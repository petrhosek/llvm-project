//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_LIBC_SRC___SUPPORT_ELFLDLTL_ALLOC_CHECKER_CONTAINER_H
#define LLVM_LIBC_SRC___SUPPORT_ELFLDLTL_ALLOC_CHECKER_CONTAINER_H

#include "src/__support/macros/attributes.h"
#include "src/__support/macros/config.h"
#include "src/__support/CPP/string_view.h"
#include "src/__support/CPP/utility.h"

#include "src/__support/alloc-checker.h"

namespace LIBC_NAMESPACE_DECL {
namespace elfldltl {

// Similar to elfldltl::StdContainer (see container.h), except
// AllocCheckerContainer leverages fbl::AllocChecker to check the allocations
// performed by the underlying type method. The string_view error parameter
// should contain a description of the allocation and is included in the
// diagnostics error message. The boolean return value indicates allocation
// success or failure. If allocation fails the Diagnostic's object's OutofMemory
// error is called.
template <template <typename, typename...> class C, typename... P>
struct AllocCheckerContainer {
  template <typename T>
  class Container : public C<T, P...> {
   public:
    using Base = C<T, P...>;

    using Base::Base;
    using typename Base::size_type;
    using typename Base::value_type;

    // Callers may use the base class methods with this container instance.
    using Base::insert;
    using Base::push_back;
    using Base::reserve;
    using Base::resize;

    LIBC_INLINE constexpr Container(Container&&) noexcept = default;

    LIBC_INLINE constexpr Container& operator=(Container&&) noexcept = default;

    template <class Diagnostics, typename U>
    LIBC_INLINE bool push_back(Diagnostics& diagnostics, cpp::string_view error, U&& value) {
      AllocChecker ac;
      Base::push_back(cpp::forward<U>(value), &ac);
      if (!ac) {
        diagnostics.out_of_memory(error, sizeof(value_type));
        return false;
      }
      return true;
    }

    template <class Diagnostics, typename U>
    LIBC_INLINE bool insert(Diagnostics& diagnostics, cpp::string_view error, size_type index, U&& value) {
      AllocChecker ac;
      Base::insert(index, cpp::forward<U>(value), &ac);
      if (!ac) {
        diagnostics.out_of_memory(error, sizeof(value_type));
        return false;
      }
      return true;
    }

    template <class Diagnostics>
    LIBC_INLINE bool reserve(Diagnostics& diagnostics, cpp::string_view error, size_type capacity) {
      AllocChecker ac;
      Base::reserve(capacity, &ac);
      if (!ac) {
        diagnostics.out_of_memory(error, capacity * sizeof(value_type));
        return false;
      }
      return true;
    }

    template <class Diagnostics>
    LIBC_INLINE bool resize(Diagnostics& diagnostics, cpp::string_view error, size_type size) {
      AllocChecker ac;
      Base::resize(size, &ac);
      if (!ac) {
        diagnostics.out_of_memory(error, size * sizeof(value_type));
        return false;
      }
      return true;
    }
  };
};

}  // namespace elfldltl
} // namespace LIBC_NAMESPACE_DECL

#endif // LLVM_LIBC_SRC___SUPPORT_ELFLDLTL_ALLOC_CHECKER_CONTAINER_H
