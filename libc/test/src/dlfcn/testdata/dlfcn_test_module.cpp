//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
///
/// \file
/// Shared object test module for dlfcn and libc-ld.so startup tests.
///
//===----------------------------------------------------------------------===//

namespace {

int g_init_cookie = 0;
int *g_fini_flag = nullptr;

void module_ctor() { g_init_cookie = 100; }

void module_dtor() {
  if (g_fini_flag != nullptr)
    *g_fini_flag = 1;
}

[[gnu::used,
  gnu::section(".init_array")]] void (*const INIT_ARRAY_ENTRY)() = &module_ctor;
[[gnu::used,
  gnu::section(".fini_array")]] void (*const FINI_ARRAY_ENTRY)() = &module_dtor;

} // namespace

extern "C" {

[[gnu::visibility("default")]] extern int dlfcn_test_global_var;
[[gnu::visibility("default")]] int dlfcn_test_global_var = 42;

[[gnu::visibility("default")]] extern __thread int dlfcn_test_tls_var;
[[gnu::visibility("default")]] __thread int dlfcn_test_tls_var = 77;

[[gnu::visibility("default")]] int dlfcn_test_compute(int x) {
  return g_init_cookie + x * 3 + 7;
}

[[gnu::visibility("default")]] void dlfcn_test_set_fini_flag(int *flag) {
  g_fini_flag = flag;
}

} // extern "C"
