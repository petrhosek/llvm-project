//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
///
/// \file
/// Proxy header for putc.
///
//===----------------------------------------------------------------------===//

#ifndef LLVM_LIBC_HDR_FUNC_PUTC_H
#define LLVM_LIBC_HDR_FUNC_PUTC_H

#ifdef LIBC_FULL_BUILD

#include "hdr/types/FILE.h"
#include "include/__llvm-libc-common.h"

__BEGIN_C_DECLS
int putc(int, FILE *) __NOEXCEPT;
__END_C_DECLS

#else // Overlay mode

#include "hdr/stdio_overlay.h"

#endif // LIBC_FULL_BUILD

#endif // LLVM_LIBC_HDR_FUNC_PUTC_H
