//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_LIBC_SRC___SUPPORT_LD_LOAD_MODULE_H
#define LLVM_LIBC_SRC___SUPPORT_LD_LOAD_MODULE_H

#include "src/__support/macros/attributes.h"
#include "src/__support/macros/config.h"
#include "src/__support/elfldltl/resolve.h"
#include "src/__support/elfldltl/tls-layout.h"

#include "src/__support/libc_assert.h"
#include "src/__support/CPP/compare.h"
#include "src/__support/CPP/concepts.h"
#include "src/__support/CPP/functional.h"
#include "src/__support/CPP/type_traits.h"
#include "src/__support/CPP/utility.h"
#include "src/__support/CPP/string_view.h"

#include "src/__support/ld/decoded-module.h"
#include "src/__support/ld/tls.h"

namespace LIBC_NAMESPACE_DECL {
namespace ld {

LIBC_INLINE_VAR constexpr elfldltl::ResolverPolicy RESOLVER_POLICY = elfldltl::ResolverPolicy::kStrongOverWeak;

// Forward declaration for a helper class defined below.
// See the name_ref() and soname_ref() methods in ld::LoadModule, below.
template <class LoadModule>
class LoadModuleRef;

// The ld::LoadModule template class provides a base class for a
// information about a given ELF file's use in a particular dynamic linking
// scenario.  This includes things like its name and runtime load bias.
//
// The template parameter can either be a ld::DecodedModule<...> instantiation
// or subclass of one, or it can be some pointer-like type that can be
// dereferenced with `*` to get to one.  That can be a plain pointer, a pointer
// to `const`, a smart pointer type of some kind, or even something like
// `std::optional`.
//
// This provides proxy methods for read-only access to the object derived from
// ld::DecodedModule.  The ld::LoadModule object itself holds little more than
// the module name.  A mutable decoded module object can be modified via the
// `decoded()` accessor.
template <DecodedModuleStorage DecodedStorage>
class LoadModule {
 private:
  // Determine whether the template parameter is derived from an instantiation
  // of ld::DecodedModule<...>.  If not, it must be some pointer-like type.
  static LIBC_INLINE_VAR constexpr bool DECODED_DIRECT = cpp::derived_from<DecodedStorage, DecodedModuleBase>;

  // Deref<T>::type is the pointed-to type for a pointer-like type, or the
  // type itself for a DecodedModule type.
  template <class Ptr>
  struct Deref {
    using type = cpp::remove_reference_t<decltype(*cpp::declval<Ptr&>())>;
  };
  template <class T>
    requires cpp::derived_from<T, DecodedModuleBase>
  struct Deref<T> {
    using type = T;
  };

 public:
  // In the simple case, this will be the same as the template parameter.  But
  // if the template parameter is pointer-like, this is the pointed-to type,
  // which might be const.
  using Decoded = Deref<DecodedStorage>::type;

  // For convenience alias all the interesting types from Decoded.
  using Elf = Decoded::Elf;
  using Addr = Decoded::Addr;
  using size_type = Decoded::size_type;
  using Phdr = Decoded::Phdr;
  using Sym = Decoded::Sym;
  using Module = Decoded::Module;
  using TlsModule = Decoded::TlsModule;
  using LoadInfo = Decoded::LoadInfo;
  using RelocationInfo = Decoded::RelocationInfo;
  using Soname = Decoded::Soname;
  using LookupResult = Decoded::LookupResult;

  static LIBC_INLINE_VAR constexpr bool MUTABLE_DECODED = !cpp::is_const_v<Decoded>;

  // This is returned by the name_ref() and soname_ref() methods.
  using Ref = LoadModuleRef<LoadModule>;

  LIBC_INLINE constexpr LoadModule() = default;

  constexpr LoadModule(const LoadModule&) = delete;

  LIBC_INLINE constexpr LoadModule(LoadModule&&) noexcept = default;

  // The LoadModule is initially constructed just with a name, which is what
  // will eventually appear in Module::link_map::name.  This is the name by
  // which the module is initially found (in the filesystem or whatever).
  // When the object has a DT_SONAME (Module::soname), this is usually the
  // same; but nothing guarantees that.
  LIBC_INLINE constexpr explicit LoadModule(cpp::string_view name) : _name(name) {}
  LIBC_INLINE constexpr explicit LoadModule(const Soname& name) : _name(name) {}

  LIBC_INLINE constexpr LoadModule& operator=(LoadModule&&) noexcept = default;

  LIBC_INLINE constexpr const Soname& name() const { return _name; }

  LIBC_INLINE constexpr void set_name(const Soname& name) {
    _name = name;
    set_abi_name();
  }
  LIBC_INLINE constexpr void set_name(cpp::string_view name) {
    _name = name;
    set_abi_name();
  }

  // If the template parameter is pointer-like, then HasDecoded() is initially
  // false and this must be used to install a pointer.
  LIBC_INLINE constexpr void set_decoded(DecodedStorage decoded) {
    _decoded = cpp::move(decoded);
    LIBC_ASSERT(has_decoded());
  }

  // For convenient container searches, equality comparison against a (hashed)
  // name checks both name fields.  An unloaded module only has a load name.
  // A loaded module may also have a SONAME.
  LIBC_INLINE constexpr bool operator==(const Soname& name) const {
    return name == _name || (has_module() && name == this->module().soname);
  }

  // This returns an object that can be used like a LoadModule* pointing at
  // this, but is suitable for use in a container like std::unordered_set or
  // fbl::HashTable keyed by name().
  LIBC_INLINE Ref name_ref() const { return {this, &LoadModule::name}; }

  // This returns an object that can be used like a LoadModule* pointing at
  // this, but is suitable for use in a container like std::unordered_set or
  // fbl::HashTable keyed by soname().
  LIBC_INLINE Ref soname_ref() const { return {this, &LoadModule::soname}; }

  // This returns the offset from the thread pointer to this module's static
  // TLS block if it has one.  The value is assigned by AssignStaticTls, below.
  // This method should not be called unless AssignStaticTls has been called.
  LIBC_INLINE constexpr size_type static_tls_bias() const { return _static_tls_bias; }

  // Use ths TlsLayout object to assign a static TLS offset for this module's
  // PT_TLS segment, if it has one.  SetTls() has already been called if it
  // will be.  This returns false if there was no PT_TLS segment.  If it
  // returns true, then the .tls_module() and .static_tls_bias() should go into
  // the Abi array fields at the the index TLS module ID - 1.  If Decoded is
  // const, then the module ID is not available directly in this class and a
  // subclass tls_module_id() definition must be used to fetch it.
  template <elfldltl::ElfMachine Machine = elfldltl::ElfMachine::kNative, size_type RedZone = 0>
  LIBC_INLINE constexpr bool assign_static_tls(elfldltl::TlsLayout<Elf>& tls_layout) {
    if (!has_module()) [[unlikely]] {
      return false;
    }

    if (module().tls_modid == 0) {
      return false;
    }

    // These correspond to the p_memsz and p_align of the PT_TLS.
    const size_type memsz = tls_module().tls_size();
    const size_type align = tls_module().tls_alignment;

    // Save the offset for use in resolving IE relocations.
    _static_tls_bias = tls_layout.template assign<Machine, RedZone>(memsz, align);

    return true;
  }

  // This returns true if it's safe to call the decoded() method.  This is
  // always true if the template parameter is a DecodedModule type itself.
  // If it's instead some pointer-like type, then this can return false
  // before the pointer has been installed.
  // TODO(https://fxbug.dev/326524302): There is not yet any way to install it!
  LIBC_INLINE constexpr bool has_decoded() const {
    if constexpr (DECODED_DIRECT) {
      return true;
    } else {
      return static_cast<bool>(_decoded);
    }
  }

  // Access the underlying DecodedModule object.  This must not be called if
  // HasDecoded() returns false.  This returns a const reference when called
  // on a const object.  But note that Decoded might be a const type itself
  // when the template parameter is a pointer-like type, in which case
  // decoded() always returns a const reference even when called on a mutable
  // LoadModule.
  LIBC_INLINE constexpr auto& decoded(this auto& self) {
    if constexpr (DECODED_DIRECT) {
      return self._decoded;
    } else {
      return *self._decoded;
    }
  }

  // When Decoded is mutable and uses AbiModuleInline::kYes, EmplaceModule(..)
  // just constructs Module{...}).
  template <typename... Args>
    requires(Decoded::MODULE_INLINE && MUTABLE_DECODED)
  LIBC_INLINE constexpr void emplace_module(uint32_t modid, Args&&... args) {
    decoded().emplace_module(modid, cpp::forward<Args>(args)...);
    set_abi_name();
  }

  // When Decoded is mutable and uses AbiModuleInline::kNo, then calling
  // NewModule(a..., c...)  does new (a...) Module{c...}.  The last argument in
  // a... must be a fbl::AllocChecker that indicates whether `new` succeeded.
  template <typename... Args>
    requires(!Decoded::MODULE_INLINE && MUTABLE_DECODED)
  LIBC_INLINE constexpr void new_module(uint32_t modid, Args&&... args) {
    decoded().new_module(modid, cpp::forward<Args>(args)...);
    set_abi_name();
  }

  // The following methods are simple proxies for the same method on decoded().
  // Note only const overloads are provided here, for reading information from
  // the DecodedModule to use in loading and dynamic linking.  For filling in
  // the information from the file in the first place, use decoded() for the
  // mutable reference.

  LIBC_INLINE constexpr bool has_module() const { return has_decoded() && decoded().has_module(); }

  LIBC_INLINE constexpr const Module& module() const { return decoded().module(); }

  LIBC_INLINE constexpr const Soname& soname() const { return decoded().soname(); }

  LIBC_INLINE constexpr const LoadInfo& load_info() const { return decoded().load_info(); }

  LIBC_INLINE constexpr const RelocationInfo& reloc_info() const
    requires Decoded::RELOC_INFO
  {
    return decoded().reloc_info();
  }

  LIBC_INLINE constexpr const TlsModule& tls_module() const { return decoded().tls_module(); }

  // The following methods satisfy the Module template API for use with
  // elfldltl::ResolverDefinition (see <lib/elfldltl/resolve.h>).

  LIBC_INLINE constexpr const auto& symbol_info() const { return module().symbols; }

  // This is only provided when Decoded is mutable.  In that case, after
  // decoding and choosing load address, module() will be updated via
  // ld::SetModuleVaddrBounds.  In other cases, a derived class must implement
  // load_bias() itself.
  LIBC_INLINE constexpr size_type load_bias() const
    requires MUTABLE_DECODED
  {
    return module().link_map.addr;
  }

  LIBC_INLINE constexpr bool uses_static_tls() const { return ld::module_uses_static_tls(module()); }

  // This is only provided when Decoded is mutable.  In that case, SetTls
  // installs the actual TLS module ID and this will return it.  When Decoded
  // is const, then SetTls will be called with the placeholder TLS module ID 1
  // just so that it's nonzero to indicate the module has a PT_TLS at all.  The
  // derived class must define tls_module_id() itself to return the real TLS
  // module ID it assigns and stores elsewhere.
  LIBC_INLINE constexpr size_type tls_module_id() const
    requires MUTABLE_DECODED
  {
    return module().tls_modid;
  }

  // This can be overridden in a subclass for custom semantics.
  LIBC_INLINE constexpr LookupResult lookup(auto& diag, elfldltl::SymbolName& name) const {
    return decoded().lookup(diag, name);
  }

 protected:
  LIBC_INLINE constexpr auto& decoded_storage() { return _decoded; }
  LIBC_INLINE constexpr auto& decoded_storage() const { return _decoded; }

  LIBC_INLINE constexpr void set_abi_name() {
    if constexpr (MUTABLE_DECODED) {
      if (has_decoded()) {
        decoded().set_abi_name(_name);
      }
    }
  }

 private:
  DecodedStorage _decoded{};
  Soname _name;
  size_type _static_tls_bias = 0;
};

// This object is returned by the name_ref() and soname_ref() methods of
// ld::LoadModule.  It's meant to be used in containers keyed by the module
// name.  Both name_ref() and soname_ref() of the same module should be
// inserted into the container so that it can be looked up by either name.
//
// The object can be used like LoadModule* or a similar smart pointer type.
// It also has methods for accessing the module's name (with hash), which is
// either LoadModule::name() or LoadModule::soname(); an operator== that takes
// a Soname (name with hash) object; and it supports both the std::hash and
// <fbl/intrusive_container_utils.h> APIs.  This makes it easy to use in
// containers like std::unordered_set or fbl::HashTable.
template <class LoadModule>
class LoadModuleRef {
 public:
  using Soname = LoadModule::Soname;

  LIBC_INLINE constexpr LoadModuleRef() = default;

  LIBC_INLINE constexpr LoadModuleRef(const LoadModuleRef&) = default;

  LIBC_INLINE constexpr LoadModuleRef(LoadModule* module, const Soname& (LoadModule::*name)())
      : _module(module), _name(name) {}

  LIBC_INLINE constexpr LoadModuleRef& operator=(const LoadModuleRef&) = default;

  LIBC_INLINE constexpr LoadModule& operator*() const { return *_module; }

  LIBC_INLINE constexpr LoadModule* operator->() const { return _module; }

  LIBC_INLINE constexpr LoadModule* get() const { return _module; }

  LIBC_INLINE constexpr const Soname& name() const { return _module->*_name(); }

  LIBC_INLINE constexpr uint32_t hash() const { return name().hash(); }

  // This is the API contract used by fbl::HashTable.
  LIBC_INLINE static const Soname& get_key(const LoadModuleRef& ref) { return ref.name(); }
  LIBC_INLINE static constexpr uint32_t get_hash(const LoadModuleRef& ref) { return ref.hash(); }

  LIBC_INLINE constexpr bool operator==(const Soname& other_name) const { return name() == other_name; }

  LIBC_INLINE constexpr bool operator!=(const Soname& other_name) const { return !(*this == other_name); }

  LIBC_INLINE constexpr bool operator==(const LoadModuleRef& other) const {
    return _module == other._module || (_module && other._module && *this == other.name());
  }

  LIBC_INLINE constexpr bool operator!=(const LoadModuleRef& other) const { return !(*this == other); }

  // While elfldltl::Soname is strictly ordered on the str() value, i.e. ASCII
  // string sorting, ld::LoadModuleRef is has a strong but arbitrary ordering.
  // That is, it's ordered first by hash value (which is precomputed), and
  // only ordered by string comparison among strings with the same hash value.
  //
  // This allows LoadModuleRef is to be used efficiently in either sorted or
  // hashed containers, but only for purposes of lookup, never for enumeration
  // where ordering should be useful.

  LIBC_INLINE constexpr cpp::strong_ordering operator<=>(const LoadModuleRef& other) const {
    return ordering<cpp::compare_three_way>(other);
  }

 private:
  template <class Compare>
  LIBC_INLINE constexpr auto ordering(const LoadModuleRef& other) const {
    return hash() == other.hash() ? Compare{}(name(), other.name())
                                  : Compare{}(hash(), other.hash());
  }

  LoadModule* _module = nullptr;
  const Soname& (LoadModule::*_name)() = nullptr;
};

}  // namespace ld
} // namespace LIBC_NAMESPACE_DECL

// This is the API contract for standard C++ hash-based containers.
namespace LIBC_NAMESPACE_DECL {
namespace cpp {
template <class LoadModule>
struct hash<ld::LoadModuleRef<LoadModule>> {
  LIBC_INLINE constexpr uint32_t operator()(ld::LoadModuleRef<LoadModule> ref) const { return ref.hash(); }
};
} // namespace cpp
} // namespace LIBC_NAMESPACE_DECL

#endif // LLVM_LIBC_SRC___SUPPORT_LD_LOAD_MODULE_H
