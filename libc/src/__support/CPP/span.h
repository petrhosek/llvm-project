//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
///
/// \file
/// Implementation of cpp::span (supporting both dynamic_extent and fixed
/// Extent).
///
//===----------------------------------------------------------------------===//
#ifndef LLVM_LIBC_SRC___SUPPORT_CPP_SPAN_H
#define LLVM_LIBC_SRC___SUPPORT_CPP_SPAN_H

#include <stddef.h> // For ptrdiff_t

#include "hdr/types/size_t.h"
#include "src/__support/CPP/array.h"
#include "src/__support/CPP/cstddef.h"
#include "src/__support/CPP/iterator.h"
#include "src/__support/CPP/limits.h"
#include "src/__support/CPP/type_traits.h"
#include "src/__support/CPP/utility/declval.h"
#include "src/__support/macros/attributes.h"
#include "src/__support/macros/config.h"
#include "src/__support/macros/optimization.h"

namespace LIBC_NAMESPACE_DECL {
namespace cpp {

LIBC_INLINE_VAR constexpr size_t dynamic_extent =
    cpp::numeric_limits<size_t>::max();

template <typename T, size_t Extent = dynamic_extent> class span;

namespace span_detail {

template <typename T> struct is_span : false_type {};
template <typename T, size_t E> struct is_span<span<T, E>> : true_type {};

template <typename T> struct is_cpp_array : false_type {};
template <typename T, size_t N> struct is_cpp_array<array<T, N>> : true_type {};

template <typename R, typename = void> struct has_data_and_size : false_type {};
template <typename R>
struct has_data_and_size<R, void_t<decltype(cpp::declval<R>().data()),
                                   decltype(cpp::declval<R>().size())>>
    : true_type {};

template <typename T, size_t Extent> struct SpanStorage {
  T *span_data = nullptr;
  LIBC_INLINE constexpr SpanStorage() = default;
  LIBC_INLINE constexpr SpanStorage(T *ptr, size_t) : span_data(ptr) {}
  LIBC_INLINE constexpr size_t size() const { return Extent; }
};

template <typename T> struct SpanStorage<T, dynamic_extent> {
  T *span_data = nullptr;
  size_t span_size = 0;
  LIBC_INLINE constexpr SpanStorage() = default;
  LIBC_INLINE constexpr SpanStorage(T *ptr, size_t sz)
      : span_data(ptr), span_size(sz) {}
  LIBC_INLINE constexpr size_t size() const { return span_size; }
};

template <size_t Extent, size_t Offset, size_t Count>
struct subspan_extent
    : integral_constant<size_t,
                        Count != dynamic_extent
                            ? Count
                            : (Extent != dynamic_extent ? Extent - Offset
                                                        : dynamic_extent)> {};

template <typename T> class SpanIterator {
public:
  using iterator_category = random_access_iterator_tag;
  using iterator_concept = contiguous_iterator_tag;
  using value_type = remove_cv_t<T>;
  using difference_type = ptrdiff_t;
  using pointer = T *;
  using reference = T &;

private:
  pointer ptr = nullptr;

public:
  LIBC_INLINE constexpr SpanIterator() noexcept = default;
  LIBC_INLINE constexpr explicit SpanIterator(pointer p) noexcept : ptr(p) {}

  template <typename U,
            enable_if_t<!is_same_v<U, T> && is_convertible_v<U (*)[], T (*)[]>,
                        int> = 0>
  LIBC_INLINE constexpr SpanIterator(const SpanIterator<U> &other) noexcept
      : ptr(other.base()) {}

  LIBC_INLINE constexpr pointer base() const noexcept { return ptr; }
  LIBC_INLINE constexpr operator pointer() const noexcept { return ptr; }

  LIBC_INLINE constexpr reference operator*() const noexcept { return *ptr; }
  LIBC_INLINE constexpr pointer operator->() const noexcept { return ptr; }

  template <typename Int, enable_if_t<is_integral_v<Int>, int> = 0>
  LIBC_INLINE constexpr reference operator[](Int n) const noexcept {
    return ptr[static_cast<difference_type>(n)];
  }

  LIBC_INLINE constexpr SpanIterator &operator++() noexcept {
    ++ptr;
    return *this;
  }
  LIBC_INLINE constexpr SpanIterator operator++(int) noexcept {
    SpanIterator tmp(*this);
    ++ptr;
    return tmp;
  }
  LIBC_INLINE constexpr SpanIterator &operator--() noexcept {
    --ptr;
    return *this;
  }
  LIBC_INLINE constexpr SpanIterator operator--(int) noexcept {
    SpanIterator tmp(*this);
    --ptr;
    return tmp;
  }

  template <typename Int, enable_if_t<is_integral_v<Int>, int> = 0>
  LIBC_INLINE constexpr SpanIterator &operator+=(Int n) noexcept {
    ptr += static_cast<difference_type>(n);
    return *this;
  }
  template <typename Int, enable_if_t<is_integral_v<Int>, int> = 0>
  LIBC_INLINE constexpr SpanIterator &operator-=(Int n) noexcept {
    ptr -= static_cast<difference_type>(n);
    return *this;
  }
  template <typename Int, enable_if_t<is_integral_v<Int>, int> = 0>
  LIBC_INLINE constexpr SpanIterator operator+(Int n) const noexcept {
    return SpanIterator(ptr + static_cast<difference_type>(n));
  }
  template <typename Int, enable_if_t<is_integral_v<Int>, int> = 0>
  LIBC_INLINE friend constexpr SpanIterator
  operator+(Int n, SpanIterator it) noexcept {
    return SpanIterator(it.ptr + static_cast<difference_type>(n));
  }
  template <typename Int, enable_if_t<is_integral_v<Int>, int> = 0>
  LIBC_INLINE constexpr SpanIterator operator-(Int n) const noexcept {
    return SpanIterator(ptr - static_cast<difference_type>(n));
  }
  LIBC_INLINE friend constexpr difference_type
  operator-(SpanIterator a, SpanIterator b) noexcept {
    return a.ptr - b.ptr;
  }

  LIBC_INLINE friend constexpr bool operator==(SpanIterator a,
                                               SpanIterator b) noexcept {
    return a.ptr == b.ptr;
  }
  LIBC_INLINE friend constexpr bool operator!=(SpanIterator a,
                                               SpanIterator b) noexcept {
    return a.ptr != b.ptr;
  }
  LIBC_INLINE friend constexpr bool operator<(SpanIterator a,
                                              SpanIterator b) noexcept {
    return a.ptr < b.ptr;
  }
  LIBC_INLINE friend constexpr bool operator<=(SpanIterator a,
                                               SpanIterator b) noexcept {
    return a.ptr <= b.ptr;
  }
  LIBC_INLINE friend constexpr bool operator>(SpanIterator a,
                                              SpanIterator b) noexcept {
    return a.ptr > b.ptr;
  }
  LIBC_INLINE friend constexpr bool operator>=(SpanIterator a,
                                               SpanIterator b) noexcept {
    return a.ptr >= b.ptr;
  }
};

} // namespace span_detail

template <typename T, size_t Extent> class span {
  template <typename U>
  LIBC_INLINE_VAR static constexpr bool is_compatible_v =
      cpp::is_convertible_v<U (*)[], T (*)[]>;

  LIBC_INLINE static constexpr void assert_precondition(bool cond) {
#ifndef NDEBUG
    if (LIBC_UNLIKELY(!cond))
      __builtin_trap();
#else
    (void)cond;
#endif
  }

  template <typename End>
  LIBC_INLINE static constexpr size_t distance_to_end(T *first, End end) {
    if constexpr (cpp::is_null_pointer_v<End>) {
      assert_precondition(first == nullptr);
      return 0;
    } else {
      const T *end_ptr = end;
      assert_precondition(first <= end_ptr);
      return static_cast<size_t>(end_ptr - first);
    }
  }

public:
  using element_type = T;
  using value_type = remove_cv_t<T>;
  using size_type = size_t;
  using difference_type = ptrdiff_t;
  using pointer = T *;
  using const_pointer = const T *;
  using reference = T &;
  using const_reference = const T &;
  using iterator = span_detail::SpanIterator<T>;
  using const_iterator = span_detail::SpanIterator<const T>;
  using reverse_iterator = cpp::reverse_iterator<iterator>;
  using const_reverse_iterator = cpp::reverse_iterator<const_iterator>;

  LIBC_INLINE_VAR static constexpr size_type extent = Extent;
  LIBC_INLINE_VAR static constexpr size_type dynamic_extent =
      cpp::dynamic_extent;

  template <size_t E = Extent,
            cpp::enable_if_t<E == 0 || E == cpp::dynamic_extent, bool> = true>
  LIBC_INLINE constexpr span() noexcept : storage(nullptr, 0) {}

  LIBC_INLINE constexpr span(const span &) noexcept = default;
  LIBC_INLINE constexpr span &operator=(const span &) noexcept = default;

  template <size_t E = Extent,
            cpp::enable_if_t<E == cpp::dynamic_extent, bool> = true>
  LIBC_INLINE constexpr span(pointer first, size_type count)
      : storage(first, count) {}

  template <size_t E = Extent,
            cpp::enable_if_t<E != cpp::dynamic_extent, bool> = true>
  LIBC_INLINE constexpr explicit span(pointer first, size_type count)
      : storage(first, count) {
    assert_precondition(count == Extent);
  }

  template <typename End, size_t E = Extent,
            cpp::enable_if_t<E == cpp::dynamic_extent &&
                                 (cpp::is_same_v<End, pointer> ||
                                  cpp::is_same_v<End, const_pointer> ||
                                  cpp::is_same_v<End, value_type *> ||
                                  cpp::is_null_pointer_v<End>),
                             bool> = true>
  LIBC_INLINE constexpr span(pointer first, End end)
      : storage(first, distance_to_end(first, end)) {}

  template <typename End, size_t E = Extent,
            cpp::enable_if_t<E != cpp::dynamic_extent &&
                                 (cpp::is_same_v<End, pointer> ||
                                  cpp::is_same_v<End, const_pointer> ||
                                  cpp::is_same_v<End, value_type *> ||
                                  cpp::is_null_pointer_v<End>),
                             bool> = true>
  LIBC_INLINE constexpr explicit span(pointer first, End end)
      : storage(first, distance_to_end(first, end)) {
    assert_precondition(distance_to_end(first, end) == Extent);
  }

  template <typename U, size_t N,
            cpp::enable_if_t<(Extent == cpp::dynamic_extent || Extent == N) &&
                                 is_compatible_v<U>,
                             bool> = true>
  LIBC_INLINE constexpr span(U (&arr)[N]) noexcept : storage(arr, N) {}

  template <typename U, size_t N,
            cpp::enable_if_t<(Extent == cpp::dynamic_extent || Extent == N) &&
                                 is_compatible_v<U>,
                             bool> = true>
  LIBC_INLINE constexpr span(array<U, N> &arr) noexcept
      : storage(arr.data(), N) {}

  template <typename U, size_t N,
            cpp::enable_if_t<(Extent == cpp::dynamic_extent || Extent == N) &&
                                 is_compatible_v<const U>,
                             bool> = true>
  LIBC_INLINE constexpr span(const array<U, N> &arr) noexcept
      : storage(arr.data(), N) {}

  template <typename U, size_t OtherExtent,
            cpp::enable_if_t<(Extent == cpp::dynamic_extent ||
                              Extent == OtherExtent) &&
                                 is_compatible_v<U>,
                             bool> = true>
  LIBC_INLINE constexpr span(const span<U, OtherExtent> &s) noexcept
      : storage(s.data(), s.size()) {}

  template <typename U, size_t OtherExtent,
            cpp::enable_if_t<Extent != cpp::dynamic_extent &&
                                 OtherExtent == cpp::dynamic_extent &&
                                 is_compatible_v<U>,
                             bool> = true>
  LIBC_INLINE constexpr explicit span(const span<U, OtherExtent> &s) noexcept
      : storage(s.data(), s.size()) {
    assert_precondition(s.size() == Extent);
  }

  template <typename R, size_t E = Extent,
            cpp::enable_if_t<
                E == cpp::dynamic_extent &&
                    !span_detail::is_span<remove_cvref_t<R>>::value &&
                    !span_detail::is_cpp_array<remove_cvref_t<R>>::value &&
                    !cpp::is_array_v<remove_cvref_t<R>> &&
                    span_detail::has_data_and_size<R>::value &&
                    is_compatible_v<
                        remove_pointer_t<decltype(cpp::declval<R>().data())>>,
                bool> = true>
  LIBC_INLINE constexpr span(R &&r)
      : storage(r.data(), static_cast<size_type>(r.size())) {}

  template <typename R, size_t E = Extent,
            cpp::enable_if_t<
                E != cpp::dynamic_extent &&
                    !span_detail::is_span<remove_cvref_t<R>>::value &&
                    !span_detail::is_cpp_array<remove_cvref_t<R>>::value &&
                    !cpp::is_array_v<remove_cvref_t<R>> &&
                    span_detail::has_data_and_size<R>::value &&
                    is_compatible_v<
                        remove_pointer_t<decltype(cpp::declval<R>().data())>>,
                bool> = true>
  LIBC_INLINE constexpr explicit span(R &&r)
      : storage(r.data(), static_cast<size_type>(r.size())) {
    assert_precondition(static_cast<size_type>(r.size()) == Extent);
  }

  LIBC_INLINE ~span() = default;

  LIBC_INLINE constexpr reference operator[](size_type index) const {
    assert_precondition(index < size());
    return data()[index];
  }

  LIBC_INLINE constexpr iterator begin() const noexcept {
    return iterator(data());
  }
  LIBC_INLINE constexpr iterator end() const noexcept {
    return iterator(data() + size());
  }
  LIBC_INLINE constexpr const_iterator cbegin() const noexcept {
    return const_iterator(data());
  }
  LIBC_INLINE constexpr const_iterator cend() const noexcept {
    return const_iterator(data() + size());
  }

  LIBC_INLINE constexpr reverse_iterator rbegin() const noexcept {
    return reverse_iterator(end());
  }
  LIBC_INLINE constexpr reverse_iterator rend() const noexcept {
    return reverse_iterator(begin());
  }
  LIBC_INLINE constexpr const_reverse_iterator crbegin() const noexcept {
    return const_reverse_iterator(cend());
  }
  LIBC_INLINE constexpr const_reverse_iterator crend() const noexcept {
    return const_reverse_iterator(cbegin());
  }

  LIBC_INLINE constexpr reference front() const {
    assert_precondition(!empty());
    return data()[0];
  }

  LIBC_INLINE constexpr reference back() const {
    assert_precondition(!empty());
    return data()[size() - 1];
  }

  LIBC_INLINE constexpr pointer data() const noexcept {
    return storage.span_data;
  }
  LIBC_INLINE constexpr size_type size() const noexcept {
    return storage.size();
  }
  LIBC_INLINE constexpr size_type size_bytes() const noexcept {
    return sizeof(T) * size();
  }
  LIBC_INLINE constexpr bool empty() const noexcept { return size() == 0; }

  LIBC_INLINE constexpr span<element_type, cpp::dynamic_extent>
  subspan(size_type offset, size_type count = cpp::dynamic_extent) const {
    assert_precondition(offset <= size() && (count == cpp::dynamic_extent ||
                                             count <= size() - offset));
    return span<element_type, cpp::dynamic_extent>(
        data() + offset, count_to_size(offset, count));
  }

  template <size_type Offset, size_type Count = cpp::dynamic_extent>
  LIBC_INLINE constexpr span<
      element_type, span_detail::subspan_extent<Extent, Offset, Count>::value>
  subspan() const {
    static_assert(Extent == cpp::dynamic_extent || Offset <= Extent,
                  "subspan Offset out of bounds");
    static_assert(Extent == cpp::dynamic_extent ||
                      Count == cpp::dynamic_extent || Offset + Count <= Extent,
                  "subspan Count out of bounds");
    assert_precondition(Offset <= size() && (Count == cpp::dynamic_extent ||
                                             Count <= size() - Offset));
    return span<element_type,
                span_detail::subspan_extent<Extent, Offset, Count>::value>(
        data() + Offset, count_to_size(Offset, Count));
  }

  LIBC_INLINE constexpr span<element_type, cpp::dynamic_extent>
  first(size_type count) const {
    assert_precondition(count <= size());
    return span<element_type, cpp::dynamic_extent>(data(), count);
  }

  template <size_type Count>
  LIBC_INLINE constexpr span<element_type, Count> first() const {
    static_assert(Extent == cpp::dynamic_extent || Count <= Extent,
                  "first Count out of bounds");
    assert_precondition(Count <= size());
    return span<element_type, Count>(data(), Count);
  }

  LIBC_INLINE constexpr span<element_type, cpp::dynamic_extent>
  last(size_type count) const {
    assert_precondition(count <= size());
    return span<element_type, cpp::dynamic_extent>(data() + (size() - count),
                                                   count);
  }

  template <size_type Count>
  LIBC_INLINE constexpr span<element_type, Count> last() const {
    static_assert(Extent == cpp::dynamic_extent || Count <= Extent,
                  "last Count out of bounds");
    assert_precondition(Count <= size());
    return span<element_type, Count>(data() + (size() - Count), Count);
  }

private:
  LIBC_INLINE constexpr size_type count_to_size(size_type offset,
                                                size_type count) const {
    if (count == cpp::dynamic_extent)
      return size() - offset;
    return count;
  }

  LIBC_NO_UNIQUE_ADDRESS span_detail::SpanStorage<T, Extent> storage;
};

template <typename T, size_t N> span(T (&)[N]) -> span<T, N>;

template <typename T, size_t N> span(array<T, N> &) -> span<T, N>;

template <typename T, size_t N> span(const array<T, N> &) -> span<const T, N>;

template <typename T> span(T *, size_t) -> span<T>;

template <typename T, typename End> span(T *, End) -> span<T>;

template <typename R>
span(R &&) -> span<remove_pointer_t<decltype(cpp::declval<R>().data())>>;

template <typename T, size_t Extent>
LIBC_INLINE span<const byte,
                 Extent == dynamic_extent ? dynamic_extent : sizeof(T) * Extent>
as_bytes(span<T, Extent> s) noexcept {
  return span<const byte,
              Extent == dynamic_extent ? dynamic_extent : sizeof(T) * Extent>(
      reinterpret_cast<const byte *>(s.data()), s.size_bytes());
}

template <typename T, size_t Extent,
          cpp::enable_if_t<!cpp::is_const_v<T>, bool> = true>
LIBC_INLINE
    span<byte, Extent == dynamic_extent ? dynamic_extent : sizeof(T) * Extent>
    as_writable_bytes(span<T, Extent> s) noexcept {
  return span<byte,
              Extent == dynamic_extent ? dynamic_extent : sizeof(T) * Extent>(
      reinterpret_cast<byte *>(s.data()), s.size_bytes());
}

} // namespace cpp
} // namespace LIBC_NAMESPACE_DECL

#endif // LLVM_LIBC_SRC___SUPPORT_CPP_SPAN_H
