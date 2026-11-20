//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_LIBC_SRC___SUPPORT_TRIVIAL_ALLOCATOR_BASIC_LEAKY_ALLOCATOR_H
#define LLVM_LIBC_SRC___SUPPORT_TRIVIAL_ALLOCATOR_BASIC_LEAKY_ALLOCATOR_H

#include "src/__support/macros/attributes.h"
#include "src/__support/macros/config.h"

#include "src/__support/libc_assert.h"
#include "src/__support/CPP/concepts.h"
#include "src/__support/CPP/cstddef.h"
#include "src/__support/CPP/memory.h"
#include "src/__support/CPP/span.h"
#include "src/__support/CPP/type_traits.h"
#include "src/__support/CPP/utility.h"
#include "src/__support/CPP/limits.h"

namespace LIBC_NAMESPACE_DECL {
namespace trivial_allocator {

// This is the most basic trivial allocator class on which others are built.
// It exemplifies the basic API they all share.  This is a move-only object
// (move-constructible and/or move-assignable if AllocateFunction is so) that
// contains an AllocateFunction object (see below).
//
// It has a basic allocate method that takes a size in bytes and an optional
// alignment, and returns void*.  It has a deallocate method that takes void*
// and a pointer passed to deallocate must not be used any further.  But there
// is no real expectation of reusing or releasing any memory during the life of
// the allocator object.  Instead, a separate allocator object can be used for
// each set of purposes whose lifetime management is circumscribed together.
// That is, all allocations are expected to live for at least the lifetime of
// the allocator object.
//
// See <lib/trivial-allocator/typed-allocator.h> for the wrapper class
// trivial_allocator::TypedAllocator to turn this into something fit for
// std::allocator_traits and <lib/trivial-allocator/new.h> for variants of the
// C++ new operator using a BasicLeakyAllocator or one of its derivatives.
//
// AllocateFunction is some type callable as `(size_t& size, size_t alignment)`
// to use uses some underlying allocator.  It should fail if size bytes cannot
// be allocated, but the alignment is only best-available and it may return a
// less-aligned pointer if it can't do any better.  It is expected to update
// size to increase the size of the allocation for its convenience and to
// amortize the cost of calling the AllocateFunction repeatedly.
//
// The return value from AllocateFunction is some object that has roughly the
// basic API of std::unique_ptr<std::byte>: moveable, default-constructible,
// contextually convertible to bool, and with get() and release() methods that
// return std::byte* or void*.
//
// Note that though it uses this smart-pointer type for the AllocateFunction
// interface, BasicLeakyAllocator always just leaks the underlying allocations
// used in live blocks it hands out.  That is, it calls release() on the
// returned object except in error recovery cases.  Some derivative classes can
// keep track of allocations and destroy them all when the allocator is
// destroyed.

template <typename AllocateFunction>
class BasicLeakyAllocator {
 public:
  using AllocationType =
      decltype(cpp::declval<AllocateFunction>()(cpp::declval<size_t&>(), size_t{}));

  LIBC_INLINE constexpr BasicLeakyAllocator() = default;

  BasicLeakyAllocator(const BasicLeakyAllocator&) = delete;

  LIBC_INLINE constexpr BasicLeakyAllocator(BasicLeakyAllocator&& other) noexcept
    requires(cpp::move_constructible<AllocateFunction>)
      : _allocate(cpp::move(other._allocate)) {
    cpp::swap(frontier, other.frontier);
    cpp::swap(space, other.space);
    cpp::swap(last_new, other.last_new);
  }

  template <typename... Args>
  LIBC_INLINE explicit constexpr BasicLeakyAllocator(Args&&... args) : _allocate(cpp::forward<Args>(args)...) {}

  LIBC_INLINE constexpr BasicLeakyAllocator& operator=(BasicLeakyAllocator&& other) noexcept
    requires(cpp::move_constructible<AllocateFunction>)
  {
    _allocate = cpp::move(other._allocate);
    cpp::swap(frontier, other.frontier);
    cpp::swap(space, other.space);
    cpp::swap(last_new, other.last_new);
    return *this;
  }

  // If this returns true, an immediate allocate() call for the same or smaller
  // size and alignment cannot fail.
  [[nodiscard]] LIBC_INLINE constexpr bool reserve(  //
      size_t size, size_t alignment = __STDCPP_DEFAULT_NEW_ALIGNMENT__) {
    void* aligned_frontier = frontier;
    size_t aligned_space = space;
    if (cpp::align(alignment, size, aligned_frontier, aligned_space)) {
      return true;
    }

    // The pending chunk can't do it.  Get a fresh one.
    size_t chunk_size = size;
    auto new_chunk = _allocate(chunk_size, alignment);
    if (!new_chunk) {
      return false;
    }
    void* new_frontier = new_chunk.get();
    void* ptr = cpp::align(alignment, size, new_frontier, chunk_size);
    if (!ptr) {
      // Ok, it failed to meet the alignment requirement.  Instead, get an
      // overly large chunk to ensure it by wasting space.
      LIBC_ASSERT(cpp::numeric_limits<size_t>::max() - size >= alignment);
      chunk_size = size + alignment - 1;
      new_chunk = _allocate(chunk_size, alignment);
      if (!new_chunk) {
        return false;
      }
      new_frontier = new_chunk.get();
      ptr = cpp::align(alignment, size, new_frontier, chunk_size);
      LIBC_ASSERT(ptr);
    }

    frontier = new_frontier;
    space = chunk_size;
    static_cast<void>(new_chunk.release());

    return true;
  }

  [[nodiscard, gnu::malloc, gnu::alloc_size(2), gnu::alloc_align(3)]] LIBC_INLINE constexpr void* allocate(
      size_t size, size_t alignment = __STDCPP_DEFAULT_NEW_ALIGNMENT__) {
    void* ptr = cpp::align(alignment, size, frontier, space);
    if (!ptr) {
      if (!reserve(size, alignment)) {
        return nullptr;
      }
      ptr = cpp::align(alignment, size, frontier, space);
      LIBC_ASSERT(ptr);
    }

    frontier = static_cast<void*>(static_cast<cpp::byte*>(ptr) + size);
    space -= size;

    last_new = ptr;
    return ptr;
  }

  LIBC_INLINE constexpr void deallocate(void* ptr) {
    if (!ptr) [[unlikely]] {
      return;
    }

    // We keep one pointer of bookkeeping so we can recover the last allocation
    // made if it's freed before any other allocations.  Otherwise just leak.
    if (ptr == last_new) {
      space += static_cast<cpp::byte*>(frontier) - static_cast<cpp::byte*>(ptr);
      frontier = ptr;
      last_new = nullptr;
    }
  }

  LIBC_INLINE AllocateFunction& allocate_function() { return _allocate; }
  LIBC_INLINE const AllocateFunction& allocate_function() const { return _allocate; }

  LIBC_INLINE constexpr cpp::span<const cpp::byte> unallocated() const {
    return {reinterpret_cast<const cpp::byte*>(frontier), space};
  }

 private:
  LIBC_NO_UNIQUE_ADDRESS AllocateFunction _allocate;
  void* frontier = nullptr;
  size_t space = 0;
  void* last_new = nullptr;
};

// Deduction guides.

template <typename T>
explicit BasicLeakyAllocator(T&& allocate) -> BasicLeakyAllocator<  //
    cpp::conditional_t<cpp::is_lvalue_reference_v<T> &&
                           !cpp::is_const_v<cpp::remove_reference_t<T>>,
                       T, cpp::decay_t<T>>>;

}  // namespace trivial_allocator
} // namespace LIBC_NAMESPACE_DECL

#endif // LLVM_LIBC_SRC___SUPPORT_TRIVIAL_ALLOCATOR_BASIC_LEAKY_ALLOCATOR_H
