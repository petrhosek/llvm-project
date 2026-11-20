//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
///
/// \file
/// Implementation of dlinfo.
///
//===----------------------------------------------------------------------===//

#include "src/dlfcn/dlinfo.h"

#include "src/__support/common.h"
#include "src/__support/macros/config.h"
#include "src/dlfcn/dl_runtime_state.h"

namespace LIBC_NAMESPACE_DECL {

LLVM_LIBC_FUNCTION(int, dlinfo,
                   (void *__restrict handle, int request,
                    void *__restrict info)) {
  return dl_runtime::info(handle, request, info);
}

} // namespace LIBC_NAMESPACE_DECL
