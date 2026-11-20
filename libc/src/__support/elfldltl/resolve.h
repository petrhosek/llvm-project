//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_LIBC_SRC___SUPPORT_ELFLDLTL_RESOLVE_H
#define LLVM_LIBC_SRC___SUPPORT_ELFLDLTL_RESOLVE_H

#include "src/__support/macros/attributes.h"
#include "src/__support/macros/config.h"
#include "src/__support/CPP/expected.h"

#include "src/__support/libc_assert.h"
#include "src/__support/CPP/concepts.h"
#include "src/__support/CPP/ranges.h"
#include "src/__support/CPP/type_traits.h"
#include "src/__support/CPP/utility.h"
#include "src/__support/CPP/iterator.h"
#include "src/__support/CPP/functional.h"
#include "src/__support/CPP/memory.h"

#include "src/__support/elfldltl/diagnostics.h"
#include "src/__support/elfldltl/layout.h"
#include "src/__support/elfldltl/link.h"
#include "src/__support/elfldltl/symbol.h"

namespace LIBC_NAMESPACE_DECL {
namespace elfldltl {

enum class ResolverPolicy : bool {
  // The first symbol found takes precedence, searching ends after finding the
  // first.
  kStrictLinkOrder,

  // This follows LD_DYNAMIC_WEAK=1 semantics, the resolver will resolve to the
  // first STB_GLOBAL symbol even if an STB_WEAK symbol was seen earlier.  If
  // no global symbol was found the first STB_WEAK symbol will prevail.
  kStrongOverWeak,
};

// The projection function passed to ResolveSymbol<Elf> returns this type.
template <ElfApi Elf>
using ResolveSymbolProjResult = cpp::expected<const typename Elf::Sym*, bool>;

// This is the value_type of the fit::result value of ResolveSymbol<Elf>.  The
// module iterator is where the projection function found the symbol pointer.
// A success return with the end() iterator and nullptr means none was found.
template <ElfApi Elf, cpp::forward_iterator Iterator>
struct ResolveSymbolResult {
  Iterator module;
  const Elf::Sym* symbol = nullptr;
};

// Apply the projection function to each module until one returns either an
// error result or a success result that's not nullptr and qualifies as the
// best definition by the policy.  If the last call attempted returned a
// success result with nullptr, then this returns a success result of
// {.module=modules.end(), .symbol=nullptr}.
template <ElfApi Elf = elfldltl::Elf<>, cpp::ranges::forward_range Range,
          cpp::invocable<cpp::ranges::range_reference_t<Range>> Proj>
  requires cpp::convertible_to<  //
      cpp::invoke_result_t<Proj, cpp::ranges::range_reference_t<Range>>,
      ResolveSymbolProjResult<Elf>>
LIBC_INLINE constexpr cpp::expected<ResolveSymbolResult<Elf, cpp::ranges::iterator_t<Range>>, bool> resolve_symbol(
    auto& diag, Range&& modules, Proj&& proj, ResolverPolicy policy) {
  using Sym = Elf::Sym;
  using Result = ResolveSymbolResult<Elf, cpp::ranges::iterator_t<Range>>;
  Result found = {.module = modules.end()};
  for (auto it = modules.begin(); it != modules.end(); ++it) {
    auto result = cpp::invoke(proj, *it);
    if (!result.has_value()) [[unlikely]] {
      // The hook said to fail the whole resolution, which to the caller likely
      // means the entire relocation of the referring module.  The error value
      // will tell the caller whether to bail out now or continue at a higher
      // level, such as relocating other modules.
      return cpp::unexpected(cpp::move(result.error()));
    }
    const Sym* sym = *result;
    if (!sym) {
      continue;
    }
    switch (sym->bind()) {
      case ElfSymBind::kWeak:
        // In kStrongOverWeak policy the first weak definition will prevail
        // if no strong definition is found later.
        if (policy == ResolverPolicy::kStrongOverWeak) {
          LIBC_ASSERT(!found.symbol == (found.module == modules.end()));
          if (!found.symbol) {  // No definition seen yet.
            found = {.module = it, .symbol = sym};
          }
          continue;
        }
        // In kStrictLinkOrder policy, STB_WEAK is like STB_GLOBAL at
        // runtime.
        [[fallthrough]];
      case ElfSymBind::kGlobal:
        // The first (strong) global always prevails regardless of policy.
        return cpp::ok(Result{.module = it, .symbol = sym});
      case ElfSymBind::kLocal:
        // Local symbols are never matched by name.
        if (!diag.format_warning("STB_LOCAL found in hash table")) {
          return cpp::unexpected{false};
        }
        continue;
      case ElfSymBind::kUnique:
        // This definition expects to prevail, but will not be used as
        // intended.  So it's always an error, rather than considering
        // another definition.
        if (!diag.format_error("STB_GNU_UNIQUE not supported")) {
          return cpp::unexpected{false};
        }
        break;
      default:
        if (!diag.format_error("Unknown symbol binding type", static_cast<unsigned>(sym->bind()))) {
          return cpp::unexpected{false};
        }
        break;
    }

    // That returned a definition or continued to look for another so this is
    // only reached for the error cases where the Diagnostics object said to
    // keep going.
    [[unlikely]] return cpp::unexpected{true};
  }
  return cpp::ok(found);
}

// This type implements a Definition which can be used as the return type for
// the `resolve` parameter for RelocateSymbolic. See link.h for more details.
// The Module type must have the following methods:
//
//  * const SymbolInfo& symbol_info() const
//    Returns the SymbolInfo type associated with this module.
//    This is used to reify the Sym in the referring module to a name.
//
//  * size_type load_bias() const
//    Returns the load bias for symbol addresses in this module.
//
//  * size_type tls_module_id() const
//    Returns the TLS module ID number for this module.
//    This will be zero for a module with no PT_TLS segment.
//    It's always one in the main executable if has a PT_TLS segment,
//    but may be one in a different module if the main executable has none.
//
//  * bool uses_static_tls() const
//    This module may have TLS relocations for IE or LE model accesses.
//
//  * size_type static_tls_bias() const
//    Returns the static TLS layout bias for the defining module.
//
//  * fit::result<bool, TlsDescGot> tls_desc(Diagnostics&, const Sym&, Addend addend) const
//  * fit::result<bool, TlsDescGot> tls_desc(Diagnostics&) const
//    See elfldltl::RelocateSymbolic API comments about the two overloads.
//    This implements that method but for some particular defined symbol in
//    `.symbols_info().symtab()`.
//
//  * fit::result<bool, const Sym*> Lookup(Diagnostics&, SymbolName& name) const
//    This can usually be just `return fit::ok(name.Lookup(symbol_info()));`.
//    It's responsible for looking up a symbol name in the module.
//    It can return failure to declare that resolution has failed entirely.
//    It returns success with nullptr just to indicate this module does not
//    define this symbol name.  The returned pointer must be from symbol_info()
//    so that its string table can be used.
//
template <class Module, typename TlsDescResolver>
struct ResolverDefinition {
  using Elf = cpp::decay_t<decltype(cpp::declval<Module>().symbol_info())>::Elf;
  using Addr = Elf::Addr;
  using Addend = Elf::Addend;
  using Sym = Elf::Sym;

  LIBC_INLINE static constexpr ResolverDefinition make_undefined_weak(TlsDescResolver* tlsdesc_resolver = nullptr) {
    static_assert(ResolverDefinition{}.undefined_weak());
    return {._tlsdesc_resolver = tlsdesc_resolver};
  }

  // This should be called before any other method to check if this Definition is valid.
  LIBC_INLINE constexpr bool undefined_weak() const { return !_symbol; }

  LIBC_INLINE constexpr const Sym& symbol() const { return *_symbol; }
  LIBC_INLINE constexpr auto bias() const { return module->load_bias(); }

  LIBC_INLINE constexpr auto tls_module_id() const { return module->tls_module_id(); }
  LIBC_INLINE constexpr bool uses_static_tls() const { return module->uses_static_tls(); }
  LIBC_INLINE constexpr auto static_tls_bias() const { return module->static_tls_bias(); }

  template <class Diagnostics>
  LIBC_INLINE constexpr auto tls_desc(Diagnostics& diag) const
    requires cpp::invocable<TlsDescResolver, Diagnostics&, const ResolverDefinition&>
  {
    return (*_tlsdesc_resolver)(diag, *this);
  }

  template <class Diagnostics>
  LIBC_INLINE constexpr auto tls_desc(Diagnostics& diag, Addend addend) const
    requires cpp::invocable<TlsDescResolver, Diagnostics&, const ResolverDefinition&, Addend>
  {
    return (*_tlsdesc_resolver)(diag, *this, addend);
  }

  LIBC_INLINE constexpr auto tls_desc_undefined_weak() const
    requires cpp::invocable<TlsDescResolver>
  {
    return (*_tlsdesc_resolver)();
  }

  LIBC_INLINE constexpr auto tls_desc_undefined_weak(Addend addend) const
    requires cpp::invocable<TlsDescResolver, Addend>
  {
    return (*_tlsdesc_resolver)(addend);
  }

  const Sym* _symbol = nullptr;
  const Module* module = nullptr;
  TlsDescResolver* _tlsdesc_resolver = nullptr;
};

// Returns a callable object which can be used for RelocateSymbolic's `resolve`
// argument.  This takes some Module object (as described above) whose
// symbol_info() contains the symbol given by RelocateSymbolic.  The `modules`
// argument is a list of modules from where symbolic definitions can be
// resolved, this list is in order of precedence.  The ModuleList type is a
// forward iterable range or container.  diag is a diagnostics object for
// reporting errors.  The TlsDescResolver is a callable object that's called as
// `fit::result<bool, TlsDescGot>(Diagnostics&, const Definition&, Addend)` or
// `fit::result<bool, TlsDescGot>(Diagnostics&, const Definition&)` for a
// TLSDESDC relocation resolved to a defined symbol; and as `TlsDescGot()` or
// `TlsDescGot(Addend)` for one resolved as an undefined weak reference.
//
// All references passed to elfldltl::MakeSymbolResolver should outlive the
// returned object, which in turn must outlive its return values (Definition
// objects).  The tlsdesc_resolver reference is saved in Definition objects so
// it can be called from the RelocateSymbolic callbacks.
template <class Module, cpp::ranges::forward_range ModuleList, class Diagnostics,
          typename TlsDescResolver>
LIBC_INLINE constexpr auto make_symbol_resolver(const Module& ref_module, ModuleList& modules, Diagnostics& diag,
                                  TlsDescResolver& tlsdesc_resolver,
                                  ResolverPolicy policy = ResolverPolicy::kStrictLinkOrder) {
  using Definition = ResolverDefinition<Module, TlsDescResolver>;
  using Elf = Definition::Elf;

  return [&ref_module, &modules, &diag, &tlsdesc_resolver, policy](
             const auto& ref, RelocateTls tls_type) mutable -> cpp::expected<Definition, bool> {
    if (ref.runtime_local()) {
      // The symbol just resolves to itself in the referring module.  Usually
      // this would have been replaced with an R_*_RELATIVE reloc (and then
      // folded into DT_RELR), but it doesn't have to be.  In practice, this
      // comes up for TLS relocations which still need to have their specific
      // reloc type but can be for purely module-local references.
      return cpp::ok(Definition{
          ._symbol = &ref,
          .module = &ref_module,

          // This member is only needed when tls_type == RelocateTls::kDesc,
          // but it doesn't hurt to set it unconditionally.  The self-defined
          // symbol (either a real one or the index 0 pseudo-symbol that always
          // has value == 0) will provide the value (offset within module) to
          // go with the reloc's addend.
          ._tlsdesc_resolver = &tlsdesc_resolver,
      });
    }

    SymbolName name{ref_module.symbol_info(), ref};
    auto lookup_in_module = [&diag, &name](const auto& module) mutable {
      return module.lookup(diag, name);
    };

    if (name.empty()) [[unlikely]] {
      return cpp::unexpected{diag.format_error("Symbol had invalid st_name")};
    }

    auto result = resolve_symbol<Elf>(diag, modules, lookup_in_module, policy);
    if (!result.has_value()) [[unlikely]] {
      return cpp::unexpected(cpp::move(result.error()));
    }

    if (result->symbol) {
      // Return the chosen Definition after some checking.
      Definition def{result->symbol, cpp::addressof(*result->module)};
      switch (tls_type) {
        case RelocateTls::kNone:
          if (def._symbol->type() == ElfSymType::kTls) [[unlikely]] {
            return cpp::unexpected{
                diag.format_error("non-TLS relocation resolves to STT_TLS symbol ", name)};
          }
          break;
        case RelocateTls::kStatic:
          // If the referring module itself must be in the initial exec set
          // then it's fine for it to use IE relocs for any of its references.
          // If the referring module itself does not have DF_STATIC_TLS set to
          // prevent it from being loaded outside the initial exec set, then
          // the defining module must be guaranteed to be in the initial exec
          // set.  Note that we expect a main executable module to always
          // return true for uses_static_tls() even though the linker doesn't
          // set DF_STATIC_TLS when generating relocs in an executable
          // (including PIE), so we're really using uses_static_tls() here as a
          // proxy for "is in initial exec set".
          if (!ref_module.uses_static_tls() && !def.module->uses_static_tls()) [[unlikely]] {
            return cpp::unexpected{diag.format_error(
                "TLS Initial Exec relocation resolves to STT_TLS symbol in module without DF_STATIC_TLS: ",
                name)};
          }
          [[fallthrough]];
        case RelocateTls::kDynamic:
        case RelocateTls::kDesc:
          if (def._symbol->type() != ElfSymType::kTls) [[unlikely]] {
            return cpp::unexpected{
                diag.format_error("TLS relocation resolves to non-STT_TLS symbol: ", name)};
          }
          break;
      }
      if (tls_type == RelocateTls::kDesc) {
        def._tlsdesc_resolver = &tlsdesc_resolver;
      }
      return cpp::ok(def);
    };

    // Undefined weak is a valid return value for an STB_WEAK reference.
    if (ref.bind() == ElfSymBind::kWeak) [[likely]] {
      return cpp::ok(Definition::make_undefined_weak(&tlsdesc_resolver));
    }

    return cpp::unexpected{diag.undefined_symbol(name)};
  };
}

}  // namespace elfldltl
} // namespace LIBC_NAMESPACE_DECL

#endif // LLVM_LIBC_SRC___SUPPORT_ELFLDLTL_RESOLVE_H
