//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_LIBC_SRC___SUPPORT_ELFLDLTL_INTERNAL_DIAGNOSTICS_PRINTF_H
#define LLVM_LIBC_SRC___SUPPORT_ELFLDLTL_INTERNAL_DIAGNOSTICS_PRINTF_H

#include "src/__support/macros/attributes.h"
#include "src/__support/macros/config.h"
#include "hdr/inttypes_macros.h"

#include "src/__support/CPP/concepts.h"
#include "src/__support/CPP/string_view.h"
#include "src/__support/CPP/tuple.h"
#include "src/__support/CPP/type_traits.h"
#include "src/__support/CPP/string.h"
#include "src/__support/CPP/utility.h"

#include "src/__support/elfldltl/constants.h"
#include "src/__support/elfldltl/internal/const-string.h"

namespace LIBC_NAMESPACE_DECL {
namespace elfldltl {

using namespace cpp::literals;

template <typename T, bool Swap>
class UnsignedField;

template <typename T, bool Swap>
class SignedField;

template <typename T>
struct FileOffset;

template <typename T>
struct FileAddress;

class SymbolName;

namespace internal {

// This only exists to be specialized.  The interface is shown here.
template <typename T>
struct PrintfType {
  // The default template also handles other unsigned types that are the
  // same size as one of the uintNN_t types but a different type, which
  // just get widened to uint64_t.  Likewise for signed types to int64_t.
  static_assert(cpp::is_integral_v<T>, "missing specialization");

  using IntegerType = cpp::conditional_t<cpp::is_signed_v<T>, int64_t, uint64_t>;

  LIBC_INLINE consteval PrintfType() = default;

  // The call operator returns a printf format string.
  LIBC_INLINE static consteval cpp::string format() {
    if constexpr (cpp::is_signed_v<T>) {
      return " %" PRId64;
    } else {
      return " %" PRIu64;
    }
  }

  // This is a function of T that returns a std::tuple<...> of the arguments to
  // pass to printf corresponding to that format string.
  LIBC_INLINE static constexpr auto arguments(IntegerType arg) { return cpp::make_tuple(arg); }
};

template <typename T>
struct PrintfType<T&> : public PrintfType<T> {};

template <typename T>
struct PrintfType<const T&> : public PrintfType<T> {};

template <typename T>
struct PrintfType<T&&> : public PrintfType<T> {};

template <>
struct PrintfType<uint8_t> {
  LIBC_INLINE static consteval cpp::string format() { return " %" PRIu8; }
  LIBC_INLINE static constexpr auto arguments(uint8_t arg) { return cpp::make_tuple(arg); }
};

template <>
struct PrintfType<uint16_t> {
  LIBC_INLINE static consteval cpp::string format() { return " %" PRIu16; }
  LIBC_INLINE static constexpr auto arguments(uint16_t arg) { return cpp::make_tuple(arg); }
};

template <>
struct PrintfType<uint32_t> {
  LIBC_INLINE static consteval cpp::string format() { return " %" PRIu32; }
  LIBC_INLINE static constexpr auto arguments(uint32_t arg) { return cpp::make_tuple(arg); }
};

template <>
struct PrintfType<int8_t> {
  LIBC_INLINE static consteval cpp::string format() { return " %" PRId8; }
  LIBC_INLINE static constexpr auto arguments(int8_t arg) { return cpp::make_tuple(arg); }
};

template <>
struct PrintfType<int16_t> {
  LIBC_INLINE static consteval cpp::string format() { return " %" PRId16; }
  LIBC_INLINE static constexpr auto arguments(int16_t arg) { return cpp::make_tuple(arg); }
};

template <>
struct PrintfType<int32_t> {
  LIBC_INLINE static consteval cpp::string format() { return " %" PRId32; }
  LIBC_INLINE static constexpr auto arguments(int32_t arg) { return cpp::make_tuple(arg); }
};

// A field.h type will implicitly convert to its underlying integer type, which
// is is why diagnostics-ostream.h doesn't need to define operator<< for them.
// But the generic definition (for uint64_t and equivalents) and the
// specializations for integer types intentionally don't work as template
// instantiations for just any type convertible to their respective integer
// types, because we don't want to use them for signed integer types.
template <typename T, bool Swap>
struct PrintfType<UnsignedField<T, Swap>> : public PrintfType<T> {};

template <typename T, bool Swap>
struct PrintfType<SignedField<T, Swap>> : public PrintfType<cpp::make_signed_t<T>> {};

template <typename T>
struct FormatFor {
  using Type = T;
  cpp::string string;
};

template <typename T, class First, class... Rest>
LIBC_INLINE consteval cpp::string pick(First first, Rest... rest) {
  if constexpr (cpp::same_as<T, typename First::Type>) {
    return first.string;
  } else {
    static_assert(sizeof...(Rest) > 0, "missing type?");
    return pick<T>(rest...);
  }
}

template <typename T>
LIBC_INLINE consteval cpp::string printf_hex_format_string_for_type() {
  return " %#"s + pick<T>(                                  //
                      FormatFor<uint8_t>(PRIx8),            //
                      FormatFor<uint16_t>(PRIx16),          //
                      FormatFor<uint32_t>(PRIx32),          //
                      FormatFor<uint64_t>(PRIx64),          //
                      FormatFor<unsigned char>("hhx"),      //
                      FormatFor<unsigned short int>("hx"),  //
                      FormatFor<unsigned int>("x"),         //
                      FormatFor<unsigned long int>("lx"),   //
                      FormatFor<unsigned long long int>("llx"));
}

// This handles string literals.  It could fold them into the format
// string, but that would require doubling any '%' inside.
template <size_t N>
struct PrintfType<const char (&)[N]> {
  LIBC_INLINE static consteval cpp::string format() { return "%s"; }
  LIBC_INLINE static constexpr auto arguments(const char (&str)[N]) { return cpp::forward_as_tuple(str); }
};

template <>
struct PrintfType<const char*> {
  LIBC_INLINE static consteval cpp::string format() { return "%s"; }
  LIBC_INLINE static constexpr auto arguments(const char* str) { return cpp::make_tuple(str); }
};

// This is specialized on its const& type because it's not copyable.
template <typename CharT, class Traits>
struct PrintfType<const ConstString<CharT, Traits>&> {
  static_assert(cpp::same_as<CharT, char>,
                "PrintfDiagnosticsReport doesn't support non-char instantiations of ConstString");
  static_assert(cpp::same_as<Traits, cpp::string_view::traits_type>,
                "PrintfDiagnosticsReport doesn't support special instantiations of ConstString");
  LIBC_INLINE static consteval cpp::string format() { return "%s"; }
  LIBC_INLINE static constexpr auto arguments(const ConstString<CharT, Traits>& str) {
    return cpp::make_tuple(str.c_str());
  }
};

template <>
struct PrintfType<cpp::string_view> {
  LIBC_INLINE static consteval cpp::string format() { return "%.*s"; }
  LIBC_INLINE static constexpr auto arguments(cpp::string_view str) {
    return cpp::make_tuple(static_cast<int>(str.size()), str.data());
  }
};

template <>
struct PrintfType<SymbolName> : public PrintfType<cpp::string_view> {};

template <typename T>
struct PrintfType<FileOffset<T>> {
  LIBC_INLINE static consteval cpp::string format() {
    return " at file offset"s + printf_hex_format_string_for_type<T>();
  }
  LIBC_INLINE static constexpr auto arguments(FileOffset<T> arg) { return cpp::make_tuple(*arg); }
};

template <typename T>
struct PrintfType<FileAddress<T>> {
  LIBC_INLINE static consteval cpp::string format() {
    return " at relative address"s + printf_hex_format_string_for_type<T>();
  }
  LIBC_INLINE static constexpr auto arguments(FileAddress<T> arg) { return cpp::make_tuple(*arg); }
};

template <>
struct PrintfType<ElfMachine> {
  LIBC_INLINE static consteval cpp::string format() { return "%.*s (%#" PRIx16 ")"; }
  LIBC_INLINE static constexpr auto arguments(ElfMachine machine) {
    cpp::string_view name = elf_machine_name(machine);
    return cpp::make_tuple(static_cast<int>(name.size()), name.data(),
                           static_cast<uint16_t>(machine));
  }
};

// This concatenates them all together in a mandatory constexpr context so the
// whole format string becomes effectively a single string literal.
template <typename... T>
LIBC_INLINE_VAR constexpr ConstString PRINTF_FORMAT{[] {  //
  return (cpp::string{} + ... + PrintfType<T>::format());
}};

// Calls printer("format string", ...) with arguments corresponding to
// prefix..., args... (each prefix argument and each later argument might
// produce multiple arguments to printer).
template <typename Printer, typename... Prefix, typename... Args>
LIBC_INLINE constexpr void printf(Printer&& printer, cpp::tuple<Prefix...> prefix, Args&&... args) {
  constexpr auto PRINTER_ARGS = [](auto&&... args) {
    constexpr const char* FORMAT = PRINTF_FORMAT<decltype(args)...>.c_str();
    constexpr auto ARG_TUPLE = [](auto&& arg) {
      using T = decltype(arg);
      return PrintfType<T>::arguments(cpp::forward<T>(arg));
    };
    return cpp::tuple_cat(cpp::make_tuple(FORMAT),
                          ARG_TUPLE(cpp::forward<decltype(args)>(args))...);
  };
  cpp::apply(
      cpp::forward<Printer>(printer),
      cpp::apply(PRINTER_ARGS, cpp::tuple_cat(cpp::move(prefix),
                                              cpp::forward_as_tuple(cpp::forward<Args>(args)...))));
}

}  // namespace internal
}  // namespace elfldltl
} // namespace LIBC_NAMESPACE_DECL

#endif // LLVM_LIBC_SRC___SUPPORT_ELFLDLTL_INTERNAL_DIAGNOSTICS_PRINTF_H
