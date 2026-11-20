//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_LIBC_SRC___SUPPORT_TRIVIAL_ALLOCATOR_BASIC_OWNING_ALLOCATOR_H
#define LLVM_LIBC_SRC___SUPPORT_TRIVIAL_ALLOCATOR_BASIC_OWNING_ALLOCATOR_H

#include "src/__support/macros/attributes.h"
#include "src/__support/macros/config.h"
#include "src/__support/CPP/algorithm.h"
#include "src/__support/libc_assert.h"
#include "src/__support/CPP/memory.h"
#include "src/__support/CPP/new.h"
#include "src/__support/CPP/type_traits.h"
#include "src/__support/CPP/utility.h"

#include "src/__support/trivial_allocator/basic-leaky-allocator.h"

namespace LIBC_NAMESPACE_DECL {
namespace trivial_allocator {

// Forward declaration for below.
template <typename AllocateFunction>
class OwningAllocateFunction;

// This takes an AllocateFunction and returns another allocator that works much
// like the object from trivial_allocator::BasicLeakyAllocator(allocator)
// would.  The difference is that the underlying allocations are all owned by
// the allocator object so all the space used for the "leaky" allocations is
// actually reclaimed when the allocator object dies.
template <typename T>
LIBC_INLINE constexpr auto basic_owning_allocator(T&& allocator) {
  using OwningT = OwningAllocateFunction<cpp::decay_t<T>>;
  return BasicLeakyAllocator(OwningT(cpp::forward<T>(allocator)));
}

// This is an adapter that wraps any AllocateFunction into one that owns all
// the allocations it returns.
template <typename RawAllocateFunction>
class OwningAllocateFunction {
 public:
  // Our "smart pointer" type is just a dumb pointer since we own everything.
  class Allocation {
   public:
    LIBC_INLINE constexpr explicit operator bool() const { return ptr; }

    LIBC_INLINE constexpr void* get() const { return ptr; }

    LIBC_INLINE constexpr void* release() { return cpp::exchange(ptr, nullptr); }

    LIBC_INLINE constexpr void reset() { ptr = nullptr; }

   private:
    friend OwningAllocateFunction;

    void* ptr = nullptr;
  };

  LIBC_INLINE constexpr OwningAllocateFunction() = default;
  constexpr OwningAllocateFunction(const OwningAllocateFunction&) = delete;
  LIBC_INLINE constexpr OwningAllocateFunction(OwningAllocateFunction&&) noexcept = default;

  template <typename... Args>
  LIBC_INLINE constexpr explicit OwningAllocateFunction(Args&&... args)
      : allocate(cpp::forward<Args>(args)...) {}

  LIBC_INLINE constexpr OwningAllocateFunction& operator=(OwningAllocateFunction&&) noexcept = default;

  LIBC_INLINE constexpr auto operator()(size_t size, size_t alignment) {
    // Bump the size up and use the tail of the underlying allocation to hold
    // the owning object.
    size_t full_size = ((size + ALIGN - 1) & -ALIGN) + sizeof(Owned);
    Allocation result;
    auto allocated = allocate(full_size, cpp::max(ALIGN, alignment));
    if (allocated) {
      void* ptr =
          static_cast<cpp::byte*>(allocated.get()) + ((full_size & -ALIGN) - sizeof(Owned));
      size_t tail_size = sizeof(Owned);
      void* aligned = cpp::align(ALIGN, sizeof(Owned), ptr, tail_size);
      LIBC_ASSERT(aligned);

      // Chain the new allocation on.
      owned = new (aligned) Owned{cpp::move(allocated), owned};

      result.ptr = owned->allocation.get();
    }
    return result;
  }

  LIBC_INLINE ~OwningAllocateFunction() {
    while (owned) {
      // The owning object is stored in its own allocation, so move it out.
      // When this object dies at the end of the iteration, the allocation will
      // be freed and the current owner_ pointer will become invalid.
      RawAllocation dead_allocation = cpp::move(owned->allocation);

      // This destructor is surely a no-op, but it's proper semantics to
      // destroy the moved-from object.
      owned->allocation.~RawAllocation();

      // Fetch the next allocation to free.  The owned_ pointer is still valid
      // until dead_allocation really dies at the end of the block.
      owned = owned->next;
    }
  }

 private:
  using RawAllocation = cpp::invoke_result_t<RawAllocateFunction, size_t&, size_t>;

  struct Owned {
    RawAllocation allocation;
    Owned* next = nullptr;
  };

  static LIBC_INLINE_VAR constexpr size_t ALIGN = alignof(Owned);

  RawAllocateFunction allocate;
  Owned* owned = nullptr;
};

}  // namespace trivial_allocator
} // namespace LIBC_NAMESPACE_DECL

#endif // LLVM_LIBC_SRC___SUPPORT_TRIVIAL_ALLOCATOR_BASIC_OWNING_ALLOCATOR_H
