//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
///
/// \file
/// Unit tests for dlopen, dlsym, dladdr, dlinfo, dlerror, dlclose, and
/// dl_iterate_phdr.
///
//===----------------------------------------------------------------------===//

#include "hdr/dlfcn_macros.h"
#include "hdr/errno_macros.h"
#include "hdr/link_macros.h"
#include "hdr/stdint_proxy.h"
#include "hdr/types/dl_info.h"
#include "hdr/types/size_t.h"
#include "hdr/types/struct_dl_phdr_info.h"
#include "hdr/types/struct_link_map.h"
#include "src/__support/CPP/string_view.h"
#include "src/__support/libc_errno.h"
#include "src/dlfcn/dladdr.h"
#include "src/dlfcn/dlclose.h"
#include "src/dlfcn/dlerror.h"
#include "src/dlfcn/dlinfo.h"
#include "src/dlfcn/dlopen.h"
#include "src/dlfcn/dlsym.h"
#include "src/link/dl_iterate_phdr.h"
#include "test/UnitTest/Test.h"

namespace {

struct PhdrSearchCtx {
  const void *target_base;
  int visited_count;
  bool found_target;
};

int check_phdr_callback(struct dl_phdr_info *info, [[maybe_unused]] size_t size,
                        void *data) {
  auto *ctx = static_cast<PhdrSearchCtx *>(data);
  ++ctx->visited_count;
  if (reinterpret_cast<const void *>(info->dlpi_addr) == ctx->target_base)
    ctx->found_target = true;
  return 0;
}

} // namespace

TEST(LlvmLibcDlfcnTest, ErrorStateOnMissingModule) {
  (void)LIBC_NAMESPACE::dlerror();
  EXPECT_EQ(LIBC_NAMESPACE::dlerror(), static_cast<char *>(nullptr));

  LIBC_NAMESPACE::libc_errno = EINVAL;
  void *bad =
      LIBC_NAMESPACE::dlopen("/nonexistent/llvm_libc_missing_mod.so", RTLD_NOW);
  EXPECT_EQ(bad, nullptr);
  EXPECT_EQ(static_cast<int>(LIBC_NAMESPACE::libc_errno), EINVAL);

  char *err = LIBC_NAMESPACE::dlerror();
  ASSERT_NE(err, static_cast<char *>(nullptr));
  EXPECT_GT(LIBC_NAMESPACE::cpp::string_view(err).size(), size_t{0});
  EXPECT_EQ(LIBC_NAMESPACE::dlerror(), static_cast<char *>(nullptr));

  // Bare SONAME lookup probes LD_LIBRARY_PATH and default library directories
  // without polluting caller errno.
  LIBC_NAMESPACE::libc_errno = 0;
  EXPECT_EQ(
      LIBC_NAMESPACE::dlopen("llvm_libc_missing_bare_soname.so", RTLD_NOW),
      nullptr);
  EXPECT_EQ(static_cast<int>(LIBC_NAMESPACE::libc_errno), 0);
  EXPECT_NE(LIBC_NAMESPACE::dlerror(), static_cast<char *>(nullptr));
}

TEST(LlvmLibcDlfcnTest, InvalidArgumentsAndMainExecutableHandle) {
  (void)LIBC_NAMESPACE::dlerror();

  // POSIX requires either RTLD_LAZY or RTLD_NOW in mode.
  EXPECT_EQ(LIBC_NAMESPACE::dlopen(DLFCN_TEST_MODULE_PATH, 0), nullptr);
  EXPECT_NE(LIBC_NAMESPACE::dlerror(), static_cast<char *>(nullptr));

  // Unknown flag bits must also be rejected.
  EXPECT_EQ(
      LIBC_NAMESPACE::dlopen(DLFCN_TEST_MODULE_PATH, RTLD_NOW | 0x4000000),
      nullptr);
  EXPECT_NE(LIBC_NAMESPACE::dlerror(), static_cast<char *>(nullptr));

  // dlopen(nullptr, RTLD_NOW) returns a handle to the main executable.
  void *main_handle = LIBC_NAMESPACE::dlopen(nullptr, RTLD_NOW);
  ASSERT_NE(main_handle, nullptr);
  EXPECT_EQ(LIBC_NAMESPACE::dlerror(), static_cast<char *>(nullptr));

  // Null symbol name must fail and set dlerror().
  EXPECT_EQ(LIBC_NAMESPACE::dlsym(main_handle, nullptr), nullptr);
  EXPECT_NE(LIBC_NAMESPACE::dlerror(), static_cast<char *>(nullptr));

  // Invalid / untracked handle must be rejected by dlsym, dlclose, and dlinfo.
  int untracked_object = 0;
  EXPECT_EQ(LIBC_NAMESPACE::dlsym(&untracked_object, "dlfcn_test_global_var"),
            nullptr);
  EXPECT_NE(LIBC_NAMESPACE::dlerror(), static_cast<char *>(nullptr));

  EXPECT_NE(LIBC_NAMESPACE::dlclose(&untracked_object), 0);
  EXPECT_NE(LIBC_NAMESPACE::dlerror(), static_cast<char *>(nullptr));

  struct link_map *lmap = nullptr;
  EXPECT_EQ(LIBC_NAMESPACE::dlinfo(&untracked_object, RTLD_DI_LINKMAP, &lmap),
            -1);
  EXPECT_NE(LIBC_NAMESPACE::dlerror(), static_cast<char *>(nullptr));

  // Null output pointer and invalid dlinfo request must fail cleanly.
  EXPECT_EQ(LIBC_NAMESPACE::dlinfo(main_handle, RTLD_DI_LINKMAP, nullptr), -1);
  EXPECT_NE(LIBC_NAMESPACE::dlerror(), static_cast<char *>(nullptr));

  EXPECT_EQ(LIBC_NAMESPACE::dlinfo(main_handle, -1, &lmap), -1);
  EXPECT_NE(LIBC_NAMESPACE::dlerror(), static_cast<char *>(nullptr));

  // dladdr on null or unmatched addresses and null Dl_info pointer returns 0.
  Dl_info info{};
  EXPECT_EQ(LIBC_NAMESPACE::dladdr(nullptr, &info), 0);
  EXPECT_EQ(LIBC_NAMESPACE::dladdr(reinterpret_cast<const void *>(uintptr_t{1}),
                                   &info),
            0);
  EXPECT_EQ(LIBC_NAMESPACE::dladdr(&untracked_object, nullptr), 0);

  // Defensive null-callback guard on dl_iterate_phdr.
  EXPECT_EQ(LIBC_NAMESPACE::dl_iterate_phdr(nullptr, nullptr), 0);
  EXPECT_EQ(LIBC_NAMESPACE::dlclose(main_handle), 0);
}

TEST(LlvmLibcDlfcnTest, OpenLookupAddrInfoIterateAndClose) {
  (void)LIBC_NAMESPACE::dlerror();

  // RTLD_NOLOAD before loading should return nullptr without error.
  EXPECT_EQ(
      LIBC_NAMESPACE::dlopen(DLFCN_TEST_MODULE_PATH, RTLD_NOW | RTLD_NOLOAD),
      nullptr);
  EXPECT_EQ(LIBC_NAMESPACE::dlerror(), static_cast<char *>(nullptr));

  // Successful dlopen must preserve caller errno.
  LIBC_NAMESPACE::libc_errno = 0;
  void *handle =
      LIBC_NAMESPACE::dlopen(DLFCN_TEST_MODULE_PATH, RTLD_NOW | RTLD_LOCAL);
  ASSERT_NE(handle, nullptr);
  EXPECT_EQ(static_cast<int>(LIBC_NAMESPACE::libc_errno), 0);
  EXPECT_EQ(LIBC_NAMESPACE::dlerror(), static_cast<char *>(nullptr));

  // RTLD_NOLOAD while loaded returns the existing module handle.
  void *noload_handle =
      LIBC_NAMESPACE::dlopen(DLFCN_TEST_MODULE_PATH, RTLD_NOW | RTLD_NOLOAD);
  EXPECT_EQ(noload_handle, handle);

  // While loaded RTLD_LOCAL, RTLD_DEFAULT must not find module-local symbols.
  EXPECT_EQ(LIBC_NAMESPACE::dlsym(RTLD_DEFAULT, "dlfcn_test_global_var"),
            nullptr);
  EXPECT_NE(LIBC_NAMESPACE::dlerror(), static_cast<char *>(nullptr));

  // Missing symbol sets dlerror().
  EXPECT_EQ(LIBC_NAMESPACE::dlsym(handle, "missing_symbol_name_xyz"), nullptr);
  EXPECT_NE(LIBC_NAMESPACE::dlerror(), static_cast<char *>(nullptr));
  EXPECT_EQ(LIBC_NAMESPACE::dlerror(), static_cast<char *>(nullptr));

  // Lookup global variable and exported function; verify DT_INIT_ARRAY ran.
  auto *global_ptr = static_cast<int *>(
      LIBC_NAMESPACE::dlsym(handle, "dlfcn_test_global_var"));
  ASSERT_NE(global_ptr, nullptr);
  EXPECT_EQ(*global_ptr, 42);

  using ComputeFn = int (*)(int);
  auto compute_fn = reinterpret_cast<ComputeFn>(
      LIBC_NAMESPACE::dlsym(handle, "dlfcn_test_compute"));
  ASSERT_NE(compute_fn, nullptr);
  EXPECT_EQ(compute_fn(10), 137);

  // Lookup dynamic TLS variable via explicit module handle.
  auto *tls_ptr =
      static_cast<int *>(LIBC_NAMESPACE::dlsym(handle, "dlfcn_test_tls_var"));
  ASSERT_NE(tls_ptr, nullptr);
  EXPECT_EQ(*tls_ptr, 77);
  EXPECT_EQ(LIBC_NAMESPACE::dlerror(), static_cast<char *>(nullptr));

  // Promote module to RTLD_GLOBAL and verify RTLD_DEFAULT and RTLD_NEXT resolve
  // global data, functions, and dynamic TLS symbols.
  EXPECT_EQ(
      LIBC_NAMESPACE::dlopen(DLFCN_TEST_MODULE_PATH, RTLD_NOW | RTLD_GLOBAL),
      handle);
  EXPECT_EQ(LIBC_NAMESPACE::dlsym(RTLD_DEFAULT, "dlfcn_test_global_var"),
            static_cast<void *>(global_ptr));
  EXPECT_EQ(LIBC_NAMESPACE::dlerror(), static_cast<char *>(nullptr));

  EXPECT_EQ(LIBC_NAMESPACE::dlsym(RTLD_NEXT, "dlfcn_test_compute"),
            reinterpret_cast<void *>(compute_fn));
  EXPECT_EQ(LIBC_NAMESPACE::dlerror(), static_cast<char *>(nullptr));

  EXPECT_EQ(LIBC_NAMESPACE::dlsym(RTLD_DEFAULT, "dlfcn_test_tls_var"),
            static_cast<void *>(tls_ptr));
  EXPECT_EQ(LIBC_NAMESPACE::dlerror(), static_cast<char *>(nullptr));
  EXPECT_EQ(LIBC_NAMESPACE::dlsym(RTLD_NEXT, "dlfcn_test_tls_var"),
            static_cast<void *>(tls_ptr));
  EXPECT_EQ(LIBC_NAMESPACE::dlerror(), static_cast<char *>(nullptr));

  // Verify dladdr resolves the module base and exact symbol.
  Dl_info info{};
  ASSERT_NE(
      LIBC_NAMESPACE::dladdr(reinterpret_cast<const void *>(compute_fn), &info),
      0);
  EXPECT_NE(info.dli_fbase, nullptr);
  ASSERT_NE(info.dli_sname, nullptr);
  EXPECT_STREQ(info.dli_sname, "dlfcn_test_compute");
  EXPECT_EQ(info.dli_saddr, reinterpret_cast<void *>(compute_fn));

  // Verify dlinfo(RTLD_DI_LINKMAP, RTLD_DI_PHDR, RTLD_DI_TLS_MODID,
  // RTLD_DI_TLS_DATA).
  struct link_map *lmap = nullptr;
  EXPECT_EQ(LIBC_NAMESPACE::dlinfo(handle, RTLD_DI_LINKMAP, &lmap), 0);
  ASSERT_NE(lmap, static_cast<struct link_map *>(nullptr));
  EXPECT_EQ(reinterpret_cast<void *>(lmap->l_addr), info.dli_fbase);

  const ElfW(Phdr) *phdrs = nullptr;
  int phnum = LIBC_NAMESPACE::dlinfo(handle, RTLD_DI_PHDR, &phdrs);
  EXPECT_GT(phnum, 0);
  EXPECT_NE(phdrs, static_cast<const ElfW(Phdr) *>(nullptr));

  size_t tls_modid = 0;
  EXPECT_EQ(LIBC_NAMESPACE::dlinfo(handle, RTLD_DI_TLS_MODID, &tls_modid), 0);
  EXPECT_GE(tls_modid, size_t{1});

  void *tls_data = nullptr;
  EXPECT_EQ(LIBC_NAMESPACE::dlinfo(handle, RTLD_DI_TLS_DATA, &tls_data), 0);
  EXPECT_EQ(tls_data, static_cast<void *>(tls_ptr));

  // Verify dl_iterate_phdr visits the dynamically loaded module.
  PhdrSearchCtx search_ctx{info.dli_fbase, 0, false};
  EXPECT_EQ(LIBC_NAMESPACE::dl_iterate_phdr(&check_phdr_callback, &search_ctx),
            0);
  EXPECT_GE(search_ctx.visited_count, 2);
  EXPECT_TRUE(search_ctx.found_target);

  // dlclose is currently a POSIX-compliant reference-keeping operation; use
  // static storage and clear the registered pointer before returning so the
  // resident test module never holds a dangling stack address.
  static int fini_called = 0;
  using SetFiniFn = void (*)(int *);
  auto set_fini = reinterpret_cast<SetFiniFn>(
      LIBC_NAMESPACE::dlsym(handle, "dlfcn_test_set_fini_flag"));
  ASSERT_NE(set_fini, nullptr);
  set_fini(&fini_called);
  EXPECT_EQ(LIBC_NAMESPACE::dlclose(handle), 0);
  EXPECT_EQ(fini_called, 0);
  set_fini(nullptr);
}
