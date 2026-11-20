//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
///
/// \file
/// Extended constructibility, assignability, and common_type traits.
///
//===----------------------------------------------------------------------===//

#ifndef LLVM_LIBC_SRC___SUPPORT_CPP_TYPE_TRAITS_EXTENDED_TRAITS_H
#define LLVM_LIBC_SRC___SUPPORT_CPP_TYPE_TRAITS_EXTENDED_TRAITS_H

#include "src/__support/CPP/type_traits/add_lvalue_reference.h"
#include "src/__support/CPP/type_traits/add_rvalue_reference.h"
#include "src/__support/CPP/type_traits/bool_constant.h"
#include "src/__support/CPP/type_traits/conditional.h"
#include "src/__support/CPP/type_traits/false_type.h"
#include "src/__support/CPP/type_traits/is_constructible.h"
#include "src/__support/CPP/type_traits/is_function.h"
#include "src/__support/CPP/type_traits/is_trivially_constructible.h"
#include "src/__support/CPP/type_traits/remove_cv.h"
#include "src/__support/CPP/type_traits/true_type.h"
#include "src/__support/macros/attributes.h"
#include "src/__support/macros/config.h"

namespace LIBC_NAMESPACE_DECL {
namespace cpp {

template <class T> struct is_default_constructible : is_constructible<T> {};
template <class T>
LIBC_INLINE_VAR constexpr bool is_default_constructible_v =
    is_default_constructible<T>::value;

template <class T>
struct is_trivially_default_constructible : is_trivially_constructible<T> {};
template <class T>
LIBC_INLINE_VAR constexpr bool is_trivially_default_constructible_v =
    is_trivially_default_constructible<T>::value;

template <class T>
struct is_trivially_copy_constructible
    : is_trivially_constructible<T, add_lvalue_reference_t<const T>> {};
template <class T>
LIBC_INLINE_VAR constexpr bool is_trivially_copy_constructible_v =
    is_trivially_copy_constructible<T>::value;

template <class T>
struct is_trivially_move_constructible
    : is_trivially_constructible<T, add_rvalue_reference_t<T>> {};
template <class T>
LIBC_INLINE_VAR constexpr bool is_trivially_move_constructible_v =
    is_trivially_move_constructible<T>::value;

template <class T, class U>
struct is_trivially_assignable
    : bool_constant<__is_trivially_assignable(T, U)> {};
template <class T, class U>
LIBC_INLINE_VAR constexpr bool is_trivially_assignable_v =
    is_trivially_assignable<T, U>::value;

template <class T>
struct is_trivially_copy_assignable
    : is_trivially_assignable<add_lvalue_reference_t<T>,
                              add_lvalue_reference_t<const T>> {};
template <class T>
LIBC_INLINE_VAR constexpr bool is_trivially_copy_assignable_v =
    is_trivially_copy_assignable<T>::value;

template <class T>
struct is_trivially_move_assignable
    : is_trivially_assignable<add_lvalue_reference_t<T>,
                              add_rvalue_reference_t<T>> {};
template <class T>
LIBC_INLINE_VAR constexpr bool is_trivially_move_assignable_v =
    is_trivially_move_assignable<T>::value;

template <class T, class... Args>
struct is_nothrow_constructible
    : bool_constant<__is_nothrow_constructible(T, Args...)> {};
template <class T, class... Args>
LIBC_INLINE_VAR constexpr bool is_nothrow_constructible_v =
    is_nothrow_constructible<T, Args...>::value;

template <class T>
struct is_nothrow_default_constructible : is_nothrow_constructible<T> {};
template <class T>
LIBC_INLINE_VAR constexpr bool is_nothrow_default_constructible_v =
    is_nothrow_default_constructible<T>::value;

template <class T>
struct is_nothrow_copy_constructible
    : is_nothrow_constructible<T, add_lvalue_reference_t<const T>> {};
template <class T>
LIBC_INLINE_VAR constexpr bool is_nothrow_copy_constructible_v =
    is_nothrow_copy_constructible<T>::value;

template <class T>
struct is_nothrow_move_constructible
    : is_nothrow_constructible<T, add_rvalue_reference_t<T>> {};
template <class T>
LIBC_INLINE_VAR constexpr bool is_nothrow_move_constructible_v =
    is_nothrow_move_constructible<T>::value;

template <class T, class U>
struct is_nothrow_assignable : bool_constant<__is_nothrow_assignable(T, U)> {};
template <class T, class U>
LIBC_INLINE_VAR constexpr bool is_nothrow_assignable_v =
    is_nothrow_assignable<T, U>::value;

template <class T>
struct is_nothrow_copy_assignable
    : is_nothrow_assignable<add_lvalue_reference_t<T>,
                            add_lvalue_reference_t<const T>> {};
template <class T>
LIBC_INLINE_VAR constexpr bool is_nothrow_copy_assignable_v =
    is_nothrow_copy_assignable<T>::value;

template <class T>
struct is_nothrow_move_assignable
    : is_nothrow_assignable<add_lvalue_reference_t<T>,
                            add_rvalue_reference_t<T>> {};
template <class T>
LIBC_INLINE_VAR constexpr bool is_nothrow_move_assignable_v =
    is_nothrow_move_assignable<T>::value;

template <class T>
struct is_standard_layout : bool_constant<__is_standard_layout(T)> {};
template <class T>
LIBC_INLINE_VAR constexpr bool is_standard_layout_v =
    is_standard_layout<T>::value;

template <class T> struct is_empty : bool_constant<__is_empty(T)> {};
template <class T>
LIBC_INLINE_VAR constexpr bool is_empty_v = is_empty<T>::value;

namespace detail {
template <class T> struct is_member_ptr_helper : false_type {};
template <class T, class U>
struct is_member_ptr_helper<T U::*> : bool_constant<!is_function_v<T>> {};

template <class T> struct is_member_fn_ptr_helper : false_type {};
template <class T, class U>
struct is_member_fn_ptr_helper<T U::*> : bool_constant<is_function_v<T>> {};
} // namespace detail

template <class T>
struct is_member_object_pointer : detail::is_member_ptr_helper<remove_cv_t<T>> {
};
template <class T>
LIBC_INLINE_VAR constexpr bool is_member_object_pointer_v =
    is_member_object_pointer<T>::value;

template <class T>
struct is_member_function_pointer
    : detail::is_member_fn_ptr_helper<remove_cv_t<T>> {};
template <class T>
LIBC_INLINE_VAR constexpr bool is_member_function_pointer_v =
    is_member_function_pointer<T>::value;

template <class...> struct conjunction : true_type {};
template <class B1> struct conjunction<B1> : B1 {};
template <class B1, class... Bn>
struct conjunction<B1, Bn...>
    : conditional_t<bool(B1::value), conjunction<Bn...>, B1> {};
template <class... B>
LIBC_INLINE_VAR constexpr bool conjunction_v = conjunction<B...>::value;

template <class...> struct disjunction : false_type {};
template <class B1> struct disjunction<B1> : B1 {};
template <class B1, class... Bn>
struct disjunction<B1, Bn...>
    : conditional_t<bool(B1::value), B1, disjunction<Bn...>> {};
template <class... B>
LIBC_INLINE_VAR constexpr bool disjunction_v = disjunction<B...>::value;

template <class B> struct negation : bool_constant<!bool(B::value)> {};
template <class B>
LIBC_INLINE_VAR constexpr bool negation_v = negation<B>::value;

} // namespace cpp
} // namespace LIBC_NAMESPACE_DECL

#endif // LLVM_LIBC_SRC___SUPPORT_CPP_TYPE_TRAITS_EXTENDED_TRAITS_H
