//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
///
/// \file
/// Unittests for UniqueFd and posix_compat Linux syscall helpers.
///
//===----------------------------------------------------------------------===//

#include "hdr/errno_macros.h"
#include "hdr/fcntl_macros.h"
#include "hdr/types/struct_stat.h"
#include "src/__support/CPP/string_view.h"
#include "src/__support/CPP/utility.h"
#include "src/__support/OSUtil/posix_syscalls.h"
#include "src/__support/OSUtil/unique_fd.h"
#include "src/__support/libc_errno.h"
#include "test/UnitTest/Test.h"

using LIBC_NAMESPACE::UniqueFd;
using LIBC_NAMESPACE::cpp::move;
using LIBC_NAMESPACE::cpp::string_view;

TEST(LlvmLibcUniqueFdTest, InvalidMoveReleaseAndSwap) {
  UniqueFd fd;
  EXPECT_FALSE(fd.is_valid());
  EXPECT_FALSE(static_cast<bool>(fd));
  EXPECT_EQ(fd.get(), UniqueFd::INVALID_VALUE);

  int *addr = fd.reset_and_get_address();
  ASSERT_NE(addr, nullptr);
  EXPECT_EQ(*addr, UniqueFd::INVALID_VALUE);

  UniqueFd other;
  fd.swap(other);
  EXPECT_FALSE(other.is_valid());
  EXPECT_EQ(other.release(), UniqueFd::INVALID_VALUE);
}

TEST(LlvmLibcUniqueFdTest, OpenFstatAndScopedClose) {
  int raw_fd = -1;
  {
    UniqueFd fd1(LIBC_NAMESPACE::posix_compat::open("/dev/null", O_RDONLY));
    ASSERT_TRUE(fd1.is_valid());
    raw_fd = fd1.get();

    UniqueFd fd2(move(fd1));
    EXPECT_FALSE(fd1.is_valid());
    ASSERT_TRUE(fd2.is_valid());
    EXPECT_EQ(fd2.get(), raw_fd);

    struct stat st{};
    ASSERT_EQ(LIBC_NAMESPACE::posix_compat::fstat(fd2.get(), &st), 0);
  }

  // Verify UniqueFd's destructor closed the underlying file descriptor.
  libc_errno = 0;
  EXPECT_EQ(LIBC_NAMESPACE::posix_compat::close(raw_fd), -1);
  EXPECT_EQ(static_cast<int>(libc_errno), EBADF);

  EXPECT_GE(LIBC_NAMESPACE::posix_compat::get_page_size(), size_t(4096));
  string_view msg(LIBC_NAMESPACE::posix_compat::strerror(ENOENT));
  EXPECT_GT(msg.size(), size_t(0));
}
