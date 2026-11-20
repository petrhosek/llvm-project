//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
///
/// \file
/// Freestanding <memory> analogues (addressof, to_address, align).
///
//===----------------------------------------------------------------------===//

#ifndef LLVM_LIBC_SRC___SUPPORT_CPP_MEMORY_H
#define LLVM_LIBC_SRC___SUPPORT_CPP_MEMORY_H

#include "hdr/stdint_proxy.h"
#include "src/__support/CPP/new.h"
#include "src/__support/CPP/type_traits.h"
#include "src/__support/CPP/unique_ptr.h"
#include "src/__support/CPP/utility/forward.h"
#include "src/__support/macros/attributes.h"
#include "src/__support/macros/config.h"

#include <stddef.h>

namespace LIBC_NAMESPACE_DECL {
namespace cpp {

template <class T> LIBC_INLINE constexpr T *addressof(T &arg) noexcept {
  return __builtin_addressof(arg);
}

template <class T> const T *addressof(const T &&) = delete;

template <class T> LIBC_INLINE constexpr void destroy_at(T *p) {
  if constexpr (is_array_v<T>) {
    for (auto &elem : *p)
      cpp::destroy_at(cpp::addressof(elem));
  } else {
    p->~T();
  }
}

LIBC_INLINE void *align(size_t alignment, size_t size, void *&ptr,
                        size_t &space) noexcept {
  if (space < size)
    return nullptr;
  const uintptr_t intptr = reinterpret_cast<uintptr_t>(ptr);
  const uintptr_t aligned = (intptr + alignment - 1) & ~(alignment - 1);
  const size_t diff = static_cast<size_t>(aligned - intptr);
  if (diff > space - size)
    return nullptr;
  space -= diff;
  ptr = reinterpret_cast<void *>(aligned);
  return ptr;
}

} // namespace cpp
} // namespace LIBC_NAMESPACE_DECL

#endif // LLVM_LIBC_SRC___SUPPORT_CPP_MEMORY_H
