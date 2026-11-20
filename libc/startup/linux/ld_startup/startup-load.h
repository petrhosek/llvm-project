//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_LIBC_STARTUP_LINUX_LD_STARTUP_STARTUP_LOAD_H
#define LLVM_LIBC_STARTUP_LINUX_LD_STARTUP_STARTUP_LOAD_H

#include "src/__support/macros/attributes.h"
#include "src/__support/macros/config.h"
#include "src/__support/elfldltl/dynamic.h"
#include "src/__support/elfldltl/fd.h"
#include "src/__support/elfldltl/link.h"
#include "src/__support/elfldltl/load.h"
#include "src/__support/elfldltl/relocation.h"
#include "src/__support/elfldltl/relro.h"
#include "src/__support/elfldltl/resolve.h"
#include "src/__support/elfldltl/self.h"
#include "src/__support/elfldltl/soname.h"
#include "src/__support/elfldltl/static-vector.h"
#include "src/__support/ld/decoded-module-in-memory.h"
#include "src/__support/ld/load-module.h"
#include "src/__support/ld/load.h"
#include "src/__support/ld/tls.h"
#include "src/__support/ld/tlsdesc.h"

#include "src/__support/CPP/algorithm.h"
#include "src/__support/CPP/span.h"
#include "src/__support/CPP/optional.h"
#include "src/__support/CPP/utility.h"
#include "src/__support/CPP/new.h"
#include "src/__support/CPP/string_view.h"
#include "src/__support/CPP/iterator.h"
#include "src/__support/libc_assert.h"

#include "src/__support/intrusive_containers.h"

#include "startup/linux/ld_startup/allocator.h"
#include "startup/linux/ld_startup/mutable-abi.h"
#include "startup/linux/ld_startup/startup-bootstrap.h"
#include "startup/linux/ld_startup/startup-diagnostics.h"
#include "src/__support/alloc-checker.h"

namespace LIBC_NAMESPACE_DECL {
namespace ld {

// The startup dynamic linker always uses the default ELF layout.
using Elf = elfldltl::Elf<>;
using size_type = Elf::size_type;
using Addr = Elf::Addr;
using Addend = Elf::Addend;
using Ehdr = Elf::Ehdr;
using Phdr = Elf::Phdr;
using Sym = Elf::Sym;
using Dyn = Elf::Dyn;
using TlsDescGot = Elf::TlsDescGot<>;

// StartupLoadModule::Load returns this.
struct StartupLoadResult {
  // This is the number of DT_NEEDED entries seen.  Their strings can't be
  // decoded without a second elfldltl::DecodeDynamic scan since the first one
  // has to find DT_STRTAB and it might not be first.  But the first scan
  // counts how many entries there are, so the second scan can be
  // short-circuited rather than always doing a full O(n) scan of all entries.
  size_t needed_count = 0;

  // These are only of interest for the main executable.
  uintptr_t entry = 0;                  // Runtime entry point address.
  cpp::span<const Addr> preinit_array;  // DT_PREINIT_ARRAY
  cpp::optional<size_t> stack_size;     // Requested initial stack size.
};

LIBC_INLINE_VAR constexpr LocalRuntimeTlsDescResolver TLS_DESC_RESOLVER{};

// StartupLoadModule is the LoadModule type used in the startup dynamic linker.
// Its LoadInfo uses fixed storage bounded by kMaxSegments.  The Module is
// allocated separately using the initial-exec allocator.

using StartupLoadModuleBase = LoadModule<DecodedModuleInMemory<>>;

template <class Loader>
struct StartupLoadModule : public StartupLoadModuleBase,
                           DoublyLinkedListable<StartupLoadModule<Loader>*> {
 public:
  using List =
      DoublyLinkedList<StartupLoadModule*, DefaultObjectTag, SizeOrder::Constant>;
  using PreloadedModulesList = cpp::pair<List, cpp::span<const Dyn>>;

  using NeededCountObserver = elfldltl::DynamicTagCountObserver<Elf, elfldltl::ElfDynTag::kNeeded>;

  using PreinitObserver = elfldltl::DynamicPreinitObserver<Elf>;

  StartupLoadModule() = delete;

  LIBC_INLINE StartupLoadModule(StartupLoadModule&&) = default;

  template <typename... LoaderArgs>
  LIBC_INLINE explicit StartupLoadModule(const elfldltl::Soname<>& name, LoaderArgs&&... loader_args)
      : StartupLoadModuleBase{name}, loader{cpp::forward<LoaderArgs>(loader_args)...} {}

  // This uses the given scratch allocator to create a new module object.
  template <class Allocator, typename... LoaderArgs>
  LIBC_INLINE static StartupLoadModule* create(Diagnostics& diag, Allocator& allocator,
                                const elfldltl::Soname<>& name, LoaderArgs&&... loader_args) {
    AllocChecker ac;
    StartupLoadModule* module =
        new (allocator, ac) StartupLoadModule{name, cpp::forward<LoaderArgs>(loader_args)...};
    check_alloc(diag, ac, "temporary module data structure");
    return module;
  }

  // Read the file and use Loader::Load on it.  If at least partially
  // successful, this uses the given initial-exec allocator to set up the
  // passive ABI module in this->module().  The allocator only guarantees two
  // mutable allocations at a time, so the caller must then promptly splice it
  // into the link_map list before the next Load call allocates the next one.
  // The scratch allocator is used for data only needed during startup, such as
  // the program headers read from the file.
  template <class ScratchAllocator, class Allocator, class File, class... PhdrObservers>
  [[nodiscard]] LIBC_INLINE StartupLoadResult load(Diagnostics& diag, ScratchAllocator& scratch,
                                       Allocator& allocator, File&& file, uint32_t symbolizer_modid,
                                       size_type& max_tls_modid,
                                       PhdrObservers&&... phdr_observers) {
    // Diagnostics sent to diag during loading will be prefixed with the module
    // name, unless the name is empty as it is for the main executable.
    ScopedModuleDiagnostics module_diag(diag, this->name().str());

    // Allocate the Module object first.
    AllocChecker ac;
    this->new_module(symbolizer_modid, allocator, ac);
    check_alloc(diag, ac, "passive ABI module");

    // All modules allocated by StartupModule are part of the initial exec set
    // and their symbols are inherently visible.
    decoded().module().symbols_visible = true;

    // Read the file header and program headers and map in the image.  This
    // fills in load_info() as well as the module vaddr bounds and phdrs
    // fields.  The program headers go into scratch memory rather than onto the
    // stack, since the startup stack is very small.  Note that module().phdrs
    // might remain empty if the phdrs aren't in the load image, so
    // DecodeFromMemory will keep using the copy read from the file instead.
    auto phdr_allocator = [&diag, &scratch](size_t count) -> cpp::optional<cpp::span<Phdr>> {
      if (count > MAX_PHDRS) [[unlikely]] {
        return cpp::nullopt;
      }
      AllocChecker ac;
      Phdr* phdrs = new (scratch, ac) Phdr[count];
      check_alloc(diag, ac, "program headers");
      return cpp::span{phdrs, count};
    };
    auto headers = decoded().load_from_file(diag, loader, cpp::forward<File>(file), phdr_allocator,
                                          cpp::forward<PhdrObservers>(phdr_observers)...);
    if (!headers) [[unlikely]] {
      return {};
    }

    // Now that there is a Memory object to use, decode everything else.
    StartupLoadResult result;
    if (auto decode_result = decoded().decode_from_memory(  //
            diag, memory(), loader.page_size(), *headers, max_tls_modid,
            NeededCountObserver(result.needed_count), PreinitObserver(result.preinit_array)))
        [[likely]] {
      // Save the span of Dyn entries for LoadDeps to scan later.  With that,
      // everything is now prepared to proceed with loading dependencies and
      // performing relocation.
      _dynamic = decode_result->dynamic;

      // The caller may also want these fields for a main executable.
      result.entry = decode_result->entry + loader.load_bias();
      result.stack_size = decode_result->stack_size;
    }
    return result;
  }

  // If a module is constructed manually rather than by Load, this points it at
  // its PT_DYNAMIC segment in memory.
  LIBC_INLINE void set_dynamic(cpp::span<const Dyn> dynamic) { _dynamic = dynamic; }

  LIBC_INLINE void relocate(Diagnostics& diag, const List& modules) {
    elfldltl::relocate_relative(diag, memory(), reloc_info(), load_bias());
    auto resolver =
        elfldltl::make_symbol_resolver(*this, modules, diag, TLS_DESC_RESOLVER, ld::RESOLVER_POLICY);
    elfldltl::relocate_symbolic(memory(), diag, reloc_info(), symbol_info(), load_bias(), resolver);
  }

  // Since later failures will be fatal anyway, we can go ahead and commit the
  // mappings so the Loader destructor won't unmap the module.  Transferring
  // ownership of the mappings and ending the lifetime of the Loader object is
  // part of preparing to apply RELRO protections.  But we have no need to hold
  // onto the Loader::Relro capability any longer.
  LIBC_INLINE void commit_and_protect_relro(Diagnostics& diag) {
    cpp::ignore = decoded().commit_loader(cpp::move(loader)).commit(diag);
  }

  LIBC_INLINE List make_list() {
    List list;
    list.push_back(this);
    return list;
  }

  // This is only valid until CommitAndProtectRelro() is called.
  LIBC_INLINE auto& memory() { return loader.memory(); }

  template <typename ScratchAllocator, typename InitialExecAllocator, typename GetDepFile,
            typename... LoaderArgs>
  LIBC_INLINE static void link_modules(Diagnostics& diag, ScratchAllocator& scratch,
                          InitialExecAllocator& initial_exec, StartupLoadModule* main_executable,
                          GetDepFile&& get_dep_file, StartupBootstrap& bootstrap,
                          size_t executable_needed_count, LoaderArgs&&... loader_args) {
    main_executable->decoded().module().symbols_visible = true;

    // The main executable implicitly can use static TLS and doesn't have to
    // have DF_STATIC_TLS set at link time.
    main_executable->decoded().module().symbols.set_flags(
        main_executable->module().symbols.flags() | elfldltl::ElfDynFlags::kStaticTls);

    List modules = main_executable->make_list();
    List preloaded_modules =
        make_preloaded_list(diag, scratch, bootstrap.preloaded(), loader_args...);

    // This will be incremented by each Load() of a module that has a PT_TLS.
    size_type max_tls_modid = main_executable->tls_module_id();

    load_deps(diag, scratch, initial_exec, modules, preloaded_modules, executable_needed_count,
             cpp::forward<GetDepFile>(get_dep_file), max_tls_modid, loader_args...);
    check_errors(diag);

    // This assigns static TLS offsets, so it must happen before relocation.
    populate_abi_tls(diag, initial_exec, modules, max_tls_modid);

    relocate_modules(diag, modules);
    check_errors(diag);

    populate_abi_loaded_modules(modules, cpp::move(preloaded_modules));
    populate_abi_rdebug(modules);

    commit_modules(diag, cpp::move(modules));
  }

 private:
  LIBC_INLINE void preload(Diagnostics& diag, Module& module, cpp::span<const Dyn> dynamic) {
    decoded().set_module(module);
    _dynamic = dynamic;

    // Scan the phdrs to populate the LoadInfo just so it can be used for
    // things like symbolizer markup.
    elfldltl::decode_phdrs(diag, module.phdrs.get(),
                          decoded().load_info().get_phdr_observer(loader.page_size()));
  }

  LIBC_INLINE bool is_loaded() const { return decoded().has_module(); }

  template <typename Allocator, typename... LoaderArgs>
  LIBC_INLINE static List make_preloaded_list(Diagnostics& diag, Allocator& allocator,
                                cpp::span<Bootstrap::Preloaded> modules,
                                LoaderArgs&&... loader_args) {
    List preloaded_modules;
    for (const auto& [module, dyn] : modules) {
      StartupLoadModule* m = create(diag, allocator, module.soname, loader_args...);
      m->preload(diag, module, dyn);
      preloaded_modules.push_back(m);
    }
    return preloaded_modules;
  }

  LIBC_INLINE void add_to_passive_abi(typename List::iterator it, bool symbols_visible) {
    decoded().module().symbols_visible = symbols_visible;
    auto& ins_link_map = it->decoded().module().link_map;
    auto& this_link_map = decoded().module().link_map;
    ins_link_map.next = &this_link_map;
    this_link_map.prev = &ins_link_map;
  }

  // If `soname` is found in `preloaded_modules` it will be removed from that
  // list and pushed into `modules`, making the symbols from those modules
  // visible to the program.
  LIBC_INLINE static bool find_module(List& modules, List& preloaded_modules, const elfldltl::Soname<>& soname) {
    if (cpp::find(modules.begin(), modules.end(), soname) != modules.end()) {
      return true;
    }
    if (auto found = cpp::find(preloaded_modules.begin(), preloaded_modules.end(), soname);
        found != preloaded_modules.end()) {
      modules.push_back(preloaded_modules.erase(found));
      return true;
    }
    return false;
  }

  template <typename Allocator, typename... LoaderArgs>
  LIBC_INLINE void enqueue_deps(Diagnostics& diag, Allocator& allocator, List& modules, List& preloaded_modules,
                   size_t needed_count, LoaderArgs&&... loader_args) {
    auto handle_needed = [&](cpp::string_view soname_str) {
      LIBC_ASSERT(needed_count > 0);
      elfldltl::Soname<> soname{soname_str};
      if (!find_module(modules, preloaded_modules, soname)) {
        modules.push_back(create(diag, allocator, soname, loader_args...));
      }
      return --needed_count > 0;
    };

    auto observer = elfldltl::DynamicNeededObserver(symbol_info(), handle_needed);
    elfldltl::decode_dynamic(diag, memory(), _dynamic, observer);
  }

  // `get_dep_file` is called as `std::optional<File>(std::string_view)`.
  // File must meet the requirements of a File type described in
  // lib/elfldltl/memory.h.
  template <typename ScratchAllocator, typename InitialExecAllocator, typename GetDepFile,
            typename... LoaderArgs>
  LIBC_INLINE static void load_deps(Diagnostics& diag, ScratchAllocator& scratch,
                       InitialExecAllocator& initial_exec, List& modules, List& preloaded_modules,
                       size_t needed_count, GetDepFile&& get_dep_file, size_type& max_tls_modid,
                       LoaderArgs&&... loader_args) {
    // Note, this assumes that ModuleList iterators are not invalidated after
    // push_back(), done by `EnqueueDeps`. This is true of lists and
    // StaticVector. No assumptions are made on the validity of the end()
    // iterator, so it is checked at every iteration.
    uint32_t symbolizer_modid = 0;
    for (auto it = modules.begin(); it != modules.end(); it++) {
      const bool was_already_loaded = it->is_loaded();
      if (was_already_loaded) {
        it->decoded().module().symbolizer_modid = symbolizer_modid++;
      } else if (auto file = get_dep_file(it->name())) {
        needed_count =
            it->load(diag, scratch, initial_exec, *file, symbolizer_modid++, max_tls_modid)
                .needed_count;
        LIBC_ASSERT(it->is_loaded());
      } else {
        diag.missing_dependency(it->name().str());
        return;
      }
      // The main executable is always first in the list, so its prev is
      // already correct and adding the second module will set its next.
      if (it != modules.begin()) {
        it->add_to_passive_abi(cpp::prev(it), true);
        // Referenced preloaded modules can't have DT_NEEDED, do don't bother
        // enqueuing their deps.
        if (was_already_loaded) {
          continue;
        }
      }
      it->enqueue_deps(diag, scratch, modules, preloaded_modules, needed_count, loader_args...);
    }
  }

  LIBC_INLINE static void relocate_modules(Diagnostics& diag, List& modules) {
    for (auto& module : modules) {
      ScopedModuleDiagnostics module_diag{diag, module.name().str()};
      module.relocate(diag, modules);
      module.commit_and_protect_relro(diag);
    }
  }

  LIBC_INLINE static void commit_modules(Diagnostics& diag, List modules) {
    while (!modules.is_empty()) {
      auto* module = modules.pop_front();
      diag.report().report_module_loaded(*module);
      // The `operator delete` this calls does nothing since the scratch
      // allocator doesn't support deallocation per se since the scratch
      // memory will be deallocated en masse, but this calls destructors.
      delete module;
    }
  }

  LIBC_INLINE static void populate_abi_loaded_modules(List& modules, List preloaded_modules) {
    // We want to add the remaining modules to the list. Their symbols aren't
    // visible for symbolic resolution, but the program can still use their
    // functions even with no relocations resolving to their symbols.
    // Therefore, we need to add these modules to the global module list so
    // they can still be seen by dl_iterate_phdr for unwinding purposes.  For
    // example, TLSDESC implementation code lives in the dynamic linker and
    // will be called as part of the TLS implementation without ever having a
    // DT_NEEDED on ld.so. On systems other than Fuchsia it may also be
    // possible to get code from the vDSO without an explicit DT_NEEDED, which
    // is common on Linux.
    auto last = cpp::prev(modules.end());
    modules.splice(modules.end(), preloaded_modules);
    for (auto next = cpp::next(last), end = modules.end(); next != end; last = next, next++) {
      // Assign increasing symbolizer module IDs to the preloaded module now,
      // so the ID order matches the list order.  Its module() is still mutable
      // since it's in .bss rather than coming from the InitialExecAllocator.
      next->decoded().module().symbolizer_modid = last->module().symbolizer_modid + 1;
      next->add_to_passive_abi(last, false);
    }

    ld::mutable_abi.loaded_modules = &modules.begin()->module();
    ld::mutable_abi.loaded_modules_count = modules.size();
  }

  LIBC_INLINE static void populate_abi_rdebug(const List& modules) {
    ld::mutable_r_debug.version = elfldltl::R_DEBUG_VERSION;
    ld::mutable_r_debug.map = &modules.begin()->module().link_map;
    LIBC_ASSERT(ld::mutable_r_debug.state == elfldltl::RDebugState::kConsistent);
    ld::mutable_r_debug.ldbase = elfldltl::Self<>::load_bias();
  }

  // The passive ABI's TlsModule structs are allocated in a contiguous array
  // indexed by TLS module ID, so they cannot be built up piecemeal in their
  // final locations.  Instead, they're stored directly in the LoadModule when
  // a module has one.  This collects all those and copies them into the
  // passive ABI's array.
  template <typename InitialExecAllocator>
  LIBC_INLINE static void populate_abi_tls(Diagnostics& diag, InitialExecAllocator& initial_exec_allocator,
                             List& modules, size_type max_tls_modid) {
    if (max_tls_modid > 0) {
      auto new_array = [&diag, &initial_exec_allocator, max_tls_modid](auto& result) {
        using T = typename cpp::decay_t<decltype(result.front())>;
        AllocChecker ac;
        T* array = new (initial_exec_allocator, ac) T[max_tls_modid];
        check_alloc(diag, ac, "passive ABI for TLS modules");
        result = {array, max_tls_modid};
      };

      cpp::span<TlsModule> tls_modules;
      cpp::span<Addr> tls_offsets;
      new_array(tls_modules);
      new_array(tls_offsets);

      for (StartupLoadModule& module : modules) {
        if (module.assign_static_tls(mutable_abi.static_tls_layout)) {
          const size_t idx = module.tls_module_id() - 1;
          tls_modules[idx] = module.tls_module();
          tls_offsets[idx] = module.static_tls_bias();
        }

        if (module.tls_module_id() == max_tls_modid) {
          // Don't keep scanning the list if there aren't any more.
          break;
        }
      }

      mutable_abi.static_tls_modules = tls_modules;
      mutable_abi.static_tls_offsets = tls_offsets;
    }
  }

  Loader loader;  // Must be initialized by constructor.
  cpp::span<const Dyn> _dynamic;
};

}  // namespace ld
} // namespace LIBC_NAMESPACE_DECL

#endif // LLVM_LIBC_STARTUP_LINUX_LD_STARTUP_STARTUP_LOAD_H
