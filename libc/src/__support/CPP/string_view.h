//===-- Standalone implementation std::string_view --------------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_LIBC_SRC___SUPPORT_CPP_STRING_VIEW_H
#define LLVM_LIBC_SRC___SUPPORT_CPP_STRING_VIEW_H

#include "src/__support/CPP/iterator.h"
#include "src/__support/CPP/limits.h"
#include "src/__support/common.h"
#include "src/__support/macros/config.h"

#include <stddef.h>

namespace LIBC_NAMESPACE_DECL {
namespace cpp {

template <typename CharT> struct char_traits {
  using char_type = CharT;

  LIBC_INLINE static constexpr void assign(CharT &c1,
                                           const CharT &c2) noexcept {
    c1 = c2;
  }

  LIBC_INLINE static constexpr bool eq(CharT c1, CharT c2) noexcept {
    return c1 == c2;
  }

  LIBC_INLINE static constexpr bool lt(CharT c1, CharT c2) noexcept {
    if constexpr (sizeof(CharT) == 1)
      return static_cast<unsigned char>(c1) < static_cast<unsigned char>(c2);
    else
      return c1 < c2;
  }

  LIBC_INLINE static constexpr int compare(const CharT *s1, const CharT *s2,
                                           size_t n) {
    for (size_t i = 0; i < n; ++i) {
      if (!eq(s1[i], s2[i]))
        return lt(s1[i], s2[i]) ? -1 : 1;
    }
    return 0;
  }

  LIBC_INLINE static constexpr size_t length(const CharT *s) {
    size_t len = 0;
    while (!eq(s[len], CharT{0}))
      ++len;
    return len;
  }

  LIBC_INLINE static constexpr const CharT *find(const CharT *s, size_t n,
                                                 const CharT &a) {
    for (size_t i = 0; i < n; ++i)
      if (eq(s[i], a))
        return s + i;
    return nullptr;
  }

  LIBC_INLINE static constexpr CharT *copy(CharT *dest, const CharT *src,
                                           size_t n) {
    for (size_t i = 0; i < n; ++i)
      dest[i] = src[i];
    return dest;
  }

  LIBC_INLINE static constexpr CharT *move(CharT *dest, const CharT *src,
                                           size_t n) {
    if (dest < src) {
      for (size_t i = 0; i < n; ++i)
        dest[i] = src[i];
    } else if (dest > src) {
      for (size_t i = n; i > 0; --i)
        dest[i - 1] = src[i - 1];
    }
    return dest;
  }

  LIBC_INLINE static constexpr CharT *assign(CharT *s, size_t n, CharT a) {
    for (size_t i = 0; i < n; ++i)
      s[i] = a;
    return s;
  }
};

template <typename CharT, typename Traits = char_traits<CharT>>
class basic_string_view;

using string_view = basic_string_view<char>;
using wstring_view = basic_string_view<wchar_t>;

// This is a very simple alternate of the std::basic_string_view class template.
// There is no bounds check performed in any of the methods. The callers are
// expected to do the checks before invoking the methods.
template <typename CharT, typename Traits> class basic_string_view {
private:
  const CharT *Data;
  size_t Len;

  LIBC_INLINE static constexpr size_t min(size_t A, size_t B) {
    return A <= B ? A : B;
  }

  LIBC_INLINE static constexpr int compareN(const CharT *Lhs, const CharT *Rhs,
                                            size_t Length) {
    return Traits::compare(Lhs, Rhs, Length);
  }

  LIBC_INLINE static constexpr size_t length(const CharT *Str) {
    return Traits::length(Str);
  }

  LIBC_INLINE constexpr bool equals(basic_string_view Other) const {
    return (Len == Other.Len && compareN(Data, Other.Data, Other.Len) == 0);
  }

public:
  using traits_type = Traits;
  using value_type = CharT;
  using size_type = size_t;
  using difference_type = ptrdiff_t;
  using pointer = CharT *;
  using const_pointer = const CharT *;
  using reference = CharT &;
  using const_reference = const CharT &;
  using const_iterator = const CharT *;
  using iterator = const_iterator;
  using const_reverse_iterator = cpp::reverse_iterator<const_iterator>;
  using reverse_iterator = const_reverse_iterator;

  // special value equal to the maximum value representable by the type
  // size_type.
  LIBC_INLINE_VAR static constexpr size_t npos =
      cpp::numeric_limits<size_t>::max();

  LIBC_INLINE constexpr basic_string_view() : Data(nullptr), Len(0) {}

  LIBC_INLINE constexpr basic_string_view(const basic_string_view &) = default;
  LIBC_INLINE constexpr basic_string_view &
  operator=(const basic_string_view &) = default;

  basic_string_view(nullptr_t) = delete;

  // Assumes Str is a null-terminated string. The length of the string does
  // not include the terminating null character.
  LIBC_INLINE constexpr basic_string_view(const CharT *Str)
      : Data(Str), Len(Str ? length(Str) : 0) {}

  // Preconditions: [Str, Str + N) is a valid range.
  LIBC_INLINE constexpr basic_string_view(const CharT *Str, size_t N)
      : Data(Str), Len(N) {}

  template <
      typename It, typename End,
      enable_if_t<is_same_v<It, const CharT *> || is_same_v<It, CharT *>, int> =
          0,
      enable_if_t<is_same_v<End, const CharT *> || is_same_v<End, CharT *>,
                  int> = 0>
  LIBC_INLINE constexpr basic_string_view(It first, End last)
      : Data(first), Len(static_cast<size_t>(last - first)) {}

  LIBC_INLINE constexpr const CharT *data() const { return Data; }

  LIBC_INLINE constexpr size_t size() const { return Len; }
  LIBC_INLINE constexpr size_t length() const { return Len; }

  LIBC_INLINE constexpr bool empty() const { return Len == 0; }

  LIBC_INLINE constexpr const CharT *begin() const { return Data; }
  LIBC_INLINE constexpr const CharT *cbegin() const { return Data; }

  LIBC_INLINE constexpr const CharT *end() const { return Data + Len; }
  LIBC_INLINE constexpr const CharT *cend() const { return Data + Len; }

  LIBC_INLINE constexpr const_reverse_iterator rbegin() const {
    return const_reverse_iterator(end());
  }
  LIBC_INLINE constexpr const_reverse_iterator crbegin() const {
    return const_reverse_iterator(cend());
  }
  LIBC_INLINE constexpr const_reverse_iterator rend() const {
    return const_reverse_iterator(begin());
  }
  LIBC_INLINE constexpr const_reverse_iterator crend() const {
    return const_reverse_iterator(cbegin());
  }

  LIBC_INLINE constexpr const CharT &operator[](size_t Index) const {
    return Data[Index];
  }

  LIBC_INLINE constexpr int compare(basic_string_view Other) const {
    if (int Res = compareN(Data, Other.Data, min(Len, Other.Len)))
      return Res;
    if (Len == Other.Len)
      return 0;
    return Len < Other.Len ? -1 : 1;
  }

  LIBC_INLINE friend constexpr bool operator==(basic_string_view Lhs,
                                               basic_string_view Rhs) {
    return Lhs.equals(Rhs);
  }
  LIBC_INLINE friend constexpr bool operator!=(basic_string_view Lhs,
                                               basic_string_view Rhs) {
    return !(Lhs == Rhs);
  }
  LIBC_INLINE friend constexpr bool operator<(basic_string_view Lhs,
                                              basic_string_view Rhs) {
    return Lhs.compare(Rhs) == -1;
  }
  LIBC_INLINE friend constexpr bool operator<=(basic_string_view Lhs,
                                               basic_string_view Rhs) {
    return Lhs.compare(Rhs) != 1;
  }
  LIBC_INLINE friend constexpr bool operator>(basic_string_view Lhs,
                                              basic_string_view Rhs) {
    return Lhs.compare(Rhs) == 1;
  }
  LIBC_INLINE friend constexpr bool operator>=(basic_string_view Lhs,
                                               basic_string_view Rhs) {
    return Lhs.compare(Rhs) != -1;
  }

  LIBC_INLINE constexpr void remove_prefix(size_t N) {
    Len -= N;
    Data += N;
  }

  LIBC_INLINE constexpr void remove_suffix(size_t N) { Len -= N; }

  LIBC_INLINE constexpr void swap(basic_string_view &Other) noexcept {
    const CharT *TmpData = Data;
    size_t TmpLen = Len;
    Data = Other.Data;
    Len = Other.Len;
    Other.Data = TmpData;
    Other.Len = TmpLen;
  }

  LIBC_INLINE constexpr size_t copy(CharT *Dest, size_t Count,
                                    size_t Pos = 0) const {
    Pos = min(Pos, Len);
    size_t CopyLen = min(Count, Len - Pos);
    Traits::copy(Dest, Data + Pos, CopyLen);
    return CopyLen;
  }

  LIBC_INLINE constexpr bool starts_with(basic_string_view Prefix) const {
    return Len >= Prefix.Len && compareN(Data, Prefix.Data, Prefix.Len) == 0;
  }

  LIBC_INLINE constexpr bool starts_with(const CharT Prefix) const {
    return !empty() && Traits::eq(front(), Prefix);
  }

  LIBC_INLINE constexpr bool starts_with(const CharT *Prefix) const {
    return starts_with(basic_string_view(Prefix));
  }

  LIBC_INLINE constexpr bool ends_with(const CharT Suffix) const {
    return !empty() && Traits::eq(back(), Suffix);
  }

  LIBC_INLINE constexpr bool ends_with(basic_string_view Suffix) const {
    return Len >= Suffix.Len &&
           compareN(end() - Suffix.Len, Suffix.Data, Suffix.Len) == 0;
  }

  LIBC_INLINE constexpr bool ends_with(const CharT *Suffix) const {
    return ends_with(basic_string_view(Suffix));
  }

  LIBC_INLINE constexpr basic_string_view substr(size_t Start = 0,
                                                 size_t N = npos) const {
    Start = min(Start, Len);
    return basic_string_view(Data + Start, min(N, Len - Start));
  }

  LIBC_INLINE constexpr const CharT &front() const { return Data[0]; }

  LIBC_INLINE constexpr const CharT &back() const { return Data[Len - 1]; }

  LIBC_INLINE constexpr size_t find(basic_string_view Str,
                                    size_t From = 0) const {
    if (From > Len || Str.Len > Len - From)
      return npos;
    if (Str.Len == 0)
      return From;
    for (size_t Pos = From; Pos <= Len - Str.Len; ++Pos)
      if (compareN(Data + Pos, Str.Data, Str.Len) == 0)
        return Pos;
    return npos;
  }

  LIBC_INLINE constexpr size_t find(CharT c, size_t From = 0) const {
    return find_first_of(c, From);
  }

  LIBC_INLINE constexpr size_t find(const CharT *Str, size_t From = 0) const {
    return find(basic_string_view(Str), From);
  }

  LIBC_INLINE constexpr size_t rfind(basic_string_view Str,
                                     size_t Pos = npos) const {
    if (Str.Len > Len)
      return npos;
    size_t Start = min(Pos, Len - Str.Len);
    if (Str.Len == 0)
      return Start;
    for (size_t I = Start + 1; I > 0; --I)
      if (compareN(Data + (I - 1), Str.Data, Str.Len) == 0)
        return I - 1;
    return npos;
  }

  LIBC_INLINE constexpr size_t rfind(CharT c, size_t Pos = npos) const {
    return find_last_of(c, Pos);
  }

  LIBC_INLINE constexpr size_t rfind(const CharT *Str,
                                     size_t Pos = npos) const {
    return rfind(basic_string_view(Str), Pos);
  }

  LIBC_INLINE constexpr size_t find_first_of(const CharT c,
                                             size_t From = 0) const {
    for (size_t Pos = From; Pos < size(); ++Pos)
      if (Traits::eq((*this)[Pos], c))
        return Pos;
    return npos;
  }

  LIBC_INLINE constexpr size_t find_first_of(basic_string_view Chars,
                                             size_t From = 0) const {
    for (size_t Pos = From; Pos < size(); ++Pos)
      if (Chars.find_first_of((*this)[Pos]) != npos)
        return Pos;
    return npos;
  }

  LIBC_INLINE constexpr size_t find_last_of(const CharT c,
                                            size_t End = npos) const {
    End = End >= size() ? size() : End + 1;
    for (; End > 0; --End)
      if (Traits::eq((*this)[End - 1], c))
        return End - 1;
    return npos;
  }

  LIBC_INLINE constexpr size_t find_last_of(basic_string_view Chars,
                                            size_t End = npos) const {
    End = End >= size() ? size() : End + 1;
    for (; End > 0; --End)
      if (Chars.find_first_of((*this)[End - 1]) != npos)
        return End - 1;
    return npos;
  }

  LIBC_INLINE constexpr size_t find_last_not_of(const CharT c,
                                                size_t end = npos) const {
    end = end >= size() ? size() : end + 1;
    for (; end > 0; --end)
      if (!Traits::eq((*this)[end - 1], c))
        return end - 1;
    return npos;
  }

  LIBC_INLINE constexpr size_t find_first_not_of(const CharT c,
                                                 size_t From = 0) const {
    for (size_t Pos = From; Pos < size(); ++Pos)
      if (!Traits::eq((*this)[Pos], c))
        return Pos;
    return npos;
  }

  LIBC_INLINE constexpr bool contains(CharT c) const {
    return find_first_of(c) != npos;
  }

  LIBC_INLINE constexpr bool contains(basic_string_view Sub) const {
    return find(Sub) != npos;
  }

  LIBC_INLINE constexpr bool contains(const CharT *Sub) const {
    return find(Sub) != npos;
  }
};

#if defined(__clang__)
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wuser-defined-literals"
#elif defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wliteral-suffix"
#endif

inline namespace literals {
inline namespace string_view_literals {

LIBC_INLINE constexpr string_view operator""sv(const char *str,
                                               size_t len) noexcept {
  return string_view(str, len);
}

LIBC_INLINE constexpr wstring_view operator""sv(const wchar_t *str,
                                                size_t len) noexcept {
  return wstring_view(str, len);
}

} // namespace string_view_literals
} // namespace literals

#if defined(__clang__)
#pragma clang diagnostic pop
#elif defined(__GNUC__)
#pragma GCC diagnostic pop
#endif

} // namespace cpp
} // namespace LIBC_NAMESPACE_DECL

#endif // LLVM_LIBC_SRC___SUPPORT_CPP_STRING_VIEW_H
