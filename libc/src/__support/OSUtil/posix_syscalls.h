//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
///
/// \file
/// OS dispatch header for freestanding POSIX-compatible syscall wrappers.
///
//===----------------------------------------------------------------------===//

#ifndef LLVM_LIBC_SRC___SUPPORT_OSUTIL_POSIX_SYSCALLS_H
#define LLVM_LIBC_SRC___SUPPORT_OSUTIL_POSIX_SYSCALLS_H

#include "src/__support/macros/properties/os.h"

#ifdef LIBC_TARGET_OS_IS_LINUX
#include "src/__support/OSUtil/linux/posix_syscalls.h"
#endif

#endif // LLVM_LIBC_SRC___SUPPORT_OSUTIL_POSIX_SYSCALLS_H
