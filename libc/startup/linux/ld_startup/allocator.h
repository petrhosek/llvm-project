//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_LIBC_STARTUP_LINUX_LD_STARTUP_ALLOCATOR_H
#define LLVM_LIBC_STARTUP_LINUX_LD_STARTUP_ALLOCATOR_H

#include "src/__support/macros/attributes.h"
#include "src/__support/macros/config.h"
#include "src/__support/trivial_allocator/basic-leaky-allocator.h"
#include "src/__support/trivial_allocator/basic-owning-allocator.h"
#include "src/__support/trivial_allocator/new.h"
#include "src/__support/trivial_allocator/page-allocator.h"
#include "src/__support/trivial_allocator/sealed-page-allocator.h"

#include "src/__support/CPP/utility.h"
#include "src/__support/CPP/string_view.h"

#include "startup/linux/ld_startup/startup-diagnostics.h"
#include "src/__support/alloc-checker.h"

namespace LIBC_NAMESPACE_DECL {
namespace ld {

// The scratch allocator gets fresh pages from the system and then unmaps them
// all at the end of the allocator object's lifetime.
template <class Memory>
LIBC_INLINE auto make_scratch_allocator(Memory&& memory) {
  return trivial_allocator::basic_owning_allocator(
      trivial_allocator::PageAllocator(cpp::forward<Memory>(memory)));
}

// The initial-exec allocator gets fresh pages from the system.  When they've
// been written, they'll be made read-only.  They're never freed.  Both the
// current whole-page chunk and the previous one allocated are kept writable.
// This always permits doing two consecutive allocations of data structures and
// then updating the first data structure to point to the second.
template <class Memory>
LIBC_INLINE auto make_initial_exec_allocator(Memory&& memory) {
  using InitialExecAllocatorBase =
      trivial_allocator::BasicLeakyAllocator<trivial_allocator::SealedPageAllocator<Memory, 1>>;

  class InitialExecAllocator : public InitialExecAllocatorBase {
   public:
    using InitialExecAllocatorBase::InitialExecAllocatorBase;

    // On destruction, seal the outstanding pages.
    LIBC_INLINE ~InitialExecAllocator() { cpp::move(this->allocate_function()).seal(); }
  };

  return InitialExecAllocator{cpp::forward<Memory>(memory)};
}

LIBC_INLINE void check_alloc(Diagnostics& diag, AllocChecker& ac, cpp::string_view what) {
  if (ac) [[likely]] {
    return;
  }
  diag.system_error("out of memory allocating ", what);
  __builtin_trap();
}

}  // namespace ld
} // namespace LIBC_NAMESPACE_DECL

#endif // LLVM_LIBC_STARTUP_LINUX_LD_STARTUP_ALLOCATOR_H
