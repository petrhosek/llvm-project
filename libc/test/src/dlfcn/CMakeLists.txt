set(libc_has_ld_arch FALSE)
if(LIBC_TARGET_OS_IS_LINUX AND
   (LIBC_TARGET_ARCHITECTURE_IS_X86_64 OR
    LIBC_TARGET_ARCHITECTURE_IS_AARCH64 OR
    LIBC_TARGET_ARCHITECTURE_IS_ANY_RISCV OR
    LIBC_TARGET_ARCHITECTURE_IS_ARM))
  set(libc_has_ld_arch TRUE)
endif()

if(NOT libc_has_ld_arch OR
   NOT EXISTS "${LIBC_SOURCE_DIR}/src/dlfcn/dl/runtime-dynamic-linker.cpp")
  return()
endif()

add_libc_testsuite(libc-dlfcn-tests)

add_library(
  libc_dlfcn_test_module
  SHARED
    testdata/dlfcn_test_module.cpp
)
target_compile_options(
  libc_dlfcn_test_module
  PRIVATE
    -fPIC
    -ffreestanding
    -fno-builtin
    -fno-exceptions
    -fno-rtti
    -fno-stack-protector
)
target_link_options(
  libc_dlfcn_test_module
  PRIVATE
    -nostdlib
)

add_libc_test(
  dlfcn_test
  SUITE
    libc-dlfcn-tests
  SRCS
    dlfcn_test.cpp
  COMPILE_OPTIONS
    -DDLFCN_TEST_MODULE_PATH="$<TARGET_FILE:libc_dlfcn_test_module>"
  DEPENDS
    libc.hdr.dlfcn_macros
    libc.hdr.errno_macros
    libc.hdr.link_macros
    libc.hdr.stdint_proxy
    libc.hdr.types.dl_info
    libc.hdr.types.size_t
    libc.hdr.types.struct_dl_phdr_info
    libc.hdr.types.struct_link_map
    libc.src.__support.CPP.string_view
    libc.src.__support.libc_errno
    libc.src.dlfcn.dladdr
    libc.src.dlfcn.dlclose
    libc.src.dlfcn.dlerror
    libc.src.dlfcn.dlinfo
    libc.src.dlfcn.dlopen
    libc.src.dlfcn.dlsym
    libc.src.link.dl_iterate_phdr
)

if(TARGET libc.test.src.dlfcn.dlfcn_test.__unit__)
  add_dependencies(libc.test.src.dlfcn.dlfcn_test.__unit__ libc_dlfcn_test_module)
endif()
if(TARGET libc.test.src.dlfcn.dlfcn_test.__hermetic__)
  add_dependencies(libc.test.src.dlfcn.dlfcn_test.__hermetic__ libc_dlfcn_test_module)
endif()

if(TARGET libc.startup.linux.ld_startup)
  add_executable(
    libc_ld_startup_smoke_bin
    testdata/ld_startup_smoke.cpp
  )
  target_compile_options(
    libc_ld_startup_smoke_bin
    PRIVATE
      -fPIC
      -ffreestanding
      -fno-builtin
      -fno-exceptions
      -fno-rtti
      -fno-stack-protector
  )
  target_link_libraries(
    libc_ld_startup_smoke_bin
    PRIVATE
      libc_dlfcn_test_module
      libc.startup.linux.ld_startup
  )
  target_link_options(
    libc_ld_startup_smoke_bin
    PRIVATE
      -pie
      -nostdlib
      "-Wl,--dynamic-linker=$<TARGET_FILE:libc.startup.linux.ld_startup>"
      "-Wl,-rpath,$<TARGET_FILE_DIR:libc_dlfcn_test_module>"
  )
  add_dependencies(
    libc_ld_startup_smoke_bin
    libc.startup.linux.ld_startup
    libc_dlfcn_test_module
  )
  add_custom_target(
    libc-ld-startup-smoke-test
    COMMAND $<TARGET_FILE:libc_ld_startup_smoke_bin>
    COMMAND ${CMAKE_COMMAND} -E env LD_DEBUG=1 $<TARGET_FILE:libc_ld_startup_smoke_bin>
    DEPENDS
      libc_ld_startup_smoke_bin
      libc.startup.linux.ld_startup
      libc_dlfcn_test_module
    COMMENT "Running dynamically linked PIE binary under freestanding libc-ld.so"
  )
  add_dependencies(libc-dlfcn-tests libc-ld-startup-smoke-test)
endif()
