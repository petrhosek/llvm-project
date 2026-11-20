//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_LIBC_SRC___SUPPORT_ELFLDLTL_INTERNAL_NO_UNIQUE_ADDRESS_H
#define LLVM_LIBC_SRC___SUPPORT_ELFLDLTL_INTERNAL_NO_UNIQUE_ADDRESS_H

// This is standard in C++20 but the MSVC and Clang's MSVC-compatible Windows
// target modes don't support it.  It's only used here as an optimization.
#if __has_cpp_attribute(no_unique_address) >= 201803L
#define ELFLDLTL_NO_UNIQUE_ADDRESS [[no_unique_address]]
#else
#define ELFLDLTL_NO_UNIQUE_ADDRESS  // Nothing.
#endif

#endif // LLVM_LIBC_SRC___SUPPORT_ELFLDLTL_INTERNAL_NO_UNIQUE_ADDRESS_H
