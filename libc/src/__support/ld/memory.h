//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_LIBC_SRC___SUPPORT_LD_MEMORY_H
#define LLVM_LIBC_SRC___SUPPORT_LD_MEMORY_H

#include "src/__support/CPP/span.h"
#include "src/__support/libc_assert.h"
#include "src/__support/macros/attributes.h"
#include "src/__support/macros/config.h"
#include "src/__support/elfldltl/memory.h"

#include "src/__support/ld/module.h"

namespace LIBC_NAMESPACE_DECL {
namespace ld {

// This provides a Memory API object that represents the Module already loaded.
class ModuleMemory : public elfldltl::DirectMemory {
 public:
  ModuleMemory() = delete;

  LIBC_INLINE ModuleMemory(const ModuleMemory&) = default;

  template <class Module>
  LIBC_INLINE explicit ModuleMemory(const Module& module)
      : elfldltl::DirectMemory{image(module), module.vaddr_start - module.link_map.addr} {}

  LIBC_INLINE ModuleMemory& operator=(const ModuleMemory&) = default;

 private:
  template <class Module>
  LIBC_INLINE static cpp::span<cpp::byte> image(const Module& module) {
    uintptr_t start = module.vaddr_start;
    LIBC_ASSERT(module.vaddr_end >= module.vaddr_start);
    size_t size = module.vaddr_end - module.vaddr_start;
    return {reinterpret_cast<cpp::byte*>(start), size};
  }
};

}  // namespace ld
} // namespace LIBC_NAMESPACE_DECL

#endif // LLVM_LIBC_SRC___SUPPORT_LD_MEMORY_H
