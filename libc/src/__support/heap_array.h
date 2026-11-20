//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
///
/// \file
/// Fixed-size heap-allocated array with runtime size tracking.
///
//===----------------------------------------------------------------------===//

#ifndef LLVM_LIBC_SRC___SUPPORT_HEAP_ARRAY_H
#define LLVM_LIBC_SRC___SUPPORT_HEAP_ARRAY_H

#include "hdr/types/size_t.h"
#include "src/__support/CPP/cstddef.h"
#include "src/__support/CPP/iterator.h"
#include "src/__support/CPP/limits.h"
#include "src/__support/CPP/new.h"
#include "src/__support/CPP/utility/swap.h"
#include "src/__support/alloc-checker.h"
#include "src/__support/libc_assert.h"
#include "src/__support/macros/attributes.h"
#include "src/__support/macros/config.h"

#include <stddef.h>

namespace LIBC_NAMESPACE_DECL {

template <typename T> class HeapArray {
  T *buf = nullptr;
  size_t elem_count = 0;

public:
  using value_type = T;
  using size_type = size_t;
  using difference_type = ptrdiff_t;
  using iterator = T *;
  using const_iterator = const T *;
  using reverse_iterator = cpp::reverse_iterator<iterator>;
  using const_reverse_iterator = cpp::reverse_iterator<const_iterator>;

  LIBC_INLINE constexpr HeapArray() noexcept = default;
  LIBC_INLINE constexpr HeapArray(cpp::nullptr_t) noexcept {}
  LIBC_INLINE constexpr HeapArray(T *array, size_t count) noexcept
      : buf(array), elem_count(count) {}

  HeapArray(const HeapArray &) = delete;
  HeapArray &operator=(const HeapArray &) = delete;

  LIBC_INLINE constexpr HeapArray(HeapArray &&other) noexcept
      : buf(other.buf), elem_count(other.elem_count) {
    other.buf = nullptr;
    other.elem_count = 0;
  }

  LIBC_INLINE HeapArray &operator=(HeapArray &&other) noexcept {
    if (this != &other) {
      reset(other.buf, other.elem_count);
      other.buf = nullptr;
      other.elem_count = 0;
    }
    return *this;
  }

  LIBC_INLINE ~HeapArray() { reset(); }

  LIBC_INLINE void reset(T *array = nullptr, size_t count = 0) {
    T *old = buf;
    buf = array;
    elem_count = array != nullptr ? count : 0;
    delete[] old;
  }

  LIBC_INLINE T *release() noexcept {
    T *res = buf;
    buf = nullptr;
    elem_count = 0;
    return res;
  }

  LIBC_INLINE void swap(HeapArray &other) noexcept {
    cpp::swap(buf, other.buf);
    cpp::swap(elem_count, other.elem_count);
  }

  LIBC_INLINE constexpr T *data() const noexcept { return buf; }
  LIBC_INLINE constexpr size_t size() const noexcept { return elem_count; }
  LIBC_INLINE constexpr bool empty() const noexcept { return elem_count == 0; }
  // Alias for empty() matching migrated Fuchsia container conventions.
  LIBC_INLINE constexpr bool is_empty() const noexcept {
    return elem_count == 0;
  }

  LIBC_INLINE explicit constexpr operator bool() const noexcept {
    return buf != nullptr;
  }

  LIBC_INLINE constexpr T &operator[](size_t i) const {
    LIBC_ASSERT(i < elem_count);
    return buf[i];
  }

  LIBC_INLINE constexpr iterator begin() const noexcept { return buf; }
  LIBC_INLINE constexpr const_iterator cbegin() const noexcept { return buf; }
  LIBC_INLINE constexpr iterator end() const noexcept {
    return buf + elem_count;
  }
  LIBC_INLINE constexpr const_iterator cend() const noexcept {
    return buf + elem_count;
  }
  LIBC_INLINE constexpr reverse_iterator rbegin() const noexcept {
    return reverse_iterator(end());
  }
  LIBC_INLINE constexpr reverse_iterator rend() const noexcept {
    return reverse_iterator(begin());
  }
};

template <typename T>
[[nodiscard]] LIBC_INLINE HeapArray<T> make_heap_array(AllocChecker *ac,
                                                       size_t count) {
  if (count == 0) {
    ac->arm(0, true);
    return HeapArray<T>();
  }
  if (count > cpp::numeric_limits<size_t>::max() / sizeof(T)) {
    ac->arm(1, false);
    return HeapArray<T>();
  }
  T *arr = new (*ac) T[count]();
  if (!ac->check())
    return HeapArray<T>();
  return HeapArray<T>(arr, count);
}

template <typename T>
[[nodiscard]] LIBC_INLINE HeapArray<T> make_heap_array(AllocChecker &ac,
                                                       size_t count) {
  return make_heap_array<T>(&ac, count);
}

} // namespace LIBC_NAMESPACE_DECL

#endif // LLVM_LIBC_SRC___SUPPORT_HEAP_ARRAY_H
