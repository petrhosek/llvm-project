//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_LIBC_SRC___SUPPORT_ELFLDLTL_INTERNAL_ABI_SPAN_H
#define LLVM_LIBC_SRC___SUPPORT_ELFLDLTL_INTERNAL_ABI_SPAN_H

#include "src/__support/macros/attributes.h"
#include "src/__support/macros/config.h"
#include "src/__support/libc_assert.h"
#include "src/__support/CPP/span.h"
#include "src/__support/CPP/type_traits.h"
#include "src/__support/CPP/algorithm.h"

#include "src/__support/elfldltl/abi-ptr.h"
#include "src/__support/elfldltl/layout.h"

namespace LIBC_NAMESPACE_DECL {
namespace elfldltl {

// Forward declaration.
template <typename T, size_t N, ElfApi Elf, AbiPtrTraitsApi<T, Elf> Traits>
class AbiSpan;

namespace internal {

// This is the common base type for all AbiSpan instantiations.
// It's separately instantiated for each one, but then different
// subclasses are defined for different instantiations.
template <typename T, size_t N, ElfApi Elf, AbiPtrTraitsApi<T, Elf> Traits>
class AbiSpanImplBase {
 public:
  using Ptr = AbiPtr<T, Elf, Traits>;
  using Addr = Ptr::Addr;
  using size_type = Ptr::size_type;

  using element_type = T;
  using value_type = cpp::remove_cv_t<T>;
  using difference_type = cpp::make_signed_t<size_type>;

  static LIBC_INLINE_VAR constexpr size_t EXTENT = N;

  LIBC_INLINE constexpr const Ptr& ptr() const { return _ptr; }

  // These are the basic methods always available.  They rely on the size()
  // method defined by the final AbiSpan instantiation.

  LIBC_INLINE constexpr bool empty() const { return as_span().size() == 0; }

  LIBC_INLINE constexpr size_t size_bytes() const { return as_span().size() * sizeof(T); }

  template <size_t Count>
  LIBC_INLINE constexpr auto first() const {
    LIBC_ASSERT(Count <= as_span().size());
    return Span<Count>{_ptr, Count};
  }

  LIBC_INLINE constexpr auto first(size_type n) const {
    LIBC_ASSERT(n <= as_span().size());
    return Span<>{_ptr, n};
  }

  template <size_t Count>
  LIBC_INLINE constexpr auto last() const {
    LIBC_ASSERT(Count <= as_span().size());
    return Span<Count>{_ptr + (as_span().size() - Count), Count};
  }

  LIBC_INLINE constexpr auto last(size_type n) const {
    LIBC_ASSERT(n <= as_span().size());
    return Span<>{_ptr + (as_span().size() - n), n};
  }

  template <size_t Offset, size_t Count = cpp::dynamic_extent>
  LIBC_INLINE constexpr auto subspan() const {
    static_assert(Offset <= N);
    LIBC_ASSERT(Offset <= as_span().size());
    if constexpr (Count == cpp::dynamic_extent) {
      if constexpr (N == cpp::dynamic_extent) {
        return Span<>{
            _ptr + Offset,
            static_cast<size_type>(as_span().size() - Offset),
        };
      } else {
        constexpr size_t SUB_COUNT = cpp::min(Count, N - Offset);
        return Span<SUB_COUNT>{_ptr + Offset, static_cast<size_type>(SUB_COUNT)};
      }
    } else {
      LIBC_ASSERT(Count <= as_span().size() - Offset);
      return Span<Count>{_ptr + Offset, static_cast<size_type>(Count)};
    }
  }

  LIBC_INLINE constexpr auto subspan(size_type offset,
                         size_type count = static_cast<size_type>(cpp::dynamic_extent)) const {
    LIBC_ASSERT(offset <= as_span().size());
    if (count == static_cast<size_type>(cpp::dynamic_extent)) {
      count = as_span().size() - offset;
    } else {
      LIBC_ASSERT(count <= as_span().size() - offset);
    }
    return Span<>{_ptr + offset, count};
  }

 protected:
  // This is the actual end-user instantiation being created.
  template <size_t Extent = N>
  using Span = AbiSpan<T, Extent, Elf, Traits>;

  LIBC_INLINE constexpr AbiSpanImplBase() = default;

  LIBC_INLINE constexpr AbiSpanImplBase(const AbiSpanImplBase&) = default;

  LIBC_INLINE constexpr explicit AbiSpanImplBase(const Ptr& ptr) : _ptr(ptr) {}

  LIBC_INLINE constexpr AbiSpanImplBase& operator=(const AbiSpanImplBase&) = default;

  LIBC_INLINE constexpr auto& as_span() const { return *static_cast<const Span<>*>(this); }

 private:
  Ptr _ptr;
};

// If AbiPtr::get() isn't supported, no access methods are provided.
template <typename T, size_t N, ElfApi Elf, AbiPtrTraitsApi<T, Elf> Traits,
          bool Local = AbiPtrLocalTraitsApi<Traits, T, Elf>>
  requires(Local == AbiPtrLocalTraitsApi<Traits, T, Elf>)
class AbiSpanImpl : public AbiSpanImplBase<T, N, Elf, Traits> {
 public:
  using AbiSpanImplBase<T, N, Elf, Traits>::AbiSpanImplBase;
  using AbiSpanImplBase<T, N, Elf, Traits>::operator=;
};

// This specialization kicks in when AbiPtr::get() is available.
template <typename T, size_t N, ElfApi Elf, class Traits>
class AbiSpanImpl<T, N, Elf, Traits, true> : public AbiSpanImplBase<T, N, Elf, Traits> {
 public:
  using pointer = T*;
  using const_pointer = const T*;
  using reference = T&;
  using const_reference = const T&;
  using iterator = cpp::span<T, N>::iterator;
  using reverse_iterator = cpp::span<T, N>::reverse_iterator;

  using AbiSpanImplBase<T, N, Elf, Traits>::AbiSpanImplBase;
  using AbiSpanImplBase<T, N, Elf, Traits>::as_span;
  using AbiSpanImplBase<T, N, Elf, Traits>::operator=;
  using AbiSpanImplBase<T, N, Elf, Traits>::ptr;

  LIBC_INLINE constexpr T* data() const { return ptr().get(); }

  LIBC_INLINE constexpr cpp::span<T, N> get() const {
    const auto count = as_span().size();
    return cpp::span<T, N>{data(), count};
  }

  LIBC_INLINE constexpr decltype(auto) front() const { return get().front(); }

  LIBC_INLINE constexpr decltype(auto) back() const { return get().back(); }

  LIBC_INLINE constexpr decltype(auto) operator[](size_t i) const { return get()[i]; }

  LIBC_INLINE constexpr iterator begin() const { return get().begin(); }

  LIBC_INLINE constexpr iterator end() const { return get().end(); }

  LIBC_INLINE constexpr reverse_iterator rbegin() const { return get().rbegin(); }

  LIBC_INLINE constexpr reverse_iterator rend() const { return get().rend(); }
};

}  // namespace internal
}  // namespace elfldltl
} // namespace LIBC_NAMESPACE_DECL

#endif // LLVM_LIBC_SRC___SUPPORT_ELFLDLTL_INTERNAL_ABI_SPAN_H
