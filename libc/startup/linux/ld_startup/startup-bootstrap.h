//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_LIBC_STARTUP_LINUX_LD_STARTUP_STARTUP_BOOTSTRAP_H
#define LLVM_LIBC_STARTUP_LINUX_LD_STARTUP_STARTUP_BOOTSTRAP_H

#include "src/__support/CPP/utility.h"
#include "src/__support/macros/attributes.h"
#include "src/__support/macros/config.h"
#include "src/__support/ld/abi.h"
#include "src/__support/ld/bootstrap.h"
#include "src/__support/ld/module.h"

namespace LIBC_NAMESPACE_DECL {
namespace ld {

class StartupBootstrap : public ld::Bootstrap {
 public:
  template <typename PageSizeT>
  LIBC_INLINE StartupBootstrap(auto& diag, const void* vdso_base, PageSizeT&& page_size)
      : ld::Bootstrap{diag, vdso_base, cpp::forward<PageSizeT>(page_size),
                      // See below about the module storage.
                      g_self_module, g_vdso_module} {}

 private:
  // We want these objects to be in bss to reduce the amount of data pages
  // which need COW.  In general the only data/bss we want should be part of
  // `_ld_abi`, but the ld.so and vDSO modules will always be in the `_ld_abi`
  // list so it is safe to keep these objects in .bss.  They will be protected
  // to read-only later.  The explicit .bss section attribute ensures this
  // object is zero initialized, we will get an assembler error otherwise.

  [[gnu::section(".bss.self_module")]] LIBC_CONSTINIT static LIBC_INLINE_VAR abi::Abi<>::Module g_self_module =
      abi::Abi<>::Module::linker_zero_initialized();

  [[gnu::section(".bss.vdso_module")]] LIBC_CONSTINIT static LIBC_INLINE_VAR abi::Abi<>::Module g_vdso_module =
      abi::Abi<>::Module::linker_zero_initialized();
};

// TODO(https://fxbug.dev/478258626): After LlvmProfdata:UseCounters, functions will load
// the new value of __llvm_profile_counter_bias and use it. However, functions
// already in progress will use a cached value from before it changed. This
// means they'll still be pointing into the data segment and updating the old
// counters there. So they'd crash with write faults if it were protected.
// There may be a way to work around this by having uninstrumented functions
// call instrumented functions such that the tail return path of any frame live
// across the transition is uninstrumented. Note that each function will
// resample even if that function is inlined into a caller that itself will
// still be using the stale pointer. However, in the long run we expect to move
// from the relocatable-counters design to a new design where the counters are
// in a separate "bss-like" location that we arrange to be in a separate VMO
// created by the program loader. If we do that, then this issue won't arise,
// so we might not get around to making protecting the data compatible with
// profdata instrumentation before it's moot.
LIBC_INLINE_VAR constexpr bool PROTECT_DATA = !HAVE_LLVM_PROFDATA;

}  // namespace ld
} // namespace LIBC_NAMESPACE_DECL

#endif // LLVM_LIBC_STARTUP_LINUX_LD_STARTUP_STARTUP_BOOTSTRAP_H
