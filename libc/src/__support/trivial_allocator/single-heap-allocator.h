//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_LIBC_SRC___SUPPORT_TRIVIAL_ALLOCATOR_SINGLE_HEAP_ALLOCATOR_H
#define LLVM_LIBC_SRC___SUPPORT_TRIVIAL_ALLOCATOR_SINGLE_HEAP_ALLOCATOR_H

#include "src/__support/macros/attributes.h"
#include "src/__support/macros/config.h"
#include "src/__support/CPP/cstddef.h"
#include "src/__support/CPP/span.h"

namespace LIBC_NAMESPACE_DECL {
namespace trivial_allocator {

// This returns an AllocateFunction-compatible callable object (lambda) that
// simply hands out a single span as its available buffer space.  (See comments
// in <lib/trivial-allocator/basic-leaky-allocator.h> for more API details.)
// The "smart pointer" objects it returns never actually hold any ownership.

class SingleHeapAllocator {
 public:
  using Bytes = cpp::span<cpp::byte>;

  // This is the non-owning "smart pointer" type returned below.
  // It's sufficient for BasicLeakyAllocator's API requirements.
  class Allocation {
   public:
    LIBC_INLINE constexpr Allocation() = default;

    constexpr Allocation(const Allocation&) = delete;

    LIBC_INLINE constexpr Allocation(Allocation&& other) noexcept : _ptr(other.release()) {}

    LIBC_INLINE constexpr Allocation& operator=(Allocation&& other) noexcept {
      void* other_ptr = other._ptr;
      other._ptr = _ptr;
      _ptr = other_ptr;
      return *this;
    }

    LIBC_INLINE constexpr explicit operator bool() const { return _ptr; }

    LIBC_INLINE constexpr void* get() { return _ptr; }

    [[nodiscard]] LIBC_INLINE constexpr void* release() {
      void* ptr = _ptr;
      _ptr = nullptr;
      return ptr;
    }

   private:
    friend SingleHeapAllocator;

    void* _ptr = nullptr;
  };

  LIBC_INLINE constexpr SingleHeapAllocator() = default;

  constexpr SingleHeapAllocator(const SingleHeapAllocator&) = delete;

  LIBC_INLINE constexpr SingleHeapAllocator(SingleHeapAllocator&& other) noexcept : _heap(other._heap) {
    other._heap = {};
  }

  LIBC_INLINE explicit constexpr SingleHeapAllocator(cpp::span<cpp::byte> heap) : _heap(heap) {}

  LIBC_INLINE constexpr SingleHeapAllocator& operator=(SingleHeapAllocator&& other) noexcept {
    auto other_heap = other._heap;
    other._heap = _heap;
    _heap = other_heap;
    return *this;
  }

  LIBC_INLINE Allocation operator()(size_t& size, size_t alignment) {
    Allocation result;
    if (size <= _heap.size()) {
      // We always ignore the alignment requested and just give back the whole
      // heap the first time it's enough, leaving nothing for the second time.
      // Update the caller's value to reflect exactly how much we have.
      size = _heap.size_bytes();
      result._ptr = _heap.data();
      _heap = {};
    }
    return result;
  }

 private:
  cpp::span<cpp::byte> _heap;
};

}  // namespace trivial_allocator
} // namespace LIBC_NAMESPACE_DECL

#endif // LLVM_LIBC_SRC___SUPPORT_TRIVIAL_ALLOCATOR_SINGLE_HEAP_ALLOCATOR_H
