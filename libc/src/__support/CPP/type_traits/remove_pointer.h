//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
///
/// \file
/// Pointer removal, volatility, and enum underlying_type traits.
///
//===----------------------------------------------------------------------===//

#ifndef LLVM_LIBC_SRC___SUPPORT_CPP_TYPE_TRAITS_REMOVE_POINTER_H
#define LLVM_LIBC_SRC___SUPPORT_CPP_TYPE_TRAITS_REMOVE_POINTER_H

#include "src/__support/CPP/type_traits/bool_constant.h"
#include "src/__support/CPP/type_traits/false_type.h"
#include "src/__support/CPP/type_traits/is_enum.h"
#include "src/__support/CPP/type_traits/true_type.h"
#include "src/__support/CPP/type_traits/type_identity.h"
#include "src/__support/macros/attributes.h"
#include "src/__support/macros/config.h"

namespace LIBC_NAMESPACE_DECL {
namespace cpp {

template <class T> struct is_volatile : false_type {};
template <class T> struct is_volatile<volatile T> : true_type {};
template <class T>
LIBC_INLINE_VAR constexpr bool is_volatile_v = is_volatile<T>::value;

template <class T> struct remove_pointer : type_identity<T> {};
template <class T> struct remove_pointer<T *> : type_identity<T> {};
template <class T> struct remove_pointer<T *const> : type_identity<T> {};
template <class T> struct remove_pointer<T *volatile> : type_identity<T> {};
template <class T>
struct remove_pointer<T *const volatile> : type_identity<T> {};
template <class T> using remove_pointer_t = typename remove_pointer<T>::type;

namespace detail {
template <class T, bool = is_enum_v<T>> struct underlying_type_impl {};
template <class T> struct underlying_type_impl<T, true> {
  using type = __underlying_type(T);
};
} // namespace detail

template <class T> struct underlying_type : detail::underlying_type_impl<T> {};
template <class T> using underlying_type_t = typename underlying_type<T>::type;

} // namespace cpp
} // namespace LIBC_NAMESPACE_DECL

#endif // LLVM_LIBC_SRC___SUPPORT_CPP_TYPE_TRAITS_REMOVE_POINTER_H
