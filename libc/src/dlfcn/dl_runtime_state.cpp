//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
///
/// \file
/// Shared runtime dynamic linker integration for dlfcn and dl_iterate_phdr.
///
//===----------------------------------------------------------------------===//

#include "src/dlfcn/dl_runtime_state.h"

#ifdef LIBC_HAS_MIGRATED_DL_RUNTIME

#ifdef LIBC_FULL_BUILD
#include "config/app.h"
#endif
#include "hdr/dlfcn_macros.h"
#include "hdr/errno_macros.h"
#include "hdr/fcntl_macros.h"
#include "hdr/link_macros.h"
#include "src/__support/CPP/expected.h"
#include "src/__support/CPP/optional.h"
#include "src/__support/CPP/span.h"
#include "src/__support/CPP/string_view.h"
#include "src/__support/CPP/unique_ptr.h"
#include "src/__support/CPP/utility.h"
#include "src/__support/OSUtil/posix_syscalls.h"
#include "src/__support/OSUtil/unique_fd.h"
#include "src/__support/alloc-checker.h"
#include "src/__support/elfldltl/layout.h"
#include "src/__support/elfldltl/mmap-loader.h"
#include "src/__support/elfldltl/posix.h"
#include "src/__support/elfldltl/symbol.h"
#include "src/__support/elfldltl/unique-fd.h"
#include "src/__support/heap_array.h"
#include "src/__support/ld/abi.h"
#include "src/__support/ld/ld_abi.h"
#include "src/__support/ld/tls.h"
#include "src/__support/libc_errno.h"
#include "src/__support/macros/attributes.h"
#include "src/__support/macros/config.h"
#include "src/__support/threads/mutex.h"
#include "src/dlfcn/dl/diagnostics.h"
#include "src/dlfcn/dl/error.h"
#include "src/dlfcn/dl/runtime-dynamic-linker.h"
#include "src/dlfcn/dl/runtime-module.h"
#include "src/dlfcn/dl/tlsdesc-runtime-dynamic.h"
#include "src/string/memory_utils/inline_memcpy.h"
#include "src/string/string_length.h"

namespace LIBC_NAMESPACE_DECL {

// NOLINTBEGIN(readability-identifier-naming)
extern "C" [[gnu::weak]] char __ehdr_start[];
#ifndef LIBC_FULL_BUILD
extern "C" char **environ;
#endif
// NOLINTEND(readability-identifier-naming)

namespace dl_runtime {
namespace {

constexpr size_t ERROR_BUFFER_SIZE = 512;
constexpr size_t MAX_PATH_BUFFER_SIZE = 4096;

class LIBC_TA_CAPABILITY("mutex") DlMutex {
  Mutex inner;

public:
  constexpr DlMutex() : inner(false, false, false, false) {}
  void lock() LIBC_TA_ACQUIRE() { inner.lock(); }
  void unlock() LIBC_TA_RELEASE() { inner.unlock(); }
};

class LIBC_THREAD_ANNOTATION_ATTR(__scoped_lockable__) DlLockGuard {
  DlMutex &mutex;

public:
  explicit DlLockGuard(DlMutex &m) LIBC_TA_ACQUIRE(m) : mutex(m) {
    mutex.lock();
  }
  ~DlLockGuard() LIBC_TA_RELEASE() { mutex.unlock(); }
  DlLockGuard(const DlLockGuard &) = delete;
  DlLockGuard &operator=(const DlLockGuard &) = delete;
};

class ErrnoPreserver {
  int saved_errno;

public:
  ErrnoPreserver() : saved_errno(libc_errno) {}
  ~ErrnoPreserver() { libc_errno = saved_errno; }
  ErrnoPreserver(const ErrnoPreserver &) = delete;
  ErrnoPreserver &operator=(const ErrnoPreserver &) = delete;
};

LIBC_CONSTINIT DlMutex g_dl_mutex;
LIBC_CONSTINIT dl::RuntimeDynamicLinker *
    g_linker LIBC_TA_GUARDED(g_dl_mutex) = nullptr;

// Trivial TLS state avoids any __cxa_thread_atexit dependency.
LIBC_THREAD_LOCAL char tl_error_buffer[ERROR_BUFFER_SIZE] = {};
LIBC_THREAD_LOCAL bool tl_has_unread_error = false;
LIBC_THREAD_LOCAL size_t tl_dynamic_tls_size = 0;

void set_error_string(cpp::string_view msg) {
  size_t len = msg.size();
  if (len >= ERROR_BUFFER_SIZE)
    len = ERROR_BUFFER_SIZE - 1;
  if (len > 0)
    inline_memcpy(tl_error_buffer, msg.data(), len);
  tl_error_buffer[len] = '\0';
  tl_has_unread_error = true;
}

void record_error(dl::Error &&err) { set_error_string(err.take_str()); }

void clear_error() { tl_has_unread_error = false; }

const ld::abi::Abi<> &active_or_fallback_abi() LIBC_TA_REQUIRES(g_dl_mutex) {
  const ld::abi::Abi<> &abi = passive_ld_abi();
  if (abi.loaded_modules)
    return abi;

  // Synthesize a minimal single-module passive ABI for static binaries/tests.
  LIBC_CONSTINIT static ld::abi::Abi<>::Module fallback_module =
      ld::abi::Abi<>::Module::linker_zero_initialized();
  LIBC_CONSTINIT static ld::abi::Abi<> fallback_abi{};
  LIBC_CONSTINIT static bool initialized = false;
  if (!initialized) {
    fallback_module.init_linker_zero_initialized();
    fallback_module.link_map.name = elfldltl::AbiPtr<const char>{""};
    const auto *ehdr = reinterpret_cast<const ElfW(Ehdr) *>(__ehdr_start);
    if (ehdr != nullptr) {
      const uintptr_t ehdr_addr = reinterpret_cast<uintptr_t>(ehdr);
      uintptr_t load_bias = ehdr_addr;
      fallback_module.vaddr_start = ehdr_addr;
      fallback_module.vaddr_end = ehdr_addr + sizeof(ElfW(Ehdr));
      if (ehdr->e_phoff != 0 && ehdr->e_phnum != 0) {
        const auto *phdrs = reinterpret_cast<const elfldltl::Elf<>::Phdr *>(
            ehdr_addr + ehdr->e_phoff);
        fallback_module.phdrs =
            cpp::span<const elfldltl::Elf<>::Phdr>{phdrs, ehdr->e_phnum};
        for (const auto &phdr : fallback_module.phdrs) {
          if (phdr.type == elfldltl::ElfPhdrType::kLoad) {
            load_bias = ehdr_addr - phdr.vaddr;
            break;
          }
        }
        uintptr_t max_end = fallback_module.vaddr_end;
        for (const auto &phdr : fallback_module.phdrs) {
          if (phdr.type == elfldltl::ElfPhdrType::kLoad) {
            uintptr_t seg_end = load_bias + phdr.vaddr + phdr.memsz;
            if (seg_end > max_end)
              max_end = seg_end;
          }
        }
        fallback_module.vaddr_end = max_end;
      }
      fallback_module.link_map.addr = load_bias;
    }
    static constexpr elfldltl::Elf<>::Dyn NULL_DYN{};
    fallback_module.link_map.ld =
        elfldltl::AbiPtr<const elfldltl::Elf<>::Dyn>{&NULL_DYN};
    fallback_module.symbols_visible = true;
    fallback_abi.loaded_modules =
        elfldltl::AbiPtr<const ld::abi::Abi<>::Module>{&fallback_module};
    initialized = true;
  }
  return fallback_abi;
}

dl::RuntimeDynamicLinker *ensure_linker_locked() LIBC_TA_REQUIRES(g_dl_mutex) {
  if (g_linker != nullptr)
    return g_linker;
  AllocChecker ac;
  cpp::unique_ptr<dl::RuntimeDynamicLinker> created =
      dl::RuntimeDynamicLinker::create(active_or_fallback_abi(), ac);
  if (!ac) {
    set_error_string("out of memory initializing dynamic linker");
    return nullptr;
  }
  g_linker = created.release();
  return g_linker;
}

bool ensure_calling_thread_dynamic_tls(const dl::RuntimeDynamicLinker &linker)
    LIBC_TA_REQUIRES(g_dl_mutex) {
  const auto &dynamic_tls_modules = linker.dynamic_tls_modules();
  const size_t target_size = dynamic_tls_modules.size();
  if (target_size <= tl_dynamic_tls_size)
    return true;

  AllocChecker ac;
  dl::SizedDynamicTlsArray new_blocks =
      dl::make_dynamic_tls_array(ac, target_size);
  if (!ac)
    return false;

  for (size_t i = tl_dynamic_tls_size; i < target_size; ++i) {
    AllocChecker block_ac;
    new_blocks[i] = dl::DynamicTlsPtr::create(block_ac, dynamic_tls_modules[i]);
    if (!block_ac)
      return false;
  }

  dl::SizedDynamicTlsArray old_blocks = dl::adopt_dynamic_tls_array(
      dl::exchange_runtime_dynamic_blocks({}), tl_dynamic_tls_size);
  for (size_t i = 0; i < tl_dynamic_tls_size; ++i)
    new_blocks[i] = cpp::move(old_blocks[i]);
  old_blocks.reset();

  (void)dl::exchange_runtime_dynamic_blocks(cpp::move(new_blocks));
  tl_dynamic_tls_size = target_size;
  return true;
}

cpp::string_view find_env_var(cpp::string_view key) {
#ifdef LIBC_FULL_BUILD
  auto *envp = reinterpret_cast<char *const *>(app.env_ptr);
#else
  char *const *envp = environ;
#endif
  if (envp == nullptr)
    return {};
  for (; *envp != nullptr; ++envp) {
    cpp::string_view entry{*envp, internal::string_length(*envp)};
    if (entry.size() > key.size() && entry.substr(0, key.size()) == key &&
        entry[key.size()] == '=') {
      return entry.substr(key.size() + 1);
    }
  }
  return {};
}

using RetrieveResult = cpp::expected<elfldltl::UniqueFdFile<dl::Diagnostics>,
                                     cpp::optional<elfldltl::PosixError>>;

int try_open_in_dir(cpp::string_view dir, cpp::string_view filename) {
  if (dir.empty())
    return -1;
  bool need_slash = dir[dir.size() - 1] != '/';
  size_t total = dir.size() + (need_slash ? 1 : 0) + filename.size();
  if (total + 1 > MAX_PATH_BUFFER_SIZE) {
    libc_errno = ENAMETOOLONG;
    return -1;
  }
  char path_buf[MAX_PATH_BUFFER_SIZE];
  inline_memcpy(path_buf, dir.data(), dir.size());
  size_t pos = dir.size();
  if (need_slash)
    path_buf[pos++] = '/';
  inline_memcpy(path_buf + pos, filename.data(), filename.size());
  path_buf[pos + filename.size()] = '\0';
  return posix_compat::open(path_buf, O_RDONLY | O_CLOEXEC);
}

RetrieveResult retrieve_posix_file(dl::Diagnostics &diag,
                                   cpp::string_view filename) {
  auto finish_fd = [&](int fd) -> RetrieveResult {
    return cpp::ok(elfldltl::UniqueFdFile<dl::Diagnostics>{UniqueFd{fd}, diag});
  };

  bool has_slash = false;
  for (char c : filename) {
    if (c == '/') {
      has_slash = true;
      break;
    }
  }

  if (has_slash) {
    if (filename.size() + 1 > MAX_PATH_BUFFER_SIZE)
      return cpp::unexpected(cpp::optional<elfldltl::PosixError>{
          elfldltl::PosixError{ENAMETOOLONG}});
    char path_buf[MAX_PATH_BUFFER_SIZE];
    inline_memcpy(path_buf, filename.data(), filename.size());
    path_buf[filename.size()] = '\0';
    int fd = posix_compat::open(path_buf, O_RDONLY | O_CLOEXEC);
    if (fd >= 0)
      return finish_fd(fd);
    if (libc_errno == ENOENT)
      return cpp::unexpected(cpp::optional<elfldltl::PosixError>{cpp::nullopt});
    return cpp::unexpected(
        cpp::optional<elfldltl::PosixError>{elfldltl::PosixError{libc_errno}});
  }

  cpp::string_view ld_lib_path = find_env_var("LD_LIBRARY_PATH");
  while (!ld_lib_path.empty()) {
    size_t colon = 0;
    while (colon < ld_lib_path.size() && ld_lib_path[colon] != ':')
      ++colon;
    cpp::string_view dir = ld_lib_path.substr(0, colon);
    int fd = try_open_in_dir(dir, filename);
    if (fd >= 0)
      return finish_fd(fd);
    if (colon >= ld_lib_path.size())
      break;
    ld_lib_path = ld_lib_path.substr(colon + 1);
  }

  static constexpr cpp::string_view DEFAULT_DIRS[] = {"/lib64", "/usr/lib64",
                                                      "/lib", "/usr/lib"};
  for (cpp::string_view dir : DEFAULT_DIRS) {
    int fd = try_open_in_dir(dir, filename);
    if (fd >= 0)
      return finish_fd(fd);
  }

  return cpp::unexpected(cpp::optional<elfldltl::PosixError>{cpp::nullopt});
}

bool is_valid_module_handle_locked(const dl::RuntimeDynamicLinker &linker,
                                   const void *handle)
    LIBC_TA_REQUIRES(g_dl_mutex) {
  for (const dl::RuntimeModule &mod : linker.modules()) {
    if (&mod == handle)
      return true;
  }
  return false;
}

bool resolve_symbol_in_module(dl::RuntimeDynamicLinker &linker,
                              const dl::RuntimeModule &mod,
                              const elfldltl::Elf<>::Sym &sym, void **out_addr)
    LIBC_TA_REQUIRES(g_dl_mutex) {
  if (sym.type() == elfldltl::ElfSymType::kTls) {
    if (mod.tls_module_id() == 0) {
      set_error_string("dlsym: TLS module has no TLS segment");
      return false;
    }
    if (!ensure_calling_thread_dynamic_tls(linker)) {
      set_error_string("dlsym: out of memory allocating dynamic TLS");
      return false;
    }
    void *tls_base = nullptr;
    auto tls_res = linker.dl_info(const_cast<dl::RuntimeModule *>(&mod),
                                  RTLD_DI_TLS_DATA, &tls_base);
    if (!tls_res.has_value()) {
      record_error(cpp::move(tls_res.error()));
      return false;
    }
    if (tls_base == nullptr) {
      set_error_string("dlsym: TLS block unavailable");
      return false;
    }
    *out_addr = reinterpret_cast<void *>(reinterpret_cast<uintptr_t>(tls_base) +
                                         sym.value);
    return true;
  }
  *out_addr = reinterpret_cast<void *>(sym.value +
                                       static_cast<uintptr_t>(mod.load_bias()));
  return true;
}

} // namespace

bool has_active_runtime() {
  DlLockGuard lock(g_dl_mutex);
  return g_linker != nullptr || passive_ld_abi().loaded_modules;
}

void *open(const char *file, int mode) {
  ErrnoPreserver preserve_errno;
  if ((mode & (RTLD_LAZY | RTLD_NOW)) == 0) {
    set_error_string("invalid mode parameter: missing RTLD_LAZY or RTLD_NOW");
    return nullptr;
  }

  dl::RuntimeModule *loaded_mod = nullptr;
  {
    DlLockGuard lock(g_dl_mutex);
    dl::RuntimeDynamicLinker *linker = ensure_linker_locked();
    if (linker == nullptr)
      return nullptr;

    auto res =
        linker->open<elfldltl::MmapLoader<>>(file, mode, retrieve_posix_file);
    if (!res.has_value()) {
      record_error(cpp::move(res.error()));
      return nullptr;
    }
    if (!ensure_calling_thread_dynamic_tls(*linker)) {
      set_error_string("out of memory allocating dynamic TLS");
      return nullptr;
    }
    clear_error();
    void *handle = res.value();
    if (handle == nullptr)
      return nullptr;
    loaded_mod = &dl::RuntimeModule::from_ptr(handle);
    dl::Diagnostics tree_diag;
    if (!loaded_mod->reify_module_tree(tree_diag)) {
      record_error(tree_diag.take_error().error());
      return nullptr;
    }
  }
  // Run module initializers outside the global dynamic linker lock.
  loaded_mod->initialize_module_tree();
  return loaded_mod;
}

void *sym(void *__restrict handle, const char *__restrict name,
          uintptr_t caller_addr) {
  ErrnoPreserver preserve_errno;
  if (name == nullptr) {
    set_error_string("dlsym: null symbol name");
    return nullptr;
  }

  DlLockGuard lock(g_dl_mutex);
  dl::RuntimeDynamicLinker *linker = ensure_linker_locked();
  if (linker == nullptr)
    return nullptr;

  if (handle == RTLD_DEFAULT || handle == RTLD_NEXT) {
    bool skip_until_caller = (handle == RTLD_NEXT);
    bool seen_caller = false;
    elfldltl::SymbolName sym_name{name};
    for (const dl::RuntimeModule &mod : linker->modules()) {
      if (skip_until_caller && !seen_caller) {
        if (caller_addr >= mod.module().vaddr_start &&
            caller_addr < mod.module().vaddr_end) {
          seen_caller = true;
        }
        continue;
      }
      if (!mod.is_global())
        continue;
      if (const auto *found = sym_name.lookup(mod.symbol_info())) {
        void *resolved = nullptr;
        if (!resolve_symbol_in_module(*linker, mod, *found, &resolved))
          return nullptr;
        clear_error();
        return resolved;
      }
    }
    set_error_string("undefined symbol");
    return nullptr;
  }

  if (!is_valid_module_handle_locked(*linker, handle)) {
    set_error_string("invalid library handle");
    return nullptr;
  }

  dl::RuntimeModule &root = dl::RuntimeModule::from_ptr(handle);
  dl::Diagnostics tree_diag;
  if (!root.reify_module_tree(tree_diag)) {
    record_error(tree_diag.take_error().error());
    return nullptr;
  }
  if (!ensure_calling_thread_dynamic_tls(*linker)) {
    set_error_string("dlsym: out of memory allocating dynamic TLS");
    return nullptr;
  }

  auto res = linker->lookup_symbol(root, name);
  if (!res.has_value()) {
    record_error(cpp::move(res.error()));
    return nullptr;
  }
  clear_error();
  return res.value();
}

int close(void *handle) {
  ErrnoPreserver preserve_errno;
  DlLockGuard lock(g_dl_mutex);
  dl::RuntimeDynamicLinker *linker = ensure_linker_locked();
  if (linker == nullptr)
    return -1;
  if (!is_valid_module_handle_locked(*linker, handle)) {
    set_error_string("invalid library handle");
    return -1;
  }
  clear_error();
  return 0;
}

char *error() {
  if (!tl_has_unread_error)
    return nullptr;
  tl_has_unread_error = false;
  return tl_error_buffer;
}

int addr(const void *__restrict addr_ptr, Dl_info *__restrict info_out) {
  ErrnoPreserver preserve_errno;
  if (info_out == nullptr)
    return 0;
  const uintptr_t vaddr = reinterpret_cast<uintptr_t>(addr_ptr);

  DlLockGuard lock(g_dl_mutex);
  dl::RuntimeDynamicLinker *linker = ensure_linker_locked();
  if (linker == nullptr)
    return 0;

  for (const dl::RuntimeModule &mod : linker->modules()) {
    const auto &abi_mod = mod.module();
    if (vaddr < abi_mod.vaddr_start || vaddr >= abi_mod.vaddr_end)
      continue;

    const uintptr_t base = abi_mod.link_map.addr;
    info_out->dli_fname = abi_mod.link_map.name.get();
    info_out->dli_fbase = reinterpret_cast<void *>(base);
    info_out->dli_sname = nullptr;
    info_out->dli_saddr = nullptr;

    if (const auto *sym = abi_mod.symbols.lookup_vaddr(vaddr - base)) {
      info_out->dli_saddr = reinterpret_cast<void *>(sym->value + base);
      info_out->dli_sname = abi_mod.symbols.string(sym->name);
    }
    return 1;
  }
  return 0;
}

int info(void *__restrict handle, int request, void *__restrict out) {
  ErrnoPreserver preserve_errno;
  if (out == nullptr) {
    set_error_string("dlinfo: null output pointer");
    return -1;
  }
  DlLockGuard lock(g_dl_mutex);
  dl::RuntimeDynamicLinker *linker = ensure_linker_locked();
  if (linker == nullptr)
    return -1;
  if (!is_valid_module_handle_locked(*linker, handle)) {
    set_error_string("invalid library handle");
    return -1;
  }
  if (!ensure_calling_thread_dynamic_tls(*linker)) {
    set_error_string("dlinfo: out of memory allocating dynamic TLS");
    return -1;
  }
  auto res = linker->dl_info(handle, request, out);
  if (!res.has_value()) {
    record_error(cpp::move(res.error()));
    return -1;
  }
  clear_error();
  return res.value();
}

int iterate_phdr(IteratePhdrCallback *callback, void *data) {
  if (callback == nullptr)
    return 0;
  DlLockGuard lock(g_dl_mutex);
  dl::RuntimeDynamicLinker *linker = nullptr;
  {
    ErrnoPreserver preserve_errno;
    linker = ensure_linker_locked();
    if (linker == nullptr)
      return 0;
    (void)ensure_calling_thread_dynamic_tls(*linker);
  }
  return linker->iterate_phdr_info(callback, data);
}

} // namespace dl_runtime
} // namespace LIBC_NAMESPACE_DECL

#else // !LIBC_HAS_MIGRATED_DL_RUNTIME

namespace LIBC_NAMESPACE_DECL {
namespace dl_runtime {

bool has_active_runtime() { return false; }
void *open(const char *, int) { return nullptr; }
void *sym(void *__restrict, const char *__restrict, uintptr_t) {
  return nullptr;
}
int close(void *) { return -1; }
char *error() { return nullptr; }
int addr(const void *__restrict, Dl_info *__restrict) { return 0; }
int info(void *__restrict, int, void *__restrict) { return -1; }
int iterate_phdr(IteratePhdrCallback *, void *) { return 0; }

} // namespace dl_runtime
} // namespace LIBC_NAMESPACE_DECL

#endif // LIBC_HAS_MIGRATED_DL_RUNTIME
