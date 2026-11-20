//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
///
/// \file
/// Allocation-checked dynamic array container for fallible heap allocations.
///
//===----------------------------------------------------------------------===//

#ifndef LLVM_LIBC_SRC___SUPPORT_ALLOC_CHECKER_VECTOR_H
#define LLVM_LIBC_SRC___SUPPORT_ALLOC_CHECKER_VECTOR_H

#include "hdr/func/free.h"
#include "hdr/types/size_t.h"
#include "src/__support/CPP/iterator.h"
#include "src/__support/CPP/limits.h"
#include "src/__support/CPP/new.h"
#include "src/__support/CPP/type_traits.h"
#include "src/__support/CPP/utility.h"
#include "src/__support/alloc-checker.h"
#include "src/__support/libc_assert.h"
#include "src/__support/macros/attributes.h"
#include "src/__support/macros/config.h"

#include <stddef.h>

namespace LIBC_NAMESPACE_DECL {

template <typename T> class AllocCheckerVector {
  LIBC_INLINE_VAR static constexpr size_t MAX_ELEMENTS =
      cpp::numeric_limits<size_t>::max() / sizeof(T);

  T *buf = nullptr;
  size_t len = 0;
  size_t cap = 0;

  LIBC_INLINE static void *alloc_raw(size_t count, AllocChecker *ac) {
    if (count == 0) {
      ac->arm(0, true);
      return nullptr;
    }
    if (count > MAX_ELEMENTS) {
      ac->arm(1, false);
      return nullptr;
    }
    const size_t bytes = count * sizeof(T);
    if constexpr (alignof(T) > __STDCPP_DEFAULT_NEW_ALIGNMENT__)
      return AllocChecker::aligned_alloc(
          bytes, static_cast<std::align_val_t>(alignof(T)), *ac);
    else
      return AllocChecker::alloc(bytes, *ac);
  }

  LIBC_INLINE static void free_raw(T *p) {
    if (p != nullptr)
      ::free(p);
  }

  LIBC_INLINE bool grow_capacity(size_t &out_cap) const {
    if (cap >= MAX_ELEMENTS)
      return false;
    out_cap = cap == 0 ? 1 : (cap > MAX_ELEMENTS / 2 ? MAX_ELEMENTS : cap * 2);
    return true;
  }

  LIBC_INLINE bool reallocate(size_t new_capacity, AllocChecker *ac) {
    if (new_capacity == 0) {
      reset();
      ac->arm(0, true);
      return true;
    }
    T *new_ptr = static_cast<T *>(alloc_raw(new_capacity, ac));
    if (!ac->check())
      return false;
    for (size_t i = 0; i < len; ++i) {
      new (&new_ptr[i]) T(cpp::move(buf[i]));
      buf[i].~T();
    }
    free_raw(buf);
    buf = new_ptr;
    cap = new_capacity;
    return true;
  }

public:
  using value_type = T;
  using size_type = size_t;
  using difference_type = ptrdiff_t;
  using reference = T &;
  using const_reference = const T &;
  using pointer = T *;
  using const_pointer = const T *;
  using iterator = T *;
  using const_iterator = const T *;
  using reverse_iterator = cpp::reverse_iterator<iterator>;
  using const_reverse_iterator = cpp::reverse_iterator<const_iterator>;

  LIBC_INLINE constexpr AllocCheckerVector() noexcept = default;

  AllocCheckerVector(const AllocCheckerVector &) = delete;
  AllocCheckerVector &operator=(const AllocCheckerVector &) = delete;

  LIBC_INLINE constexpr AllocCheckerVector(AllocCheckerVector &&other) noexcept
      : buf(other.buf), len(other.len), cap(other.cap) {
    other.buf = nullptr;
    other.len = 0;
    other.cap = 0;
  }

  LIBC_INLINE AllocCheckerVector &
  operator=(AllocCheckerVector &&other) noexcept {
    if (this != &other) {
      reset();
      buf = other.buf;
      len = other.len;
      cap = other.cap;
      other.buf = nullptr;
      other.len = 0;
      other.cap = 0;
    }
    return *this;
  }

  LIBC_INLINE ~AllocCheckerVector() { reset(); }

  LIBC_INLINE void reset() {
    clear();
    free_raw(buf);
    buf = nullptr;
    cap = 0;
  }

  LIBC_INLINE void clear() {
    while (len > 0) {
      --len;
      buf[len].~T();
    }
  }

  LIBC_INLINE void swap(AllocCheckerVector &other) noexcept {
    cpp::swap(buf, other.buf);
    cpp::swap(len, other.len);
    cpp::swap(cap, other.cap);
  }

  LIBC_INLINE void reserve(size_t new_cap, AllocChecker *ac) {
    if (new_cap <= cap) {
      ac->arm(0, true);
      return;
    }
    reallocate(new_cap, ac);
  }

  LIBC_INLINE void resize(size_t new_size, AllocChecker *ac) {
    if (new_size <= len) {
      while (len > new_size) {
        --len;
        buf[len].~T();
      }
      ac->arm(0, true);
      return;
    }
    if (new_size > cap) {
      if (!reallocate(new_size, ac))
        return;
    } else {
      ac->arm(0, true);
    }
    while (len < new_size) {
      new (&buf[len]) T();
      ++len;
    }
  }

  LIBC_INLINE void push_back(const T &val, AllocChecker *ac) {
    if (len == cap) {
      size_t next_cap = 0;
      if (!grow_capacity(next_cap)) {
        ac->arm(1, false);
        return;
      }
      if (!reallocate(next_cap, ac))
        return;
    } else {
      ac->arm(0, true);
    }
    new (&buf[len]) T(val);
    ++len;
  }

  LIBC_INLINE void push_back(T &&val, AllocChecker *ac) {
    if (len == cap) {
      size_t next_cap = 0;
      if (!grow_capacity(next_cap)) {
        ac->arm(1, false);
        return;
      }
      if (!reallocate(next_cap, ac))
        return;
    } else {
      ac->arm(0, true);
    }
    new (&buf[len]) T(cpp::move(val));
    ++len;
  }

  // Unchecked push_back (caller already reserved capacity).
  LIBC_INLINE void push_back(const T &val) {
    LIBC_ASSERT(len < cap);
    new (&buf[len]) T(val);
    ++len;
  }

  LIBC_INLINE void push_back(T &&val) {
    LIBC_ASSERT(len < cap);
    new (&buf[len]) T(cpp::move(val));
    ++len;
  }

  template <typename U>
  LIBC_INLINE void insert(size_t index, U &&val, AllocChecker *ac) {
    LIBC_ASSERT(index <= len);
    if (len == cap) {
      size_t next_cap = 0;
      if (!grow_capacity(next_cap)) {
        ac->arm(1, false);
        return;
      }
      T *new_ptr = static_cast<T *>(alloc_raw(next_cap, ac));
      if (!ac->check())
        return;
      for (size_t i = 0; i < index; ++i) {
        new (&new_ptr[i]) T(cpp::move(buf[i]));
        buf[i].~T();
      }
      new (&new_ptr[index]) T(cpp::forward<U>(val));
      for (size_t i = index; i < len; ++i) {
        new (&new_ptr[i + 1]) T(cpp::move(buf[i]));
        buf[i].~T();
      }
      free_raw(buf);
      buf = new_ptr;
      cap = next_cap;
      ++len;
      return;
    }
    ac->arm(0, true);
    if (index == len) {
      new (&buf[len]) T(cpp::forward<U>(val));
      ++len;
      return;
    }
    new (&buf[len]) T(cpp::move(buf[len - 1]));
    for (size_t i = len - 1; i > index; --i)
      buf[i] = cpp::move(buf[i - 1]);
    buf[index] = cpp::forward<U>(val);
    ++len;
  }

  LIBC_INLINE void pop_back() {
    LIBC_ASSERT(len > 0);
    --len;
    buf[len].~T();
  }

  LIBC_INLINE T erase(size_t index) {
    LIBC_ASSERT(index < len);
    T removed = cpp::move(buf[index]);
    for (size_t i = index + 1; i < len; ++i)
      buf[i - 1] = cpp::move(buf[i]);
    --len;
    buf[len].~T();
    return removed;
  }

  LIBC_INLINE constexpr T *data() noexcept { return buf; }
  LIBC_INLINE constexpr const T *data() const noexcept { return buf; }
  LIBC_INLINE constexpr size_t size() const noexcept { return len; }
  LIBC_INLINE constexpr size_t capacity() const noexcept { return cap; }
  LIBC_INLINE constexpr bool empty() const noexcept { return len == 0; }
  // Alias for empty() matching migrated Fuchsia container conventions.
  LIBC_INLINE constexpr bool is_empty() const noexcept { return len == 0; }

  LIBC_INLINE constexpr T &operator[](size_t i) {
    LIBC_ASSERT(i < len);
    return buf[i];
  }
  LIBC_INLINE constexpr const T &operator[](size_t i) const {
    LIBC_ASSERT(i < len);
    return buf[i];
  }

  LIBC_INLINE constexpr T &front() {
    LIBC_ASSERT(len > 0);
    return buf[0];
  }
  LIBC_INLINE constexpr const T &front() const {
    LIBC_ASSERT(len > 0);
    return buf[0];
  }
  LIBC_INLINE constexpr T &back() {
    LIBC_ASSERT(len > 0);
    return buf[len - 1];
  }
  LIBC_INLINE constexpr const T &back() const {
    LIBC_ASSERT(len > 0);
    return buf[len - 1];
  }

  LIBC_INLINE constexpr iterator begin() noexcept { return buf; }
  LIBC_INLINE constexpr const_iterator begin() const noexcept { return buf; }
  LIBC_INLINE constexpr const_iterator cbegin() const noexcept { return buf; }
  LIBC_INLINE constexpr iterator end() noexcept { return buf + len; }
  LIBC_INLINE constexpr const_iterator end() const noexcept {
    return buf + len;
  }
  LIBC_INLINE constexpr const_iterator cend() const noexcept {
    return buf + len;
  }
  LIBC_INLINE constexpr reverse_iterator rbegin() noexcept {
    return reverse_iterator(end());
  }
  LIBC_INLINE constexpr const_reverse_iterator rbegin() const noexcept {
    return const_reverse_iterator(end());
  }
  LIBC_INLINE constexpr reverse_iterator rend() noexcept {
    return reverse_iterator(begin());
  }
  LIBC_INLINE constexpr const_reverse_iterator rend() const noexcept {
    return const_reverse_iterator(begin());
  }
};

} // namespace LIBC_NAMESPACE_DECL

#endif // LLVM_LIBC_SRC___SUPPORT_ALLOC_CHECKER_VECTOR_H
