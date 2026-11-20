//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_LIBC_SRC___SUPPORT_ELFLDLTL_SONAME_H
#define LLVM_LIBC_SRC___SUPPORT_ELFLDLTL_SONAME_H

#include "src/__support/macros/attributes.h"
#include "src/__support/macros/config.h"
#include "src/__support/libc_assert.h"
#include "hdr/stdint_proxy.h"
#include "src/__support/CPP/string_view.h"

#include "src/__support/elfldltl/abi-ptr.h"
#include "src/__support/elfldltl/gnu-hash.h"
#include "src/__support/elfldltl/layout.h"

namespace LIBC_NAMESPACE_DECL {
namespace elfldltl {

// This provides an optimized type for holding a DT_SONAME / DT_NEEDED string.
// It always hashes the string to make equality comparisons faster.
template <ElfApi Elf = Elf<>, AbiPtrTraitsApi<const char, Elf> AbiTraits = LocalAbiTraits>
class Soname {
 public:
  static LIBC_INLINE_VAR constexpr bool LOCAL = AbiPtrLocalTraitsApi<AbiTraits, const char, Elf>;

  LIBC_INLINE constexpr Soname() = default;

  LIBC_INLINE constexpr Soname(const Soname&) = default;

  LIBC_INLINE constexpr explicit Soname(cpp::string_view name)
    requires LOCAL
      : _name(name.data()), _size(static_cast<uint32_t>(name.size())), _hash(gnu_hash_string(name)) {
    LIBC_ASSERT(_size == name.size());
  }

  LIBC_INLINE constexpr Soname& operator=(const Soname&) noexcept = default;

  LIBC_INLINE constexpr Soname& operator=(cpp::string_view name) noexcept
    requires LOCAL
  {
    *this = Soname{name};
    return *this;
  }

  LIBC_INLINE constexpr cpp::string_view str() const
    requires LOCAL
  {
    return {_name.get(), _size};
  }

  // This can only be used if the std::string_view used in construction is
  // known to point to a NUL-terminated string, such as a string literal or a
  // DT_STRTAB entry.
  LIBC_INLINE constexpr const char* c_str() const
    requires LOCAL
  {
    LIBC_ASSERT(_name.get()[_size] == '\0');
    return _name.get();
  }

  // This is slightly different from str().copy() because it also includes the
  // '\0' terminator in the count of chars to be copied.  Hence it can return
  // up to size() + 1, not only up to size() like std::string_view::copy.
  LIBC_INLINE constexpr size_t copy(char* dest, size_t count, size_t pos = 0) const
    requires LOCAL
  {
    LIBC_ASSERT(_name.get()[_size] == '\0');
    size_t n = str().copy(dest, count, pos);
    if (n < count) {
      dest[n++] = '\0';
    }
    return n;
  }

  // This returns the size of a buffer sufficient for copy() not to truncate.
  LIBC_INLINE constexpr size_t copy_size() const { return _size + 1; }

  LIBC_INLINE constexpr bool empty() const { return _size == 0; }

  LIBC_INLINE constexpr uint32_t size() const { return _size; }

  LIBC_INLINE constexpr uint32_t hash() const { return _hash; }

  LIBC_INLINE constexpr bool operator==(const Soname& other) const
    requires LOCAL
  {
    return other._hash == _hash && other.str() == str();
  }

  LIBC_INLINE constexpr auto operator<=>(const Soname& other) const
    requires LOCAL
  {
    return str() <=> other.str();
  }

  // This returns a convenient unary predicate for using things such as
  // std::ranges::find_if or std::ranges::any_of across a range of things that
  // support operator==(const Soname&).
  LIBC_INLINE constexpr auto equal_to() const {
    return [self = *this](const auto& other) { return other == self; };
  }

 private:
  // This stores a pointer and 32-bit length directly rather than just using
  // std::string_view so that the whole object is still only two 64-bit words.
  // Crucially, both x86-64 and AArch64 ABIs pass and return trivial two-word
  // objects in registers but anything larger in memory, so this keeps passing
  // Soname as cheap as passing std::string_view.  This limits lengths to 4GiB,
  // which is far more than the practical limit.
  AbiPtr<const char, Elf, AbiTraits> _name;
  Elf::Word _size = 0;
  Elf::Word _hash = 0;

 public:
  // <lib/ld/remote-abi-transcriber.h> introspection API.  These aliases must
  // be public, but can't be defined lexically before the private: section that
  // declares the members; so this special public: section is at the end.

  using AbiLocal = Soname<Elf, LocalAbiTraits>;

  template <template <class...> class Template>
  using AbiBases = Template<>;

  template <template <auto...> class Template>
  using AbiMembers = Template<&Soname::_name, &Soname::_size, &Soname::_hash>;
};

inline namespace literals {

LIBC_INLINE consteval elfldltl::Soname<> operator""_soname(const char* str, size_t len) {
  return elfldltl::Soname<>{cpp::string_view{str, len}};
}

}  // namespace literals
}  // namespace elfldltl
} // namespace LIBC_NAMESPACE_DECL

// This is the API contract for standard C++ hash-based containers.
namespace LIBC_NAMESPACE_DECL {
namespace cpp {
template <class Elf, class AbiTraits>
struct hash<elfldltl::Soname<Elf, AbiTraits>> {
  LIBC_INLINE constexpr uint32_t operator()(const elfldltl::Soname<Elf, AbiTraits>& soname) const {
    return soname.hash();
  }
};
} // namespace cpp
} // namespace LIBC_NAMESPACE_DECL

#endif // LLVM_LIBC_SRC___SUPPORT_ELFLDLTL_SONAME_H
