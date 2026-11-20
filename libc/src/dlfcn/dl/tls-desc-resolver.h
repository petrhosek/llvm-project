//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_LIBC_SRC_DLFCN_DL_TLS_DESC_RESOLVER_H
#define LLVM_LIBC_SRC_DLFCN_DL_TLS_DESC_RESOLVER_H

#include "src/__support/macros/attributes.h"
#include "src/__support/macros/config.h"
#include "src/__support/ld/tlsdesc.h"

#include "src/__support/libc_assert.h"
#include "src/__support/CPP/cstddef.h"
#include "src/__support/CPP/memory.h"
#include "src/__support/CPP/type_traits.h"

#include "src/__support/intrusive_containers.h"

#include "src/dlfcn/dl/tlsdesc-runtime-dynamic.h"
#include "src/__support/CPP/expected.h"

namespace LIBC_NAMESPACE_DECL {
namespace dl {

class Diagnostics;

// TlsDescResolver is used with elfldltl::MakeSymbolResolver, which specifies
// its API.  For static TLS, it uses the <lib/ld/tlsdesc.h> implementation and
// its relocation protocol (based on the <lib/ld/tls.h> passive ABI).  For
// dynamic TLS, it uses the tlsdesc-runtime-dynamic.h implementation with the
// relocation protocol described there.
class TlsDescResolver;

// When _dl_tlsdesc_runtime_dynamic_indirect is chosen for the runtime, it
// needs a TlsdescIndirect object to point to from the GOT.  Those objects'
// lifetimes must be bound to the lifetime of the module containing that GOT.
// TlsdescIndirectList is a std::unique_ptr-owning list of address-stable
// objects; relocation has stored pointers into those objects in the GOT.
class TlsdescIndirectStorage;
using TlsdescIndirectList = SinglyLinkedList<cpp::unique_ptr<TlsdescIndirectStorage>>;

// TlsDescResolver is a tiny, trivial object meant to be ephemeral.  It can be
// constructed directly in an rvalue argument to elfldltl::MakeSymbolResolver.
// The constructor requires two arguments: the current threshold between static
// TLS and dynamic TLS module IDs; and a reference to the TlsdescIndirectList
// owned by the RuntimeModule being relocated.
//
// The argument is the maximum TLS module ID handled by the <lib/ld/tlsdesc.h>
// runtime for static TLS cases.  The first dynamic PT_TLS module, stored in
// _dl_tlsdesc_runtime_dynamic_blocks[0], has ID max_static_tls_modid + 1,
//
// The TlsdescIndirectList only needs to be default-constructed, and then
// eventually destroyed when the module's GOT is definitely no longer in use
// (or never was).  It will never be touched again after this module's
// relocaton is complete; only elements' TlsdescIndirect contents will be read.
class TlsDescResolver : public ld::LocalRuntimeTlsDescResolver {
 public:
  using Base = ld::LocalRuntimeTlsDescResolver;

  LIBC_INLINE TlsDescResolver(size_type max_static_tls_modid, TlsdescIndirectList& indirect_list)
      : _max_static_tls_modid(max_static_tls_modid), _indirect_list(indirect_list) {}

  // The overload for undefined weak references can be used as is.
  using Base::operator();

  // For defined TLS symbols, the base class handles the static TLS modules.
  // The dynamic TLS modules are handled in the Dynamic() method.
  LIBC_INLINE cpp::expected<TlsDescGot, bool> operator()(auto& diag, const auto& defn) const {
    // The catch-all signature is needed to always override the base class, but
    // this can only be used with dl::Diagnostics.
    static_assert(cpp::is_same_v<Diagnostics, cpp::decay_t<decltype(diag)>>);
    if (defn.tls_module_id() <= _max_static_tls_modid) {
      return Base::operator()(diag, defn);
    }
    return dynamic(diag,
                   ld::abi::Abi<>::dynamic_tls_index(defn.tls_module_id(), _max_static_tls_modid),
                   defn.symbol().value);
  }

 private:
  cpp::expected<TlsDescGot, bool> dynamic(Diagnostics& diag, size_type index, size_type offset) const;

  size_type _max_static_tls_modid;
  TlsdescIndirectList& _indirect_list;
};

class TlsdescIndirectStorage final
    : public SinglyLinkedListable<cpp::unique_ptr<TlsdescIndirectStorage>>,
      private TlsdescIndirect {
 public:
  // These are only constructed once, and never moved or copied.
  TlsdescIndirectStorage() = delete;
  TlsdescIndirectStorage(const TlsdescIndirectStorage&) = delete;
  TlsdescIndirectStorage(TlsdescIndirectStorage&&) = delete;

  LIBC_INLINE explicit TlsdescIndirectStorage(const TlsdescIndirect& values) noexcept
      : TlsdescIndirect{values} {}

  LIBC_INLINE elfldltl::Elf<>::GotEntry<> got_value() const {
    return reinterpret_cast<uintptr_t>(static_cast<const TlsdescIndirect*>(this));
  }
};

}  // namespace dl
} // namespace LIBC_NAMESPACE_DECL

#endif // LLVM_LIBC_SRC_DLFCN_DL_TLS_DESC_RESOLVER_H
