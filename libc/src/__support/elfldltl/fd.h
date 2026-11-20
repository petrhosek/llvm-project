//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_LIBC_SRC___SUPPORT_ELFLDLTL_FD_H
#define LLVM_LIBC_SRC___SUPPORT_ELFLDLTL_FD_H

#include "src/__support/macros/attributes.h"
#include "src/__support/macros/config.h"
#include "src/__support/CPP/expected.h"
#include "hdr/unistd_macros.h"
#include "hdr/types/off_t.h"
#include "hdr/types/ssize_t.h"
#include "src/__support/OSUtil/posix_syscalls.h"

#include "src/__support/libc_errno.h"
#include "src/__support/CPP/span.h"

#include "src/__support/elfldltl/file.h"
#include "src/__support/elfldltl/posix.h"

namespace LIBC_NAMESPACE_DECL {
namespace elfldltl {

// elfldltl::FdFile is constructible from int file descriptor and meets the
// File API (see <lib/elfldltl/memory.h>) by calling pread.

namespace internal {

LIBC_INLINE cpp::expected<void, PosixError> read_fd(int fd, off_t offset, cpp::span<cpp::byte> buffer) {
  do {
    ssize_t n = posix_compat::pread(fd, buffer.data(), buffer.size(), offset);
    if (n < 0) {
      return cpp::unexpected{PosixError{libc_errno}};
    }
    if (n == 0) {
      return cpp::unexpected{PosixError{}};  // This signifies EOF.
    }
    buffer = buffer.subspan(static_cast<size_t>(n));
    offset += n;
  } while (!buffer.empty());
  return cpp::ok();
}

LIBC_INLINE int make_invalid_fd() { return -1; }

template <class Diagnostics>
using FdFileBase = File<Diagnostics, int, off_t, internal::read_fd, internal::make_invalid_fd>;

}  // namespace internal

template <class Diagnostics>
class FdFile : public internal::FdFileBase<Diagnostics> {
 public:
  using internal::FdFileBase<Diagnostics>::FdFileBase;

  LIBC_INLINE FdFile(const FdFile&) noexcept = default;

  LIBC_INLINE FdFile(FdFile&&) noexcept = default;

  LIBC_INLINE FdFile& operator=(const FdFile&) noexcept = default;

  LIBC_INLINE FdFile& operator=(FdFile&&) noexcept = default;

  LIBC_INLINE int borrow() const { return this->get(); }
};

// Deduction guides.

template <class Diagnostics>
FdFile(int fd, Diagnostics& diagnostics) -> FdFile<Diagnostics>;

template <class Diagnostics>
FdFile(Diagnostics& diagnostics) -> FdFile<Diagnostics>;

}  // namespace elfldltl
} // namespace LIBC_NAMESPACE_DECL

#endif // LLVM_LIBC_SRC___SUPPORT_ELFLDLTL_FD_H
