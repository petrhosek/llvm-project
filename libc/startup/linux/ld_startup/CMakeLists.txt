set(libc_has_ld_arch FALSE)
if(LIBC_TARGET_OS_IS_LINUX AND
   (LIBC_TARGET_ARCHITECTURE_IS_X86_64 OR
    LIBC_TARGET_ARCHITECTURE_IS_AARCH64 OR
    LIBC_TARGET_ARCHITECTURE_IS_ANY_RISCV OR
    LIBC_TARGET_ARCHITECTURE_IS_ARM))
  set(libc_has_ld_arch TRUE)
endif()

if(libc_has_ld_arch AND EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/posix-startup.cpp")
  set(ld_startup_deps
    libc.hdr.errno_macros
    libc.hdr.fcntl_macros
    libc.hdr.link_macros
    libc.hdr.stdint_proxy
    libc.hdr.sys_mman_macros
    libc.hdr.types.size_t
    libc.hdr.types.struct_dl_phdr_info
    libc.hdr.types.struct_iovec
    libc.hdr.types.struct_link_map
    libc.src.__support.alloc_checker
    libc.src.__support.common
    libc.src.__support.intrusive_containers
    libc.src.__support.libc_assert
    libc.src.__support.libc_errno
    libc.src.__support.macros.asm
    libc.src.__support.macros.attributes
    libc.src.__support.macros.config
    libc.src.__support.OSUtil.posix_syscalls
    libc.src.__support.OSUtil.unique_fd
    libc.src.__support.printf_core.printf_main
    libc.src.__support.printf_core.printf_to_callback
    libc.src.__support.StringUtil.error_to_string
    libc.src.__support.threads.callonce
    libc.src.__support.elfldltl.headers
    libc.src.__support.elfldltl.elfldltl
    libc.src.__support.ld.headers
    libc.src.__support.ld.static_tls_get_addr
    libc.src.__support.ld.tlsdesc_runtime_static
    libc.src.__support.symbolizer_markup.headers
    libc.src.__support.trivial_allocator.headers
    libc.src.__support.trivial_allocator.stub_delete
    libc.src.__support.CPP.algorithm
    libc.src.__support.CPP.array
    libc.src.__support.CPP.bit
    libc.src.__support.CPP.compare
    libc.src.__support.CPP.concepts
    libc.src.__support.CPP.cstddef
    libc.src.__support.CPP.expected
    libc.src.__support.CPP.functional
    libc.src.__support.CPP.inplace_vector
    libc.src.__support.CPP.iterator
    libc.src.__support.CPP.limits
    libc.src.__support.CPP.memory
    libc.src.__support.CPP.new
    libc.src.__support.CPP.optional
    libc.src.__support.CPP.ranges
    libc.src.__support.CPP.span
    libc.src.__support.CPP.string
    libc.src.__support.CPP.string_view
    libc.src.__support.CPP.tuple
    libc.src.__support.CPP.type_traits
    libc.src.__support.CPP.utility
    libc.src.__support.CPP.variant
    libc.src.string.string_utils
    libc.src.string.memory_utils.inline_memcmp
    libc.src.string.memory_utils.inline_memcpy
    libc.src.string.memory_utils.inline_memmove
    libc.src.string.memory_utils.inline_memset
  )

  add_object_library(
    ld_startup_objects
    SRCS
      log-posix.cpp
      mutable-abi.cpp
      posix-startup.cpp
      posix-startup.S
      standalone-assert.cpp
      startup-diagnostics.cpp
      startup_errno.cpp
    HDRS
      allocator.h
      mutable-abi.h
      posix.h
      startup-bootstrap.h
      startup-diagnostics.h
      startup-load.h
    CXX_STANDARD
      23
    COMPILE_OPTIONS
      -fPIC
      -DNDEBUG
      -ffreestanding
      -fno-builtin
      -fno-stack-protector
      -fsized-deallocation
      -Wno-unused-parameter
      -Wno-ctad-maybe-unsupported
      -Wno-covered-switch-default
      -Wno-missing-field-initializers
      -Wno-shadow
      -DHAVE_LLVM_PROFDATA=0
      -DTLSDESC_RETAIN=
      -DLIBC_COPT_PRINTF_DISABLE_FLOAT
      -DLIBC_COPT_PRINTF_DISABLE_STRERROR
      -DLIBC_COPT_PRINTF_DISABLE_WRITE_INT
      -DLIBC_COPT_PRINTF_DISABLE_WIDE
      -DLIBC_COPT_PRINTF_DISABLE_FIXED_POINT
      -DLIBC_COPT_PRINTF_DISABLE_INDEX_MODE
    DEPENDS
      ${ld_startup_deps}
      libc.src.__support.OSUtil.linux.linux_util
  )

  if(LLVM_ENABLE_LLD)
    set(ld_self_base_script "${LIBC_SOURCE_DIR}/src/__support/elfldltl/self-base.ld")
  else()
    set(ld_self_base_script "${LIBC_SOURCE_DIR}/src/__support/elfldltl/self-base-bfd.ld")
  endif()

  add_library(
    libc.startup.linux.ld_startup
    SHARED
      $<TARGET_OBJECTS:libc.startup.linux.ld_startup.ld_startup_objects>
      $<TARGET_OBJECTS:libc.src.__support.elfldltl.elfldltl>
      $<TARGET_OBJECTS:libc.src.__support.ld.static_tls_get_addr>
      $<TARGET_OBJECTS:libc.src.__support.ld.tlsdesc_runtime_static>
      $<TARGET_OBJECTS:libc.src.__support.trivial_allocator.stub_delete>
      $<TARGET_OBJECTS:libc.src.__support.OSUtil.linux.linux_util>
  )
  add_dependencies(
    libc.startup.linux.ld_startup
    libc.startup.linux.ld_startup.ld_startup_objects
    libc.src.__support.elfldltl.elfldltl
    libc.src.__support.ld.static_tls_get_addr
    libc.src.__support.ld.tlsdesc_runtime_static
    libc.src.__support.trivial_allocator.stub_delete
    libc.src.__support.OSUtil.linux.linux_util
  )
  set(ld_so_link_opts
    -nostdlib
    -Wl,-soname,ld.so.1
    -Wl,-Bsymbolic
    -Wl,-e,_start
    -Wl,--no-undefined
    "${ld_self_base_script}"
  )
  if(explicit_target_triple AND LLVM_ENABLE_LLD)
    list(APPEND ld_so_link_opts --target=${explicit_target_triple})
  endif()
  target_link_options(libc.startup.linux.ld_startup PRIVATE ${ld_so_link_opts})
  set_target_properties(
    libc.startup.linux.ld_startup
    PROPERTIES
      LIBRARY_OUTPUT_DIRECTORY ${LIBC_LIBRARY_DIR}
      NO_SONAME ON
      OUTPUT_NAME "libc-ld"
      PREFIX ""
  )
  if(TARGET libc-startup)
    add_dependencies(libc-startup libc.startup.linux.ld_startup)
  endif()
endif()
