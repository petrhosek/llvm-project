//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_LIBC_SRC___SUPPORT_ELFLDLTL_STATIC_PIE_WITH_VDSO_H
#define LLVM_LIBC_SRC___SUPPORT_ELFLDLTL_STATIC_PIE_WITH_VDSO_H

#include "src/__support/macros/attributes.h"
#include "src/__support/macros/config.h"
#include "src/__support/CPP/expected.h"

#include "src/__support/CPP/atomic.h"
#include "src/__support/CPP/limits.h"
#include "src/__support/CPP/tuple.h"
#include "src/__support/CPP/utility.h"
#include "src/__support/CPP/span.h"

#include "src/__support/elfldltl/diagnostics.h"
#include "src/__support/elfldltl/dynamic.h"
#include "src/__support/elfldltl/layout.h"
#include "src/__support/elfldltl/link.h"
#include "src/__support/elfldltl/memory.h"
#include "src/__support/elfldltl/relocation.h"
#include "src/__support/elfldltl/self.h"
#include "src/__support/elfldltl/symbol.h"

// This file implements self-relocation for a static PIE that can have limited
// symbolic relocations against a single vDSO module.
//
// The instantiation of the templates here must be statically linked into the
// startup code of the PIE.  It must be called before anything that uses any
// relocated data, including implicit GOT or PLT references--i.e. anything not
// explicitly declared with [[gnu::visibility("hidden")]]--or initialized data
// containing pointer values.
//
// This supports not only simple fixup but symbolic relocation too.  However
// this uses the most trivial symbol resolution rules: all symbolic relocations
// are presumed to use undefined symbols that must be resolved in the vDSO
// symbol table.

namespace LIBC_NAMESPACE_DECL {
namespace elfldltl {

// Do self-relocation against the vDSO so system calls can be made normally.
// This is the simplified all-in-one version that decodes the all vDSO details
// from memory itself.  It returns the the program's own SymbolInfo data; see
// <lib/elfldltl/symbol.h> for details.
template <class Self, class DiagnosticsType>
LIBC_INLINE SymbolInfo<typename Self::Elf> link_static_pie_with_vdso(  //
    const Self& self, DiagnosticsType& diagnostics, const void* vdso_base);

// This version takes vDSO details already distilled separately.
template <class Self, class DiagnosticsType, typename... DynamicObservers>
LIBC_INLINE SymbolInfo<typename Self::Elf> link_static_pie_with_vdso(
    const Self& self, DiagnosticsType& diagnostics,
    const SymbolInfo<typename Self::Elf>& vdso_symbols, typename Self::Elf::size_type vdso_bias,
    DynamicObservers&&... dynamic_observers) {
  using namespace cpp::literals;
  using Elf = Self::Elf;
  using size_type = Elf::size_type;
  using Sym = Elf::Sym;
  using TlsDescGot = Elf::template TlsDescGot<>;

  auto memory = Self::memory();
  auto bias = static_cast<size_type>(Self::load_bias());

  // Collect our own information.
  RelocationInfo<Elf> reloc_info;
  SymbolInfo<Elf> symbol_info;
  decode_dynamic(diagnostics, memory, Self::dynamic(),       //
                DynamicRelocationInfoObserver(reloc_info),  //
                DynamicSymbolInfoObserver(symbol_info),
                cpp::forward<DynamicObservers>(dynamic_observers)...);

  // Apply simple fixups first, just in case anything else needs them done.
  if (relocate_relative(diagnostics, memory, reloc_info, bias)) {
    cpp::atomic_signal_fence(cpp::MemoryOrder::SEQ_CST);
  } else [[unlikely]] {
    __builtin_trap();
  }

  // This communicates the results of a symbol lookup back to RelocateSymbolic.
  struct Definition {
    LIBC_INLINE constexpr bool undefined_weak() const { return !_symbol; }

    LIBC_INLINE constexpr const Sym& symbol() const { return *_symbol; }

    LIBC_INLINE constexpr size_type bias() const { return _bias; }

    // These will never actually be called.
    LIBC_INLINE constexpr size_type tls_module_id() const { return 0; }
    LIBC_INLINE constexpr size_type static_tls_bias() const { return 0; }
    LIBC_INLINE constexpr cpp::expected<TlsDescGot, bool> tls_desc(DiagnosticsType& diagnostics) const {
      return cpp::unexpected{false};
    }
    LIBC_INLINE constexpr TlsDescGot tls_desc_undefined_weak() const { return {}; }

    const Sym* _symbol;
    size_type _bias;
  };

  // Symbol resolution is trivial: it's defined in the vDSO (or we crash).
  auto resolve = [&](const auto& ref, RelocateTls tls_type)  //
      -> cpp::expected<Definition, bool> {
    if (tls_type != RelocateTls::kNone) [[unlikely]] {
      return cpp::unexpected{diagnostics.format_error("TLS relocations not supported in vDSO"sv)};
    }
    SymbolName name(symbol_info, ref);
    const Sym* vdso_sym = name.lookup(vdso_symbols);
    if (!vdso_sym && ref.bind() != ElfSymBind::kWeak) [[unlikely]] {
      return cpp::unexpected{
          diagnostics.format_error("reference to symbol not defined in vDSO: "sv, name)};
    }
    return cpp::ok(Definition{vdso_sym, vdso_bias});
  };

  // Apply all the symbolic relocations, resolving each reference in the vDSO.
  if (relocate_symbolic(memory, diagnostics, reloc_info, symbol_info, bias, resolve)) {
    cpp::atomic_signal_fence(cpp::MemoryOrder::SEQ_CST);
  } else [[unlikely]] {
    __builtin_trap();
  }

  return symbol_info;
}

// This distills the vDSO symbols and load bias from the image in memory.
template <ElfApi Elf, class DiagnosticsType>
LIBC_INLINE cpp::pair<SymbolInfo<Elf>, uintptr_t> get_vdso_symbols(DiagnosticsType& diagnostics,
                                                            const void* vdso_base) {
  using Ehdr = Elf::Ehdr;
  using Phdr = Elf::Phdr;
  using Dyn = Elf::Dyn;

  SymbolInfo<Elf> vdso_symbols;

  // The true size of the vDSO image isn't known until it's examined.  So start
  // with a byte span that includes as much as it could conceivably be.  It's
  // always valid to form the one-byte-past "limit" address (data() + size())
  // as long as it's not dereferenced.  But that must not overflow pointer
  // size!  So the largest conceivable size that could be accessed without
  // undefined behavior is the largest pointer value minus the base address.
  // The span will only be used with valid offsets within the file (unless the
  // ELF metadata is corrupt--if so, this code itself might be corrupt too) so
  // that accesses are both in bounds of the span and to actually valid memory.
  constexpr uintptr_t LIMIT = cpp::numeric_limits<uintptr_t>::max();
  const size_t vdso_max_size = LIMIT - reinterpret_cast<uintptr_t>(vdso_base);
  DirectMemory vdso_image{
      {static_cast<cpp::byte*>(const_cast<void*>(vdso_base)), vdso_max_size},
      0,
  };

  const Ehdr& vdso_ehdr = *vdso_image.read_from_file<Ehdr>(0);
  cpp::span<const Phdr> vdso_phdrs = *vdso_image.read_array_from_file<Phdr>(
      vdso_ehdr.phoff, NoArrayFromFile<Phdr>(), vdso_ehdr.phnum);

  constexpr uintptr_t NO_ADDR = ~uintptr_t{};
  uintptr_t vdso_image_vaddr = NO_ADDR;
  for (const auto& ph : vdso_phdrs) {
    if (ph.type == ElfPhdrType::kDynamic) {
      auto dyn = vdso_image.read_array<Dyn>(ph.vaddr(), ph.filesz() / sizeof(Dyn));
      if (!dyn) [[unlikely]] {
        diagnostics.format_error("cannot read vDSO PT_DYNAMIC"sv, FileAddress{ph.vaddr()});
        __builtin_trap();
      }
      decode_dynamic(diagnostics, vdso_image, *dyn, DynamicSymbolInfoObserver(vdso_symbols));
    } else if (ph.type == ElfPhdrType::kLoad && vdso_image_vaddr == NO_ADDR) {
      vdso_image_vaddr = ph.vaddr;
    }
  }
  if (vdso_image_vaddr == NO_ADDR) [[unlikely]] {
    diagnostics.format_error("no PT_LOAD found in vDSO"sv);
    __builtin_trap();
  }

  auto vdso_bias = reinterpret_cast<uintptr_t>(vdso_base) - vdso_image_vaddr;
  return {vdso_symbols, vdso_bias};
}

// This just combines the two functions above.
template <class Self, class DiagnosticsType>
LIBC_INLINE SymbolInfo<typename Self::Elf> link_static_pie_with_vdso(  //
    const Self& self, DiagnosticsType& diagnostics, const void* vdso_base) {
  using Elf = Self::Elf;

  // Fetch the vDSO symbol table.
  auto [vdso_symbols, vdso_bias] = get_vdso_symbols<Elf>(diagnostics, vdso_base);

  // The main work is done in the overload defined above.
  return link_static_pie_with_vdso(self, diagnostics, vdso_symbols, vdso_bias);
}

}  // namespace elfldltl
} // namespace LIBC_NAMESPACE_DECL

#endif // LLVM_LIBC_SRC___SUPPORT_ELFLDLTL_STATIC_PIE_WITH_VDSO_H
