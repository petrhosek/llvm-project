//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_LIBC_SRC_DLFCN_DL_LINKING_SESSION_H
#define LLVM_LIBC_SRC_DLFCN_DL_LINKING_SESSION_H

#include "src/__support/macros/attributes.h"
#include "src/__support/macros/config.h"
#include "src/__support/elfldltl/init-fini.h"
#include "src/__support/elfldltl/resolve.h"
#include "src/__support/CPP/expected.h"
#include "src/__support/ld/decoded-module-in-memory.h"
#include "src/__support/ld/load-module.h"

#include "src/__support/CPP/algorithm.h"
#include "src/__support/CPP/ranges.h"
#include "src/__support/CPP/utility.h"
#include "src/__support/CPP/memory.h"
#include "src/__support/CPP/string_view.h"
#include "src/__support/CPP/concepts.h"
#include "src/__support/CPP/iterator.h"
#include "src/__support/CPP/new.h"
#include "src/__support/CPP/optional.h"

#include "src/dlfcn/dl/concat-view.h"
#include "src/dlfcn/dl/diagnostics.h"
#include "src/dlfcn/dl/runtime-module.h"
#include "src/dlfcn/dl/tls-desc-resolver.h"
#include "src/__support/intrusive_containers.h"
#include "src/__support/alloc-checker.h"

namespace LIBC_NAMESPACE_DECL {
namespace dl {

using size_type = Elf::size_type;

class RuntimeDynamicLinker;  // runtime-dynamic-linker.h

// A LinkingSession encapsulates the decoding, loading, relocation and creation
// of RuntimeModules from a single dlopen call.  A LinkingSession instance only
// lives as long as the dlopen call, and a successful LinkingSession will
// provide the results via the Commit() method, which returns this object.
struct LinkingResult {
  // The list of new modules loaded by the LinkingSession, to be appended to
  // the RuntimeDynamicLinker::modules_ list.
  ModuleList loaded_modules;

  // ABI information for the modules in the above list with TLS.  Ordered parallel to
  // loaded_modules, which is also in order of sequentially increasing TLS module ID.
  Vector<TlsModule> tls_modules;
};

// The base class holds the state that's independent of the Loader class used.
class LinkingSessionBase {
 public:
  LinkingSessionBase() = delete;
  LinkingSessionBase(LinkingSessionBase&&) = delete;

  // The caller calls Commit() to finalize the LinkingSession after it has
  // loaded and linked all the modules needed for a single dlopen call. This
  // will transfer ownership of the RuntimeModules and TlsModules created during
  // this session in the LinkingResult returned back to the caller.
  LIBC_INLINE LinkingResult commit() && { return cpp::move(result); }

 protected:
  // The RuntimeDynamicLinker and its modules() list are always treated as
  // const by LinkingSession methods.  But it needs to be a non-const reference
  // so that the RuntimeModule pointers drawn from it can be non-const, as the
  // RuntimeModule lists of pointers into other RuntimeModules need to be
  // non-const (mostly for MakeGlobal).
  explicit LinkingSessionBase(RuntimeDynamicLinker& linker);

  ModuleList& loaded_modules();

  size_type max_static_tls_modid() const;
  size_type max_tls_modid() const;

  LIBC_INLINE ModuleList& result_modules() { return result.loaded_modules; }

  RuntimeDynamicLinker& _linker;

  // New (prospective) "permanent" modules are appended here to parallel new session_modules_
  // elements, and TLS modules are appended likewise for each new PT_TLS segment.  Commit() moves
  // this out of a successful session.
  LinkingResult result;
};

template <class Loader>
class LinkingSession : public LinkingSessionBase {
 public:
  LIBC_INLINE explicit LinkingSession(RuntimeDynamicLinker& linker) : LinkingSessionBase{linker} {}

  template <typename RetrieveFile>
  LIBC_INLINE bool link(Diagnostics& diag, Soname soname, RetrieveFile&& retrieve_file) {
    if (!load(diag, soname, cpp::forward<RetrieveFile>(retrieve_file))) {
      return false;
    }
    // The root module for the dlopen-ed file is always the first module
    // enqueued in this list.
    RuntimeModule& root_module = result_modules().front();
    return root_module.reify_module_tree(diag) && relocate(diag, root_module.module_tree());
  }

 private:
  // Forward declaration; see definition below.
  class SessionModule;

  using SessionModuleList = DoublyLinkedList<cpp::unique_ptr<SessionModule>>;

  // Load the root module and all its dependencies. If a module for a dependency
  // is already loaded (e.g. by a previous dlopen call), its reference is
  // reused. The `retrieve_file` argument is a callable passed down from `Open`
  // and is invoked to retrieve a new module's file from the file system for
  // processing.
  template <typename RetrieveFile>
  LIBC_INLINE bool load(Diagnostics& diag, Soname soname, RetrieveFile&& retrieve_file) {
    static_assert(cpp::is_invocable_v<RetrieveFile, Diagnostics&, cpp::string_view>);

    // The root module will always be the first module in the LinkingSession's
    // bookkeeping lists.
    if (!enqueue_module(diag, soname)) {
      return false;
    }

    // This lambda will retrieve the module's file, load the module into the
    // system image, and then create new modules for each of its dependencies
    // to enqueue onto session_modules_ for future processing. A
    // fit::result<bool> is returned to the caller where the boolean indicates
    // if the file was found, so that the caller can handle the "not-found"
    // error case.
    auto load_and_enqueue_deps = [&](auto& module) -> cpp::expected<void, bool> {
      auto file = retrieve_file(diag, module.name().str());
      if (!file.has_value()) [[unlikely]] {
        // Check if the error is a not-found error or a system error.
        if (auto error = file.error()) {
          // If a general system error occurred, emit the error for the module.
          diag.system_error("cannot open ", module.name().str(), ": ", *error);
          return cpp::unexpected(false);
        }
        // A "not-found" error occurred, and the caller is responsible for
        // emitting the error message for the module.
        return cpp::unexpected(true);
      }

      if (auto dep_names =
              module.load(diag, *cpp::move(file), max_tls_modid() + result.tls_modules.size())) {
        if (module.tls_module()) {
          if (!result.tls_modules.push_back(diag, "TLS module vector", *module.tls_module())) {
            return cpp::unexpected(false);
          }
        }
        // Create and enqueue a module for each dependency, skipping
        // dependencies that have already been loaded or enqueued. The (parent)
        // module that was just loaded will also store a reference to its
        // dependencies' RuntimeModules in its direct_deps list.
        auto enqueue_dep = [this, &diag, &parent_list = module.runtime_module().direct_deps()](
                               const Soname& name) {
          if (RuntimeModule* dep = enqueue_module(diag, name)) {
            return parent_list.push_back(diag, "direct dependency container", dep);
          }
          return false;
        };
        if (cpp::ranges::all_of(*dep_names, enqueue_dep)) {
          return cpp::ok();
        }
      }

      return cpp::unexpected(false);
    };

    // Proceed to load and enqueue the root module's dependencies and their
    // dependencies in a breadth-first order.
    for (auto it = _session_modules.begin(); it != _session_modules.end(); ++it) {
      if (auto result = load_and_enqueue_deps(*it); !result.has_value()) {
        // If fit::error{true} is returned, this is a not-found error.
        if (result.error()) {
          if (it == _session_modules.begin()) {
            diag.system_error(it->name().str(), " not found");
          } else {
            // TODO(https://fxbug.dev/336633049): harmonize this error message
            // with musl, which appends a "(needed by <depending module>)" to the
            // message.
            diag.missing_dependency(it->name().str());
          }
        }
        return false;
      }
    }

    return true;
  }

  // Create module data structures for `soname` and enqueue the modules onto
  // this LinkingSession's bookkeeping lists. If a module with `soname` has
  // already been loaded or enqueued in this session, then a reference to that
  // module is returned instead.
  LIBC_INLINE RuntimeModule* enqueue_module(Diagnostics& diag, Soname soname) {
    if (auto it = cpp::ranges::find_if(_session_modules, soname.equal_to());
        it != _session_modules.end()) {
      return &it->runtime_module();
    }
    auto& known_modules = loaded_modules();
    if (auto it = cpp::ranges::find_if(known_modules, soname.equal_to());
        it != known_modules.end()) {
      // Return a reference to the module if it was already loaded at startup
      // or by a LinkingSession from a previous dlopen() call.
      return &*it;
    }

    AllocChecker module_ac;
    auto module = RuntimeModule::create(module_ac, soname);
    if (!module_ac) [[unlikely]] {
      diag.out_of_memory("permanent module data structure", sizeof(RuntimeModule));
      return nullptr;
    }
    AllocChecker session_module_ac;
    auto session_module = SessionModule::create(session_module_ac, *module);
    if (!session_module_ac) [[unlikely]] {
      diag.out_of_memory("temporary module data structure", sizeof(SessionModule));
      return nullptr;
    }

    result_modules().push_back(cpp::move(module));
    _session_modules.push_back(cpp::move(session_module));

    // Return the RuntimeModule pointer that was just created and enqueued.
    return &result_modules().back();
  }

  // Perform relocations on all pending modules to be loaded. Return a boolean
  // if relocations succeeded on all modules.
  LIBC_INLINE bool relocate(Diagnostics& diag, auto&& session_modules) {
    if (session_modules.empty()) {
      return false;
    }

    // Construct a view of modules that will be used for symbol resolution.
    // This is an ordered list of global modules that have already been loaded,
    // followed by the non-global modules being loaded by this session.
    auto loaded_global = cpp::views::filter(loaded_modules(), &RuntimeModule::is_global);
    auto session_local = cpp::views::filter(session_modules, &RuntimeModule::is_local);
    static_assert(
        cpp::same_as<RuntimeModule&, cpp::ranges::range_reference_t<decltype(loaded_global)>>);
    static_assert(
        cpp::same_as<RuntimeModule&, cpp::ranges::range_reference_t<decltype(session_local)>>);
    auto relocate_and_relro =
        // The concat_view created here will be used as const since the lambda
        // is not mutable--anyway RuntimeModule::Relocate et al take the module
        // list object as const& rather than assuming it's a view.  filter_view
        // doesn't have const overloads so it can't be used as const and thus
        // can't be directly in a const concat_view.  However, ref_view has
        // const overloads that don't need the referenced view to have them.
        [resolution_modules =
             ConcatView{
                 cpp::ranges::ref_view(loaded_global),
                 cpp::ranges::ref_view(session_local),
             },
         &diag, this](SessionModule& session_module) -> bool {
      // TODO(https://fxbug.dev/339662473): this doesn't use the root module's
      // name in the scoped diagnostics. Add test for missing transitive symbol
      // and make sure the correct name is used in the error message.
      ld::ScopedModuleDiagnostics root_module_diag{diag, session_module.name().str()};
      return session_module.relocate(diag, resolution_modules, max_static_tls_modid()) &&
             session_module.protect_relro(diag);
    };
    return cpp::all_of(cpp::begin(_session_modules), cpp::end(_session_modules),
                       relocate_and_relro);
  }

  // The list of "temporary" SessionModules needed to perform loading,
  // decoding, relocations, etc during this LinkingSession.  There is a 1:1
  // mapping between elements in session_modules_ and result_.loaded_modules:
  // each element in this list is responsible for filling out the runtime and
  // ABI data for the corresponding RuntimeModule located at the same index in
  // result_.loaded_modules.  IOW, session_modules_[idx].runtime_module() is a
  // reference to the runtime module at result_.loaded_modules[idx].  Unlike
  // the result_ list, this list will live only as long as the LinkingSession.
  SessionModuleList _session_modules;
};

// SessionModule is the temporary data structure created to load a file and
// perform relocations for a new module. A SessionModule is managed by
// session_modules_ and will get destroyed with the LinkingSession instance.
template <class Loader>
class LinkingSession<Loader>::SessionModule
    : public ld::LoadModule<ld::DecodedModuleInMemory<>>,
      public DoublyLinkedListable<cpp::unique_ptr<SessionModule>> {
 public:
  using Relro = typename Loader::Relro;
  using Phdr = Elf::Phdr;
  using Dyn = Elf::Dyn;
  using LoadInfo = elfldltl::LoadInfo<Elf, elfldltl::StaticVector<ld::MAX_SEGMENTS>::Container>;

  // The SessionModule::Create(...) takes a reference to the Module for the
  // file, setting information on it during the loading, decoding, and
  // relocation process.
  [[nodiscard]] LIBC_INLINE static cpp::unique_ptr<SessionModule> create(AllocChecker& ac,
                                                             RuntimeModule& runtime_module) {
    cpp::unique_ptr<SessionModule> session_module{new (ac) SessionModule(runtime_module)};
    if (session_module) [[likely]] {
      // Have the underlying DecodedModule (see <lib/ld/decoded-module.h>) point to
      // the ABIModule embedded in the Module, so that its information will
      // be filled out during decoding operations.
      session_module->decoded().set_module(runtime_module.module());
      session_module->set_name(runtime_module.name());
    }
    return session_module;
  }

  // Load `file` into the system image, decode phdrs and save the metadata in
  // the the ABI module. A vector of Soname objects of the module's DT_NEEDEDs
  // are returned to the caller.
  template <class File>
  LIBC_INLINE cpp::optional<Vector<Soname>> load(Diagnostics& diag, File&& file, size_type max_tls_modid) {
    // Read the file header and program headers into stack buffers and map in
    // the image.  This fills in load_info() as well as the module vaddr bounds
    // and phdrs fields.
    Loader loader;
    ld::DecodedModuleInMemory<>::FixedPhdrAllocator phdr_allocator;
    auto headers = decoded().load_from_file(diag, loader, cpp::forward<File>(file), phdr_allocator);
    if (!headers) [[unlikely]] {
      return {};
    }

    Vector<size_type> needed_offsets;
    if (!decoded().decode_from_memory(  //
            diag, loader.memory(), loader.page_size(), *headers, max_tls_modid,
            elfldltl::DynamicRelocationInfoObserver(decoded().reloc_info()),
            elfldltl::DynamicInitObserver(decoded().module().init),
            elfldltl::DynamicFiniObserver(decoded().module().fini),
            decoded().make_needed_observer(needed_offsets))) [[unlikely]] {
      return {};
    }

    if (decoded().tls_module_id() > 0) {
      _tls_module = decoded().tls_module();
    }

    // After successfully loading the file, finalize the module's mapping by
    // calling `Commit` on the loader. Save the returned relro capability that
    // will be used to apply relro protections later.
    relro = decoded().commit_loader(cpp::move(loader));

    // Return the parsed Sonames from the DT_NEEDED offsets.
    return decoded().template reify_needed<Vector>(diag, needed_offsets);
  }

  // Perform relative and symbolic relocations, resolving symbols from the
  // ordered list of modules as needed.
  LIBC_INLINE bool relocate(Diagnostics& diag, cpp::ranges::forward_range auto&& ordered_modules,
                size_type max_static_tls_modid) {
    TlsDescResolver tls_desc_resolver =
        TlsDescResolver(max_static_tls_modid, _runtime_module.tls_desc_indirect_list());
    ld::ModuleMemory memory = ld::ModuleMemory{module()};
    auto resolver = elfldltl::make_symbol_resolver(
        _runtime_module, cpp::forward<decltype(ordered_modules)>(ordered_modules), diag,
        tls_desc_resolver, ld::RESOLVER_POLICY);
    return elfldltl::relocate_relative(diag, memory, reloc_info(), load_bias()) &&
           elfldltl::relocate_symbolic(memory, diag, reloc_info(), symbol_info(), load_bias(),
                                      resolver);
  }

  // Apply relro protections. `relro_` cannot be used after this call.
  LIBC_INLINE bool protect_relro(Diagnostics& diag) { return cpp::move(relro).commit(diag); }

  LIBC_INLINE RuntimeModule& runtime_module() { return _runtime_module; }
  LIBC_INLINE const cpp::optional<TlsModule>& tls_module() const { return _tls_module; }

 private:
  // A SessionModule can only be created with SessionModule::Create...).
  LIBC_INLINE explicit SessionModule(RuntimeModule& runtime_module) : _runtime_module(runtime_module) {}

  // This is a reference to the "permanent" module data structure that this
  // SessionModule is responsible for: runtime information is set on the
  // `runtime_module_` during the course of the loading process. Whereas this
  // SessionModule instance will get destroyed at the end of `dlopen`,
  // its `runtime_module_` will live as long as the file is loaded, in the
  // RuntimeDynamicLinker's `modules_` list.
  RuntimeModule& _runtime_module;

  // The TLS header info for the module.
  cpp::optional<TlsModule> _tls_module;

  // The relro capability that is provided when the module is decoded and is
  // used to apply relro protections after the module is relocated.
  Relro relro;
};

}  // namespace dl
} // namespace LIBC_NAMESPACE_DECL

#endif // LLVM_LIBC_SRC_DLFCN_DL_LINKING_SESSION_H
