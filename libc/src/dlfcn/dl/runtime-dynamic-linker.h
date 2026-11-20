//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_LIBC_SRC_DLFCN_DL_RUNTIME_DYNAMIC_LINKER_H
#define LLVM_LIBC_SRC_DLFCN_DL_RUNTIME_DYNAMIC_LINKER_H

#include "src/__support/macros/attributes.h"
#include "src/__support/macros/config.h"
#include "hdr/dlfcn_macros.h"
#include "hdr/types/dl_info.h"
#include "src/__support/CPP/memory.h"
#include "src/__support/CPP/utility.h"  // for RTLD_* macros
#include "src/__support/elfldltl/soname.h"
#include "src/__support/CPP/expected.h"

#include "src/__support/intrusive_containers.h"

#include "src/dlfcn/dl/diagnostics.h"
#include "src/dlfcn/dl/error.h"
#include "src/dlfcn/dl/linking-session.h"
#include "src/dlfcn/dl/runtime-module.h"
#include "src/__support/alloc-checker.h"

// TODO(https://fxbug.dev/338239201): These flags should go into the new libc's
// dlfcn.h.
#ifndef RTLD_DI_TLS_MODID
#define RTLD_DI_TLS_MODID 9
#endif

#ifndef RTLD_DI_TLS_DATA
#define RTLD_DI_TLS_DATA 10
#endif

#ifndef RTLD_DI_PHDR
#define RTLD_DI_PHDR 11
#endif

namespace LIBC_NAMESPACE_DECL {
namespace dl {

using size_type = Elf::size_type;
using DlIteratePhdrCallback = int(dl_phdr_info*, size_t, void*);

// Supported dlopen flags:
LIBC_INLINE_VAR constexpr int LOCAL = RTLD_LOCAL;
LIBC_INLINE_VAR constexpr int GLOBAL = RTLD_GLOBAL;
LIBC_INLINE_VAR constexpr int NOW = RTLD_NOW;
// RTLD_LAZY functionality is not supported, but keep the flag definition
// because it's a legitimate flag that can be passed in.
LIBC_INLINE_VAR constexpr int LAZY = RTLD_LAZY;
LIBC_INLINE_VAR constexpr int NOLOAD = RTLD_NOLOAD;
LIBC_INLINE_VAR constexpr int NODELETE = RTLD_NODELETE;
// TODO(https://fxbug.dev/323425900): support glibc's RTLD_DEEPBIND flag.
// kDEEPBIND = RTLD_DEEPBIND,

// Supported dlinfo request values:
LIBC_INLINE_VAR constexpr int LINK_MAP = RTLD_DI_LINKMAP;
LIBC_INLINE_VAR constexpr int TLS_MODID = RTLD_DI_TLS_MODID;
LIBC_INLINE_VAR constexpr int TLS_DATA = RTLD_DI_TLS_DATA;
LIBC_INLINE_VAR constexpr int PHDRS = RTLD_DI_PHDR;

// Masks used to validate flag values.
LIBC_INLINE_VAR constexpr int OPEN_SYMBOL_SCOPE_MASK = LOCAL | GLOBAL;
LIBC_INLINE_VAR constexpr int OPEN_BINDING_MODE_MASK = LAZY | NOW;
LIBC_INLINE_VAR constexpr int OPEN_FLAGS_MASK = NOLOAD | NODELETE;

class RuntimeDynamicLinker {
 public:
  using Soname = elfldltl::Soname<>;

  // Create a RuntimeDynamicLinker with the passed in passive `abi`. The caller
  // is required to pass an AllocChecker and check it to verify the
  // RuntimeDynamicLinker was created and initialized successfully.
  static cpp::unique_ptr<RuntimeDynamicLinker> create(const ld::abi::Abi<>& abi,
                                                      AllocChecker& ac);

  LIBC_INLINE constexpr const ModuleList& modules() const { return _modules; }
  LIBC_INLINE constexpr ModuleList& modules() { return _modules; }

  LIBC_INLINE size_t max_static_tls_modid() const { return _abi.static_tls_modules.size(); }

  // Lookup a symbol from the given module, returning a pointer to it in memory,
  // or an error if not found (ie undefined symbol).
  cpp::expected<void*, Error> lookup_symbol(const RuntimeModule& root, const char* ref);

  // - TODO(https://fxbug.dev/339037138): Add a test exercising the system error
  // case and include it as an example for the fit::error{Error} description.

  // Open `file` with the given `mode`, returning a pointer to the loaded module
  // for the file. The `retrieve_file` argument is to the LinkingSession and
  // is called as a `fit::result<std::optional<Error>, File>(Diagnostics&, std::string_view)`
  // with the following semantics:
  //   - fit::error{std::nullopt} is a not found error
  //   - fit::error{Error} is an error type that can be passed to
  //     Diagnostics::SystemError (see <lib/elfldltl/diagnostics.h>) to give
  //     more context to the error message.
  //   - fit::ok{File} is the found elfldltl File API type for the module
  //     (see <lib/elfldltl/memory.h>).
  // The Diagnostics reference passed to `retrieve_file` is not used by the
  // function itself to report its errors, but is plumbed into the created File
  // API object that will use it for reporting file read errors.
  template <class Loader, typename RetrieveFile>
  LIBC_INLINE cpp::expected<void*, Error> open(const char* file, int mode, RetrieveFile&& retrieve_file) {
    // `mode` must be a valid value.
    if (mode & ~(OPEN_SYMBOL_SCOPE_MASK | OPEN_BINDING_MODE_MASK | OPEN_FLAGS_MASK)) {
      return cpp::unexpected{Error{"invalid mode parameter"}};
    }

    // Use a non-scoped diagnostics object for the root module. Because errors
    // are generated on this module directly, its name does not need to be
    // prefixed to the error, as is the case using ld::ScopedModuleDiagnostics.
    dl::Diagnostics diag;

    // If NULL is passed in for `file`, return a handle to the first module in
    // the modules_ list (ie the executable).
    if (!file) {
      return diag.ok(&_modules.front());
    }

    Soname name{file};
    // If a module for this file is already loaded, return a reference to it.
    // Update its global visibility if dlopen(...RTLD_GLOBAL) was passed.
    if (RuntimeModule* found = find_module(name)) {
      if (!found->reify_module_tree(diag)) {
        return diag.take_error();
      }
      if (mode & GLOBAL) {
        make_global(found->module_tree());
      }
      if (mode & NODELETE) {
        found->set_no_delete();
      }
      return diag.ok(found);
    }

    if (mode & NOLOAD) {
      return diag.ok(nullptr);
    }

    // A Module for `file` does not yet exist; create a new LinkingSession
    // to perform the loading and linking of the file and all its dependencies.
    LinkingSession<Loader> linking_session{*this};

    if (!linking_session.link(diag, name, cpp::forward<RetrieveFile>(retrieve_file))) {
      return diag.take_error();
    }

    // Commit the linking session and its mapped modules.
    LinkingResult linking_result = cpp::move(linking_session).commit();

    // Obtain a reference to the root module for the dlopen-ed file to return
    // back to the caller.
    RuntimeModule& root_module = linking_result.loaded_modules.front();

    if (auto result = add_new_tls_modules(cpp::move(linking_result.tls_modules)); !result.has_value()) {
      return cpp::unexpected(cpp::move(result.error()));
    }

    // After successful loading and relocation, append the new permanent modules
    // created by the linking session to the dynamic linker's module list.
    add_new_modules(cpp::move(linking_result.loaded_modules));

    // If RTLD_GLOBAL was passed, make the module and all of its dependencies
    // global. This is done after modules from the linking session have been
    // added to the modules_ list, because this operation may change the
    // ordering of all loaded modules.
    if (mode & GLOBAL) {
      make_global(root_module.module_tree());
    }

    if (mode & NODELETE) {
      root_module.set_no_delete();
    }

    return diag.ok(&root_module);
  }

  // Create a `dl_phdr_info` for each module in `modules_` and pass it
  // to the caller-supplied `callback`. Iteration ceases when `callback` returns
  // a non-zero value. The result of the last callback function to run is
  // returned to the caller.
  int iterate_phdr_info(DlIteratePhdrCallback* callback, void* data) const;

  // Information specified by `request` is stored in the location pointed to by
  // `info`. On success:
  //  - Returns the number of program headers if `request` is `RTLD_DI_PHDR`.
  //  - Returns 0 for all other valid `RTLD_DI_*` values.
  // An error message is returned on failure.
  cpp::expected<int, Error> dl_info(void* handle, int request, void* info);

  LIBC_INLINE const Vector<TlsModule>& dynamic_tls_modules() const { return _dynamic_tls_modules; }

 private:
  // A The RuntimeDynamicLinker can only be created with RuntimeDynamicLinker::Create...).
  LIBC_INLINE explicit RuntimeDynamicLinker(const ld::abi::Abi<>& abi) : _abi(abi) {}

  // Append new modules to the end of the `modules_`.
  void add_new_modules(ModuleList modules);

  // Append new dynamic TLS modules to the dynamic TLS array.
  cpp::expected<void, Error> add_new_tls_modules(Vector<TlsModule> tls_modules);

  // Attempt to find the loaded module with the given name, returning a nullptr
  // if the module was not found.
  RuntimeModule* find_module(Soname name);

  // Apply RTLD_GLOBAL to any module that is not already global in the provided
  // `module_tree`. When a module is promoted to global, its load order in the
  // dynamic linker's modules_ list changes: it is moved to the back of the
  // list, as if it was just loaded with RTLD_GLOBAL.
  void make_global(ModuleTree module_tree);

  // Create RuntimeModule data structures from the passive ABI and add them to
  // the dynamic linker's modules_ list. The caller is required to pass an
  // AllocChecker and check it to verify the success/failure of loading the
  // passive ABI into the RuntimeDynamicLinker.
  void populate_startup_modules(AllocChecker& ac, const ld::abi::Abi<>& abi);

  LIBC_INLINE ld::DlPhdrInfoCounts dl_phdr_info_counts() const {
    return {.adds = loaded, .subs = loaded - _modules.size()};
  }

  // Return a pointer to the beginning of a module's static or dynamic TLS block.
  void* tls_block(const RuntimeModule& module) const;

  const ld::abi::Abi<>& _abi;

  // The RuntimeDynamicLinker owns the list of all 'live' modules that have
  // been loaded into the system image.
  ModuleList _modules;

  // The dynamic TLS modules that have been loaded by dlopen.  Elements are ordered by sequentially
  // increasing TLS module ID.
  Vector<TlsModule> _dynamic_tls_modules;

  // This is incremented every time a module is loaded into the system. This
  // number only ever increases and includes startup modules.
  size_t loaded = 0;
};

}  // namespace dl
} // namespace LIBC_NAMESPACE_DECL

#endif // LLVM_LIBC_SRC_DLFCN_DL_RUNTIME_DYNAMIC_LINKER_H
