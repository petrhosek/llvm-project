//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
///
/// \file
/// Shared runtime state declarations for dlfcn and dl_iterate_phdr entrypoints.
///
//===----------------------------------------------------------------------===//

#ifndef LLVM_LIBC_SRC_DLFCN_DL_RUNTIME_STATE_H
#define LLVM_LIBC_SRC_DLFCN_DL_RUNTIME_STATE_H

#include "hdr/stdint_proxy.h"
#include "hdr/types/dl_info.h"
#include "hdr/types/size_t.h"
#include "hdr/types/struct_dl_phdr_info.h"
#include "src/__support/macros/config.h"

namespace LIBC_NAMESPACE_DECL {
namespace dl_runtime {

using IteratePhdrCallback = int(struct dl_phdr_info *, size_t, void *);

void *open(const char *file, int mode);
void *sym(void *__restrict handle, const char *__restrict name,
          uintptr_t caller_addr);
int close(void *handle);
char *error();
int addr(const void *__restrict addr, Dl_info *__restrict info);
int info(void *__restrict handle, int request, void *__restrict out);
int iterate_phdr(IteratePhdrCallback *callback, void *data);
bool has_active_runtime();

} // namespace dl_runtime
} // namespace LIBC_NAMESPACE_DECL

#endif // LLVM_LIBC_SRC_DLFCN_DL_RUNTIME_STATE_H
