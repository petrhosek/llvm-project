//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
///
/// \file
/// Implementation of dlopen.
///
//===----------------------------------------------------------------------===//

#include "src/dlfcn/dlopen.h"

#include "src/__support/common.h"
#include "src/__support/macros/config.h"
#include "src/dlfcn/dl_runtime_state.h"

namespace LIBC_NAMESPACE_DECL {

LLVM_LIBC_FUNCTION(void *, dlopen, (const char *file, int mode)) {
  return dl_runtime::open(file, mode);
}

} // namespace LIBC_NAMESPACE_DECL
