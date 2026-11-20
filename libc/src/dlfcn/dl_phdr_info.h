//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_LIBC_SRC_DLFCN_DL_PHDR_INFO_H
#define LLVM_LIBC_SRC_DLFCN_DL_PHDR_INFO_H

// Avoid symbol conflict between <ld/abi/abi.h> and <link.h>
#pragma push_macro("_r_debug")
#undef _r_debug
#define _r_debug not_using_system_r_debug
#include "hdr/link_macros.h"
#include "hdr/types/struct_dl_phdr_info.h"
#include "hdr/types/struct_link_map.h"  // IWYU pragma: export
#pragma pop_macro("_r_debug")

#endif // LLVM_LIBC_SRC_DLFCN_DL_PHDR_INFO_H
