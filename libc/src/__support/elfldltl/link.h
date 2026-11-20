//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_LIBC_SRC___SUPPORT_ELFLDLTL_LINK_H
#define LLVM_LIBC_SRC___SUPPORT_ELFLDLTL_LINK_H

// This file provides template APIs that do the central orchestration of
// dynamic linking: resolving and applying relocations.

#include "src/__support/macros/attributes.h"
#include "src/__support/macros/config.h"
#include "src/__support/CPP/expected.h"

#include "src/__support/CPP/concepts.h"
#include "src/__support/CPP/utility.h"

#include "src/__support/elfldltl/diagnostics.h"
#include "src/__support/elfldltl/machine.h"
#include "src/__support/elfldltl/memory.h"
#include "src/__support/elfldltl/relocation.h"

namespace LIBC_NAMESPACE_DECL {
namespace elfldltl {

// Apply simple fixups as directed by Elf::RelocationInfo, given the load bias:
// the difference between runtime addresses and addresses that appear in the
// relocation records.  This calls memory.Store(reloc_address, runtime_address)
// or memory.StoreAdd(reloc_address, bias) to store the adjusted values.
// Returns false iff any calls into the Memory object returned false.
template <class Diagnostics, class RelocInfo>
LIBC_INLINE constexpr bool relocate_relative(
    Diagnostics& diag,
    MemoryWriter<typename RelocInfo::size_type, typename RelocInfo::Addr> auto& memory,
    const RelocInfo& info, typename RelocInfo::size_type bias) {
  using Addr = RelocInfo::Addr;
  using size_type = RelocInfo::size_type;

  struct Visitor {
    LIBC_INLINE constexpr bool check_store(bool b, size_type addr) {
      if (!b) [[unlikely]] {
        return diag.format_error("invalid address in RELATIVE relocation", FileAddress{addr});
      }
      return true;
    }

    // RELA entry with separate addend.
    LIBC_INLINE constexpr bool operator()(const RelocInfo::Rela& reloc) {
      auto addr = bias + reloc.addend();
      return check_store(memory.template store<Addr>(reloc.offset, addr), reloc.offset);
    }

    // REL or RELR entry with addend in place.
    LIBC_INLINE constexpr bool operator()(size_type addr) {
      return check_store(memory.template store_add<Addr>(addr, bias), addr);
    }

    decltype(memory) memory;
    Diagnostics& diag;
    size_type bias;
  };

  return info.visit_relative(Visitor{memory, diag, bias});
}

// Symbolic relocation for STT_TLS symbols requires the symbolic resolution
// engine meet different invariants depending on the specific relocation type.
enum class RelocateTls {
  kNone,     // Not TLS.
  kDynamic,  // Dynamic TLS reloc: the defining module will have a TLS segment.
  kStatic,   // Static TLS reloc: the defining module needs static TLS layout.
  kDesc,     // TLSDESC reloc: the definition must supply hook and parameter.
};

// This concept defines the contract for types referred to as Definition in the
// RelocateSymbolic API specified here.  See <lib/elfldltl/resolve.h> for some
// examples implementing this contract.
//
// Callback methods that can fail return `fit::result<bool, ...>`.  The error
// value is like the return value from a Diagnostics object, indicating whether
// to continue applying more relocations or to bail out immediately.
template <class Definition, class Elf, class Diagnostics, ElfMachine Machine>
concept RelocateSymbolicDefinitionApi =
    ElfApi<Elf> &&
    requires(const Definition& defn) {
      // Returns true iff the symbol was resolved as an undefined weak
      // reference.
      { defn.undefined_weak() } -> cpp::convertible_to<bool>;

      // Returns the load bias for symbol addresses in the defining module.
      { defn.bias() } -> cpp::convertible_to<typename Elf::size_type>;

      // Returns the defining symbol table entry.
      { defn.symbol() } -> cpp::convertible_to<const typename Elf::Sym&>;

      // Returns the TLS module ID number for the defining module.
      { defn.tls_module_id() } -> cpp::convertible_to<typename Elf::size_type>;

      // Returns the static TLS layout bias for the defining module.
      { defn.static_tls_bias() } -> cpp::convertible_to<typename Elf::size_type>;
    } &&  // If the one-argument tls_desc_undefined_weak() is provided, it will
          // always be used.  If not, the no-argument tls_desc_undefined_weak()
          // must be provided instead.
    (
        requires(const Definition& defn, Elf::Addend addend) {
          // This is only called if undefined_weak() returned true first.
          // Returns the GOT contents for a TLSDESC resolution that was an
          // undefined weak.  This overload can use the relocation addend in
          // choosing the particular TLSDESC implementation, but this requires
          // an extra load in the DT_REL case.  The return value will be used
          // as is.
          {
            defn.tls_desc_undefined_weak(addend)
          } -> cpp::convertible_to<typename Elf::template TlsDescGot<Machine>>;
        } ||
        requires(const Definition& defn) {
          // This is only called if undefined_weak() returned true first.
          // Returns the GOT contents for a TLSDESC resolution that was an
          // undefined weak symbol.  This overload does not require the addend
          // up front.  Instead, the TlsDescGot::value field will have the
          // addend applied implicitly.
          {
            defn.tls_desc_undefined_weak()
          } -> cpp::convertible_to<typename Elf::template TlsDescGot<Machine>>;
        }) &&  // If the two-argument tls_desc() is provided, it will always be
               // used.  If not, the one-argument tls_desc() must be provided
               // instead.
    (
        requires(const Definition& defn, Elf::Addend addend, Diagnostics& diag) {
          // Returns the GOT contents for a TLSDESC resolution, which can fail.
          // If this overload is present, then it is always used and the second
          // overload below need not be defined.  This overload can use the
          // relocation addend in choosing the TLSDESC implementation, but this
          // requires an extra load in the DT_REL case.  The return value will
          // be used as is.
          {
            defn.tls_desc(diag, addend)
          } -> cpp::same_as<cpp::expected<typename Elf::template TlsDescGot<Machine>, bool>>;
        } ||
        requires(const Definition& defn, Diagnostics& diag) {
          // Returns the GOT contents for a TLSDESC resolution, which can fail.
          // This overload does not require the addend up front.  Instead, the
          // TlsDescGot::value field will have the addend applied implicitly.
          {
            defn.tls_desc(diag)
          } -> cpp::same_as<cpp::expected<typename Elf::template TlsDescGot<Machine>, bool>>;
        });

// This is a helper concept, describing the fit::result<bool, ...> return value
// for a RelocateSymbolicResolverApi<Elf> callable.
template <typename T, class Elf, class Diagnostics, ElfMachine Machine>
concept RelocateSymbolicResolverResultApi =
    cpp::same_as<T, cpp::expected<typename T::value_type, bool>> &&
    RelocateSymbolicDefinitionApi<typename T::value_type, Elf, Diagnostics, Machine>;

// This describes the callback passed to RelocateSymbolic to do the actual
// symbol resolution.  It returns fit::result<bool, Definition> where the
// error_value treatment is as described for Definition methods above.
template <typename T, class Elf, class Diagnostics, ElfMachine Machine>
concept RelocateSymbolicResolverApi =
    ElfApi<Elf> && cpp::invocable<T, const typename Elf::Sym&, RelocateTls> &&
    RelocateSymbolicResolverResultApi<
        cpp::invoke_result_t<T, const typename Elf::Sym&, RelocateTls>,  //
        Elf, Diagnostics, Machine>;

// Apply symbolic relocations as directed by Elf::RelocationInfo, referring to
// Elf::SymbolInfo as adjusted by the load bias (as used in RelocateRelative).
// The callback function and methods on its returned Definition here use
// `fit::result<bool, ...>` for cases where failure to deliver a result is an
// option.  The callback function is:
//
//  * fit::result<bool, Definition> resolve(const Sym&, RelocateTls)
//
// where Definition is some type defined by the caller that supports methods:
//
template <ElfMachine Machine = ElfMachine::kNative, class DiagnosticsType, class RelocInfo,
          class SymbolInfo,
          RelocateSymbolicResolverApi<typename RelocInfo::Elf, DiagnosticsType, Machine> Resolve>
LIBC_INLINE constexpr bool relocate_symbolic(
    MemoryApi<typename RelocInfo::size_type, typename RelocInfo::Elf::Addr,
              typename RelocInfo::Elf::Addend> auto& memory,
    DiagnosticsType& diagnostics, const RelocInfo& reloc_info, const SymbolInfo& symbol_info,
    typename RelocInfo::size_type bias, Resolve&& resolve) {
  using namespace cpp::literals;

  using Elf = RelocInfo::Elf;
  using Addr = Elf::Addr;
  using Addend = Elf::Addend;
  using size_type = Elf::size_type;
  using Rel = Elf::Rel;
  using Rela = Elf::Rela;
  using TlsDescGot = Elf::template TlsDescGot<Machine>;

  static_assert(cpp::same_as<typename SymbolInfo::Addr, Addr>,
                "incompatible RelocInfo and SymbolInfo types passed to elfldltl::RelocateSymbolic");
  using Sym = SymbolInfo::Sym;

  static_assert(cpp::invocable<Resolve, const Sym&, RelocateTls>,
                "elfldltl::RelocateSymbolic requires resolve(const Sym&, RelocateTls) callback");

  using Traits = RelocationTraits<Machine>;
  using Tls = TlsTraits<Elf, Machine>;
  using Type = Traits::Type;

  // Apply either a REL or RELA reloc resolved to a value, ignoring the addend.
  auto apply_no_addend = [&](const auto& reloc, size_type value) -> bool {
    return memory.template store<Addr>(reloc.offset, value);
  };

  // Apply either a REL or RELA reloc resolved to a value, using the addend.
  auto apply_with_addend = [&](const auto& reloc, size_type value) -> bool {
    if constexpr (cpp::same_as<decltype(reloc), const Rel&>) {
      return memory.template store_add<Addr>(reloc.offset, value);
    } else {
      static_assert(cpp::same_as<decltype(reloc), const Rela&>);
      return memory.template store<Addr>(reloc.offset, value + reloc.addend());
    }
  };

  // Resolve a symbolic relocation and call apply(reloc, defn) to apply it to
  // the resolved Definition object (as `const&`), if successful.
  auto relocate_symbolic = [&](const auto& reloc, auto&& apply,
                               RelocateTls tls = RelocateTls::kNone) -> bool {
    const uint32_t symndx = reloc.symndx();
    decltype(auto) symtab = symbol_info.symtab();
    if (symndx >= symtab.size()) [[unlikely]] {
      return diagnostics.format_error("relocation entry symbol table index out of bounds"sv);
    }
    const Sym& sym = symtab[symndx];
    // Symbol index zero is mostly treated like anything else because the null
    // symbol at index zero's all-zero fields map to an STB_LOCAL symbol with
    // st_value of zero, which does the right thing.  However, it's also an
    // STT_NOTYPE symbol but still does the right thing for a TLS relocation.
    if (symndx != 0) {
      const bool is_tls = tls != RelocateTls::kNone;
      if ((sym.type() == ElfSymType::kTls) != is_tls) [[unlikely]] {
        return diagnostics.format_error(  //
            is_tls ? "TLS relocation entry with non-STT_TLS symbol: "sv
                   : "non-TLS relocation entry with STT_TLS symbol: "sv,
            symbol_info.string(sym.name));
      }
    }
    auto defn = resolve(sym, tls);
    return !defn.has_value() ? defn.error() : apply(reloc, *defn);
  };

  // The Definition for a non-TLS reloc is applied by passing the biased symbol
  // value to the low-level apply_{no,with}_addend function.
  constexpr auto NONTLS = [](auto&& apply) {
    return [apply](const auto& reloc, const auto& defn) {
      if (defn.undefined_weak()) {
        return apply(reloc, 0);
      }
      return apply(reloc, defn.symbol().value() + defn.bias());
    };
  };

  // Static TLS relocs resolve to an offset from the thread pointer.  Each
  // module capable of resolving definitions for static TLS relocs will have
  // had a static TLS layout assigned.  Consistent with the glibc behavior, an
  // undefined weak symbol results in not applying the relocation at all, which
  // results in an offset from the thread pointer that's either zero or is the
  // reloc's nonzero addend in the DT_REL (vs DT_RELA) case.
  auto tls_absolute = [apply_with_addend](const auto& reloc, const auto& defn) {
    return defn.undefined_weak() ||
           apply_with_addend(reloc, defn.symbol().value() + defn.static_tls_bias());
  };

  // TLSMOD relocs resolve to a module ID (index), not an address value.  This
  // is stored in a GOT slot to be passed to __tls_get_addr.  Consistent with
  // the glibc behavior, an undefined weak symbol results in not applying the
  // relocation at all, leaving the slot to yield module ID zero.  The glibc
  // __tls_get_addr will not handle that well--it's really not expected to be
  // called at all when the symbol is an undefined weak, so nothing should
  // really care what's in the GOT slots.
  auto tls_module = [apply_no_addend](const auto& reloc, const auto& defn) {
    return defn.undefined_weak() || apply_no_addend(reloc, defn.tls_module_id());
  };

  // Dynamic TLS relocs resolve to an offset into the defining module's TLS
  // segment, stored in a GOT slot to be passed to __tls_get_addr.  The
  // undefined weak case is as for tls_module (above), see comments there.
  auto tls_relative = [apply_with_addend](const auto& reloc, const auto& defn) {
    return defn.undefined_weak() ||
           apply_with_addend(reloc, defn.symbol().value() - Tls::TLS_RELATIVE_BIAS);
  };

  // Each TLSDESC reloc acts like two relocs to consecutive GOT slots: first
  // the hook function, which is passed the address of its own GOT slot; then a
  // stored value for the hook to retrieve.  The reloc's addend is applied only
  // to the value (for REL, stored in place in that second slot).  The resolver
  // selects an appropriate hook function for the defining module (static or
  // dynamic), and the encoding of the value is between the resolver and its
  // hook function (except that it must be some sort of byte offset in a TLS
  // block such that applying the addend here makes sense).
  auto tls_desc = [&](const auto& reloc, const auto& defn) -> bool {
    // reloc.offset points to the function slot but indicates filling both
    // slots.  value_reloc will point to the second slot, which is where
    // the addend is used.
    auto value_reloc = reloc;
    value_reloc.offset = reloc.offset + sizeof(size_type);

    // Call either signature of the Definition::tls_desc_undefined_weak method.
    // It cannot fail, so wrap it in an OK result.  The return type is always
    // fit::result<bool, TlsDescGot>, which is what would be deduced.  But
    // using explicit decltype on the call expression makes calls
    // SFINAE-friendly so that std::invocable can be used below.  Otherwise the
    // lambda looks like it can be called with any arguments.
    auto weak_desc = [&defn](auto&&... args)
        -> cpp::expected<decltype(defn.tls_desc_undefined_weak(cpp::forward<decltype(args)>(args)...)), //
            bool> {
      return cpp::ok(defn.tls_desc_undefined_weak(cpp::forward<decltype(args)>(args)...));
    };

    // Call either signature of the Definition::tls_desc method.  It already
    // returns the result type, but the SFINAE dance is required here too.
    auto defn_desc = [&diagnostics, &defn](auto&&... args)
        -> decltype(defn.tls_desc(diagnostics, cpp::forward<decltype(args)>(args)...)) {
      return defn.tls_desc(diagnostics, cpp::forward<decltype(args)>(args)...);
    };

    auto apply = [reloc, value_reloc, apply_no_addend, apply_with_addend,
                  &memory](auto&& get_desc) -> bool {
      using Reloc = cpp::decay_t<decltype(value_reloc)>;
      constexpr bool ADDEND = cpp::invocable<decltype(get_desc), Addend>;

      const auto& apply_value = [&]() -> auto& {
        if constexpr (ADDEND) {
          // The callback gets the addend and includes it in the value.
          return apply_no_addend;
        } else {
          // The callback doesn't see the addend, so it's implicitly applied
          // to the value slot.
          return apply_with_addend;
        }
      }();

      auto get_addend = [&]() -> cpp::expected<Addend, bool> {
        if constexpr (cpp::same_as<Reloc, Rel>) {
          // The addend must be read out of the memory being relocated.
          auto read = memory.template read_array<Addend>(value_reloc.offset, 1);
          if (!read) {
            return cpp::unexpected{false};
          }
          return cpp::ok(read->front());
        } else {
          static_assert(cpp::same_as<Reloc, Rela>);
          cpp::ignore = &memory;
          return cpp::ok(value_reloc.addend);
        }
        __builtin_unreachable();
      };

      auto resolve_desc = [&]() -> cpp::expected<TlsDescGot, bool> {
        if constexpr (ADDEND) {
          // Definition::tls_get_desc(Addend) is available, so use it.
          auto addend = get_addend();
          return !addend.has_value() ? cpp::unexpected(cpp::move(addend.error())) : get_desc(*addend);
        } else {
          // Just use Definition::tls_get_desc() without giving it the addend.
          // The addend will be implicitly applied to the value slot.
          return get_desc();
        }
        __builtin_unreachable();
      };

      cpp::expected<TlsDescGot, bool> desc = resolve_desc();

      return !desc.has_value() ? desc.error()
                             : (apply_no_addend(reloc, desc->function) &&
                                apply_value(value_reloc, desc->value));
    };

    return defn.undefined_weak() ? apply(weak_desc) : apply(defn_desc);
  };

  // Apply a single relocation record by dispatching on its type.
  auto relocate = [&](const auto& reloc) -> bool {
    const uint32_t type = reloc.type();

    switch (static_cast<Type>(type)) {
      case Type::kNone:
        return diagnostics.format_warning("R_*_NONE relocation record encountered"sv);

      case Type::kRelative:
        return diagnostics.format_warning("R_*_RELATIVE relocation record not sorted properly"sv) &&
               apply_with_addend(reloc, bias);

      case Type::kAbsolute:
        return relocate_symbolic(reloc, NONTLS(apply_with_addend));

      case Type::kPlt:
        return relocate_symbolic(reloc, NONTLS(apply_no_addend));

      case Type::kTlsModule:
        return relocate_symbolic(reloc, tls_module, RelocateTls::kDynamic);

      case Type::kTlsAbsolute:
        return relocate_symbolic(reloc, tls_absolute, RelocateTls::kStatic);

      case Type::kTlsRelative:
        return relocate_symbolic(reloc, tls_relative, RelocateTls::kDynamic);
    }

    // These two are not in the enum because they don't exist on every machine.
    // So they are defined as std::optional<uint32_t> and may be std::nullopt,
    // which will make these tautological comparisons that get eliminated.

    if (type == Traits::GOT) {
      return relocate_symbolic(reloc, NONTLS(apply_no_addend));
    }

    if (type == Traits::TLS_DESC) {
      return relocate_symbolic(reloc, tls_desc, RelocateTls::kDesc);
    }

    return diagnostics.format_error("unrecognized relocation type"sv, type);
  };

  return reloc_info.visit_symbolic(relocate);
}

}  // namespace elfldltl
} // namespace LIBC_NAMESPACE_DECL

#endif // LLVM_LIBC_SRC___SUPPORT_ELFLDLTL_LINK_H
