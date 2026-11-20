//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_LIBC_SRC___SUPPORT_ELFLDLTL_FIELD_H
#define LLVM_LIBC_SRC___SUPPORT_ELFLDLTL_FIELD_H

#include "src/__support/macros/attributes.h"
#include "src/__support/macros/config.h"
#include "src/__support/CPP/bit.h"

#include "src/__support/CPP/cstddef.h"
#include "hdr/stdint_proxy.h"
#include "src/__support/CPP/type_traits.h"
#include "src/__support/CPP/utility.h"
#include "src/__support/CPP/array.h"

namespace LIBC_NAMESPACE_DECL {
namespace elfldltl {

// This wraps an unsigned integer type T, which might need byte-swapping.
// If kSwap is false, this is a fancy way to just define a plain integer.
// If kSwap is true, then assignments, extractions, and comparisons (only
// == and != are supported, not all inequalities) perform byte-swapping.
// The type is constexpr friendly and safely default (zero) constructible.
// But it's usually used only via a pointer to memory holding data from an
// ELF file or target process memory.
template <typename T, bool kSwap>
class UnsignedField;

// This is like UnsignedField but for signed integer types.
// Note that T is the corresponding unsigned integer type, not
// the signed integer type.  The SignedField<T> object behaves
// for implicit conversions like the signed integer type.

template <typename T, bool kSwap>
class SignedField;

template <typename T, bool kSwap>
class FieldStorage {
 public:
  using value_type = T;

  static_assert(cpp::is_integral_v<value_type>);
  static_assert(cpp::is_unsigned_v<value_type>);

  using Unsigned = FieldStorage<T, kSwap>;
  using Signed = SignedField<T, kSwap>;

  LIBC_INLINE constexpr FieldStorage() = default;

  LIBC_INLINE constexpr FieldStorage(const FieldStorage&) = default;

  LIBC_INLINE explicit constexpr FieldStorage(value_type x) : value(convert(x)) {}

  LIBC_INLINE explicit constexpr FieldStorage(cpp::array<cpp::byte, sizeof(value_type)> bytes)
      : value(convert(bytes)) {}

  LIBC_INLINE explicit constexpr FieldStorage(cpp::array<char, sizeof(value_type)> bytes)
      : value(convert(bytes)) {}

  LIBC_INLINE constexpr FieldStorage& operator=(const FieldStorage&) = default;

  LIBC_INLINE constexpr FieldStorage& operator=(value_type x) {
    value = convert(x);
    return *this;
  }

  LIBC_INLINE constexpr value_type get() const { return convert(value); }

 private:
  template <typename Byte>
    requires(sizeof(Byte) == 1)
  LIBC_INLINE static constexpr value_type convert(cpp::array<Byte, sizeof(value_type)> bytes) {
    auto [first, last] = [&bytes]() {
      if constexpr (cpp::endian::native == cpp::endian::little) {
        return cpp::make_pair(bytes.crbegin(), bytes.crend());
      } else if constexpr (cpp::endian::native == cpp::endian::big) {
        return cpp::make_pair(bytes.cbegin(), bytes.cend());
      }
    }();
    value_type x{};
    for (auto it = first; it != last; ++it) {
      x <<= 8;
      x |= cpp::bit_cast<uint8_t>(*it);
    }
    return x;
  }

  LIBC_INLINE static constexpr value_type convert(value_type val) {
    if constexpr (kSwap) {
      return cpp::byteswap(val);
    } else {
      return val;
    }
  }

  value_type value{};
};

template <typename T, bool kSwap>
class UnsignedField final : public FieldStorage<T, kSwap> {
 public:
  using Storage = FieldStorage<T, kSwap>;
  using typename Storage::value_type;

  using Storage::get;
  using Storage::Storage;

  LIBC_INLINE constexpr UnsignedField(const UnsignedField&) = default;

  // Allow implicit conversion.
  LIBC_INLINE constexpr UnsignedField(value_type x) : Storage{x} {}

  LIBC_INLINE constexpr UnsignedField& operator=(const UnsignedField&) = default;

  LIBC_INLINE constexpr UnsignedField& operator=(value_type x) {
    Storage::operator=(x);
    return *this;
  }

  LIBC_INLINE constexpr value_type operator()() const { return get(); }

  LIBC_INLINE constexpr operator value_type() const { return get(); }
};

template <typename T, bool kSwap>
class SignedField final : public FieldStorage<T, kSwap> {
 public:
  using Storage = FieldStorage<T, kSwap>;

  using value_type = cpp::make_signed_t<T>;

  using Storage::Storage;

  LIBC_INLINE constexpr SignedField(value_type value) : Storage{cpp::bit_cast<T>(value)} {}

  LIBC_INLINE constexpr SignedField(const SignedField&) = default;

  LIBC_INLINE constexpr SignedField& operator=(const SignedField&) = default;

  LIBC_INLINE constexpr SignedField& operator=(value_type x) {
    Storage::operator=(cpp::bit_cast<T>(x));
    return *this;
  }

  LIBC_INLINE constexpr value_type get() const { return cpp::bit_cast<value_type>(Storage::get()); }

  LIBC_INLINE constexpr value_type operator()() const { return get(); }

  LIBC_INLINE constexpr operator value_type() const { return get(); }
};

// This is like UnsignedField but for enum types defined with a specified
// underlying unsigned integer type.  The underlying type of the actual field
// to access (before possible byte-swapping) can be given as an explicit
// template argument if in case it differs from the enum's underlying type.
template <typename T, bool kSwap, typename Uint = cpp::underlying_type_t<T>>
class EnumField final {
 public:
  using value_type = T;
  static_assert(cpp::is_enum_v<value_type>);

  LIBC_INLINE constexpr EnumField() = default;

  LIBC_INLINE constexpr EnumField(const EnumField&) = default;

  LIBC_INLINE constexpr EnumField(value_type x) : value(static_cast<Uint>(x)) {}

  LIBC_INLINE constexpr EnumField& operator=(const EnumField&) = default;

  LIBC_INLINE constexpr EnumField& operator=(value_type x) {
    value = static_cast<Uint>(x);
    return *this;
  }

  LIBC_INLINE constexpr bool operator==(const EnumField& other) { return value == other.value; }
  LIBC_INLINE constexpr bool operator!=(const EnumField& other) { return value != other.value; }

  LIBC_INLINE constexpr bool operator==(value_type other) { return *this == EnumField{other}; }
  LIBC_INLINE constexpr bool operator!=(value_type other) { return *this != EnumField{other}; }

  LIBC_INLINE constexpr value_type get() const { return static_cast<value_type>(value.get()); }

  LIBC_INLINE constexpr value_type operator()() const { return get(); }

  LIBC_INLINE constexpr operator value_type() const { return get(); }

 private:
  UnsignedField<Uint, kSwap> value;
};

}  // namespace elfldltl
} // namespace LIBC_NAMESPACE_DECL

#endif // LLVM_LIBC_SRC___SUPPORT_ELFLDLTL_FIELD_H
