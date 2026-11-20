//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_LIBC_SRC___SUPPORT_ELFLDLTL_UNIQUE_FD_H
#define LLVM_LIBC_SRC___SUPPORT_ELFLDLTL_UNIQUE_FD_H

#include "src/__support/CPP/span.h"
#include "src/__support/macros/attributes.h"
#include "src/__support/macros/config.h"
#include "src/__support/OSUtil/unique_fd.h"

#include "src/__support/elfldltl/fd.h"
#include "src/__support/CPP/expected.h"

namespace LIBC_NAMESPACE_DECL {
namespace elfldltl {

// elfldltl::UniqueFdFile is constructible from fbl::unique_fd and meets the
// File API (see <lib/elfldltl/memory.h>) by calling pread.
//
// See <lib/elfldltl/fd.h>, on which this is based.

namespace internal {

LIBC_INLINE cpp::expected<void, PosixError> read_unique_fd(const UniqueFd& fd, off_t offset,
                                            cpp::span<cpp::byte> buffer) {
  return read_fd(fd.get(), offset, buffer);
}

template <class Diagnostics>
using UniqueFdFileBase = File<Diagnostics, UniqueFd, off_t, internal::read_unique_fd>;

}  // namespace internal

template <class Diagnostics>
class UniqueFdFile : public internal::UniqueFdFileBase<Diagnostics> {
 public:
  using Base = internal::UniqueFdFileBase<Diagnostics>;

  using Base::Base;

  LIBC_INLINE UniqueFdFile(UniqueFdFile&&) noexcept = default;

  LIBC_INLINE UniqueFdFile& operator=(UniqueFdFile&&) noexcept = default;

  LIBC_INLINE int get() const { return Base::get().get(); }

  LIBC_INLINE int borrow() const { return get(); }
};

// Deduction guides.

template <class Diagnostics>
UniqueFdFile(UniqueFd fd, Diagnostics& diagnostics) -> UniqueFdFile<Diagnostics>;

template <class Diagnostics>
UniqueFdFile(Diagnostics& diagnostics) -> UniqueFdFile<Diagnostics>;

}  // namespace elfldltl
} // namespace LIBC_NAMESPACE_DECL

#endif // LLVM_LIBC_SRC___SUPPORT_ELFLDLTL_UNIQUE_FD_H
