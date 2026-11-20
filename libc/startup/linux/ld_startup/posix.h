//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_LIBC_STARTUP_LINUX_LD_STARTUP_POSIX_H
#define LLVM_LIBC_STARTUP_LINUX_LD_STARTUP_POSIX_H

#include "src/__support/macros/attributes.h"
#include "src/__support/macros/config.h"
#include "src/__support/elfldltl/mmap-loader.h"
#include "src/__support/ld/log-posix.h"

#include "src/__support/CPP/array.h"
#include "src/__support/CPP/cstddef.h"
#include "hdr/stdint_proxy.h"

#include "startup/linux/ld_startup/startup-load.h"

namespace LIBC_NAMESPACE_DECL {
namespace ld {

using StartupModule = StartupLoadModule<elfldltl::MmapLoader<>>;

// The auxiliary vector on the stack is a sequence of tag, value pairs.
using Auxv = cpp::array<uintptr_t, 2>;

// On entry, the SP points to this.
struct StartupStack {
  uintptr_t argc;
  char* argv[];
  // After argv[argc] is nullptr, then envp[...] terminated by nullptr.
  // After that is the auxv, which is pairs of tag, value (uintptr_t)
  // words, terminated by the AT_NULL (zero) tag.

  LIBC_INLINE constexpr char** envp() { return &argv[argc] + 1; }

  LIBC_INLINE const Auxv* get_auxv() {
    char** ep = envp();
    while (*ep != nullptr) {
      ++ep;
    }
    return reinterpret_cast<const Auxv*>(ep + 1);
  }
};

// These are the AT_* tag values of potential interest here.
enum class AuxvTag : uintptr_t {
  kNull = 0,
  kExecFd = 2,
  kPhdr = 3,
  kPhent = 4,
  kPhnum = 5,
  kPagesz = 6,
  kEntry = 9,
  kSysinfoEhdr = 33,
};

// This collects the data gleaned from the initial stack and the auxv on it.
struct StartupData {
  uintptr_t argc = 0;
  char** argv = nullptr;
  char** envp = nullptr;

  size_t page_size = 0;

  bool ld_debug = false;

  [[no_unique_address]] Log log;
};

}  // namespace ld
} // namespace LIBC_NAMESPACE_DECL

#endif // LLVM_LIBC_STARTUP_LINUX_LD_STARTUP_POSIX_H
