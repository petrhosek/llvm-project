//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "src/__support/macros/config.h"
#include "src/__support/macros/macro-utils.h"
#include "src/__support/CPP/cstddef.h"
#include "src/__support/CPP/new.h"

#ifndef STUB_BODY
#define STUB_BODY \
  do {            \
  } while (0)  // Silent no-op
#endif

// See the BUILD.gn target "stub-delete" for more commentary.
//
// The compiler can choose to generate any of the `operator delete` overloads
// for a `delete` statement and any of the `operator delete[]` overloads for a
// `delete[]` statement, depending how much information it kept track of and
// always matching which `operator new` or `operator new[]` overload it would
// have generated for the corresponding `new` expressions.
//
// Any class with a virtual destructor will implicitly define a "delete
// destructor" function in its vtable.  This is reached only via `delete ptr`.
// But even if there is no actual use of `delete` anywhere in the program, the
// vtables will have these functions nonetheless.  They tail-call the `operator
// delete` function to do the actual deletion, so those entry points must be
// defined even if though they can never be reached.

// NOLINTNEXTLINE(llvmlibc-implementation-in-namespace)
void operator delete(void* ptr) noexcept { STUB_BODY; }
// NOLINTNEXTLINE(llvmlibc-implementation-in-namespace)
void operator delete[](void* ptr) noexcept { STUB_BODY; }

// NOLINTNEXTLINE(llvmlibc-implementation-in-namespace)
void operator delete(void* ptr, std::align_val_t alignment) noexcept { STUB_BODY; }
// NOLINTNEXTLINE(llvmlibc-implementation-in-namespace)
void operator delete[](void* ptr, std::align_val_t alignment) noexcept { STUB_BODY; }

// NOLINTNEXTLINE(llvmlibc-implementation-in-namespace)
void operator delete(void* ptr, size_t size) noexcept { STUB_BODY; }
// NOLINTNEXTLINE(llvmlibc-implementation-in-namespace)
void operator delete[](void* ptr, size_t size) noexcept { STUB_BODY; }

// NOLINTNEXTLINE(llvmlibc-implementation-in-namespace)
void operator delete(void* ptr, size_t size, std::align_val_t al) noexcept { STUB_BODY; }

// NOLINTNEXTLINE(llvmlibc-implementation-in-namespace)
void operator delete[](void* ptr, size_t size, std::align_val_t al) noexcept { STUB_BODY; }

// These are the mangled names of all the functions above.  Because these
// functions are magical in the language, the compiler insists on making
// default-visibility definitions regardless of all the ways to tell it to use
// hidden visibility.  So there is nothing left but to go around the compiler's
// back and force them to .hidden via assembler directives.

#if defined(__ELF__)
#define HIDDEN(name) __asm__(".hidden " #name)
#elif defined(__MACH__)
#define HIDDEN(name) __asm__(".private_extern _" #name)
#endif

namespace LIBC_NAMESPACE_DECL {
#if defined(__ELF__)
__asm__(".hidden " LLVM_LIBC_STRINGIFY(LIBC_NAMESPACE) "_delete_array");
__asm__(".hidden " LLVM_LIBC_STRINGIFY(LIBC_NAMESPACE) "_delete_array_sized");
__asm__(".hidden " LLVM_LIBC_STRINGIFY(LIBC_NAMESPACE) "_delete");
__asm__(".hidden " LLVM_LIBC_STRINGIFY(LIBC_NAMESPACE) "_delete_sized");
__asm__(".hidden " LLVM_LIBC_STRINGIFY(LIBC_NAMESPACE) "_delete_array_aligned");
__asm__(".hidden " LLVM_LIBC_STRINGIFY(LIBC_NAMESPACE) "_delete_aligned");
__asm__(".hidden " LLVM_LIBC_STRINGIFY(LIBC_NAMESPACE) "_delete_array_sized_aligned");
__asm__(".hidden " LLVM_LIBC_STRINGIFY(LIBC_NAMESPACE) "_delete_sized_aligned");
#elif defined(__MACH__)
__asm__(".private_extern _" LLVM_LIBC_STRINGIFY(LIBC_NAMESPACE) "_delete_array");
__asm__(".private_extern _" LLVM_LIBC_STRINGIFY(LIBC_NAMESPACE) "_delete_array_sized");
__asm__(".private_extern _" LLVM_LIBC_STRINGIFY(LIBC_NAMESPACE) "_delete");
__asm__(".private_extern _" LLVM_LIBC_STRINGIFY(LIBC_NAMESPACE) "_delete_sized");
__asm__(".private_extern _" LLVM_LIBC_STRINGIFY(LIBC_NAMESPACE) "_delete_array_aligned");
__asm__(".private_extern _" LLVM_LIBC_STRINGIFY(LIBC_NAMESPACE) "_delete_aligned");
__asm__(".private_extern _" LLVM_LIBC_STRINGIFY(LIBC_NAMESPACE) "_delete_array_sized_aligned");
__asm__(".private_extern _" LLVM_LIBC_STRINGIFY(LIBC_NAMESPACE) "_delete_sized_aligned");
#endif
} // namespace LIBC_NAMESPACE_DECL
