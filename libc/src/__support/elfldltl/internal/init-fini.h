//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_LIBC_SRC___SUPPORT_ELFLDLTL_INTERNAL_INIT_FINI_H
#define LLVM_LIBC_SRC___SUPPORT_ELFLDLTL_INTERNAL_INIT_FINI_H

#include "src/__support/macros/attributes.h"
#include "src/__support/macros/config.h"
#include "src/__support/CPP/concepts.h"
#include "src/__support/CPP/ranges.h"
#include "src/__support/CPP/type_traits.h"
#include "src/__support/CPP/utility.h"

namespace LIBC_NAMESPACE_DECL {
namespace elfldltl::internal {

// This is instantiated with a function type solely to be partially
// specialized as the means of getting that type's argument list into a
// parameter pack.  By having the precise argument signature unpacked as the
// call signature of operator(), arguments are handled at call sites entirely
// like arguments in a call site using the function pointer type directly.
// If instead it just defined operator()(auto&&...), then all the things like
// interpreting literals as particular integer types, or {...} as an implicit
// constructor for the given type, would not work the same way.
template <typename F>
  requires cpp::is_function_v<F>
struct SignatureOf;

template <typename R, typename... Args>
struct SignatureOf<R(Args...)> {
  // Instantiate Template with the argument types.
  template <template <typename...> class Template>
  using Arguments = Template<Args...>;

  // Instantiate Template with the return type and argument types.
  template <template <typename, typename...> class Template>
  using Invoke = Template<R, Args...>;

  // Just the return type, same as std::invoke_result_t<F, Args...>.
  using Result = R;
  static_assert(cpp::same_as<Result, cpp::invoke_result_t<R(Args...), Args...>>);
};

// Certain attributes are importantly part of the function type, and thus
// part of the function pointer type.  This matters a lot for attributes that
// control the calling convention and so forth.  So the actual call is always
// made via the function pointer type F that the explicit template parameter
// specified.  F needs to be decomposed into R(Args...) so that Args... is
// available as a parameter pack.  Two issues arise when F has attributes:
//
//  * F is not the same as R(Args...), it's actually R(Args...) [[...]] so
//    the operator()(Args...) implementation's actual call better use `F*`
//    and not `(R*)(Args...)`.  This is not an issue here because the inner
//    template is instantiated on the range type whose range_value_t is the
//    correct `F*`.  The `R(Args...)` _type_ is not used anywhere, just the
//    `Args...` _pack_.
//
//  * Partial specialization matching doesn't have a way to ignore the
//    attributes.  The partial specialization `R(Args...)` does _not_ match
//    some `R(Args...) [[Attrs...]]` and there's no way to spell that kind of
//    matching generically.  Attributes can be stripped via partial template
//    specialization, by only individual known ones.  (The same is true of
//    qualifiers, but the set of qualifiers is known and fixed; and the
//    tedium has been implemented already with std::remove_cv_t and such.)
//
// Unfortunately, thus each attribute that might be part of an F type must be
// handled here individually.  If the compiler ignores an attribute it
// doesn't grok as meaningful for a function type, then it will diagnose an
// error for a partial specialization using it as being redundant.
#ifdef __clang__
template <typename R, typename... Args>
struct SignatureOf<R(Args...) [[clang::cfi_unchecked_callee]]> : public SignatureOf<R(Args...)> {};
#endif

// Instantiated via SignatureOf<F>::Arguments.
template <typename... Args>
struct CallableWith {
  // Range adaptor adding callability with those argument types.
  template <cpp::ranges::input_range Range>
    requires cpp::invocable<cpp::ranges::range_value_t<Range>, Args...>
  struct CallableRange : public Range {
    LIBC_INLINE constexpr CallableRange() = default;
    LIBC_INLINE constexpr CallableRange(const CallableRange&) = default;
    LIBC_INLINE constexpr CallableRange(CallableRange&&) noexcept = default;

    LIBC_INLINE constexpr explicit CallableRange(cpp::convertible_to<Range> auto&& range)
        : Range(cpp::forward<decltype(range)>(range)) {}

    LIBC_INLINE constexpr CallableRange& operator=(const CallableRange&) = default;
    LIBC_INLINE constexpr CallableRange& operator=(CallableRange&&) noexcept = default;

    LIBC_INLINE constexpr void operator()(this auto&& funcs, Args... args) {
      static_assert(cpp::default_initializable<CallableRange> == cpp::default_initializable<Range>);
      static_assert(cpp::copyable<CallableRange> == cpp::copyable<Range>);
      static_assert(cpp::movable<CallableRange> == cpp::movable<Range>);
      for (auto&& func : funcs) {
        func(args...);
      }
    }
  };
};

// Range adaptor adding callability with the argument signature of F.
template <typename F, cpp::ranges::input_range R>
  requires cpp::is_function_v<F>
using CallableRange = SignatureOf<F>::template Arguments<CallableWith>::template CallableRange<R>;

// Used to perform std::invocable<...> via CallableWith.
template <typename T>
struct InvocableOn {
  template <typename... Args>
  using type = cpp::is_invocable<T, Args...>;
};

// Used to implement InvocableAsR<T, F> via SignatureOf<F>::Invoke.
template <typename T>
struct InvocableROn {
  template <typename R, typename... Args>
  LIBC_INLINE static consteval bool check() {
    if constexpr (!cpp::is_invocable_v<T, Args...>) {
      return false;
    } else if constexpr (cpp::is_void_v<R>) {
      return cpp::is_void_v<cpp::invoke_result_t<T, Args...>>;
    } else {
      return cpp::is_invocable_r_v<R, T, Args...>;
    }
  }

  template <typename R, typename... Args>
  using type = cpp::bool_constant<check<R, Args...>()>;
};

}  // namespace elfldltl::internal
} // namespace LIBC_NAMESPACE_DECL

#endif // LLVM_LIBC_SRC___SUPPORT_ELFLDLTL_INTERNAL_INIT_FINI_H
