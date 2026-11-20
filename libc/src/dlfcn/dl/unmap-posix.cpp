//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "src/__support/macros/config.h"
#include "hdr/sys_mman_macros.h"
#include "src/__support/OSUtil/posix_syscalls.h"
#include "src/__support/CPP/new.h"

#include "src/dlfcn/dl/runtime-module.h"

namespace LIBC_NAMESPACE_DECL {
namespace dl {

RuntimeModule::~RuntimeModule() {
  delete[] _name.c_str();
  if (!no_delete && vaddr_size() > 0) {
    posix_compat::munmap(reinterpret_cast<void*>(static_cast<uintptr_t>(_abi_module.vaddr_start)), vaddr_size());
  }
}

}  // namespace dl
} // namespace LIBC_NAMESPACE_DECL
