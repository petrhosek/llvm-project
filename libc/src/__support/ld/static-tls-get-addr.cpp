//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "src/__support/macros/config.h"
#include "src/__support/elfldltl/machine.h"
#include "src/__support/ld/abi.h"
#include "src/__support/ld/tls.h"
#include "src/__support/macros/attributes.h"

namespace LIBC_NAMESPACE_DECL {
namespace ld::abi {

LIBC_DL_EXPORT void* __tls_get_addr(const elfldltl::Elf<>::TlsGetAddrGot<>& got) {
  if (got.tls_modid == 0) [[unlikely]] {
    // Note that glibc doesn't handle this case properly at all, and is liable
    // to crash if it gets called.  It's clearly only intended for undefined
    // weak TLS symbols to be allowed if they aren't actually referenced in
    // live code paths at runtime.
    return nullptr;
  }
  return tp_relative(tls_initial_exec_offset(_ld_abi, got.tls_modid) +
                    static_cast<ptrdiff_t>(got.offset + elfldltl::TlsTraits<>::TLS_RELATIVE_BIAS));
}

}  // namespace ld::abi
} // namespace LIBC_NAMESPACE_DECL
