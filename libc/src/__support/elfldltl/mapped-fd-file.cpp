//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "src/__support/macros/config.h"
#include "src/__support/elfldltl/mapped-fd-file.h"
#include "src/__support/CPP/expected.h"

#include "src/__support/libc_errno.h"
#include "src/string/memory_utils/inline_memcpy.h"
#include "src/string/memory_utils/inline_memset.h"
#include "src/string/string_length.h"
#include "hdr/sys_mman_macros.h"
#include "src/__support/OSUtil/posix_syscalls.h"
#include "hdr/sys_stat_macros.h"
#include "hdr/types/struct_stat.h"
#include "hdr/types/off_t.h"
#include "hdr/types/ssize_t.h"

namespace LIBC_NAMESPACE_DECL {
namespace elfldltl {

cpp::expected<void, int> MappedFdFile::init(int fd) {
  // Stat the file to get its size.
  struct stat st;
  if (posix_compat::fstat(fd, &st) < 0) {
    return cpp::unexpected{libc_errno};
  }

  // If it's not a regular file, st_size doesn't mean something useful.
  if (!S_ISREG(st.st_mode)) {
    return cpp::unexpected{ENOTSUP};
  }

  const size_t file_size = static_cast<size_t>(st.st_size);
  if (st.st_size > static_cast<ssize_t>(file_size)) {
    return cpp::unexpected{EFBIG};
  }

  void* mapped = posix_compat::mmap(nullptr, file_size, PROT_READ, MAP_PRIVATE, fd, 0);
  if (mapped == MAP_FAILED) {
    return cpp::unexpected{libc_errno};
  }

  set_image({static_cast<cpp::byte*>(mapped), file_size});

  return cpp::ok();
}

MappedFdFile::~MappedFdFile() {
  if (!image().empty()) {
    posix_compat::munmap(image().data(), image().size_bytes());
  }
}

}  // namespace elfldltl
} // namespace LIBC_NAMESPACE_DECL
