//===-- A simple implementation of the string class -------------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_LIBC_SRC___SUPPORT_CPP_STRING_H
#define LLVM_LIBC_SRC___SUPPORT_CPP_STRING_H

#include "hdr/func/free.h"
#include "hdr/func/malloc.h"
#include "hdr/func/realloc.h"
#include "hdr/stdint_proxy.h"
#include "src/__support/CPP/algorithm.h"
#include "src/__support/CPP/iterator.h"
#include "src/__support/CPP/new.h"
#include "src/__support/CPP/string_view.h"
#include "src/__support/CPP/type_traits/conditional.h"
#include "src/__support/CPP/type_traits/enable_if.h"
#include "src/__support/CPP/type_traits/is_constant_evaluated.h"
#include "src/__support/integer_to_string.h" // IntegerToString
#include "src/__support/libc_assert.h"
#include "src/__support/macros/attributes.h"
#include "src/__support/macros/config.h"
#include "src/__support/macros/null_check.h"
#include "src/string/memory_utils/inline_memcpy.h"
#include "src/string/memory_utils/inline_memmove.h"
#include "src/string/memory_utils/inline_memset.h"
#include "src/string/string_utils.h" // string_length

#include <stddef.h> // size_t

#if __cplusplus >= 202002L
#define LIBC_STRING_CONSTEXPR constexpr
#else
#define LIBC_STRING_CONSTEXPR
#endif

namespace LIBC_NAMESPACE_DECL {
namespace cpp {
namespace string_internal {

LIBC_INLINE char *realloc_or_die(char *ptr, size_t size) {
  void *new_ptr = ::realloc(ptr, size);
  LIBC_CRASH_ON_NULLPTR(new_ptr);
  return reinterpret_cast<char *>(new_ptr);
}

LIBC_INLINE char *malloc_or_die(size_t size) {
  return realloc_or_die(nullptr, size);
}

LIBC_INLINE LIBC_STRING_CONSTEXPR char *alloc_chars(size_t size) {
#if __cplusplus >= 202002L
  if (cpp::is_constant_evaluated())
    return new char[size]();
#endif
  return malloc_or_die(size);
}

LIBC_INLINE LIBC_STRING_CONSTEXPR void free_chars(char *ptr) {
#if __cplusplus >= 202002L
  if (cpp::is_constant_evaluated()) {
    delete[] ptr;
    return;
  }
#endif
  ::free(ptr);
}

LIBC_INLINE LIBC_STRING_CONSTEXPR void copy_chars(char *dst, const char *src,
                                                  size_t n) {
  if (n == 0)
    return;
#if __cplusplus >= 202002L
  if (cpp::is_constant_evaluated()) {
    char_traits<char>::copy(dst, src, n);
    return;
  }
#endif
  inline_memcpy(dst, src, n);
}

LIBC_INLINE LIBC_STRING_CONSTEXPR void move_chars(char *dst, const char *src,
                                                  size_t n) {
  if (n == 0)
    return;
#if __cplusplus >= 202002L
  if (cpp::is_constant_evaluated()) {
    char_traits<char>::move(dst, src, n);
    return;
  }
#endif
  inline_memmove(dst, src, n);
}

LIBC_INLINE LIBC_STRING_CONSTEXPR void fill_chars(char *dst, char ch,
                                                  size_t n) {
  if (n == 0)
    return;
#if __cplusplus >= 202002L
  if (cpp::is_constant_evaluated()) {
    char_traits<char>::assign(dst, n, ch);
    return;
  }
#endif
  inline_memset(dst, static_cast<uint8_t>(ch), n);
}

LIBC_INLINE LIBC_STRING_CONSTEXPR size_t str_len(const char *cstr) {
#if __cplusplus >= 202002L
  if (cpp::is_constant_evaluated())
    return char_traits<char>::length(cstr);
#endif
  return ::LIBC_NAMESPACE::internal::string_length(cstr);
}

LIBC_INLINE bool ptr_le(const char *a, const char *b) {
  return reinterpret_cast<uintptr_t>(a) <= reinterpret_cast<uintptr_t>(b);
}

LIBC_INLINE LIBC_STRING_CONSTEXPR bool memory_overlaps(cpp::string_view a,
                                                       cpp::string_view b) {
#if __cplusplus >= 202002L
  if (cpp::is_constant_evaluated())
    return true;
#endif
  return !(ptr_le(b.data() + b.size(), a.data()) ||
           ptr_le(a.data() + a.size(), b.data()));
}

template <bool IsConst> class StringIterator {
public:
  using iterator_category = random_access_iterator_tag;
  using iterator_concept = contiguous_iterator_tag;
  using value_type = char;
  using difference_type = ptrdiff_t;
  using pointer = conditional_t<IsConst, const char *, char *>;
  using reference = conditional_t<IsConst, const char &, char &>;

private:
  pointer ptr = nullptr;

public:
  LIBC_INLINE constexpr StringIterator() noexcept = default;
  LIBC_INLINE constexpr explicit StringIterator(pointer p) noexcept : ptr(p) {}

  template <bool WasConst, enable_if_t<IsConst && !WasConst, int> = 0>
  LIBC_INLINE constexpr StringIterator(
      const StringIterator<WasConst> &other) noexcept
      : ptr(other.base()) {}

  LIBC_INLINE constexpr pointer base() const noexcept { return ptr; }
  LIBC_INLINE constexpr reference operator*() const noexcept { return *ptr; }
  LIBC_INLINE constexpr pointer operator->() const noexcept { return ptr; }
  LIBC_INLINE constexpr reference operator[](difference_type n) const noexcept {
    return ptr[n];
  }

  LIBC_INLINE constexpr StringIterator &operator++() noexcept {
    ++ptr;
    return *this;
  }
  LIBC_INLINE constexpr StringIterator operator++(int) noexcept {
    StringIterator tmp(*this);
    ++ptr;
    return tmp;
  }
  LIBC_INLINE constexpr StringIterator &operator--() noexcept {
    --ptr;
    return *this;
  }
  LIBC_INLINE constexpr StringIterator operator--(int) noexcept {
    StringIterator tmp(*this);
    --ptr;
    return tmp;
  }

  LIBC_INLINE constexpr StringIterator &operator+=(difference_type n) noexcept {
    ptr += n;
    return *this;
  }
  LIBC_INLINE constexpr StringIterator &operator-=(difference_type n) noexcept {
    ptr -= n;
    return *this;
  }
  LIBC_INLINE constexpr StringIterator
  operator+(difference_type n) const noexcept {
    return StringIterator(ptr + n);
  }
  LIBC_INLINE friend constexpr StringIterator
  operator+(difference_type n, StringIterator it) noexcept {
    return StringIterator(it.ptr + n);
  }
  LIBC_INLINE constexpr StringIterator
  operator-(difference_type n) const noexcept {
    return StringIterator(ptr - n);
  }
  LIBC_INLINE friend constexpr difference_type
  operator-(StringIterator a, StringIterator b) noexcept {
    return a.ptr - b.ptr;
  }

  LIBC_INLINE friend constexpr bool operator==(StringIterator a,
                                               StringIterator b) noexcept {
    return a.ptr == b.ptr;
  }
  LIBC_INLINE friend constexpr bool operator!=(StringIterator a,
                                               StringIterator b) noexcept {
    return a.ptr != b.ptr;
  }
  LIBC_INLINE friend constexpr bool operator<(StringIterator a,
                                              StringIterator b) noexcept {
    return a.ptr < b.ptr;
  }
  LIBC_INLINE friend constexpr bool operator<=(StringIterator a,
                                               StringIterator b) noexcept {
    return a.ptr <= b.ptr;
  }
  LIBC_INLINE friend constexpr bool operator>(StringIterator a,
                                              StringIterator b) noexcept {
    return a.ptr > b.ptr;
  }
  LIBC_INLINE friend constexpr bool operator>=(StringIterator a,
                                               StringIterator b) noexcept {
    return a.ptr >= b.ptr;
  }
};

} // namespace string_internal

class string {
private:
  LIBC_INLINE_VAR static constexpr char NULL_CHARACTER = '\0';
  LIBC_INLINE static constexpr char *get_empty_string() {
    return const_cast<char *>(&NULL_CHARACTER);
  }

  char *buffer_ = nullptr;
  size_t size_ = 0;
  size_t capacity_ = 0;

  LIBC_INLINE constexpr bool is_empty_buffer() const {
    return buffer_ == nullptr;
  }

  LIBC_INLINE constexpr void reset_no_deallocate() {
    buffer_ = nullptr;
    size_ = 0;
    capacity_ = 0;
  }

  LIBC_INLINE LIBC_STRING_CONSTEXPR void
  set_size_and_add_null_character(size_t size) {
    size_ = size;
    if (!is_empty_buffer())
      buffer_[size_] = NULL_CHARACTER;
  }

  LIBC_INLINE LIBC_STRING_CONSTEXPR void
  move_assign_from_buffer(char *new_buffer, size_t new_capacity,
                          size_t new_size) {
    if (!is_empty_buffer())
      string_internal::free_chars(buffer_);

    buffer_ = new_buffer;
    size_ = new_size;
    capacity_ = new_capacity;
  }

  LIBC_INLINE static constexpr size_t
  amortized_capacity(size_t requested_capacity) {
    if (requested_capacity == SIZE_MAX)
      __builtin_trap();
    size_t new_capacity = requested_capacity + 1;
    if (new_capacity < SIZE_MAX / 11)
      new_capacity = new_capacity * 11 / 8;
    return new_capacity;
  }

  LIBC_INLINE LIBC_STRING_CONSTEXPR void
  grow_and_replace(size_t keep_prefix_size, cpp::string_view new_data,
                   size_t keep_suffix_size) {
    size_t new_size = keep_prefix_size + new_data.size() + keep_suffix_size;
    size_t new_capacity = amortized_capacity(new_size);
    char *new_buffer = string_internal::alloc_chars(new_capacity);

    if (keep_prefix_size > 0)
      string_internal::copy_chars(new_buffer, data(), keep_prefix_size);
    if (!new_data.empty())
      string_internal::copy_chars(new_buffer + keep_prefix_size,
                                  new_data.data(), new_data.size());
    if (keep_suffix_size > 0)
      string_internal::copy_chars(
          new_buffer + keep_prefix_size + new_data.size(),
          data() + size_ - keep_suffix_size, keep_suffix_size);

    move_assign_from_buffer(new_buffer, new_capacity, new_size);
    set_size_and_add_null_character(new_size);
  }

public:
  using value_type = char;
  using traits_type = char_traits<char>;
  using size_type = size_t;
  using difference_type = ptrdiff_t;
  using reference = char &;
  using const_reference = const char &;
  using pointer = char *;
  using const_pointer = const char *;
  using iterator = string_internal::StringIterator<false>;
  using const_iterator = string_internal::StringIterator<true>;

  LIBC_INLINE_VAR static constexpr size_t npos = string_view::npos;

  LIBC_INLINE constexpr string() = default;
  LIBC_INLINE LIBC_STRING_CONSTEXPR string(const string &other) {
    this->operator+=(string_view(other.data(), other.size()));
  }
  LIBC_INLINE constexpr string(string &&other) noexcept
      : buffer_(other.buffer_), size_(other.size_), capacity_(other.capacity_) {
    other.reset_no_deallocate();
  }
  LIBC_INLINE LIBC_STRING_CONSTEXPR string(const char *cstr, size_t count) {
    if (count > 0) {
      reserve(count);
      string_internal::copy_chars(buffer_, cstr, count);
      set_size_and_add_null_character(count);
    }
  }
  LIBC_INLINE explicit LIBC_STRING_CONSTEXPR string(const string_view &view)
      : string(view.data(), view.size()) {}
  LIBC_INLINE LIBC_STRING_CONSTEXPR string(const char *cstr)
      : string(cstr, string_internal::str_len(cstr)) {}
  LIBC_INLINE LIBC_STRING_CONSTEXPR string(size_t count, char value) {
    resize(count, value);
  }
  template <typename InputIt, enable_if_t<!is_integral_v<InputIt>, int> = 0>
  LIBC_INLINE LIBC_STRING_CONSTEXPR string(InputIt first, InputIt last) {
    for (; first != last; ++first)
      push_back(*first);
  }

  LIBC_INLINE LIBC_STRING_CONSTEXPR string &assign(cpp::string_view view) {
    if (view.empty()) {
      set_size_and_add_null_character(0);
      return *this;
    }

    if (capacity() < view.size()) {
      grow_and_replace(0, view, 0);
      return *this;
    }

    string_internal::move_chars(buffer_, view.data(), view.size());
    set_size_and_add_null_character(view.size());
    return *this;
  }

  LIBC_INLINE LIBC_STRING_CONSTEXPR string &operator=(const string &other) {
    if (this == &other)
      return *this;
    return assign(string_view(other.data(), other.size()));
  }

  LIBC_INLINE LIBC_STRING_CONSTEXPR string &operator=(char other) {
    return assign(string_view(&other, 1));
  }

  LIBC_INLINE LIBC_STRING_CONSTEXPR string &operator=(string_view view) {
    return assign(view);
  }

  LIBC_INLINE LIBC_STRING_CONSTEXPR string &operator=(const char *cstr) {
    return assign(string_view(cstr));
  }

  LIBC_INLINE LIBC_STRING_CONSTEXPR string &operator=(string &&other) noexcept {
    if (this == &other)
      return *this;

    move_assign_from_buffer(other.buffer_, other.capacity_, other.size_);
    other.reset_no_deallocate();
    return *this;
  }

  LIBC_INLINE LIBC_STRING_CONSTEXPR ~string() {
    if (!is_empty_buffer())
      string_internal::free_chars(buffer_);
  }

  LIBC_INLINE constexpr size_t capacity() const {
    if (capacity_ == 0)
      return 0;
    return capacity_ - 1;
  }
  LIBC_INLINE constexpr size_t size() const { return size_; }
  LIBC_INLINE constexpr size_t length() const { return size_; }
  LIBC_INLINE constexpr bool empty() const { return size_ == 0; }

  LIBC_INLINE constexpr const char *data() const {
    return is_empty_buffer() ? &NULL_CHARACTER : buffer_;
  }
  LIBC_INLINE LIBC_STRING_CONSTEXPR char *data() {
    return is_empty_buffer() ? get_empty_string() : buffer_;
  }

  LIBC_INLINE constexpr const_iterator begin() const {
    return const_iterator(data());
  }
  LIBC_INLINE LIBC_STRING_CONSTEXPR iterator begin() {
    return iterator(data());
  }
  LIBC_INLINE constexpr const_iterator cbegin() const {
    return const_iterator(data());
  }

  LIBC_INLINE constexpr const_iterator end() const {
    return const_iterator(data() + size_);
  }
  LIBC_INLINE LIBC_STRING_CONSTEXPR iterator end() {
    return iterator(data() + size_);
  }
  LIBC_INLINE constexpr const_iterator cend() const {
    return const_iterator(data() + size_);
  }

  LIBC_INLINE constexpr const char &front() const { return data()[0]; }
  LIBC_INLINE LIBC_STRING_CONSTEXPR char &front() { return data()[0]; }

  LIBC_INLINE constexpr const char &back() const { return data()[size_ - 1]; }
  LIBC_INLINE LIBC_STRING_CONSTEXPR char &back() { return data()[size_ - 1]; }

  LIBC_INLINE constexpr const char &operator[](size_t index) const {
    return data()[index];
  }
  LIBC_INLINE LIBC_STRING_CONSTEXPR char &operator[](size_t index) {
    return data()[index];
  }

  LIBC_INLINE constexpr const char *c_str() const { return data(); }

  LIBC_INLINE constexpr operator string_view() const {
    return string_view(data(), size_);
  }

  LIBC_INLINE LIBC_STRING_CONSTEXPR void clear() noexcept {
    set_size_and_add_null_character(0);
  }

  LIBC_INLINE LIBC_STRING_CONSTEXPR void reserve(size_t new_cap) {
    if (new_cap <= capacity())
      return;
    size_t allocation_size = amortized_capacity(new_cap);

#if __cplusplus >= 202002L
    if (cpp::is_constant_evaluated()) {
      char *new_buf = string_internal::alloc_chars(allocation_size);
      if (size_ > 0)
        string_internal::copy_chars(new_buf, data(), size_);
      new_buf[size_] = NULL_CHARACTER;
      move_assign_from_buffer(new_buf, allocation_size, size_);
      return;
    }
#endif

    if (is_empty_buffer()) {
      buffer_ = string_internal::malloc_or_die(allocation_size);
      buffer_[0] = NULL_CHARACTER;
    } else {
      buffer_ = string_internal::realloc_or_die(buffer_, allocation_size);
    }

    capacity_ = allocation_size;
  }

  LIBC_INLINE LIBC_STRING_CONSTEXPR void resize(size_t size, char fill = '\0') {
    if (size == size_)
      return;

    if (size > size_) {
      if (size > capacity())
        reserve(size);
      const size_t size_extension = size - size_;
      string_internal::fill_chars(buffer_ + size_, fill, size_extension);
    }
    set_size_and_add_null_character(size);
  }

  LIBC_INLINE char *release_c_str() {
    if (is_empty_buffer()) {
      char *res = string_internal::malloc_or_die(1);
      res[0] = '\0';
      return res;
    }

    char *res = buffer_;
    reset_no_deallocate();
    return res;
  }

  LIBC_INLINE LIBC_STRING_CONSTEXPR string &append(cpp::string_view view) {
    if (view.empty())
      return *this;

    if (capacity() - size_ < view.size()) {
      grow_and_replace(size_, view, 0);
      return *this;
    }

    size_t new_size = size_ + view.size();
    string_internal::copy_chars(buffer_ + size_, view.data(), view.size());
    set_size_and_add_null_character(new_size);
    return *this;
  }

  LIBC_INLINE LIBC_STRING_CONSTEXPR string &append(size_t count, char ch) {
    for (size_t i = 0; i < count; ++i)
      push_back(ch);
    return *this;
  }

  LIBC_INLINE LIBC_STRING_CONSTEXPR void push_back(char ch) {
    append(string_view(&ch, 1));
  }

  LIBC_INLINE LIBC_STRING_CONSTEXPR void pop_back() {
    if (size_ > 0)
      set_size_and_add_null_character(size_ - 1);
  }

  LIBC_INLINE LIBC_STRING_CONSTEXPR iterator insert(const_iterator pos,
                                                    char ch) {
    size_t idx = static_cast<size_t>(pos - cbegin());
    replace(idx, 0, string_view(&ch, 1));
    return begin() + static_cast<ptrdiff_t>(idx);
  }

  LIBC_INLINE LIBC_STRING_CONSTEXPR string &insert(size_t pos,
                                                   string_view str) {
    return replace(pos, 0, str);
  }

  LIBC_INLINE LIBC_STRING_CONSTEXPR string substr(size_t pos = 0,
                                                  size_t count = npos) const {
    return string(string_view(*this).substr(pos, count));
  }

  LIBC_INLINE constexpr size_t find(string_view sv, size_t pos = 0) const {
    return string_view(*this).find(sv, pos);
  }
  LIBC_INLINE constexpr size_t find(char ch, size_t pos = 0) const {
    return string_view(*this).find(ch, pos);
  }

  LIBC_INLINE LIBC_STRING_CONSTEXPR string &operator+=(string_view rhs) {
    return append(rhs);
  }
  LIBC_INLINE LIBC_STRING_CONSTEXPR string &operator+=(const string &rhs) {
    return append(string_view(rhs));
  }
  LIBC_INLINE LIBC_STRING_CONSTEXPR string &operator+=(const char *rhs) {
    return append(string_view(rhs));
  }
  LIBC_INLINE LIBC_STRING_CONSTEXPR string &operator+=(const char c) {
    push_back(c);
    return *this;
  }

  LIBC_INLINE LIBC_STRING_CONSTEXPR string &replace(size_t pos, size_t count,
                                                    string_view str) {
    if (pos > size_)
      __builtin_trap();

    count = min(count, size_ - pos);
    size_t new_size = str.size() + size_ - count;

    if (new_size > capacity()) {
      grow_and_replace(pos, str, size_ - pos - count);
      return *this;
    }

    bool has_overlap = string_internal::memory_overlaps(
        str, string_view(data() + pos, size_ - pos));
    string tmp;
    if (LIBC_UNLIKELY(has_overlap)) {
      tmp = str;
      str = tmp;
    }

    if (str.size() != count)
      string_internal::move_chars(buffer_ + pos + str.size(),
                                  buffer_ + pos + count, size_ - pos - count);

    string_internal::copy_chars(buffer_ + pos, str.data(), str.size());
    set_size_and_add_null_character(new_size);
    return *this;
  }
};

template <typename CharT, typename Traits = char_traits<CharT>>
using basic_string = string;

LIBC_INLINE constexpr bool operator==(const string &lhs, const string &rhs) {
  return string_view(lhs) == string_view(rhs);
}
LIBC_INLINE constexpr bool operator==(const string &lhs, const char *rhs) {
  return string_view(lhs) == string_view(rhs);
}
LIBC_INLINE constexpr bool operator==(const char *lhs, const string &rhs) {
  return string_view(lhs) == string_view(rhs);
}

LIBC_INLINE constexpr bool operator!=(const string &lhs, const string &rhs) {
  return !(lhs == rhs);
}
LIBC_INLINE constexpr bool operator!=(const string &lhs, const char *rhs) {
  return !(lhs == rhs);
}
LIBC_INLINE constexpr bool operator!=(const char *lhs, const string &rhs) {
  return !(lhs == rhs);
}

LIBC_INLINE constexpr bool operator<(const string &lhs, const string &rhs) {
  return string_view(lhs) < string_view(rhs);
}
LIBC_INLINE constexpr bool operator<=(const string &lhs, const string &rhs) {
  return string_view(lhs) <= string_view(rhs);
}
LIBC_INLINE constexpr bool operator>(const string &lhs, const string &rhs) {
  return string_view(lhs) > string_view(rhs);
}
LIBC_INLINE constexpr bool operator>=(const string &lhs, const string &rhs) {
  return string_view(lhs) >= string_view(rhs);
}

LIBC_INLINE LIBC_STRING_CONSTEXPR string operator+(const string &lhs,
                                                   const string &rhs) {
  string tmp(lhs);
  tmp += rhs;
  return tmp;
}
LIBC_INLINE LIBC_STRING_CONSTEXPR string operator+(string &&lhs,
                                                   const string &rhs) {
  lhs += rhs;
  return cpp::move(lhs);
}
LIBC_INLINE LIBC_STRING_CONSTEXPR string operator+(const string &lhs,
                                                   string_view rhs) {
  string tmp(lhs);
  tmp += rhs;
  return tmp;
}
LIBC_INLINE LIBC_STRING_CONSTEXPR string operator+(string &&lhs,
                                                   string_view rhs) {
  lhs += rhs;
  return cpp::move(lhs);
}
LIBC_INLINE LIBC_STRING_CONSTEXPR string operator+(string_view lhs,
                                                   const string &rhs) {
  string tmp(lhs);
  tmp += rhs;
  return tmp;
}
LIBC_INLINE LIBC_STRING_CONSTEXPR string operator+(const string &lhs,
                                                   const char *rhs) {
  string tmp(lhs);
  tmp += string_view(rhs);
  return tmp;
}
LIBC_INLINE LIBC_STRING_CONSTEXPR string operator+(string &&lhs,
                                                   const char *rhs) {
  lhs += string_view(rhs);
  return cpp::move(lhs);
}
LIBC_INLINE LIBC_STRING_CONSTEXPR string operator+(const char *lhs,
                                                   const string &rhs) {
  string tmp(lhs);
  tmp += rhs;
  return tmp;
}
LIBC_INLINE LIBC_STRING_CONSTEXPR string operator+(const string &lhs,
                                                   char rhs) {
  string tmp(lhs);
  tmp.push_back(rhs);
  return tmp;
}
LIBC_INLINE LIBC_STRING_CONSTEXPR string operator+(string &&lhs, char rhs) {
  lhs.push_back(rhs);
  return cpp::move(lhs);
}
LIBC_INLINE LIBC_STRING_CONSTEXPR string operator+(char lhs,
                                                   const string &rhs) {
  string tmp(1, lhs);
  tmp += rhs;
  return tmp;
}

namespace internal {
template <typename T> LIBC_INLINE string to_dec_string(T value) {
  const IntegerToString<T> buffer(value);
  return string(buffer.view());
}
} // namespace internal

LIBC_INLINE string to_string(int value) {
  return internal::to_dec_string<int>(value);
}
LIBC_INLINE string to_string(long value) {
  return internal::to_dec_string<long>(value);
}
LIBC_INLINE string to_string(long long value) {
  return internal::to_dec_string<long long>(value);
}
LIBC_INLINE string to_string(unsigned value) {
  return internal::to_dec_string<unsigned>(value);
}
LIBC_INLINE string to_string(unsigned long value) {
  return internal::to_dec_string<unsigned long>(value);
}
LIBC_INLINE string to_string(unsigned long long value) {
  return internal::to_dec_string<unsigned long long>(value);
}

#if defined(__clang__)
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wuser-defined-literals"
#elif defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wliteral-suffix"
#endif

inline namespace literals {
inline namespace string_literals {

LIBC_INLINE LIBC_STRING_CONSTEXPR string operator""s(const char *str,
                                                     size_t len) {
  return string(str, len);
}

} // namespace string_literals
} // namespace literals

#if defined(__clang__)
#pragma clang diagnostic pop
#elif defined(__GNUC__)
#pragma GCC diagnostic pop
#endif

} // namespace cpp
} // namespace LIBC_NAMESPACE_DECL

#undef LIBC_STRING_CONSTEXPR

#endif // LLVM_LIBC_SRC___SUPPORT_CPP_STRING_H
