//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
///
/// \file
/// Scoped RAII file descriptor wrapper.
///
//===----------------------------------------------------------------------===//

#ifndef LLVM_LIBC_SRC___SUPPORT_OSUTIL_UNIQUE_FD_H
#define LLVM_LIBC_SRC___SUPPORT_OSUTIL_UNIQUE_FD_H

#include "src/__support/OSUtil/posix_syscalls.h"
#include "src/__support/macros/attributes.h"
#include "src/__support/macros/config.h"

namespace LIBC_NAMESPACE_DECL {

class UniqueFd {
  int fd_val = INVALID_VALUE;

public:
  LIBC_INLINE_VAR static constexpr int INVALID_VALUE = -1;

  LIBC_INLINE static constexpr int invalid_value() { return INVALID_VALUE; }

  LIBC_INLINE constexpr UniqueFd() = default;
  LIBC_INLINE explicit constexpr UniqueFd(int fd) : fd_val(fd) {}

  LIBC_INLINE ~UniqueFd() { reset(); }

  UniqueFd(const UniqueFd &) = delete;
  UniqueFd &operator=(const UniqueFd &) = delete;

  LIBC_INLINE constexpr UniqueFd(UniqueFd &&other) noexcept
      : fd_val(other.release()) {}

  LIBC_INLINE UniqueFd &operator=(UniqueFd &&other) noexcept {
    if (this != &other)
      reset(other.release());
    return *this;
  }

  LIBC_INLINE constexpr bool operator==(int fd) const { return fd_val == fd; }
  LIBC_INLINE constexpr bool operator!=(int fd) const { return fd_val != fd; }
  LIBC_INLINE constexpr bool operator==(const UniqueFd &other) const {
    return fd_val == other.fd_val;
  }
  LIBC_INLINE constexpr bool operator!=(const UniqueFd &other) const {
    return fd_val != other.fd_val;
  }

  LIBC_INLINE constexpr int release() {
    int tmp = fd_val;
    fd_val = INVALID_VALUE;
    return tmp;
  }

  LIBC_INLINE int reset(int next_fd = INVALID_VALUE) {
    int err = -1;
    if (fd_val != INVALID_VALUE)
      err = posix_compat::close(fd_val);
    fd_val = next_fd;
    return err;
  }

  LIBC_INLINE int *reset_and_get_address() {
    reset();
    return &fd_val;
  }

  LIBC_INLINE constexpr void swap(UniqueFd &other) noexcept {
    int tmp = fd_val;
    fd_val = other.fd_val;
    other.fd_val = tmp;
  }

  LIBC_INLINE constexpr int get() const { return fd_val; }
  LIBC_INLINE constexpr bool is_valid() const {
    return fd_val != INVALID_VALUE;
  }
  LIBC_INLINE explicit constexpr operator bool() const { return is_valid(); }
  LIBC_INLINE explicit constexpr operator int() const { return fd_val; }
};

} // namespace LIBC_NAMESPACE_DECL

#endif // LLVM_LIBC_SRC___SUPPORT_OSUTIL_UNIQUE_FD_H
