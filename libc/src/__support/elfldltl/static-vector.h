//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_LIBC_SRC___SUPPORT_ELFLDLTL_STATIC_VECTOR_H
#define LLVM_LIBC_SRC___SUPPORT_ELFLDLTL_STATIC_VECTOR_H

#include "src/__support/macros/attributes.h"
#include "src/__support/macros/config.h"
#include "src/__support/CPP/array.h"
#include "src/__support/CPP/span.h"
#include "src/__support/CPP/string_view.h"
#include "src/__support/CPP/initializer_list.h"

#include "src/__support/elfldltl/preallocated-vector.h"

namespace LIBC_NAMESPACE_DECL {
namespace elfldltl {

// elfldltl::StaticVector<N>::Container can be used with elfldltl::LoadInfo.
//
// This wraps a fixed T[N] array with a container interface that looks like a
// std::vector but provides the container.h API for the allocating methods.
template <size_t N>
struct StaticVector {
  template <typename T>
  class Container : public PreallocatedVector<T, N> {
   public:
    using typename PreallocatedVector<T, N>::iterator;
    using typename PreallocatedVector<T, N>::const_iterator;

    LIBC_INLINE constexpr Container() : PreallocatedVector<T, N>(cpp::span<T, N>{_storage.array}) {}

    template <class Diagnostics>
    LIBC_INLINE constexpr Container(Diagnostics& diagnostics, cpp::string_view error,
                        cpp::initializer_list<T> list)
        : Container() {
      this->insert(diagnostics, error, this->begin(), list.begin(), list.end());
    }

   private:
    // Using a union allows leaving the array elements uninitialized even if
    // the type has a nontrivial default constructor.  The first field is the
    // default one for initialization, and it's uninitialized.  So the T
    // constructor is not called implicitly by the StaticVector constructor.
    // Instead, it's only called via placement new in the insertion methods.
    union Storage {
      LIBC_INLINE Storage() {}

      LIBC_INLINE ~Storage() {}

      struct {
      } uninitialized;

      cpp::array<T, N> array;
    };

    Storage _storage;
  };
};

}  // namespace elfldltl
} // namespace LIBC_NAMESPACE_DECL

#endif // LLVM_LIBC_SRC___SUPPORT_ELFLDLTL_STATIC_VECTOR_H
