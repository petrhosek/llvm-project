//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
///
/// \file
/// Linux implementation of freestanding POSIX-compatible syscall wrappers.
///
//===----------------------------------------------------------------------===//

#ifndef LLVM_LIBC_SRC___SUPPORT_OSUTIL_LINUX_POSIX_SYSCALLS_H
#define LLVM_LIBC_SRC___SUPPORT_OSUTIL_LINUX_POSIX_SYSCALLS_H

#include "hdr/errno_macros.h"
#include "hdr/fcntl_macros.h"
#include "hdr/sys_auxv_macros.h"
#include "hdr/sys_mman_macros.h"
#include "hdr/sys_stat_macros.h"
#include "hdr/types/mode_t.h"
#include "hdr/types/off_t.h"
#include "hdr/types/size_t.h"
#include "hdr/types/ssize_t.h"
#include "hdr/types/struct_iovec.h"
#include "hdr/types/struct_stat.h"
#include "src/__support/OSUtil/linux/auxv.h"
#include "src/__support/OSUtil/linux/syscall.h"
#include "src/__support/OSUtil/linux/syscall_wrappers/close.h"
#include "src/__support/OSUtil/linux/syscall_wrappers/exit_group.h"
#include "src/__support/OSUtil/linux/syscall_wrappers/mmap.h"
#include "src/__support/OSUtil/linux/syscall_wrappers/mprotect.h"
#include "src/__support/OSUtil/linux/syscall_wrappers/munmap.h"
#include "src/__support/OSUtil/linux/syscall_wrappers/open.h"
#include "src/__support/OSUtil/linux/syscall_wrappers/pread.h"
#include "src/__support/OSUtil/linux/syscall_wrappers/read.h"
#include "src/__support/OSUtil/linux/syscall_wrappers/write.h"
#include "src/__support/OSUtil/linux/syscall_wrappers/writev.h"
#include <sys/syscall.h>
#ifdef SYS_statx
#include "src/__support/OSUtil/linux/stat/stat_via_statx.h"
#endif
#include "src/__support/StringUtil/platform_errors.h"
#include "src/__support/error_or.h"
#include "src/__support/libc_errno.h"
#include "src/__support/macros/attributes.h"
#include "src/__support/macros/config.h"

#include <linux/param.h>

namespace LIBC_NAMESPACE_DECL {
namespace posix_compat {

LIBC_INLINE int open(const char *path, int flags, mode_t mode = 0) {
  ErrorOr<int> ret = linux_syscalls::open(path, flags, mode);
  if (!ret.has_value()) {
    libc_errno = ret.error();
    return -1;
  }
  return ret.value();
}

LIBC_INLINE int close(int fd) {
  ErrorOr<int> ret = linux_syscalls::close(fd);
  if (!ret.has_value()) {
    libc_errno = ret.error();
    return -1;
  }
  return ret.value();
}

LIBC_INLINE ssize_t read(int fd, void *buf, size_t count) {
  ErrorOr<ssize_t> ret = linux_syscalls::read(fd, buf, count);
  if (!ret.has_value()) {
    libc_errno = ret.error();
    return -1;
  }
  return ret.value();
}

LIBC_INLINE ssize_t pread(int fd, void *buf, size_t count, off_t offset) {
  ErrorOr<ssize_t> ret = linux_syscalls::pread(fd, buf, count, offset);
  if (!ret.has_value()) {
    libc_errno = ret.error();
    return -1;
  }
  return ret.value();
}

LIBC_INLINE ssize_t write(int fd, const void *buf, size_t count) {
  ErrorOr<ssize_t> ret = linux_syscalls::write(fd, buf, count);
  if (!ret.has_value()) {
    libc_errno = ret.error();
    return -1;
  }
  return ret.value();
}

LIBC_INLINE ssize_t writev(int fd, const struct iovec *iov, int iovcnt) {
  ErrorOr<ssize_t> ret = linux_syscalls::writev(fd, iov, iovcnt);
  if (!ret.has_value()) {
    libc_errno = ret.error();
    return -1;
  }
  return ret.value();
}

LIBC_INLINE void *mmap(void *addr, size_t size, int prot, int flags, int fd,
                       off_t offset) {
  ErrorOr<void *> ret =
      linux_syscalls::mmap(addr, size, prot, flags, fd, offset);
  if (!ret.has_value()) {
    libc_errno = ret.error();
    return MAP_FAILED;
  }
  return ret.value();
}

LIBC_INLINE int munmap(void *addr, size_t size) {
  ErrorOr<int> ret = linux_syscalls::munmap(addr, size);
  if (!ret.has_value()) {
    libc_errno = ret.error();
    return -1;
  }
  return ret.value();
}

LIBC_INLINE int munmap(const void *addr, size_t size) {
  return munmap(const_cast<void *>(addr), size);
}

LIBC_INLINE int mprotect(void *addr, size_t size, int prot) {
  ErrorOr<int> ret = linux_syscalls::mprotect(addr, size, prot);
  if (!ret.has_value()) {
    libc_errno = ret.error();
    return -1;
  }
  return ret.value();
}

LIBC_INLINE int mprotect(const void *addr, size_t size, int prot) {
  return mprotect(const_cast<void *>(addr), size, prot);
}

LIBC_INLINE int fstat(int fd, struct stat *statbuf) {
#ifdef SYS_statx
  ErrorOr<void> ret = internal::stat_via_statx(fd, "", AT_EMPTY_PATH, statbuf);
  if (!ret.has_value()) {
    libc_errno = ret.error();
    return -1;
  }
  return 0;
#elif defined(SYS_fstat)
  ErrorOr<int> ret =
      linux_syscalls::syscall_checked<int>(SYS_fstat, fd, statbuf);
  if (!ret.has_value()) {
    libc_errno = ret.error();
    return -1;
  }
  return ret.value();
#else
  ErrorOr<int> ret = linux_syscalls::syscall_checked<int>(
      SYS_newfstatat, fd, "", statbuf, AT_EMPTY_PATH);
  if (!ret.has_value()) {
    libc_errno = ret.error();
    return -1;
  }
  return ret.value();
#endif
}

[[noreturn]] LIBC_INLINE void _exit(int status) {
  linux_syscalls::exit_group(status);
}

[[noreturn]] LIBC_INLINE void exit_group(int status) {
  linux_syscalls::exit_group(status);
}

LIBC_INLINE constexpr const char *strerror(int err_num) {
  for (const auto &entry : PLATFORM_ERRORS) {
    if (entry.num == err_num)
      return entry.msg.data();
  }
  return "Unknown error";
}

LIBC_INLINE size_t get_page_size() {
  if (auto ps = auxv::get(AT_PAGESZ); ps.has_value() && *ps != 0)
    return static_cast<size_t>(*ps);
  return static_cast<size_t>(EXEC_PAGESIZE);
}

} // namespace posix_compat
} // namespace LIBC_NAMESPACE_DECL

#endif // LLVM_LIBC_SRC___SUPPORT_OSUTIL_LINUX_POSIX_SYSCALLS_H
