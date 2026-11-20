//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "src/__support/macros/config.h"
#include "src/dlfcn/dl/runtime-dynamic-linker.h"


#include "src/__support/CPP/algorithm.h"
#include "src/__support/CPP/utility.h"
#include "src/__support/CPP/ranges.h"
#include "src/__support/CPP/memory.h"
#include "src/__support/CPP/new.h"
#include "src/__support/libc_assert.h"

#include "src/__support/heap_array.h"

#include "src/dlfcn/dl/tlsdesc-runtime-dynamic.h"
#include "src/__support/CPP/expected.h"
#include "src/__support/alloc-checker.h"

namespace LIBC_NAMESPACE_DECL {
namespace dl {

LinkingSessionBase::LinkingSessionBase(RuntimeDynamicLinker& linker) : _linker{linker} {}

ModuleList& LinkingSessionBase::loaded_modules() { return _linker.modules(); }

size_type LinkingSessionBase::max_static_tls_modid() const {
  return _linker.max_static_tls_modid();
}

size_type LinkingSessionBase::max_tls_modid() const {
  return _linker.max_static_tls_modid() + _linker.dynamic_tls_modules().size();
}

cpp::expected<void, Error> RuntimeDynamicLinker::add_new_tls_modules(Vector<TlsModule> tls_modules) {
  Diagnostics diag;
  if (!_dynamic_tls_modules.reserve(diag, "dynamic TLS vector",
                                    _dynamic_tls_modules.size() + tls_modules.size()))
      [[unlikely]] {
    return diag.take_error();
  }
  for (auto& tls_module : tls_modules) {
    _dynamic_tls_modules.push_back(cpp::move(tls_module));
  }
  return diag.ok();
}

void RuntimeDynamicLinker::add_new_modules(ModuleList modules) {
  loaded += modules.size();
  _modules.splice(_modules.end(), modules);
}

RuntimeModule* RuntimeDynamicLinker::find_module(Soname name) {
  auto it = cpp::ranges::find_if(_modules, name.equal_to());
  if (it == _modules.end()) {
    return nullptr;
  }
  // TODO(https://fxbug.dev/328135195): increase reference count.
  RuntimeModule& found = *it;
  return &found;
}

void* RuntimeDynamicLinker::tls_block(const RuntimeModule& module) const {
  LIBC_ASSERT(module.tls_module_id() > 0);
  return module.tls_module_id() <= max_static_tls_modid()
             ? ld::tls_initial_exec_data(_abi, module.tls_module_id())
             : dl::dynamic_tls_data(
                   _abi, module.tls_module_id(),
                   _dynamic_tls_modules[_abi.dynamic_tls_index(module.tls_module_id())]);
}

cpp::expected<void*, Error> RuntimeDynamicLinker::lookup_symbol(const RuntimeModule& root,
                                                             const char* ref) {
  Diagnostics diag;
  // The root module's name is included in symbol not found errors.
  ld::ScopedModuleDiagnostics root_diag{diag, root.name().str()};

  elfldltl::SymbolName name{ref};
  // TODO(https://fxbug.dev/428046261): properly handle weak symbols.
  for (const RuntimeModule& module : root.module_tree()) {
    if (const auto* sym = name.lookup(module.symbol_info())) {
      bool is_tls = sym->type() == elfldltl::ElfSymType::kTls;
      uintptr_t bias = (is_tls ? reinterpret_cast<uintptr_t>(tls_block(module))
                               : static_cast<size_type>(module.load_bias()));
      return diag.ok(reinterpret_cast<void*>(sym->value + bias));
    }
  }
  diag.undefined_symbol(ref);
  return diag.take_error();
}

void RuntimeDynamicLinker::make_global(ModuleTree module_tree) {
  // This iterates through the `module_tree`, promoting any modules that are
  // not already global.  When a module is promoted, it is looked up in the
  // dynamic linker's `modules_` list and moved to the back of that
  // doubly-linked list.  Note, that this loop does not change the ordering of
  // the `module_tree`.
  for (RuntimeModule& loaded_module : module_tree) {
    // If the loaded module is already global, then its load order does not
    // change in modules_.
    if (loaded_module.is_global()) {
      continue;
    }
    loaded_module.set_global();
    // Move the promoted module to the back of the dynamic linker's modules_
    // list.
    _modules.push_back(_modules.erase(loaded_module));
  }
}

void RuntimeDynamicLinker::populate_startup_modules(AllocChecker& func_ac,
                                                  const ld::abi::Abi<>& abi) {
  // Arm the function-level AllocChecker with the result of the function.
  auto set_result = [&func_ac](bool v) { func_ac.arm(sizeof(RuntimeModule), v); };

  ModuleList startup_modules;
  for (const AbiModule& abi_module : ld::abi_loaded_modules(abi)) {
    AllocChecker ac;
    cpp::unique_ptr<RuntimeModule> module =
        RuntimeModule::create(ac, Soname{abi_module.link_map.name.get()});
    if (!ac) [[unlikely]] {
      set_result(false);
      return;
    }
    module->set_startup_module(abi_module, abi);
    startup_modules.push_back(cpp::move(module));
  }

  // In a second pass, set the direct dependencies for each startup module.
  // This loop will get each DT_NEEDED offset from the ABI module's PT_DYNAMIC
  // (provided by `link_map.ld`) and look the offset up in the ABI module's
  // symbol table to get the name of the dependency. The module for the dep
  // (which should also be in the `startup_modules` list) is then added to the
  // depending module's `direct_deps` list.
  for (RuntimeModule& module : startup_modules) {
    const AbiModule& abi_module = module.module();
    for (const Elf::Dyn* dyn_entry = abi_module.link_map.ld.get();
         dyn_entry->tag != elfldltl::ElfDynTag::kNull; ++dyn_entry) {
      // Skip any entries that are not a DT_NEEDED.
      if (dyn_entry->tag != elfldltl::ElfDynTag::kNeeded) {
        continue;
      }
      const char* dep_name = abi_module.symbols.string(dyn_entry->val);
      auto found = cpp::ranges::find_if(startup_modules, Soname{dep_name}.equal_to());
      // The ABI should include all the dependencies of every startup module in
      // its .loaded_modules list.
      LIBC_ASSERT(found != startup_modules.end());

      AllocChecker ac;
      module.direct_deps().push_back(&*found, &ac);
      if (!ac) [[unlikely]] {
        set_result(false);
        return;
      }
    }
  }

  add_new_modules(cpp::move(startup_modules));

  set_result(true);
}

// TODO(https://fxbug.dev/342484765): Have this function return fit::result<Error::OutOfMemory>.
cpp::unique_ptr<RuntimeDynamicLinker> RuntimeDynamicLinker::create(const ld::abi::Abi<>& abi,
                                                                   AllocChecker& ac) {
  LIBC_ASSERT(abi.loaded_modules);
  LIBC_ASSERT(abi.static_tls_modules.size() == abi.static_tls_offsets.size());

  // Arm the caller's AllocChecker with the return value of this function.
  auto result = [&ac](cpp::unique_ptr<RuntimeDynamicLinker> v) {
    ac.arm(sizeof(RuntimeDynamicLinker), v);
    return v;
  };

  AllocChecker linker_ac;
  cpp::unique_ptr<RuntimeDynamicLinker> dynamic_linker{new (linker_ac) RuntimeDynamicLinker(abi)};
  if (linker_ac) [[likely]] {
    AllocChecker populate_ac;
    dynamic_linker->populate_startup_modules(populate_ac, abi);
    if (!populate_ac) [[unlikely]] {
      return result(nullptr);
    }
  }

  return result(cpp::move(dynamic_linker));
}

// TODO(https://fxbug.dev/382516279): This needs to handle synchronization
// between locking the modules_ list and running the user callback outside
// of any locks.
int RuntimeDynamicLinker::iterate_phdr_info(DlIteratePhdrCallback* callback, void* data) const {
  for (const RuntimeModule& module : _modules) {
    void* tls = module.tls_module_id() == 0 ? nullptr : tls_block(module);
    dl_phdr_info phdr_info = module.make_dl_phdr_info(tls, dl_phdr_info_counts());
    // A non-zero return value ends the iteration.
    if (int result = callback(&phdr_info, sizeof(phdr_info), data); result != 0) {
      return result;
    }
  }
  return 0;
}

cpp::expected<int, Error> RuntimeDynamicLinker::dl_info(void* handle, int request, void* info) {
  const RuntimeModule& module = RuntimeModule::from_ptr(handle);
  switch (request) {
    case LINK_MAP:
      *static_cast<const link_map**>(info) = module.user_link_map();
      return cpp::ok(0);

    case TLS_MODID:
      *static_cast<size_t*>(info) = module.tls_module_id();
      return cpp::ok(0);

    case TLS_DATA:
      *static_cast<void**>(info) = module.tls_module_id() == 0 ? nullptr : tls_block(module);
      return cpp::ok(0);

    case PHDRS:
      *static_cast<ElfW(Phdr)**>(info) = const_cast<ElfW(Phdr)*>(
          reinterpret_cast<const ElfW(Phdr)*>(module.module().phdrs.data()));
      return cpp::ok(static_cast<int>(module.module().phdrs.size()));

    default:
      return cpp::unexpected{Error{"unsupported dlinfo request"}};
  };
}

}  // namespace dl
} // namespace LIBC_NAMESPACE_DECL
