//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_LIBC_SRC___SUPPORT_ELFLDLTL_MAPPED_FD_FILE_H
#define LLVM_LIBC_SRC___SUPPORT_ELFLDLTL_MAPPED_FD_FILE_H

#include "src/__support/macros/attributes.h"
#include "src/__support/macros/config.h"
#include "src/__support/CPP/expected.h"

#include "src/__support/elfldltl/memory.h"

namespace LIBC_NAMESPACE_DECL {
namespace elfldltl {

// elfldltl::MappedFdFile provides the File and Memory APIs and most other
// features of elfldltl::DirectMemory (see <lib/elfldltl/memory.h>), but on a
// read-only mmap'd file's entire contents.
//
// The object is default-constructible and move-only.  The Init() function uses
// an unowned fd to set up the mapping but does not need the fd thereafter.
// The mapping will be removed on the object's destruction.
class MappedFdFile : public DirectMemory {
 public:
  LIBC_INLINE MappedFdFile() = default;

  MappedFdFile(const MappedFdFile&) = delete;

  LIBC_INLINE MappedFdFile(MappedFdFile&& other) noexcept : DirectMemory(other.image(), other.base()) {
    other.set_image({});
  }

  LIBC_INLINE MappedFdFile& operator=(MappedFdFile&& other) noexcept {
    auto old_image = image();
    set_image(other.image());
    other.set_image(old_image);
    set_base(other.base());
    return *this;
  }

  // Fails with an errno code if fstat or mmap failed.
  cpp::expected<void, int> init(int fd);

  ~MappedFdFile();

 private:
  // Make this private so it can't be used.
  using DirectMemory::set_image;
};

}  // namespace elfldltl
} // namespace LIBC_NAMESPACE_DECL

#endif // LLVM_LIBC_SRC___SUPPORT_ELFLDLTL_MAPPED_FD_FILE_H
