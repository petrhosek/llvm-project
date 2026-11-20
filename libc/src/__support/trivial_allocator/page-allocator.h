//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_LIBC_SRC___SUPPORT_TRIVIAL_ALLOCATOR_PAGE_ALLOCATOR_H
#define LLVM_LIBC_SRC___SUPPORT_TRIVIAL_ALLOCATOR_PAGE_ALLOCATOR_H

#include "src/__support/macros/attributes.h"
#include "src/__support/macros/config.h"

#include "src/__support/CPP/concepts.h"
#include "src/__support/CPP/cstddef.h"
#include "src/__support/CPP/limits.h"
#include "src/__support/CPP/type_traits.h"
#include "src/__support/CPP/utility.h"

namespace LIBC_NAMESPACE_DECL {
namespace trivial_allocator {

// A memory resource that can be allocated and leaked.
template <typename T>
concept MemoryApi =
    cpp::movable<typename T::Capability> &&
    cpp::is_default_constructible_v<typename T::Capability> &&
    requires(const T const_memory, T memory, typename T::Capability cap, void* alloc, size_t size) {
      // The page_size() returned must be a power of two.
      { const_memory.page_size() } -> cpp::convertible_to<size_t>;

      // Allocate `size` bytes, where size is a multiple of `const_memory.page_size()`, and return
      // a pointer to the allocation and a capability gating access to such allocation, where
      // supported.
      { memory.allocate(size) } -> cpp::convertible_to<cpp::pair<void*, typename T::Capability>>;

      // Free `size` bytes pointed by `alloc`.
      { memory.deallocate(cpp::move(cap), alloc, size) };

      // Leak `size` bytes pointed by `alloc`.
      { memory.release(cpp::move(cap), alloc, size) };
    };

// A memory representation that can become read-only.
template <typename T>
concept SealableMemory =
    MemoryApi<T> && requires(T memory, typename T::Capability cap, void* alloc, size_t size) {
      // Seal `size` bytes pointed by `alloc`, and the leak them. Sealed memory is `read-only`.
      { memory.seal(cpp::move(cap), alloc, size) };
    };

// trivial_allocator::PageAllocator is an AllocateFunction compatible with
// trivial_allocator::BasicLeakyAllocator.  It uses the Memory object to do
// whole-page allocations.
//
// Its constructor forwards arguments to the Memory constructor, so the PageAllocator object is
// copyable and/or movable if the Memory object is.
//
// Some Memory object implementations are provided by:
//    * <lib/trivial-allocator/zircon.h>
//    * <lib/trivial-allocator/posix.h>
template <MemoryApi Memory>
class PageAllocator {
 public:
  class Allocation {
   public:
    LIBC_INLINE Allocation() = default;

    Allocation(const Allocation&) = delete;

    LIBC_INLINE Allocation(Allocation&& other) noexcept
        : _allocator(cpp::exchange(other._allocator, nullptr)),
          capability(cpp::exchange(other.capability, {})),
          ptr(cpp::exchange(other.ptr, nullptr)),
          size(cpp::exchange(other.size, 0)) {}

    Allocation& operator=(const Allocation&) = delete;

    LIBC_INLINE Allocation& operator=(Allocation&& other) noexcept {
      reset();
      _allocator = cpp::exchange(other._allocator, nullptr);
      capability = cpp::exchange(other.capability, {});
      ptr = cpp::exchange(other.ptr, nullptr);
      size = cpp::exchange(other.size, 0);
      return *this;
    }

    LIBC_INLINE ~Allocation() { reset(); }

    LIBC_INLINE void* get() const { return ptr; }

    LIBC_INLINE explicit operator bool() const { return ptr; }

    LIBC_INLINE size_t size_bytes() const { return size; }

    LIBC_INLINE void reset() {
      if (ptr) {
        _allocator->memory().deallocate(cpp::exchange(capability, {}),
                                        cpp::exchange(ptr, nullptr), cpp::exchange(size, 0));
      }
    }

    LIBC_INLINE void* release() {
      _allocator->memory().release(cpp::exchange(capability, {}), ptr, cpp::exchange(size, 0));
      return cpp::exchange(ptr, nullptr);
    }

    // Seal the memory and then leak it.
    LIBC_INLINE void seal() &&
      requires SealableMemory<Memory>
    {
      _allocator->memory().seal(cpp::exchange(capability, {}), cpp::exchange(ptr, nullptr),
                                cpp::exchange(size, 0));
    }

    LIBC_INLINE PageAllocator& allocator() const { return *_allocator; }

   private:
    friend PageAllocator;

    PageAllocator* _allocator = nullptr;
    LIBC_NO_UNIQUE_ADDRESS typename Memory::Capability capability;
    void* ptr = nullptr;
    size_t size = 0;
  };
  static_assert(cpp::is_default_constructible_v<Allocation>);
  static_assert(cpp::is_nothrow_move_constructible_v<Allocation>);
  static_assert(cpp::is_nothrow_move_assignable_v<Allocation>);
  static_assert(!cpp::is_copy_constructible_v<Allocation>);
  static_assert(!cpp::is_copy_assignable_v<Allocation>);

  LIBC_INLINE constexpr PageAllocator() = default;
  LIBC_INLINE constexpr PageAllocator(const PageAllocator&) = default;
  LIBC_INLINE constexpr PageAllocator(PageAllocator&&) noexcept = default;

  LIBC_INLINE constexpr PageAllocator& operator=(PageAllocator&&) noexcept = default;

  template <typename... Args>
  LIBC_INLINE constexpr explicit PageAllocator(Args&&... args) : _memory(cpp::forward<Args>(args)...) {}

  LIBC_INLINE Allocation operator()(size_t& size, size_t alignment) {
    Allocation result;
    if (size <= cpp::numeric_limits<size_t>::max() - _memory.page_size() + 1) [[likely]] {
      size = (size + _memory.page_size() - 1) & -_memory.page_size();
      auto [ptr, capability] = _memory.allocate(size);
      if (ptr) {
        result._allocator = this;
        result.capability = cpp::move(capability);
        result.ptr = ptr;
        result.size = size;
      }
    }
    return result;
  }

  LIBC_INLINE Memory& memory() { return _memory; }
  LIBC_INLINE const Memory& memory() const { return _memory; }

 private:
  Memory _memory;
};

// Deduction guide.
template <MemoryApi Memory>
PageAllocator(Memory) -> PageAllocator<cpp::decay_t<Memory>>;

}  // namespace trivial_allocator
} // namespace LIBC_NAMESPACE_DECL

#endif // LLVM_LIBC_SRC___SUPPORT_TRIVIAL_ALLOCATOR_PAGE_ALLOCATOR_H
