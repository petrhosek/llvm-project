//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
///
/// \file
/// Passive dynamic linker ABI bridge for llvm-libc.
///
//===----------------------------------------------------------------------===//

#ifndef LLVM_LIBC_SRC___SUPPORT_LD_LD_ABI_H
#define LLVM_LIBC_SRC___SUPPORT_LD_LD_ABI_H

#include "src/__support/ld/abi.h"
#include "src/__support/macros/attributes.h"
#include "src/__support/macros/config.h"

namespace LIBC_NAMESPACE_DECL {
namespace ld::abi {

// Mark `_ld_abi` weak with default visibility for clients inside `libc.a` so
// statically linked binaries and standalone unit tests link cleanly when
// `libc-ld.so` is absent while dynamically linked processes resolve `_ld_abi`
// to `libc-ld.so` at load time.
// NOLINTBEGIN(readability-identifier-naming)
[[gnu::weak]] LIBC_DL_EXPORT extern decltype(_ld_abi)
    _ld_abi __asm__("_ld_abi");
// NOLINTEND(readability-identifier-naming)

} // namespace ld::abi

using ld::abi::_ld_abi; // NOLINT(readability-identifier-naming)

LIBC_INLINE const ld::abi::Abi<> &passive_ld_abi() {
  static constexpr ld::abi::Abi<> EMPTY_LD_ABI{};
  const ld::abi::Abi<> *abi_ptr = &_ld_abi;
  return abi_ptr != nullptr ? *abi_ptr : EMPTY_LD_ABI;
}

} // namespace LIBC_NAMESPACE_DECL

#endif // LLVM_LIBC_SRC___SUPPORT_LD_LD_ABI_H
