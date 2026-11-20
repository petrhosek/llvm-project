//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
///
/// \file
/// End-to-end runtime startup smoke binary executed under libc-ld.so.
///
//===----------------------------------------------------------------------===//

#include <stdint.h>
#include <sys/syscall.h>

struct LdAbiHeader {
  const void *loaded_modules;
  uintptr_t loaded_modules_count;
};

struct RDebugHeader {
  uint32_t version;
  const void *map;
};

extern const LdAbiHeader _ld_abi __asm__("_ld_abi");
extern const RDebugHeader _r_debug __asm__("_r_debug");

extern "C" {

extern int dlfcn_test_global_var;
int dlfcn_test_compute(int x);

[[noreturn]] void exit_group_now(int status) {
#if defined(__x86_64__)
  __asm__ volatile("syscall"
                   :
                   : "a"(SYS_exit_group), "D"(status)
                   : "rcx", "r11", "memory");
#elif defined(__aarch64__)
  register long x8 __asm__("x8") = SYS_exit_group;
  register long x0 __asm__("x0") = status;
  __asm__ volatile("svc #0" : : "r"(x8), "r"(x0) : "memory");
#elif defined(__riscv)
  register long a7 __asm__("a7") = SYS_exit_group;
  register long a0 __asm__("a0") = status;
  __asm__ volatile("ecall" : : "r"(a7), "r"(a0) : "memory");
#elif defined(__arm__)
  register long r7 __asm__("r7") = SYS_exit_group;
  register long r0 __asm__("r0") = status;
  __asm__ volatile("svc #0" : : "r"(r7), "r"(r0) : "memory");
#endif
  __builtin_trap();
}

[[gnu::visibility("default")]] void _start() {
  // Verify global data relocation + cross-DSO PLT/GOT call via passive-ABI
  // libc-ld.so (which records .init_array in _ld_abi for libc startup rather
  // than running constructors prior to _start, so g_init_cookie == 0 -> 37).
  if (dlfcn_test_global_var != 42)
    exit_group_now(11);
  if (dlfcn_test_compute(10) != 37)
    exit_group_now(12);

  // Verify passive ABI symbols _ld_abi and _r_debug exported by libc-ld.so
  // resolved dynamically and reflect the loaded module graph.
  if (_ld_abi.loaded_modules == nullptr || _ld_abi.loaded_modules_count < 3)
    exit_group_now(13);
  if (_r_debug.version != 1 || _r_debug.map == nullptr)
    exit_group_now(14);

  exit_group_now(0);
}

} // extern "C"
