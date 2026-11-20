//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_LIBC_SRC_DLFCN_DL_RUNTIME_MODULE_H
#define LLVM_LIBC_SRC_DLFCN_DL_RUNTIME_MODULE_H

#include "src/__support/macros/attributes.h"
#include "src/__support/macros/config.h"
#include "src/__support/elfldltl/alloc-checker-container.h"
#include "src/__support/elfldltl/layout.h"
#include "src/__support/elfldltl/soname.h"
#include "src/__support/elfldltl/symbol.h"
#include "src/__support/ld/abi.h"
#include "src/__support/ld/dl-phdr-info.h"
#include "src/__support/ld/load.h"  // For ld::AbiModule
#include "src/__support/ld/tls.h"

#include "src/string/memory_utils/inline_memcpy.h"
#include "src/string/memory_utils/inline_memset.h"
#include "src/string/string_length.h"
#include "src/__support/CPP/memory.h"
#include "src/__support/CPP/new.h"
#include "src/__support/CPP/utility.h"
#include "src/__support/CPP/ranges.h"
#include "src/__support/CPP/concepts.h"
#include "src/__support/libc_assert.h"

#include "src/__support/alloc-checker.h"
#include "src/__support/intrusive_containers.h"
#include "src/__support/alloc_checker_vector.h"

#include "src/dlfcn/dl_phdr_info.h"
#include "src/dlfcn/dl/diagnostics.h"
#include "src/dlfcn/dl/tls-desc-resolver.h"
#include "src/__support/CPP/expected.h"

namespace LIBC_NAMESPACE_DECL {
namespace dl {

using AbiModule = ld::AbiModule<>;
using TlsModule = ld::abi::Abi<>::TlsModule;
using Elf = elfldltl::Elf<>;
using Soname = elfldltl::Soname<>;

// Forward declaration; defined below.
class RuntimeModule;

// A list of unique "permanent" RuntimeModule data structures used to represent
// a loaded file in the system image.
using ModuleList = DoublyLinkedList<cpp::unique_ptr<RuntimeModule>, DefaultObjectTag,
                                         SizeOrder::Constant>;

// Use an AllocCheckerContainer that supports fallible allocations; methods
// return a boolean value to signify allocation success or failure.
template <typename T>
using Vector = elfldltl::AllocCheckerContainer<AllocCheckerVector>::Container<T>;

// TODO(https://fxbug.dev/478041736): comment on how RuntimeModule relates to
// startup modules when the latter is supported.
// TODO(https://fxbug.dev/328135195): comment on the reference counting when
// that gets implemented.

// RuntimeModules are managed by the RuntimeDynamicLinker. A RuntimeModule is
// created for every unique ELF file object loaded either directly or indirectly
// as a dependency of another module. It holds the ld::abi::Abi<...>::Module
// data structure that describes the module in the passive ABI
// (see <sdk/lib/ld/module.h>).

// A RuntimeModule is created along with a LinkingSession::SessionModule (see
// linking-session.h) to represent the ELF file when it is first loaded by
// `dlopen`. Whereas a SessionModule is ephemeral and only lives as long as the
// the LinkingSession in a `dlopen` call, the RuntimeModule is a "permanent"
// data structure that is kept alive in the RuntimeDynamicLinker's `modules_`
// list until it is unloaded.

// While this is an internal API, a RuntimeModule* is the void* handle returned
// by the public <dlfcn.h> API.
class RuntimeModule : public DoublyLinkedListable<cpp::unique_ptr<RuntimeModule>> {
 public:
  using Addr = Elf::Addr;
  using SymbolInfo = elfldltl::SymbolInfo<Elf>;
  using size_type = Elf::size_type;

  // Not copyable, but movable.
  RuntimeModule(const RuntimeModule&) = delete;
  LIBC_INLINE RuntimeModule(RuntimeModule&&) = default;

  // See unmap-[posix|zircon].cc for the dtor. On destruction, the module's load
  // image is unmapped per the semantics of the OS implementation.
  ~RuntimeModule();

  // The name of the runtime module is set to the filename passed to dlopen() to
  // create the runtime module. This is usually the same as the DT_SONAME of the
  // AbiModule, but that is not guaranteed. When performing an equality check,
  // match against both possible name values.
  LIBC_INLINE constexpr bool operator==(const Soname& other) const {
    return other == name() || other == _abi_module.soname;
  }

  LIBC_INLINE constexpr const Soname& name() const { return _name; }

  // Translate a void * pointer, as when passed to public-facing <dlfcn.h> APIs,
  // into a RuntimeModule reference.
  LIBC_INLINE static constexpr const RuntimeModule& from_ptr(const void* ptr) {
    return *static_cast<const RuntimeModule*>(ptr);
  }
  LIBC_INLINE static constexpr RuntimeModule& from_ptr(void* ptr) { return *static_cast<RuntimeModule*>(ptr); }

  // TODO(https://fxbug.dev/333920495): pass in the symbolizer_modid.
  [[nodiscard]] LIBC_INLINE static cpp::unique_ptr<RuntimeModule> create(AllocChecker& ac, Soname soname) {
    auto result = [&ac](cpp::unique_ptr<RuntimeModule> v) {
      ac.arm(sizeof(RuntimeModule), v);
      return v;
    };

    AllocChecker module_ac;
    cpp::unique_ptr<RuntimeModule> module{new (module_ac) RuntimeModule};
    if (!module_ac) [[unlikely]] {
      return result(nullptr);
    }
    AllocChecker name_ac;

    size_t buf_sz = soname.size() + 1;
    char* buf = new (name_ac) char[buf_sz];
    if (!name_ac) [[unlikely]] {
      return result(nullptr);
    }
    soname.copy(buf, buf_sz);
    module->_name = Soname{buf};

    return result(cpp::move(module));
  }

  // This is called if the RuntimeModule is created from a startup module (i.e.
  // a module that was linked and loaded with the running program). This sets
  // the abi, TLS, and direct_deps information onto the RuntimeModule.
  LIBC_INLINE void set_startup_module(const AbiModule& abi_module, const ld::abi::Abi<>& abi) {
    _abi_module = abi_module;
    no_delete = true;
    initialized = true;

    if (_abi_module.tls_modid > 0) {
      _static_tls_bias = abi.static_tls_offsets[_abi_module.tls_modid - 1];
    }
  }

  LIBC_INLINE constexpr AbiModule& module() { return _abi_module; }
  LIBC_INLINE constexpr const AbiModule& module() const { return _abi_module; }

  LIBC_INLINE size_t vaddr_size() const { return _abi_module.vaddr_end - _abi_module.vaddr_start; }

  // The following methods satisfy the Module template API for use with
  // elfldltl::ResolverDefinition (see <lib/elfldltl/resolve.h>).

  LIBC_INLINE const SymbolInfo& symbol_info() const { return _abi_module.symbols; }

  LIBC_INLINE constexpr const ld::abi::Abi<>::LinkMap& link_map() const { return _abi_module.link_map; }

  // The ld::abi::Abi<>::LinkMap embedded in the RuntimeModule's ABI module is
  // compatible with `struct link_map` (see <lib/elfldltl/svr4-abi.h>). This
  // will cast the module's LinkMap into the `struct link_map` type used by
  // users of the public-facing <dlfcn.h> API.
  LIBC_INLINE const struct link_map* user_link_map() const {
    return reinterpret_cast<const struct link_map*>(&link_map());
  }

  LIBC_INLINE constexpr Addr load_bias() const { return _abi_module.link_map.addr; }

  LIBC_INLINE constexpr size_type tls_module_id() const { return _abi_module.tls_modid; }

  LIBC_INLINE constexpr bool uses_static_tls() const { return ld::module_uses_static_tls(_abi_module); }

  LIBC_INLINE constexpr size_t static_tls_bias() const { return _static_tls_bias; }

  LIBC_INLINE constexpr cpp::expected<const typename Elf::Sym*, bool> lookup(  //
      Diagnostics& diag, elfldltl::SymbolName& name) const {
    return cpp::ok(name.lookup(symbol_info()));
  }

  // This is a list of module pointers to this module's DT_NEEDEDs, i.e. the
  // first level of dependencies in this module's module tree. If this list is
  // empty, the module does not have any dependencies.
  LIBC_INLINE constexpr auto& direct_deps() { return _direct_deps; }

  // This is the breadth-first ordered list of module references, representing
  // this module's tree of modules.  A reference to this module (the root) is
  // always the first in this list.  The other modules in this list are
  // non-owning references to modules that were explicitly linked with this
  // module; global modules that may have been used for relocations, but are
  // not a DT_NEEDED of any dependency, are not included in this list.  This
  // list is set when dlopen() is called on this module.
  LIBC_INLINE constexpr auto module_tree() const {  // Returns a constant view.
    // RuntimeModule::ReifyModuleTree should have been called before any
    // callers call this accessor.
    LIBC_ASSERT(!_module_tree.is_empty());
    return cpp::views::transform(_module_tree, Deref<const RuntimeModule>{});
  }
  LIBC_INLINE constexpr auto module_tree() {  // Returns the mutable view.
    LIBC_ASSERT(!_module_tree.is_empty());
    return cpp::views::transform(_module_tree, Deref<RuntimeModule>{});
  }

  // Constructs this module's `module_tree` if it has not been set yet.
  bool reify_module_tree(Diagnostics& diag);

  // Whether this module is a global module: either the module was loaded at
  // startup or loaded by dlopen() with the RTLD_GLOBAL flag.
  LIBC_INLINE constexpr bool is_global() const { return _abi_module.symbols_visible; }
  LIBC_INLINE constexpr void set_global() { _abi_module.symbols_visible = true; }
  LIBC_INLINE constexpr bool is_local() const { return !is_global(); }

  // Prevent this module from being unloaded. Once this is set (usually by
  // passing RTLD_NODELETE to dlopen), it cannot be unset. Setting this on a
  // module implies that none of its dependencies can be unloaded either: since
  // this module will live for the lifetime of the main program, so will its
  // dependencies.
  LIBC_INLINE constexpr void set_no_delete() { no_delete = true; }

  // This is the list of TlsDesc objects (see tls-desc-resolver.h) that was set
  // during TLS relocation for this module. The RuntimeModule owns this list:
  // it will get destroyed with the module.
  LIBC_INLINE constexpr TlsdescIndirectList& tls_desc_indirect_list() { return _tls_desc_indirect_list; }

  // Run the init functions for this module (as the root module) and the init
  // functions for all its dependencies.
  void initialize_module_tree();

  // Run only this module's init functions. This is called if this module is
  // loaded as a dependency to another module.
  void initialize();

  // Construct the `dl_phdr_info` for this module.
  LIBC_INLINE dl_phdr_info make_dl_phdr_info(void* tls_data, ld::DlPhdrInfoCounts counts) const {
    return ld::make_dl_phdr_info(module(), tls_data, counts);
  }

 private:
  template <typename T>
  struct Deref {
    LIBC_INLINE constexpr T& operator()(auto&& ptr) const { return *ptr; }
  };

  // A RuntimeModule can only be created with Module::Create...).
  LIBC_INLINE RuntimeModule() = default;

  static void unmap(uintptr_t vaddr, size_t len);

  // This name matches abi_module_.link_map.name, not abi_module_.soname.
  Soname _name;
  AbiModule _abi_module;

  Vector<RuntimeModule*> _direct_deps;
  Vector<RuntimeModule*> _module_tree;  // This is a superset of direct_deps_.

  TlsdescIndirectList _tls_desc_indirect_list;
  size_type _static_tls_bias = 0;
  bool no_delete = false;
  bool initialized = false;
};

// This is the module tree view type returned by RuntimeModule::module_tree().
using ModuleTree = decltype(cpp::declval<RuntimeModule>().module_tree());
using ConstModuleTree = decltype(cpp::declval<const RuntimeModule>().module_tree());
static_assert(cpp::ranges::forward_range<ModuleTree>);
static_assert(cpp::ranges::forward_range<ConstModuleTree>);
static_assert(cpp::same_as<RuntimeModule&, cpp::ranges::range_reference_t<ModuleTree>>);
static_assert(cpp::same_as<const RuntimeModule&, cpp::ranges::range_reference_t<ConstModuleTree>>);

}  // namespace dl
} // namespace LIBC_NAMESPACE_DECL

#endif // LLVM_LIBC_SRC_DLFCN_DL_RUNTIME_MODULE_H
