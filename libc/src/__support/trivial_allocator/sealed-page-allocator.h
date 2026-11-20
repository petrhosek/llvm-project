//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_LIBC_SRC___SUPPORT_TRIVIAL_ALLOCATOR_SEALED_PAGE_ALLOCATOR_H
#define LLVM_LIBC_SRC___SUPPORT_TRIVIAL_ALLOCATOR_SEALED_PAGE_ALLOCATOR_H

#include "src/__support/macros/attributes.h"
#include "src/__support/macros/config.h"
#include "src/__support/CPP/array.h"
#include "src/__support/CPP/type_traits.h"
#include "src/__support/CPP/utility.h"

#include "src/__support/trivial_allocator/page-allocator.h"

namespace LIBC_NAMESPACE_DECL {
namespace trivial_allocator {

// trivial_allocator::SealedPageAllocator is a variant of PageAllocator that
// automatically "seals" its allocations to make them read-only.
//
// The release() method on the "smart pointer" object it returns has a special
// behavior: it moves that allocation to a "staging area" in the allocator.
// The staging area has space for at least one allocation, and as many more as
// the Reserve template argument requests.  While "released" allocations are in
// the staging area, they are writable.  When old allocations are evicted from
// the staging area to make room for a new allocation's release(), they get
// "sealed" so their memory is read-only, and then they are leaked.  Just
// before destruction, the Seal() method can be called to seal (and leak) the
// last allocations still in flight.  If Seal() is not called, any unsealed
// allocations still outstanding will be deallocated on destruction.

template <SealableMemory Memory, size_t Reserve = 0>
class SealedPageAllocator : public PageAllocator<Memory> {
 public:
  using Base = PageAllocator<Memory>;

  class Allocation {
   public:
    LIBC_INLINE constexpr Allocation() = default;
    constexpr Allocation(const Allocation&) = delete;
    LIBC_INLINE constexpr Allocation(Allocation&&) noexcept = default;

    LIBC_INLINE constexpr Allocation& operator=(Allocation&&) noexcept = default;

    LIBC_INLINE constexpr SealedPageAllocator& allocator() const {
      return static_cast<SealedPageAllocator&>(allocation.allocator());
    }

    LIBC_INLINE constexpr void* get() const { return allocation.get(); }

    LIBC_INLINE constexpr explicit operator bool() const { return static_cast<bool>(allocation); }

    LIBC_INLINE constexpr size_t size_bytes() const { return allocation.size_bytes(); }

    LIBC_INLINE constexpr void reset() { allocation.reset(); }

    // When the allocation is "released", actually move it to the reserve list.
    LIBC_INLINE constexpr void* release() { return allocator().release_to_reserve(cpp::move(*this)); }

   private:
    friend SealedPageAllocator;

    typename Base::Allocation allocation;
  };

  using Base::Base;

  LIBC_INLINE constexpr SealedPageAllocator(SealedPageAllocator&&) noexcept = default;

  LIBC_INLINE constexpr SealedPageAllocator& operator=(SealedPageAllocator&&) noexcept = default;

  LIBC_INLINE constexpr Allocation operator()(size_t& size, size_t alignment) {
    Allocation result;
    result.allocation = Base::operator()(size, alignment);
    return result;
  }

  LIBC_INLINE constexpr void seal() && {
    for (Allocation& slot : unsealed) {
      if (slot) {
        cpp::exchange(slot, {}).allocation.seal();
      }
    }
  }

 private:
  using ReserveArray = cpp::array<Allocation, Reserve + 1>;
  using ReserveIndex = cpp::conditional_t<Reserve == 0, cpp::integral_constant<size_t, 0>, size_t>;

  LIBC_INLINE constexpr Allocation& next_reserve_slot() {
    Allocation& reserve_slot = unsealed[unsealed_idx];
    if constexpr (Reserve > 0) {
      ++unsealed_idx;
      unsealed_idx %= unsealed.size();
    }
    return reserve_slot;
  }

  LIBC_INLINE constexpr void* release_to_reserve(Allocation&& released) {
    // Stash the most recently released allocation in the next slot.
    Allocation& reserve_slot = next_reserve_slot();
    if (Allocation old = cpp::exchange(reserve_slot, cpp::move(released))) {
      // The slot was already occupied, meaning the reserve is now full.
      // Seal (and leak) the old allocation whose slot was just taken.
      cpp::move(old).allocation.seal();
    }
    return reserve_slot.get();
  }

  [[no_unique_address]] ReserveArray unsealed;
  [[no_unique_address]] ReserveIndex unsealed_idx{};
};

}  // namespace trivial_allocator
} // namespace LIBC_NAMESPACE_DECL

#endif // LLVM_LIBC_SRC___SUPPORT_TRIVIAL_ALLOCATOR_SEALED_PAGE_ALLOCATOR_H
