//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "src/__support/CPP/span.h"
#include "src/__support/CPP/utility.h"
#include "src/__support/libc_assert.h"
#include "src/__support/macros/config.h"
#include "src/dlfcn/dl/tlsdesc-runtime-dynamic.h"
#include "src/__support/CPP/expected.h"
#include "src/__support/alloc-checker.h"

namespace LIBC_NAMESPACE_DECL {
namespace dl {

cpp::expected<void, Error> prepare_tls_blocks_for_thread(cpp::span<const TlsModule> dynamic_tls_modules,
                                             void* tp) {
  AllocChecker ac;
  SizedDynamicTlsArray blocks = make_dynamic_tls_array(ac, dynamic_tls_modules.size());
  if (!ac) [[unlikely]] {
    dl::Diagnostics diag;
    diag.out_of_memory("dynamic TLS vector", dynamic_tls_modules.size() * sizeof(blocks[0]));
    return diag.take_error();
  }

  auto next = blocks.begin();
  for (const TlsModule& storage : dynamic_tls_modules) {
    *next++ = DynamicTlsPtr::create(ac, storage);
    if (!ac) [[unlikely]] {
      dl::Diagnostics diag;
      diag.out_of_memory("dynamic TLS block", storage.tls_size());
      return diag.take_error();
    }
  }
  LIBC_ASSERT(next == blocks.end());

  UnsizedDynamicTlsArray old_blocks = exchange_runtime_dynamic_blocks(cpp::move(blocks), tp);
  LIBC_ASSERT(!old_blocks);

  return cpp::ok();
}

}  // namespace dl
} // namespace LIBC_NAMESPACE_DECL
