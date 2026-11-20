//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "src/__support/macros/config.h"
#include "src/dlfcn/dl/runtime-module.h"

#include "src/__support/ld/decoded-module.h"
#include "src/__support/ld/dl-phdr-info.h"

#include "src/__support/CPP/algorithm.h"
#include "src/__support/CPP/ranges.h"

namespace LIBC_NAMESPACE_DECL {
namespace dl {

bool RuntimeModule::reify_module_tree(Diagnostics& diag) {
  if (!_module_tree.is_empty()) {
    return true;
  }

  auto enqueue = [this, &diag](RuntimeModule* module) -> bool {
    return _module_tree.push_back(diag, "module dependencies list", module);
  };

  // This module is the root and always the first entry in the module tree.
  if (!enqueue(this)) {
    return false;
  }

  auto on_queue = [this](const RuntimeModule& module) -> bool {
    return cpp::ranges::any_of(module_tree(), module.name().equal_to());
  };

  // Skip if the module has already been enqueued, preventing circular deps.
  auto enqueue_unique = [enqueue, on_queue](RuntimeModule* module) {
    return on_queue(*module) || enqueue(module);
  };

  // Build the BFS-ordered queue: this uses an indexed-for-loop to iterate
  // over the list since it can't be invalidated as modules are enqueued.
  for (size_t i = 0; i < _module_tree.size(); ++i) {
    // Enqueue the first-level dependencies of the current module.
    if (!cpp::ranges::all_of(_module_tree[i]->direct_deps(), enqueue_unique)) {
      return false;
    }
  }

  return true;
}

// TODO(https://fxbug.dev/382527519): support synchronization with initializers.
void RuntimeModule::initialize_module_tree() {
  // If this module is already initialized, then all its dependencies are
  // initialized, so return early.
  if (initialized) {
    return;
  }

  // Initializers are run in reverse-order of the dependency tree, so that init
  // funcs for dependencies are run before the init funcs of dependent modules.
  // The init functions for this module will be run last.
  cpp::ranges::for_each(cpp::ranges::reverse_view(module_tree()), &RuntimeModule::initialize);
}

void RuntimeModule::initialize() {
  // If this module's init functions have already run, don't run them again.
  if (initialized) {
    return;
  }
  initialized = true;

  auto init_module = module().init.callable_init(load_bias());
  init_module();
}

}  // namespace dl
} // namespace LIBC_NAMESPACE_DECL
