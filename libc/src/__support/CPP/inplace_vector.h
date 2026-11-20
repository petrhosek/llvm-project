//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
///
/// \file
/// Freestanding implementation of C++26 inplace_vector.
///
//===----------------------------------------------------------------------===//

#ifndef LLVM_LIBC_SRC___SUPPORT_CPP_INPLACE_VECTOR_H
#define LLVM_LIBC_SRC___SUPPORT_CPP_INPLACE_VECTOR_H

#include "hdr/types/size_t.h"
#include "src/__support/CPP/initializer_list.h"
#include "src/__support/CPP/iterator.h"
#include "src/__support/CPP/type_traits.h"
#include "src/__support/CPP/utility.h"
#include "src/__support/macros/attributes.h"
#include "src/__support/macros/config.h"
#include "src/__support/macros/optimization.h"

#include <stddef.h>

#if __cplusplus >= 202002L
#define LIBC_INPLACE_VEC_DTOR_CONSTEXPR constexpr
#else
#define LIBC_INPLACE_VEC_DTOR_CONSTEXPR
#endif

namespace LIBC_NAMESPACE_DECL {
namespace cpp {

namespace inplace_vec_detail {

template <typename T> union InplaceSlot {
  char dummy;
  T val;
  LIBC_INLINE constexpr InplaceSlot() noexcept : dummy() {}
  LIBC_INLINE LIBC_INPLACE_VEC_DTOR_CONSTEXPR ~InplaceSlot() {}
};

// Random-access / contiguous iterator over InplaceSlot<T>[N] so pointer
// arithmetic steps across the InplaceSlot<T> array without forming pointers to
// inactive union members during C++20 constant evaluation.
template <typename T, bool IsConst> class InplaceSlotIterator {
  using slot_ptr_t =
      conditional_t<IsConst, const InplaceSlot<T> *, InplaceSlot<T> *>;
  slot_ptr_t slot_ptr = nullptr;

  template <typename, bool> friend class InplaceSlotIterator;

public:
  using difference_type = ptrdiff_t;
  using value_type = remove_cv_t<T>;
  using pointer = conditional_t<IsConst, const T *, T *>;
  using reference = conditional_t<IsConst, const T &, T &>;
  using iterator_category = random_access_iterator_tag;
  using iterator_concept = contiguous_iterator_tag;

  LIBC_INLINE constexpr InplaceSlotIterator() noexcept = default;
  LIBC_INLINE constexpr explicit InplaceSlotIterator(slot_ptr_t p) noexcept
      : slot_ptr(p) {}

  template <bool WasConst, enable_if_t<IsConst && !WasConst, int> = 0>
  LIBC_INLINE constexpr InplaceSlotIterator(
      const InplaceSlotIterator<T, WasConst> &other) noexcept
      : slot_ptr(other.slot_ptr) {}

  LIBC_INLINE constexpr reference operator*() const noexcept {
    return slot_ptr->val;
  }
  LIBC_INLINE constexpr pointer operator->() const noexcept {
    return __builtin_addressof(slot_ptr->val);
  }
  LIBC_INLINE constexpr reference operator[](difference_type n) const noexcept {
    return slot_ptr[n].val;
  }

  LIBC_INLINE constexpr InplaceSlotIterator &operator++() noexcept {
    ++slot_ptr;
    return *this;
  }
  LIBC_INLINE constexpr InplaceSlotIterator operator++(int) noexcept {
    InplaceSlotIterator tmp(*this);
    ++slot_ptr;
    return tmp;
  }
  LIBC_INLINE constexpr InplaceSlotIterator &operator--() noexcept {
    --slot_ptr;
    return *this;
  }
  LIBC_INLINE constexpr InplaceSlotIterator operator--(int) noexcept {
    InplaceSlotIterator tmp(*this);
    --slot_ptr;
    return tmp;
  }

  LIBC_INLINE constexpr InplaceSlotIterator &
  operator+=(difference_type n) noexcept {
    slot_ptr += n;
    return *this;
  }
  LIBC_INLINE constexpr InplaceSlotIterator &
  operator-=(difference_type n) noexcept {
    slot_ptr -= n;
    return *this;
  }

  LIBC_INLINE friend constexpr InplaceSlotIterator
  operator+(InplaceSlotIterator it, difference_type n) noexcept {
    return InplaceSlotIterator(it.slot_ptr + n);
  }
  LIBC_INLINE friend constexpr InplaceSlotIterator
  operator+(difference_type n, InplaceSlotIterator it) noexcept {
    return InplaceSlotIterator(it.slot_ptr + n);
  }
  LIBC_INLINE friend constexpr InplaceSlotIterator
  operator-(InplaceSlotIterator it, difference_type n) noexcept {
    return InplaceSlotIterator(it.slot_ptr - n);
  }

  template <bool OtherConst>
  LIBC_INLINE constexpr difference_type
  operator-(const InplaceSlotIterator<T, OtherConst> &rhs) const noexcept {
    return slot_ptr - rhs.slot_ptr;
  }

  template <bool OtherConst>
  LIBC_INLINE constexpr bool
  operator==(const InplaceSlotIterator<T, OtherConst> &rhs) const noexcept {
    return slot_ptr == rhs.slot_ptr;
  }
  template <bool OtherConst>
  LIBC_INLINE constexpr bool
  operator!=(const InplaceSlotIterator<T, OtherConst> &rhs) const noexcept {
    return slot_ptr != rhs.slot_ptr;
  }
  template <bool OtherConst>
  LIBC_INLINE constexpr bool
  operator<(const InplaceSlotIterator<T, OtherConst> &rhs) const noexcept {
    return slot_ptr < rhs.slot_ptr;
  }
  template <bool OtherConst>
  LIBC_INLINE constexpr bool
  operator>(const InplaceSlotIterator<T, OtherConst> &rhs) const noexcept {
    return slot_ptr > rhs.slot_ptr;
  }
  template <bool OtherConst>
  LIBC_INLINE constexpr bool
  operator<=(const InplaceSlotIterator<T, OtherConst> &rhs) const noexcept {
    return slot_ptr <= rhs.slot_ptr;
  }
  template <bool OtherConst>
  LIBC_INLINE constexpr bool
  operator>=(const InplaceSlotIterator<T, OtherConst> &rhs) const noexcept {
    return slot_ptr >= rhs.slot_ptr;
  }
};

template <typename T, size_t N,
          bool Triv = is_trivially_default_constructible_v<T> &&
                      is_trivially_destructible_v<T>>
struct InplaceStorage {
  using iterator = T *;
  using const_iterator = const T *;

  T elems[N]{};
  size_t len = 0;

  LIBC_INLINE constexpr T *data_ptr() noexcept { return elems; }
  LIBC_INLINE constexpr const T *data_ptr() const noexcept { return elems; }

  LIBC_INLINE constexpr T *ptr(size_t i) noexcept { return &elems[i]; }
  LIBC_INLINE constexpr const T *ptr(size_t i) const noexcept {
    return &elems[i];
  }

  LIBC_INLINE constexpr iterator begin_iter() noexcept { return elems; }
  LIBC_INLINE constexpr const_iterator begin_iter() const noexcept {
    return elems;
  }
  LIBC_INLINE constexpr iterator end_iter() noexcept { return elems + len; }
  LIBC_INLINE constexpr const_iterator end_iter() const noexcept {
    return elems + len;
  }

  template <typename... Args>
  LIBC_INLINE constexpr T &construct_at_end(Args &&...args) {
    elems[len] = T(cpp::forward<Args>(args)...);
    return elems[len++];
  }

  LIBC_INLINE constexpr void destroy_last() noexcept { --len; }
  LIBC_INLINE constexpr void destroy_all() noexcept { len = 0; }
};

template <typename T, size_t N> struct InplaceStorage<T, N, false> {
  static_assert(sizeof(InplaceSlot<T>) == sizeof(T) &&
                    alignof(InplaceSlot<T>) == alignof(T),
                "InplaceSlot<T> must be layout-compatible with T");

  using iterator = InplaceSlotIterator<T, false>;
  using const_iterator = InplaceSlotIterator<T, true>;

  InplaceSlot<T> slots[N];
  size_t len = 0;

  LIBC_INLINE constexpr InplaceStorage() noexcept = default;

  LIBC_INLINE constexpr InplaceStorage(const InplaceStorage &other) {
    for (size_t i = 0; i < other.len; ++i)
      construct_at_end(*other.ptr(i));
  }

  LIBC_INLINE constexpr InplaceStorage(InplaceStorage &&other) noexcept(
      is_nothrow_move_constructible_v<T>) {
    for (size_t i = 0; i < other.len; ++i)
      construct_at_end(cpp::move(*other.ptr(i)));
  }

  LIBC_INLINE LIBC_INPLACE_VEC_DTOR_CONSTEXPR ~InplaceStorage() {
    destroy_all();
  }

  LIBC_INLINE constexpr InplaceStorage &operator=(const InplaceStorage &other) {
    if (this == &other)
      return *this;
    destroy_all();
    for (size_t i = 0; i < other.len; ++i)
      construct_at_end(*other.ptr(i));
    return *this;
  }

  LIBC_INLINE constexpr InplaceStorage &operator=(
      InplaceStorage &&other) noexcept(is_nothrow_move_constructible_v<T>) {
    if (this == &other)
      return *this;
    destroy_all();
    for (size_t i = 0; i < other.len; ++i)
      construct_at_end(cpp::move(*other.ptr(i)));
    return *this;
  }

  LIBC_INLINE constexpr T *data_ptr() noexcept {
    if (cpp::is_constant_evaluated())
      return len == 0 ? nullptr : __builtin_addressof(slots[0].val);
    return reinterpret_cast<T *>(slots);
  }
  LIBC_INLINE constexpr const T *data_ptr() const noexcept {
    if (cpp::is_constant_evaluated())
      return len == 0 ? nullptr : __builtin_addressof(slots[0].val);
    return reinterpret_cast<const T *>(slots);
  }

  LIBC_INLINE constexpr T *ptr(size_t i) noexcept {
    return __builtin_addressof(slots[i].val);
  }
  LIBC_INLINE constexpr const T *ptr(size_t i) const noexcept {
    return __builtin_addressof(slots[i].val);
  }

  LIBC_INLINE constexpr iterator begin_iter() noexcept {
    return iterator(slots);
  }
  LIBC_INLINE constexpr const_iterator begin_iter() const noexcept {
    return const_iterator(slots);
  }
  LIBC_INLINE constexpr iterator end_iter() noexcept {
    return iterator(slots + len);
  }
  LIBC_INLINE constexpr const_iterator end_iter() const noexcept {
    return const_iterator(slots + len);
  }

  template <typename... Args>
  LIBC_INLINE constexpr T &construct_at_end(Args &&...args) {
    T *p = cpp::construct_at(__builtin_addressof(slots[len].val),
                             cpp::forward<Args>(args)...);
    ++len;
    return *p;
  }

  LIBC_INLINE LIBC_INPLACE_VEC_DTOR_CONSTEXPR void destroy_last() noexcept {
    --len;
    slots[len].val.~T();
    if (cpp::is_constant_evaluated())
      cpp::construct_at(&slots[len].dummy, '\0');
  }

  LIBC_INLINE LIBC_INPLACE_VEC_DTOR_CONSTEXPR void destroy_all() noexcept {
    while (len > 0)
      destroy_last();
  }
};

} // namespace inplace_vec_detail

template <typename T, size_t N> class inplace_vector {
  using storage_type = inplace_vec_detail::InplaceStorage<T, N>;
  storage_type storage;

  LIBC_INLINE static constexpr void check(bool cond) {
    if (LIBC_UNLIKELY(!cond))
      __builtin_trap();
  }

public:
  using value_type = T;
  using size_type = size_t;
  using difference_type = ptrdiff_t;
  using reference = T &;
  using const_reference = const T &;
  using pointer = T *;
  using const_pointer = const T *;
  using iterator = typename storage_type::iterator;
  using const_iterator = typename storage_type::const_iterator;
  using reverse_iterator = cpp::reverse_iterator<iterator>;
  using const_reverse_iterator = cpp::reverse_iterator<const_iterator>;

  LIBC_INLINE constexpr inplace_vector() noexcept = default;
  LIBC_INLINE constexpr inplace_vector(const inplace_vector &) = default;
  LIBC_INLINE constexpr inplace_vector(inplace_vector &&) = default;
  LIBC_INLINE constexpr inplace_vector &
  operator=(const inplace_vector &) = default;
  LIBC_INLINE constexpr inplace_vector &operator=(inplace_vector &&) = default;

  LIBC_INLINE constexpr explicit inplace_vector(size_type count) {
    resize(count);
  }

  LIBC_INLINE constexpr inplace_vector(size_type count, const T &value) {
    resize(count, value);
  }

  template <typename InputIt, enable_if_t<!is_integral_v<InputIt>, int> = 0>
  LIBC_INLINE constexpr inplace_vector(InputIt first, InputIt last) {
    for (; first != last; ++first)
      emplace_back(*first);
  }

  LIBC_INLINE constexpr inplace_vector(initializer_list<T> init)
      : inplace_vector(init.begin(), init.end()) {}

  LIBC_INLINE constexpr inplace_vector &operator=(initializer_list<T> ilist) {
    clear();
    for (const auto &elem : ilist)
      push_back(elem);
    return *this;
  }

  LIBC_INLINE constexpr pointer data() noexcept { return storage.data_ptr(); }
  LIBC_INLINE constexpr const_pointer data() const noexcept {
    return storage.data_ptr();
  }

  LIBC_INLINE constexpr iterator begin() noexcept {
    return storage.begin_iter();
  }
  LIBC_INLINE constexpr const_iterator begin() const noexcept {
    return storage.begin_iter();
  }
  LIBC_INLINE constexpr const_iterator cbegin() const noexcept {
    return storage.begin_iter();
  }

  LIBC_INLINE constexpr iterator end() noexcept { return storage.end_iter(); }
  LIBC_INLINE constexpr const_iterator end() const noexcept {
    return storage.end_iter();
  }
  LIBC_INLINE constexpr const_iterator cend() const noexcept {
    return storage.end_iter();
  }

  LIBC_INLINE constexpr reverse_iterator rbegin() noexcept {
    return reverse_iterator(end());
  }
  LIBC_INLINE constexpr const_reverse_iterator rbegin() const noexcept {
    return const_reverse_iterator(end());
  }
  LIBC_INLINE constexpr const_reverse_iterator crbegin() const noexcept {
    return const_reverse_iterator(cend());
  }

  LIBC_INLINE constexpr reverse_iterator rend() noexcept {
    return reverse_iterator(begin());
  }
  LIBC_INLINE constexpr const_reverse_iterator rend() const noexcept {
    return const_reverse_iterator(begin());
  }
  LIBC_INLINE constexpr const_reverse_iterator crend() const noexcept {
    return const_reverse_iterator(cbegin());
  }

  LIBC_INLINE constexpr bool empty() const noexcept { return storage.len == 0; }
  LIBC_INLINE constexpr size_type size() const noexcept { return storage.len; }
  LIBC_INLINE static constexpr size_type max_size() noexcept { return N; }
  LIBC_INLINE static constexpr size_type capacity() noexcept { return N; }
  LIBC_INLINE static constexpr void reserve(size_type n) { check(n <= N); }
  LIBC_INLINE static constexpr void shrink_to_fit() noexcept {}

  LIBC_INLINE constexpr reference operator[](size_type pos) {
    return *storage.ptr(pos);
  }
  LIBC_INLINE constexpr const_reference operator[](size_type pos) const {
    return *storage.ptr(pos);
  }

  LIBC_INLINE constexpr reference front() { return *storage.ptr(0); }
  LIBC_INLINE constexpr const_reference front() const {
    return *storage.ptr(0);
  }
  LIBC_INLINE constexpr reference back() { return *storage.ptr(size() - 1); }
  LIBC_INLINE constexpr const_reference back() const {
    return *storage.ptr(size() - 1);
  }

  template <typename... Args>
  LIBC_INLINE constexpr pointer try_emplace_back(Args &&...args) {
    if (size() >= N)
      return nullptr;
    return __builtin_addressof(
        storage.construct_at_end(cpp::forward<Args>(args)...));
  }

  template <typename... Args>
  LIBC_INLINE constexpr reference unchecked_emplace_back(Args &&...args) {
    return storage.construct_at_end(cpp::forward<Args>(args)...);
  }

  template <typename... Args>
  LIBC_INLINE constexpr reference emplace_back(Args &&...args) {
    check(size() < N);
    return unchecked_emplace_back(cpp::forward<Args>(args)...);
  }

  LIBC_INLINE constexpr pointer try_push_back(const T &value) {
    return try_emplace_back(value);
  }
  LIBC_INLINE constexpr pointer try_push_back(T &&value) {
    return try_emplace_back(cpp::move(value));
  }

  LIBC_INLINE constexpr reference unchecked_push_back(const T &value) {
    return unchecked_emplace_back(value);
  }
  LIBC_INLINE constexpr reference unchecked_push_back(T &&value) {
    return unchecked_emplace_back(cpp::move(value));
  }

  LIBC_INLINE constexpr reference push_back(const T &value) {
    return emplace_back(value);
  }
  LIBC_INLINE constexpr reference push_back(T &&value) {
    return emplace_back(cpp::move(value));
  }

  LIBC_INLINE constexpr void pop_back() {
    check(!empty());
    storage.destroy_last();
  }

  LIBC_INLINE constexpr void clear() noexcept { storage.destroy_all(); }

  LIBC_INLINE constexpr void resize(size_type count) {
    check(count <= N);
    while (size() > count)
      storage.destroy_last();
    while (size() < count)
      storage.construct_at_end();
  }

  LIBC_INLINE constexpr void resize(size_type count, const value_type &value) {
    check(count <= N);
    while (size() > count)
      storage.destroy_last();
    while (size() < count)
      storage.construct_at_end(value);
  }

  LIBC_INLINE constexpr iterator erase(const_iterator pos) {
    return erase(pos, pos + 1);
  }

  LIBC_INLINE constexpr iterator erase(const_iterator first,
                                       const_iterator last) {
    size_type idx_first = static_cast<size_type>(first - cbegin());
    size_type idx_last = static_cast<size_type>(last - cbegin());
    size_type count = idx_last - idx_first;
    if (count > 0) {
      for (size_type i = idx_last; i < size(); ++i)
        *storage.ptr(i - count) = cpp::move(*storage.ptr(i));
      for (size_type i = 0; i < count; ++i)
        storage.destroy_last();
    }
    return begin() + static_cast<difference_type>(idx_first);
  }

  LIBC_INLINE friend constexpr bool operator==(const inplace_vector &lhs,
                                               const inplace_vector &rhs) {
    if (lhs.size() != rhs.size())
      return false;
    for (size_type i = 0; i < lhs.size(); ++i)
      if (!(lhs[i] == rhs[i]))
        return false;
    return true;
  }

  LIBC_INLINE friend constexpr bool operator!=(const inplace_vector &lhs,
                                               const inplace_vector &rhs) {
    return !(lhs == rhs);
  }
};

template <typename T> class inplace_vector<T, 0> {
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

  LIBC_INLINE constexpr inplace_vector() noexcept = default;
  LIBC_INLINE constexpr explicit inplace_vector(size_type count) {
    if (LIBC_UNLIKELY(count != 0))
      __builtin_trap();
  }
  LIBC_INLINE constexpr inplace_vector(size_type count, const T &) {
    if (LIBC_UNLIKELY(count != 0))
      __builtin_trap();
  }
  LIBC_INLINE constexpr inplace_vector(initializer_list<T> init) {
    if (LIBC_UNLIKELY(init.size() != 0))
      __builtin_trap();
  }

  LIBC_INLINE constexpr pointer data() noexcept { return nullptr; }
  LIBC_INLINE constexpr const_pointer data() const noexcept { return nullptr; }
  LIBC_INLINE constexpr iterator begin() noexcept { return nullptr; }
  LIBC_INLINE constexpr const_iterator begin() const noexcept {
    return nullptr;
  }
  LIBC_INLINE constexpr const_iterator cbegin() const noexcept {
    return nullptr;
  }
  LIBC_INLINE constexpr iterator end() noexcept { return nullptr; }
  LIBC_INLINE constexpr const_iterator end() const noexcept { return nullptr; }
  LIBC_INLINE constexpr const_iterator cend() const noexcept { return nullptr; }
  LIBC_INLINE constexpr reverse_iterator rbegin() noexcept {
    return reverse_iterator(end());
  }
  LIBC_INLINE constexpr const_reverse_iterator rbegin() const noexcept {
    return const_reverse_iterator(end());
  }
  LIBC_INLINE constexpr const_reverse_iterator crbegin() const noexcept {
    return const_reverse_iterator(cend());
  }
  LIBC_INLINE constexpr reverse_iterator rend() noexcept {
    return reverse_iterator(begin());
  }
  LIBC_INLINE constexpr const_reverse_iterator rend() const noexcept {
    return const_reverse_iterator(begin());
  }
  LIBC_INLINE constexpr const_reverse_iterator crend() const noexcept {
    return const_reverse_iterator(cbegin());
  }

  LIBC_INLINE constexpr bool empty() const noexcept { return true; }
  LIBC_INLINE constexpr size_type size() const noexcept { return 0; }
  LIBC_INLINE static constexpr size_type max_size() noexcept { return 0; }
  LIBC_INLINE static constexpr size_type capacity() noexcept { return 0; }

  template <typename... Args>
  LIBC_INLINE constexpr pointer try_emplace_back(Args &&...) noexcept {
    return nullptr;
  }
  LIBC_INLINE constexpr pointer try_push_back(const T &) noexcept {
    return nullptr;
  }
  LIBC_INLINE constexpr pointer try_push_back(T &&) noexcept { return nullptr; }
  template <typename... Args>
  [[noreturn]] LIBC_INLINE constexpr reference emplace_back(Args &&...) {
    __builtin_trap();
  }
  [[noreturn]] LIBC_INLINE constexpr reference push_back(const T &) {
    __builtin_trap();
  }
  [[noreturn]] LIBC_INLINE constexpr reference push_back(T &&) {
    __builtin_trap();
  }

  LIBC_INLINE constexpr void clear() noexcept {}
  LIBC_INLINE constexpr void resize(size_type count) {
    if (LIBC_UNLIKELY(count != 0))
      __builtin_trap();
  }
  LIBC_INLINE constexpr void resize(size_type count, const value_type &) {
    if (LIBC_UNLIKELY(count != 0))
      __builtin_trap();
  }

  LIBC_INLINE friend constexpr bool
  operator==(const inplace_vector &, const inplace_vector &) noexcept {
    return true;
  }
  LIBC_INLINE friend constexpr bool
  operator!=(const inplace_vector &, const inplace_vector &) noexcept {
    return false;
  }
};

} // namespace cpp
} // namespace LIBC_NAMESPACE_DECL

#undef LIBC_INPLACE_VEC_DTOR_CONSTEXPR

#endif // LLVM_LIBC_SRC___SUPPORT_CPP_INPLACE_VECTOR_H
