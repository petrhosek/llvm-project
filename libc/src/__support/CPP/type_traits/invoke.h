//===-- invoke and is_invocable type_traits ---------------------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_LIBC_SRC___SUPPORT_CPP_TYPE_TRAITS_INVOKE_H
#define LLVM_LIBC_SRC___SUPPORT_CPP_TYPE_TRAITS_INVOKE_H

#include "src/__support/CPP/type_traits/always_false.h"
#include "src/__support/CPP/type_traits/bool_constant.h"
#include "src/__support/CPP/type_traits/decay.h"
#include "src/__support/CPP/type_traits/enable_if.h"
#include "src/__support/CPP/type_traits/false_type.h"
#include "src/__support/CPP/type_traits/is_base_of.h"
#include "src/__support/CPP/type_traits/is_convertible.h"
#include "src/__support/CPP/type_traits/is_function.h"
#include "src/__support/CPP/type_traits/is_pointer.h"
#include "src/__support/CPP/type_traits/is_same.h"
#include "src/__support/CPP/type_traits/is_void.h"
#include "src/__support/CPP/type_traits/true_type.h"
#include "src/__support/CPP/type_traits/void_t.h"
#include "src/__support/CPP/utility/declval.h"
#include "src/__support/CPP/utility/forward.h"
#include "src/__support/macros/attributes.h"
#include "src/__support/macros/config.h"

namespace LIBC_NAMESPACE_DECL {
namespace cpp {

template <class T> class reference_wrapper;

namespace detail {

template <class T> struct is_reference_wrapper : false_type {};
template <class U>
struct is_reference_wrapper<reference_wrapper<U>> : true_type {};

template <class FunctionPtrType> struct invoke_dispatcher {
  template <class T, class... Args>
  LIBC_INLINE static constexpr auto call(T &&fun, Args &&...args)
      -> decltype(cpp::forward<T>(fun)(cpp::forward<Args>(args)...)) {
    return cpp::forward<T>(fun)(cpp::forward<Args>(args)...);
  }
};

template <class Class, class MemberType>
struct invoke_dispatcher<MemberType Class::*> {
  using MemberPtrType = MemberType Class::*;

  // Member function pointer on object/derived reference.
  template <class T, class... Args, class DecayT = cpp::decay_t<T>,
            cpp::enable_if_t<cpp::is_function_v<MemberType> &&
                                 cpp::is_base_of_v<Class, DecayT>,
                             int> = 0>
  LIBC_INLINE static constexpr auto call(MemberPtrType mem, T &&t1,
                                         Args &&...args)
      -> decltype((cpp::forward<T>(t1).*mem)(cpp::forward<Args>(args)...)) {
    return (cpp::forward<T>(t1).*mem)(cpp::forward<Args>(args)...);
  }

  // Member function pointer on reference_wrapper.
  template <class T, class... Args, class DecayT = cpp::decay_t<T>,
            cpp::enable_if_t<cpp::is_function_v<MemberType> &&
                                 !cpp::is_base_of_v<Class, DecayT> &&
                                 is_reference_wrapper<DecayT>::value,
                             int> = 0>
  LIBC_INLINE static constexpr auto call(MemberPtrType mem, T &&t1,
                                         Args &&...args)
      -> decltype((t1.get().*mem)(cpp::forward<Args>(args)...)) {
    return (t1.get().*mem)(cpp::forward<Args>(args)...);
  }

  // Member function pointer on pointer / smart pointer.
  template <class T, class... Args, class DecayT = cpp::decay_t<T>,
            cpp::enable_if_t<cpp::is_function_v<MemberType> &&
                                 !cpp::is_base_of_v<Class, DecayT> &&
                                 !is_reference_wrapper<DecayT>::value,
                             int> = 0>
  LIBC_INLINE static constexpr auto call(MemberPtrType mem, T &&t1,
                                         Args &&...args)
      -> decltype(((*cpp::forward<T>(t1)).*mem)(cpp::forward<Args>(args)...)) {
    return ((*cpp::forward<T>(t1)).*mem)(cpp::forward<Args>(args)...);
  }

  // Member object pointer (0 extra arguments) on object/derived reference.
  template <class T, class DecayT = cpp::decay_t<T>,
            cpp::enable_if_t<!cpp::is_function_v<MemberType> &&
                                 cpp::is_base_of_v<Class, DecayT>,
                             int> = 0>
  LIBC_INLINE static constexpr auto call(MemberPtrType mem, T &&t1)
      -> decltype(cpp::forward<T>(t1).*mem) {
    return cpp::forward<T>(t1).*mem;
  }

  // Member object pointer (0 extra arguments) on reference_wrapper.
  template <class T, class DecayT = cpp::decay_t<T>,
            cpp::enable_if_t<!cpp::is_function_v<MemberType> &&
                                 !cpp::is_base_of_v<Class, DecayT> &&
                                 is_reference_wrapper<DecayT>::value,
                             int> = 0>
  LIBC_INLINE static constexpr auto call(MemberPtrType mem, T &&t1)
      -> decltype(t1.get().*mem) {
    return t1.get().*mem;
  }

  // Member object pointer (0 extra arguments) on pointer / smart pointer.
  template <class T, class DecayT = cpp::decay_t<T>,
            cpp::enable_if_t<!cpp::is_function_v<MemberType> &&
                                 !cpp::is_base_of_v<Class, DecayT> &&
                                 !is_reference_wrapper<DecayT>::value,
                             int> = 0>
  LIBC_INLINE static constexpr auto call(MemberPtrType mem, T &&t1)
      -> decltype((*cpp::forward<T>(t1)).*mem) {
    return (*cpp::forward<T>(t1)).*mem;
  }

  // Member callable-field pointer (>0 extra arguments, e.g. int
  // (*Class::*)(int) tested by type_traits_test.cpp).
  template <class T, class Arg0, class... Rest, class DecayT = cpp::decay_t<T>,
            cpp::enable_if_t<!cpp::is_function_v<MemberType> &&
                                 cpp::is_base_of_v<Class, DecayT>,
                             int> = 0>
  LIBC_INLINE static constexpr auto call(MemberPtrType mem, T &&t1, Arg0 &&arg0,
                                         Rest &&...rest)
      -> decltype((cpp::forward<T>(t1).*mem)(cpp::forward<Arg0>(arg0),
                                             cpp::forward<Rest>(rest)...)) {
    return (cpp::forward<T>(t1).*mem)(cpp::forward<Arg0>(arg0),
                                      cpp::forward<Rest>(rest)...);
  }
};

template <class Void, class Fn, class... Args>
struct is_invocable_impl : false_type {};

template <class Fn, class... Args>
struct is_invocable_impl<
    void_t<decltype(invoke_dispatcher<cpp::decay_t<Fn>>::call(
        cpp::declval<Fn>(), cpp::declval<Args>()...))>,
    Fn, Args...> : true_type {};

template <class Void, class R, class Fn, class... Args>
struct is_invocable_r_impl : false_type {};

template <class R, class Fn, class... Args>
struct is_invocable_r_impl<
    void_t<decltype(invoke_dispatcher<cpp::decay_t<Fn>>::call(
        cpp::declval<Fn>(), cpp::declval<Args>()...))>,
    R, Fn, Args...>
    : bool_constant<cpp::is_void_v<R> ||
                    cpp::is_convertible_v<
                        decltype(invoke_dispatcher<cpp::decay_t<Fn>>::call(
                            cpp::declval<Fn>(), cpp::declval<Args>()...)),
                        R>> {};

} // namespace detail

template <class Function, class... Args>
LIBC_INLINE constexpr auto invoke(Function &&fun, Args &&...args)
    -> decltype(detail::invoke_dispatcher<cpp::decay_t<Function>>::call(
        cpp::forward<Function>(fun), cpp::forward<Args>(args)...)) {
  return detail::invoke_dispatcher<cpp::decay_t<Function>>::call(
      cpp::forward<Function>(fun), cpp::forward<Args>(args)...);
}

template <class Fn, class... Args>
struct is_invocable : detail::is_invocable_impl<void, Fn, Args...> {};
template <class Fn, class... Args>
LIBC_INLINE_VAR constexpr bool is_invocable_v =
    is_invocable<Fn, Args...>::value;

template <class R, class Fn, class... Args>
struct is_invocable_r : detail::is_invocable_r_impl<void, R, Fn, Args...> {};
template <class R, class Fn, class... Args>
LIBC_INLINE_VAR constexpr bool is_invocable_r_v =
    is_invocable_r<R, Fn, Args...>::value;

} // namespace cpp
} // namespace LIBC_NAMESPACE_DECL

#endif // LLVM_LIBC_SRC___SUPPORT_CPP_TYPE_TRAITS_INVOKE_H
