set(libc_has_ld_arch FALSE)
if(LIBC_TARGET_OS_IS_LINUX AND
   (LIBC_TARGET_ARCHITECTURE_IS_X86_64 OR
    LIBC_TARGET_ARCHITECTURE_IS_AARCH64 OR
    LIBC_TARGET_ARCHITECTURE_IS_ANY_RISCV OR
    LIBC_TARGET_ARCHITECTURE_IS_ARM))
  set(libc_has_ld_arch TRUE)
endif()

if(libc_has_ld_arch AND EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/dl/runtime-dynamic-linker.cpp")
  add_subdirectory(dl)

  set(dlfcn_migrated_compile_options
    -fsized-deallocation
    -Wno-unused-parameter
    -Wno-ctad-maybe-unsupported
    -Wno-covered-switch-default
    -Wno-missing-field-initializers
    -Wno-shadow
    -DLIBC_HAS_MIGRATED_DL_RUNTIME=1
  )

  set(dlfcn_runtime_deps
    libc.hdr.dlfcn_macros
    libc.hdr.errno_macros
    libc.hdr.fcntl_macros
    libc.hdr.link_macros
    libc.hdr.stdint_proxy
    libc.hdr.types.dl_info
    libc.hdr.types.size_t
    libc.hdr.types.struct_dl_phdr_info
    libc.hdr.types.struct_link_map
    libc.src.__support.alloc_checker
    libc.src.__support.common
    libc.src.__support.heap_array
    libc.src.__support.libc_errno
    libc.src.__support.macros.attributes
    libc.src.__support.macros.config
    libc.src.__support.OSUtil.posix_syscalls
    libc.src.__support.OSUtil.unique_fd
    libc.src.__support.printf_core.printf_main
    libc.src.__support.OSUtil.osutil
    libc.src.__support.StringUtil.error_to_string
    libc.src.__support.threads.callonce
    libc.src.__support.threads.mutex
    libc.src.__support.elfldltl.headers
    libc.src.__support.elfldltl.elfldltl
    libc.src.__support.ld.headers
    libc.src.__support.ld.tlsdesc_runtime_static
    libc.src.__support.CPP.expected
    libc.src.__support.CPP.new
    libc.src.__support.CPP.optional
    libc.src.__support.CPP.span
    libc.src.__support.CPP.string_view
    libc.src.__support.CPP.unique_ptr
    libc.src.__support.CPP.utility
    libc.src.__support.freelist_heap
    libc.config.app_h
    libc.src.dlfcn.dl.dl_impl
    libc.src.errno.errno
    libc.src.string.string_utils
    libc.src.string.memory_utils.inline_memcpy
  )

  add_object_library(
    dl_runtime_state
    SRCS
      dl_runtime_state.cpp
    HDRS
      dl_runtime_state.h
    CXX_STANDARD
      23
    COMPILE_OPTIONS
      ${dlfcn_migrated_compile_options}
    DEPENDS
      ${dlfcn_runtime_deps}
  )

  set(dlfcn_entrypoint_deps
    .dl_runtime_state
    libc.src.errno.errno
  )
else()
  add_object_library(
    dl_runtime_state
    SRCS
      dl_runtime_state.cpp
    HDRS
      dl_runtime_state.h
    DEPENDS
      libc.hdr.stdint_proxy
      libc.hdr.types.dl_info
      libc.hdr.types.size_t
      libc.hdr.types.struct_dl_phdr_info
      libc.src.__support.macros.config
  )
  set(dlfcn_entrypoint_deps .dl_runtime_state)
endif()

add_entrypoint_object(
  dlclose
  SRCS
    dlclose.cpp
  HDRS
    dlclose.h
  DEPENDS
    ${dlfcn_entrypoint_deps}
)

add_entrypoint_object(
  dlerror
  SRCS
    dlerror.cpp
  HDRS
    dlerror.h
  DEPENDS
    ${dlfcn_entrypoint_deps}
)

add_entrypoint_object(
  dlopen
  SRCS
    dlopen.cpp
  HDRS
    dlopen.h
  DEPENDS
    ${dlfcn_entrypoint_deps}
)

add_entrypoint_object(
  dlsym
  SRCS
    dlsym.cpp
  HDRS
    dlsym.h
  DEPENDS
    libc.hdr.stdint_proxy
    ${dlfcn_entrypoint_deps}
)

add_entrypoint_object(
  dlinfo
  SRCS
    dlinfo.cpp
  HDRS
    dlinfo.h
  DEPENDS
    ${dlfcn_entrypoint_deps}
)

add_entrypoint_object(
  dladdr
  SRCS
    dladdr.cpp
  HDRS
    dladdr.h
  DEPENDS
    libc.hdr.types.dl_info
    ${dlfcn_entrypoint_deps}
)
