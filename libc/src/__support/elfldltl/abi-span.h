//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_LIBC_SRC___SUPPORT_ELFLDLTL_ABI_SPAN_H
#define LLVM_LIBC_SRC___SUPPORT_ELFLDLTL_ABI_SPAN_H

#include "src/__support/macros/attributes.h"
#include "src/__support/macros/config.h"
#include "src/__support/CPP/concepts.h"
#include "src/__support/CPP/span.h"
#include "src/__support/CPP/utility.h"
#include "src/__support/CPP/string_view.h"
#include "src/__support/libc_assert.h"

#include "src/__support/elfldltl/internal/abi-span.h"
#include "src/__support/elfldltl/layout.h"

namespace LIBC_NAMESPACE_DECL {
namespace elfldltl {
namespace internal {

template <typename>
LIBC_INLINE_VAR constexpr bool IS_ABI_SPAN = false;
template <typename T, size_t N, ElfApi Elf, AbiPtrTraitsApi<T, Elf> Traits>
LIBC_INLINE_VAR constexpr bool IS_ABI_SPAN<AbiSpan<T, N, Elf, Traits>> = true;

template <class Ptr, typename U, size_t Extent, ElfApi Elf, AbiPtrTraitsApi<U, Elf> Traits>
LIBC_INLINE constexpr Ptr convert_abi_ptr(const AbiSpan<U, Extent, Elf, Traits>& other) {
  if constexpr (Ptr::LOCAL) {
    return Ptr{other.data()};
  } else {
    return Ptr{other.ptr()};
  }
}

}  // namespace internal

// elfldltl::AbiSpan<T> is like a C++20 std::span<T> but with the same
// properties as elfldltl::AbiPtr<T> (see <lib/elfldltl/abi-ptr.h>): it can be
// used to store pointers and lengths that use a different byte order, address
// size, or address space, than the current process.
//
// It always supports the std::span constructors and operations that don't use
// take T* pointers or dereference into the span (size, subspan, etc.), but
// not the iterator methods (begin, end, etc.).
//
// When instantiated for the native byte order, address size, and address
// space, it supports all the other std::span<T> methods (though not all the
// fancy constructors), can be copy-constructed from std::span<T>, and also has
// an explicit `get()` method to return it.  The iterator methods (begin, end,
// etc.) return the std::span<T> iterator types directly.

template <typename T, size_t N = cpp::dynamic_extent, ElfApi Elf = elfldltl::Elf<>,
          AbiPtrTraitsApi<T, Elf> Traits = LocalAbiTraits>
class AbiSpan : public internal::AbiSpanImpl<T, N, Elf, Traits> {
 public:
  using typename internal::AbiSpanImpl<T, N, Elf, Traits>::Ptr;
  using typename internal::AbiSpanImpl<T, N, Elf, Traits>::size_type;

  LIBC_INLINE constexpr AbiSpan() = default;

  LIBC_INLINE constexpr AbiSpan(const AbiSpan&) = default;

  LIBC_INLINE explicit constexpr AbiSpan(Ptr ptr, size_type size) noexcept
      : internal::AbiSpanImpl<T, N, Elf, Traits>(ptr) {
    LIBC_ASSERT(size == N);
  }

  template <typename U>
    requires cpp::constructible_from<cpp::span<T, N>, U*, size_t>
  LIBC_INLINE explicit constexpr AbiSpan(AbiPtr<U, Elf, Traits> ptr, size_type size) noexcept
      : AbiSpan{Ptr{ptr}, size} {}

  // Allow whatever conversions to related AbiSpan types std::span would allow.
  template <typename U, size_t Extent>
    requires cpp::constructible_from<cpp::span<T, N>, cpp::span<U, Extent>> &&
             cpp::convertible_to<AbiPtr<U, Elf, Traits>, Ptr>
  LIBC_INLINE constexpr explicit(!cpp::convertible_to<cpp::span<U, Extent>, cpp::span<T, N>>)
      AbiSpan(AbiSpan<U, Extent, Elf, Traits> other)
      : internal::AbiSpanImpl<T, N, Elf, Traits>{internal::convert_abi_ptr<Ptr>(other)} {
    LIBC_ASSERT(other.size() == N);
  }

  // If pointers are local, allow whatever kinds of construction span would.
  template <typename Other>
    requires(!internal::IS_ABI_SPAN<cpp::remove_cvref_t<Other>> &&
             !cpp::same_as<cpp::remove_cvref_t<Other>, cpp::span<T, N>> && Ptr::LOCAL &&
             cpp::constructible_from<cpp::span<T, N>, Other>)
  LIBC_INLINE constexpr explicit(!cpp::convertible_to<Other, cpp::span<T, N>>) AbiSpan(Other&& other)
      : AbiSpan{cpp::span<T, N>{cpp::forward<Other>(other)}} {}

  // Allow copy-construction from the corresponding span type if it admits
  // construction from a pointer.
  LIBC_INLINE explicit(false) constexpr AbiSpan(cpp::span<T, N> other)
    requires Ptr::LOCAL
      : internal::AbiSpanImpl<T, N, Elf, Traits>(Ptr{other.data()}) {}

  // If pointers are local, convert implicitly to the plain std::span.
  LIBC_INLINE constexpr explicit(false) operator cpp::span<T, N>() const
    requires Ptr::LOCAL
  {
    return cpp::span<T, N>{this->data(), size()};
  }

  LIBC_INLINE constexpr AbiSpan& operator=(const AbiSpan&) = default;

  template <typename U, size_t Extent>
    requires cpp::constructible_from<cpp::span<T, N>, cpp::span<U, Extent>>
  LIBC_INLINE constexpr AbiSpan& operator=(const AbiSpan<U, Extent, Elf, Traits>& other) {
    *this = AbiSpan{other.ptr(), other.size()};
    return *this;
  }

  template <typename U, size_t Extent>
    requires cpp::constructible_from<cpp::span<T, N>, cpp::span<U, Extent>> && Ptr::LOCAL
  LIBC_INLINE constexpr AbiSpan& operator=(cpp::span<U, Extent> other) {
    *this = AbiSpan{other};
    return *this;
  }

  LIBC_INLINE constexpr size_type size() const { return static_cast<size_type>(N); }
};

// Deduction guide, equivalent to the std::span deduction guide.
template <typename... Args>
AbiSpan(Args&&... args)
    -> AbiSpan<typename decltype(cpp::span{cpp::forward<Args>(args)...})::element_type,
               decltype(cpp::span{cpp::forward<Args>(args)...})::extent>;

template <typename T, ElfApi Elf, class Traits>
class AbiSpan<T, cpp::dynamic_extent, Elf, Traits>
    : public internal::AbiSpanImpl<T, cpp::dynamic_extent, Elf, Traits> {
 public:
  using typename internal::AbiSpanImpl<T, cpp::dynamic_extent, Elf, Traits>::Ptr;
  using typename internal::AbiSpanImpl<T, cpp::dynamic_extent, Elf, Traits>::Addr;
  using typename internal::AbiSpanImpl<T, cpp::dynamic_extent, Elf, Traits>::size_type;

  LIBC_INLINE constexpr AbiSpan() = default;

  LIBC_INLINE constexpr AbiSpan(const AbiSpan&) = default;

  LIBC_INLINE constexpr AbiSpan(Ptr ptr, size_type size) noexcept
      : internal::AbiSpanImpl<T, cpp::dynamic_extent, Elf, Traits>{ptr}, _size(size) {}

  template <typename U>
    requires cpp::constructible_from<cpp::span<T>, U*, size_t>
  LIBC_INLINE constexpr AbiSpan(AbiPtr<U, Elf, Traits> ptr, size_type size) noexcept
      : AbiSpan{Ptr{ptr}, size} {}

  // Allow whatever conversions to related AbiSpan types std::span would allow.
  template <typename U, size_t Extent>
    requires cpp::constructible_from<cpp::span<T>, cpp::span<U, Extent>> &&
                 cpp::convertible_to<AbiPtr<U, Elf, Traits>, Ptr>
  LIBC_INLINE constexpr explicit(!cpp::convertible_to<cpp::span<U, Extent>, cpp::span<T>>)
      AbiSpan(AbiSpan<U, Extent, Elf, Traits> other)
      : internal::AbiSpanImpl<T, cpp::dynamic_extent, Elf, Traits>{
            internal::convert_abi_ptr<Ptr>(other)},
        _size{other.size()} {}

  // If pointers are local, allow whatever kinds of construction span would.
  template <typename Other>
    requires(!internal::IS_ABI_SPAN<cpp::remove_cvref_t<Other>> &&
             !cpp::same_as<cpp::remove_cvref_t<Other>, cpp::span<T>> && Ptr::LOCAL &&
             cpp::constructible_from<cpp::span<T>, Other>)
  LIBC_INLINE constexpr explicit(!cpp::convertible_to<Other, cpp::span<T>>) AbiSpan(Other&& other)
      : AbiSpan{cpp::span<T>{cpp::forward<Other>(other)}} {}

  // See comment above.
  LIBC_INLINE explicit(false) constexpr AbiSpan(cpp::span<T> other)
    requires Ptr::LOCAL
      : internal::AbiSpanImpl<T, cpp::dynamic_extent, Elf, Traits>{Ptr{other.data()}},
        _size{static_cast<size_type>(other.size())} {}

  // If pointers are local, convert implicitly to the plain std::span.
  LIBC_INLINE constexpr explicit(false) operator cpp::span<T>() const
    requires Ptr::LOCAL
  {
    return cpp::span<T>{this->data(), size()};
  }

  LIBC_INLINE constexpr AbiSpan& operator=(const AbiSpan&) = default;

  template <typename U, size_t Extent>
    requires cpp::constructible_from<cpp::span<T>, cpp::span<U, Extent>>
  LIBC_INLINE constexpr AbiSpan& operator=(const AbiSpan<U, Extent, Elf, Traits>& other) {
    *this = AbiSpan{other.ptr(), other.size()};
    return *this;
  }

  template <typename U, size_t Extent>
    requires cpp::constructible_from<cpp::span<T>, cpp::span<U, Extent>> && Ptr::LOCAL
  LIBC_INLINE constexpr AbiSpan& operator=(cpp::span<U, Extent> other) {
    *this = AbiSpan{other};
    return *this;
  }

  LIBC_INLINE constexpr size_type size() const { return _size; }

 private:
  Addr _size = 0;
};

// elfldltl::AbiStringView stands in for std::string_view, but is actually
// based on elfldltl::AbiSpan<const char>.
//
// It only replicates the most basic methods of std::string_view.  When
// dereferencing is supported by the Traits type, it just provides a `get()`
// method and implicit conversion to and from std::string_view so it can be
// copied into a std::string_view to call the various methods.
template <ElfApi Elf = elfldltl::Elf<>, class Traits = LocalAbiTraits>
class AbiStringView {
 public:
  using Span = AbiSpan<const char, cpp::dynamic_extent, Elf, Traits>;
  using Ptr = Span::Ptr;
  using size_type = Span::size_type;

  LIBC_INLINE constexpr AbiStringView() = default;

  LIBC_INLINE constexpr AbiStringView(const AbiStringView&) = default;

  LIBC_INLINE constexpr explicit AbiStringView(Span contents) : _contents(contents) {}

  LIBC_INLINE constexpr AbiStringView(Ptr ptr, size_type length) : _contents{ptr, length} {}

  LIBC_INLINE explicit(false) constexpr AbiStringView(cpp::string_view str)
    requires Ptr::LOCAL
      : _contents{cpp::span{str}} {}

  LIBC_INLINE constexpr AbiStringView& operator=(const AbiStringView&) = default;

  LIBC_INLINE constexpr AbiStringView& operator=(cpp::string_view other)
    requires Ptr::LOCAL
  {
    *this = AbiStringView{other};
    return *this;
  }

  LIBC_INLINE constexpr bool empty() const { return _contents.empty(); }

  LIBC_INLINE constexpr size_t size() const { return _contents.size(); }
  LIBC_INLINE constexpr size_t length() const { return _contents.size(); }

  LIBC_INLINE constexpr Ptr ptr() const { return _contents.ptr(); }

  LIBC_INLINE constexpr Span as_span() const { return _contents; }

  LIBC_INLINE explicit(false) constexpr operator cpp::string_view() const
    requires Ptr::LOCAL
  {
    return get();
  }

  LIBC_INLINE constexpr cpp::string_view get() const
    requires Ptr::LOCAL
  {
    return {data(), size()};
  }

  LIBC_INLINE constexpr const char* data() const
    requires Ptr::LOCAL
  {
    return _contents.data();
  }

 private:
  Span _contents;
};

}  // namespace elfldltl
} // namespace LIBC_NAMESPACE_DECL

#endif // LLVM_LIBC_SRC___SUPPORT_ELFLDLTL_ABI_SPAN_H
