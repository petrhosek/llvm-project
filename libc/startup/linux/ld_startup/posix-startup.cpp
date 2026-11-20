//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "src/__support/macros/config.h"
#include "hdr/fcntl_macros.h"
#include "src/__support/OSUtil/posix_syscalls.h"
#include "src/__support/elfldltl/posix.h"
#include "src/__support/elfldltl/unique-fd.h"
#include "src/__support/ld/memory.h"
#include "src/__support/trivial_allocator/new.h"
#include "src/__support/trivial_allocator/posix.h"
#include "hdr/sys_mman_macros.h"
#include "src/__support/macros/attributes.h"

#include "src/__support/CPP/array.h"
#include "src/__support/libc_assert.h"
#include "src/__support/libc_errno.h"
#include "src/string/memory_utils/inline_memcpy.h"
#include "src/string/memory_utils/inline_memset.h"
#include "src/string/string_length.h"
#include "src/__support/CPP/string_view.h"
#include "src/__support/CPP/utility.h"
#include "src/__support/CPP/span.h"
#include "src/__support/CPP/optional.h"

#include "startup/linux/ld_startup/allocator.h"
#include "startup/linux/ld_startup/posix.h"
#include "startup/linux/ld_startup/startup-bootstrap.h"
#include "startup/linux/ld_startup/startup-diagnostics.h"
#include "src/__support/alloc-checker.h"
#include "src/__support/OSUtil/unique_fd.h"

namespace LIBC_NAMESPACE_DECL {
namespace ld {
namespace {

constexpr cpp::string_view LD_DEBUG_PREFIX = "LD_DEBUG=";

// This is defined in assembly, and doesn't actually use the C calling
// convention.  It calls StartLd.
extern "C" [[noreturn]] void _start();

using UniqueFdFile = elfldltl::UniqueFdFile<Diagnostics>;

using Module = abi::Abi<>::Module;

using SystemPageAllocator = trivial_allocator::PosixMmap;

constexpr auto make_startup_system_page_allocator(StartupData& startup) {
  return SystemPageAllocator{startup.page_size};
}

auto make_startup_scratch_allocator(SystemPageAllocator system) {
  return make_scratch_allocator(cpp::move(system));
}

using ScratchAllocator = decltype(make_startup_scratch_allocator(SystemPageAllocator{}));

auto make_startup_initial_exec_allocator(SystemPageAllocator system) {
  return make_initial_exec_allocator(cpp::move(system));
}

using InitialExecAllocator = decltype(make_startup_initial_exec_allocator(SystemPageAllocator{}));

// This "loads" the executable image that's already in memory such that the
// StartupModule returned is fully populated like loading another module does.
cpp::pair<StartupModule*, size_t> load_executable(Diagnostics& diag, StartupData& startup,
                                                 ScratchAllocator& scratch,
                                                 InitialExecAllocator& initial_exec,
                                                 uintptr_t entry, uintptr_t phdr, uintptr_t phnum) {
  if (entry == reinterpret_cast<uintptr_t>(&_start)) [[unlikely]] {
    // The dynamic linker was started directly as a standalone program,
    // rather than via PT_INTERP.
    //
    // TODO(https://fxbug.dev/479303931): The glibc dynamic linker has the
    // useful semantics of handling command line args for various behavior
    // options and for the name of an executable to load as if it had been
    // executed with a PT_INTERP pointing at this dynamic linker.
    diag.system_error("dynamic linker executed directly, not via PT_INTERP");
    __builtin_trap();
  }

  cpp::span phdrs{reinterpret_cast<const Phdr*>(phdr), phnum};

  auto no_phdrs = [&diag]() { diag.format_error("no PT_PHDR in preloaded main executable!"); };

  // The phdrs and entry point from auxv describe the main executable, which
  // was loaded into the address space before its PT_INTERP file (this
  // dynamic linker itself).
  if (phdrs.empty()) [[unlikely]] {
    no_phdrs();
  }

  // Allocate the StartupModule for the main executable.
  StartupModule* main_executable =
      StartupModule::create(diag, scratch, abi::Abi<>::EXECUTABLE_NAME, startup.page_size);
  AllocChecker ac;
  main_executable->new_module(0, initial_exec, ac);
  check_alloc(diag, ac, "passive ABI module");
  Module& module = main_executable->decoded().module();

  // We already have the direct pointer to the phdrs in the load image, from
  // AT_PHDR even though we never see the Ehdr::phoff value.
  module.phdrs = phdrs;

  // Scan the phdrs for both the vaddr bounds that would normally be
  // determined before loading a module and for everything that would
  // normally be picked up from phdrs after loading a module.
  using PhdrPhdrObserver =
      elfldltl::PhdrSingletonObserver<elfldltl::Elf<>, elfldltl::ElfPhdrType::kPhdr>;
  cpp::optional<Phdr> phdr_phdr;
  auto phdr_info = decode_module_phdrs(
      diag, phdrs, main_executable->decoded().load_info().get_phdr_observer(startup.page_size),
      PhdrPhdrObserver{phdr_phdr});
  if (!phdr_info) {
    return {};
  }

  main_executable->decoded().set_relro(phdr_info->relro_phdr, startup.page_size);

  // The PT_PHDR gives the link-time view of the p_vaddr of the phdrs.  Since
  // we never saw the Ehdr, we can't use Ehdr::phoff to locate it among the
  // segments, so comparing that p_vaddr to the AT_PHDR value is the only way
  // to find the load bias.
  if (!phdr_phdr) [[unlikely]] {
    no_phdrs();
    __builtin_unreachable();
  }

  set_module_vaddr_bounds(module, main_executable->load_info(), phdr - phdr_phdr->vaddr);

  // The module now has enough information to use ModuleMemory.  The common
  // code expects StartupModule::loader() to have the image and load bias,
  // so set its memory() to match.  This means that destruction would munmap
  // the executable image, but the object will never be destroyed anyway.
  main_executable->memory() = ModuleMemory{module};

  // A second phdr scan is needed to decode notes now that they can be
  // accessed in memory.
  elfldltl::decode_phdrs(diag, phdrs, phdr_memory_build_id_observer(main_executable->memory(), module));

  if (phdr_info->tls_phdr) {
    main_executable->decoded().set_tls(diag, main_executable->memory(), startup.page_size,
                                      *phdr_info->tls_phdr, 1);
  }

  cpp::span<const Addr> preinit_array;
  size_t needed_count = 0;
  main_executable->set_dynamic(*main_executable->decoded().decode_dynamic(  //
      diag, main_executable->memory(), phdr_info->dyn_phdr,
      StartupModule::NeededCountObserver(needed_count),
      StartupModule::PreinitObserver(preinit_array)));
  mutable_abi.preinit_array = preinit_array;
  mutable_abi.stack_size = phdr_info->stack_size.value_or(0);

  return {main_executable, needed_count};
}

[[maybe_unused]] void protect_data(Diagnostics& diag, const StartupBootstrap& bootstrap) {
  bootstrap.on_writable_pages([&diag](uintptr_t start, size_t size) {
    void* const ptr = reinterpret_cast<void*>(start);
    if (posix_compat::mprotect(ptr, size, PROT_READ) != 0) [[unlikely]] {
      diag.system_error("cannot mprotect dynamic linker data pages", elfldltl::PosixError{libc_errno});
    }
  });
}

}  // namespace

// This gets called from the entry-point written in assembly, which just
// passes the incoming SP value as the first argument.  It returns the main
// executable entry point address to jump to after unwinding the stack back
// to the starting state.
extern "C" uintptr_t StartLd(StartupStack& stack) { // NOLINT(readability-identifier-naming)
  StartupData startup = {
      .argc = stack.argc,
      .argv = stack.argv,
      .envp = stack.envp(),
  };

  // First scan the auxv for important pointers and values.
  uintptr_t phdr = 0, phnum = 0, entry = 0;
  const void* vdso = nullptr;
  for (const auto* av = stack.get_auxv(); av->front() != 0; ++av) {
    const auto& [tag, value] = *av;
    switch (static_cast<AuxvTag>(tag)) {
      case AuxvTag::kPagesz:
        startup.page_size = value;
        break;
      case AuxvTag::kEntry:
        entry = value;
        break;
      case AuxvTag::kSysinfoEhdr:
        vdso = reinterpret_cast<const void*>(value);
        break;
      case AuxvTag::kPhdr:
        phdr = value;
        break;
      case AuxvTag::kPhnum:
        phnum = value;
        break;
      case AuxvTag::kPhent:
        LIBC_ASSERT(value == sizeof(Phdr));
        break;
      default:
        break;
    }
  }

  // First thing, bootstrap our own dynamic linking against ourselves and the
  // vDSO.  For this, nothing should go wrong so use a diagnostics object that
  // crashes the process at the first error.  But we can still use direct
  // system calls to write error messages.
  auto bootstrap_diag = elfldltl::Diagnostics{
      DiagnosticsReport(startup),
      elfldltl::DiagnosticsPanicFlags{},
  };
  StartupBootstrap bootstrap{bootstrap_diag, vdso, startup.page_size};

  // Check for the LD_DEBUG environment variable.
  for (char** ep = startup.envp; *ep; ++ep) {
    cpp::string_view str = *ep;
    if (str.size() > LD_DEBUG_PREFIX.size() && str.starts_with(LD_DEBUG_PREFIX)) {
      startup.ld_debug = true;
      break;
    }
  }

  // Now that things are bootstrapped, set up the main diagnostics object.
  Diagnostics diag{startup};

  // Set up the allocators.
  auto system_page_allocator = make_startup_system_page_allocator(startup);
  auto scratch = make_startup_scratch_allocator(system_page_allocator);
  auto initial_exec = make_startup_initial_exec_allocator(system_page_allocator);

  // "Load" the main executable.  It's usually already loaded by the system
  // program loader before the dynamic linker was loaded, so this really
  // consists of doing the bookkeeping that loading other modules does.
  auto [main_executable, needed_count] =
      load_executable(diag, startup, scratch, initial_exec, entry, phdr, phnum);

  auto open_file = [&diag](const elfldltl::Soname<>& soname) -> cpp::optional<UniqueFdFile> {
    if (UniqueFd fd{posix_compat::open(soname.c_str(), O_RDONLY)}) {
      return UniqueFdFile{cpp::move(fd), diag};
    }
    if (libc_errno != ENOENT) {
      diag.system_error("cannot open dependency ", soname.str(), ": ", elfldltl::PosixError{libc_errno});
    }
    return {};
  };

  StartupModule::link_modules(diag, scratch, initial_exec, main_executable, open_file, bootstrap,
                             needed_count, startup.page_size);

  // Bail out before relocation if there were any loading errors.
  check_errors(diag);

  if constexpr (PROTECT_DATA) {
    // Now that startup is completed, protect not only the RELRO, but also all
    // the data and bss.
    protect_data(diag, bootstrap);
  }

  // Bail out before handoff if any errors have been detected.
  check_errors(diag);

  return entry;
}

}  // namespace ld
} // namespace LIBC_NAMESPACE_DECL
