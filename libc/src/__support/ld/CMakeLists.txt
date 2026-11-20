if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/abi.h")
  set(ld_support_deps
    libc.hdr.link_macros
    libc.hdr.stdint_proxy
    libc.hdr.types.struct_dl_phdr_info
    libc.hdr.types.struct_link_map
    libc.src.__support.alloc_checker
    libc.src.__support.common
    libc.src.__support.libc_assert
    libc.src.__support.macros.asm
    libc.src.__support.macros.attributes
    libc.src.__support.macros.config
    libc.src.__support.OSUtil.posix_syscalls
    libc.src.__support.elfldltl.headers
    libc.src.__support.symbolizer_markup.headers
    libc.src.__support.CPP.array
    libc.src.__support.CPP.bit
    libc.src.__support.CPP.compare
    libc.src.__support.CPP.concepts
    libc.src.__support.CPP.cstddef
    libc.src.__support.CPP.expected
    libc.src.__support.CPP.functional
    libc.src.__support.CPP.iterator
    libc.src.__support.CPP.limits
    libc.src.__support.CPP.new
    libc.src.__support.CPP.optional
    libc.src.__support.CPP.ranges
    libc.src.__support.CPP.span
    libc.src.__support.CPP.string_view
    libc.src.__support.CPP.tuple
    libc.src.__support.CPP.type_traits
    libc.src.__support.CPP.utility
  )

  add_header_library(
    headers
    HDRS
      abi.h
      bootstrap.h
      decoded-module-in-memory.h
      decoded-module.h
      diagnostics.h
      dl-phdr-info.h
      ld_abi.h
      load-module.h
      load.h
      log-posix.h
      memory.h
      module.h
      tls.h
      tlsdesc.h
    DEPENDS
      ${ld_support_deps}
  )

  set(libc_has_ld_arch FALSE)
  if(LIBC_TARGET_OS_IS_LINUX AND
     (LIBC_TARGET_ARCHITECTURE_IS_X86_64 OR
      LIBC_TARGET_ARCHITECTURE_IS_AARCH64 OR
      LIBC_TARGET_ARCHITECTURE_IS_ANY_RISCV OR
      LIBC_TARGET_ARCHITECTURE_IS_ARM))
    set(libc_has_ld_arch TRUE)
  endif()

  if(libc_has_ld_arch AND EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/static-tls-get-addr.cpp")
    add_object_library(
      static_tls_get_addr
      SRCS
        static-tls-get-addr.cpp
      CXX_STANDARD
        23
      COMPILE_OPTIONS
        -fPIC
        -fno-stack-protector
        -fsized-deallocation
        -Wno-unused-parameter
        -Wno-ctad-maybe-unsupported
        -Wno-covered-switch-default
        -Wno-missing-field-initializers
        -Wno-shadow
      DEPENDS
        .headers
        ${ld_support_deps}
        libc.src.__support.elfldltl.elfldltl
    )
  endif()

  if(libc_has_ld_arch AND EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/tlsdesc-runtime-static.S")
    add_object_library(
      tlsdesc_runtime_static
      SRCS
        tlsdesc-runtime-static.S
        tlsdesc-runtime-undefined-weak.S
      COMPILE_OPTIONS
        -fPIC
        -fno-stack-protector
        -DTLSDESC_RETAIN=
      DEPENDS
        .headers
        libc.src.__support.macros.asm
    )
  endif()
endif()
