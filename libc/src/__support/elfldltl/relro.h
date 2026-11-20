//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_LIBC_SRC___SUPPORT_ELFLDLTL_RELRO_H
#define LLVM_LIBC_SRC___SUPPORT_ELFLDLTL_RELRO_H

#include "src/__support/macros/attributes.h"
#include "src/__support/macros/config.h"
#include "src/__support/CPP/optional.h"
#include "src/__support/CPP/span.h"
#include "src/__support/CPP/utility.h"

#include "src/__support/elfldltl/layout.h"

namespace LIBC_NAMESPACE_DECL {
namespace elfldltl {

// Returns {start, size} whole-page subregion of the segment, possibly {0, 0}.
template <class Phdr>
LIBC_INLINE constexpr auto relro_bounds(const Phdr& phdr, decltype(phdr.memsz()) pagesize)
    -> cpp::pair<decltype(phdr.vaddr()), decltype(phdr.memsz())> {
  auto start = (phdr.vaddr + pagesize - 1) & -pagesize;
  auto end = phdr.vaddr + phdr.memsz;
  if (start >= end) {
    return {};
  }
  end &= -pagesize;
  if (start >= end) {
    return {};
  }
  return {start, end - start};
}

// Given a span of all the phdrs, find and reduce the PT_GNU_RELRO segment.
template <class Phdr>
LIBC_INLINE constexpr auto relro_bounds(cpp::span<const Phdr> phdrs, decltype(phdrs[0].memsz()) pagesize)
    -> cpp::pair<decltype(phdrs[0].vaddr()), decltype(phdrs[0].memsz())> {
  for (const Phdr& phdr : phdrs) {
    if (phdr.type == elfldltl::ElfPhdrType::kRelro) {
      return relro_bounds(phdr, pagesize);
    }
  }
  return {};
}

}  // namespace elfldltl
} // namespace LIBC_NAMESPACE_DECL

#endif // LLVM_LIBC_SRC___SUPPORT_ELFLDLTL_RELRO_H
