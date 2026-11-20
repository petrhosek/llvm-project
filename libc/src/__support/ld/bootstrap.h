//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_LIBC_SRC___SUPPORT_LD_BOOTSTRAP_H
#define LLVM_LIBC_SRC___SUPPORT_LD_BOOTSTRAP_H

#include "src/__support/macros/attributes.h"
#include "src/__support/macros/config.h"
#include "src/__support/elfldltl/diagnostics.h"
#include "src/__support/elfldltl/init-fini.h"
#include "src/__support/elfldltl/memory.h"
#include "src/__support/elfldltl/note.h"
#include "src/__support/elfldltl/phdr.h"
#include "src/__support/elfldltl/self.h"
#include "src/__support/elfldltl/static-pie-with-vdso.h"
#include "src/__support/elfldltl/symbol.h"
#include "src/__support/ld/load.h"
#include "src/__support/ld/module.h"

#include "src/__support/CPP/array.h"
#include "src/__support/CPP/concepts.h"
#include "src/__support/CPP/cstddef.h"
#include "hdr/stdint_proxy.h"
#include "src/__support/CPP/tuple.h"
#include "src/__support/CPP/span.h"
#include "src/__support/CPP/utility.h"
#include "src/__support/CPP/limits.h"
#include "src/__support/CPP/optional.h"
#include "src/__support/libc_assert.h"

namespace LIBC_NAMESPACE_DECL {
namespace ld {

// The ld::Bootstrap constructor's page_size argument can be an integer if the
// page size is available immediately, i.e. before dynamic linking.
template <typename PageSizeT>
concept BootstrapEarlyPageSize = cpp::convertible_to<PageSizeT, size_t>;

// The ld::Bootstrap constructor's page_size argument can instead be callable
// as size_t() that will be called only after dynamic linking.
template <typename PageSizeT>
concept BootstrapPageSize =
    BootstrapEarlyPageSize<PageSizeT> || cpp::is_invocable_r_v<size_t, PageSizeT>;

// Just constructing the ld::Bootstrap object does all the bootstrapping work
// for a startup dynamic linker itself or for any static PIE.  It's expected to
// be called first thing, before any code that might rely on dynamic linking,
// including any calls into the vDSO as well as just any variables (even if
// constinit and/or const) with dynamic relocations in their initializer data.
//
// The diagnostics object will be used for assertion failures in case messages
// can be printed, but it's not really expected to return from FormatError et
// al and various kinds of failures might get crashes if FormatError ever
// returns.  It should be an object from TrapDiagnostics() or similar.
//
// This mostly initializes the Module data structures for the preloaded
// modules: this program itself, and the vDSO.  It fills out only the name,
// symbols, and vaddr bounds in each Module.  The caller supplies the two
// objects to fill.  Each must be in LinkerZeroInitialized() state as regards
// those members filled by Bootstrap, but other members may be set already.
//
// The vdso_module() describes the vDSO, which is already fully loaded
// according to its PT_LOAD segments, relocated and initialized in place as we
// find it.  The ELF image as loaded is presumed valid.
//
// The constructor does all this program's own dynamic linking for simple
// fixups and for symbolic references resolved in the vdso_module().  The
// program's own ELF image is presumed valid and its PT_LOAD segments correctly
// loaded; the diagnostics object is used for assertion failures, but not
// expected to return after errors.  The self_module() describes this program
// itself, already loaded and now fully relocated; RELRO pages remain writable.
//
// Additional observer arguments for elfldltl::DecodePhdr can be passed to the
// constructor.  These can collect e.g. PT_TLS and PT_GNU_RELRO from a static
// PIE.  The startup dynamic linker doesn't need those.

class Bootstrap {
 public:
  using Elf = elfldltl::Elf<>;
  using Ehdr = Elf::Ehdr;
  using Phdr = Elf::Phdr;
  using Dyn = Elf::Dyn;
  using Addr = Elf::Addr;
  using size_type = Elf::size_type;
  using Module = abi::Abi<>::Module;

  // For the startup dynamic linker's convenience, the correctly-bounded Dyn
  // array is returned along with the filled-out Module.
  struct Preloaded {
    Module& module;
    cpp::span<const Dyn> dyn;
  };
  using PreloadedList = cpp::array<Preloaded, 2>;

  template <BootstrapPageSize PageSizeT, class... PhdrObservers, class... DynamicObservers>
  LIBC_INLINE Bootstrap(auto& diag, const void* vdso_base,
            // The page size now, or how to get it after dynamic linking.
            PageSizeT&& get_page_size,
            // The caller supplies storage for the two preloaded modules.
            Module& self_module_storage, Module& vdso_module_storage,
            // Optional additional self-phdr and self-dynamic observers.
            cpp::tuple<PhdrObservers...> phdr_observers = {},
            cpp::tuple<DynamicObservers...> dynamic_observers = {})
      : _preloaded{
            Preloaded{.module = self_module_storage},
            Preloaded{.module = vdso_module_storage},
        } {
    self_module_storage.init_linker_zero_initialized();
    vdso_module_storage.init_linker_zero_initialized();

    // If the page-size argument is an integer, the true size is already known.
    // Otherwise, it's a callback that cannot be made until after relocation.
    constexpr bool HAVE_EARLY_PAGE_SIZE = BootstrapEarlyPageSize<PageSizeT>;
    if constexpr (HAVE_EARLY_PAGE_SIZE) {
      _page_size = get_page_size;
    }

    // First collect information from the vDSO.  If there is none, then there
    // will be empty symbols to link against and no references can resolve to
    // any vDSO-defined symbols.  This on1y happens on POSIX, never on Fuchsia.
    if (ALWAYS_HAVE_VDSO || vdso_base) [[likely]] {
      init_vdso(diag, vdso_base, vdso_module());
    }

    // Now collect information from this executable itself and do the linking.
    link_self(diag, cpp::move(phdr_observers), cpp::move(dynamic_observers));

    if constexpr (!HAVE_EARLY_PAGE_SIZE) {
      // Now that relocation is done, the true page size can be determined.
      _page_size = get_page_size();
      reify_vaddr_bounds(self_module());
      reify_vaddr_bounds(vdso_module());
    }
  }

  LIBC_INLINE PreloadedList& preloaded() { return _preloaded; }

  LIBC_INLINE Module& self_module() { return _preloaded.front().module; }
  LIBC_INLINE const Module& self_module() const { return _preloaded.front().module; }

  LIBC_INLINE Module& vdso_module() { return _preloaded.back().module; }
  LIBC_INLINE const Module& vdso_module() const { return _preloaded.back().module; }

  LIBC_INLINE size_t page_size() const { return _page_size; }

  // Call f(start, size) for each whole-page region in self_module() containing
  // writable PT_LOAD segment data.
  LIBC_INLINE void on_writable_pages(elfldltl::InvocableAsR<void(uintptr_t, size_t)> auto&& f) const {
    const Module& self = self_module();
    uintptr_t pending_start = self.vaddr_start;
    uintptr_t pending_end = self.vaddr_start;

    auto report_pending = [&f, &pending_start, &pending_end]() {
      if (pending_end > pending_start) {
        const size_t size = pending_end - pending_start;
        f(pending_start, size);
      }
    };

    for (const auto& phdr : self.phdrs.get()) {
      if (phdr.type == elfldltl::ElfPhdrType::kLoad && (phdr.flags & Phdr::kWrite)) {
        // This is a writable segment.  Compute its page-rounded bounds.
        uintptr_t vaddr = phdr.vaddr + self.link_map.addr;
        uintptr_t start = vaddr & -page_size();
        uintptr_t end = (vaddr + phdr.memsz + page_size() - 1) & -page_size();

        // If this is contiguous with the pending segment, just extend it.
        if (start == pending_end) {
          pending_end = end;
          continue;
        }

        // Call f on the pending segment (if any).
        report_pending();

        // Collect this segment as pending for the next iteration.
        pending_start = start;
        pending_end = end;
      }
    }

    report_pending();
  }

 private:
  LIBC_INLINE static void fill_module(Module& module, cpp::span<const Dyn> dyn, size_t vaddr_start,
                         size_t vaddr_size, size_t bias, cpp::span<const Phdr> phdrs) {
    module.link_map.addr = bias;
    module.link_map.ld = dyn.data();
    module.vaddr_start = vaddr_start;
    module.vaddr_end = vaddr_start + vaddr_size;
    module.phdrs = phdrs;
    module.soname = module.symbols.soname();
  }

  LIBC_INLINE static cpp::span<const Dyn> read_dyn(elfldltl::DirectMemory& memory, const Phdr& phdr) {
    return *memory.read_array<Dyn>(phdr.vaddr, phdr.memsz);
  }

  LIBC_INLINE void init_vdso(auto& diag, const void* vdso_base, Module& vdso_module) {
    auto& vdso_dyn = _preloaded.back().dyn;

    // The vDSO base address comes without an immediately known upper bound on
    // the valid range of mapped image.  Create a span that's the most it could
    // possibly be and still fit it entirely into the address space while not
    // allowing .data() + .size() to wrap around.
    constexpr auto UNBOUNDED_SPAN = [](cpp::byte* base) {
      constexpr uintptr_t END = cpp::numeric_limits<uintptr_t>::max();
      uintptr_t begin = reinterpret_cast<uintptr_t>(base);
      return cpp::span{base, END - begin};
    };

    // The vDSO's static vaddr_start is presumed to be zero.
    auto* vdso_bytes = static_cast<cpp::byte*>(const_cast<void*>(vdso_base));
    elfldltl::DirectMemory memory(UNBOUNDED_SPAN(vdso_bytes), 0);
    const Ehdr& ehdr = *memory.read_from_file<Ehdr>(0);
    const cpp::span phdrs =
        *memory.read_array_from_file<Phdr>(ehdr.phoff, elfldltl::NoArrayFromFile<Phdr>{}, ehdr.phnum);

    size_type vaddr_start, vaddr_size;
    cpp::optional<Phdr> dyn_phdr;
    elfldltl::decode_phdrs(diag, phdrs,
                          elfldltl::PhdrLoadObserver<Elf>(_page_size, vaddr_start, vaddr_size),
                          elfldltl::PhdrDynamicObserver<Elf>(dyn_phdr),
                          phdr_memory_build_id_observer(memory, vdso_module));

    vdso_dyn = read_dyn(memory, *dyn_phdr);
    elfldltl::decode_dynamic(diag, memory, vdso_dyn,
                            elfldltl::DynamicSymbolInfoObserver(vdso_module.symbols));

    size_type bias = reinterpret_cast<uintptr_t>(vdso_base) - vaddr_start;
    fill_module(vdso_module, vdso_dyn, vaddr_start, vaddr_size, bias, phdrs);
    vdso_module.link_map.name = vdso_module.soname.c_str();
  }

  template <class... PhdrObservers, class... DynamicObservers>
  LIBC_INLINE void link_self(auto& diag, cpp::tuple<PhdrObservers...> phdr_observers,
                cpp::tuple<DynamicObservers...> dynamic_observers) {
    auto& self_dyn = _preloaded.front().dyn;

    auto memory = elfldltl::Self<>::memory();
    const cpp::span phdrs = elfldltl::Self<>::phdrs();
    const uintptr_t bias = elfldltl::Self<>::load_bias();
    const uintptr_t start = memory.base() + bias;

    cpp::optional<Phdr> dyn_phdr;
    auto decode_phdrs = [this, &diag, &phdrs, &dyn_phdr, &memory](  //
                            PhdrObservers&... phdr_observers) {
      elfldltl::decode_phdrs(diag, phdrs, elfldltl::PhdrDynamicObserver<Elf>(dyn_phdr),
                            phdr_memory_build_id_observer(memory, self_module()), phdr_observers...);
    };
    cpp::apply(decode_phdrs, phdr_observers);

    auto link = [this, &diag](DynamicObservers&... dynamic_observers) {
      self_module().symbols = elfldltl::link_static_pie_with_vdso(  //
          elfldltl::Self<>(), diag, vdso_module().symbols, vdso_module().link_map.addr,
          dynamic_observers...);
    };
    cpp::apply(link, dynamic_observers);

    self_dyn = elfldltl::Self<>::dynamic();
    LIBC_ASSERT(self_dyn.data() == read_dyn(memory, *dyn_phdr).data());
    self_dyn = self_dyn.subspan(0, dyn_phdr->memsz / sizeof(Dyn));
    fill_module(self_module(), self_dyn, start, memory.image().size(), bias, phdrs);
    self_module().link_map.name = abi::Abi<>::EXECUTABLE_NAME.c_str();
  }

  // This is called only when the module was originally set up without knowing
  // the page size.  Page-round the bounds correctly now.
  LIBC_INLINE void reify_vaddr_bounds(Module& module) const {
    module.vaddr_start = module.vaddr_start & -_page_size;
    module.vaddr_end = (module.vaddr_end + _page_size - 1) & -_page_size;
  }

 static LIBC_INLINE_VAR constexpr bool ALWAYS_HAVE_VDSO = false;

  PreloadedList _preloaded;
  cpp::span<const Elf::Addr> preinit_array;
  size_t _page_size = 1;
};

}  // namespace ld
} // namespace LIBC_NAMESPACE_DECL

#endif // LLVM_LIBC_SRC___SUPPORT_LD_BOOTSTRAP_H
