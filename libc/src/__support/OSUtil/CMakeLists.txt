if(NOT EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/${LIBC_TARGET_OS})
  return()
endif()
add_subdirectory(${LIBC_TARGET_OS})

set(target_os_util libc.src.__support.OSUtil.${LIBC_TARGET_OS}.${LIBC_TARGET_OS}_util)
if(TARGET ${target_os_util})
  add_object_library(
    osutil
    ALIAS
      ${target_os_util}
    DEPENDS
      ${target_os_util}
  )
endif()

set(target_path libc.src.__support.OSUtil.${LIBC_TARGET_OS}.path)
if(TARGET ${target_path})
  add_header_library(
    path
    HDRS
      path.h
    DEPENDS
      ${target_path}
  )
endif()

set(target_posix_syscalls libc.src.__support.OSUtil.${LIBC_TARGET_OS}.posix_syscalls)
if(TARGET ${target_posix_syscalls})
  add_header_library(
    posix_syscalls
    HDRS
      posix_syscalls.h
    DEPENDS
      ${target_posix_syscalls}
      libc.src.__support.macros.properties.os
  )

  add_header_library(
    unique_fd
    HDRS
      unique_fd.h
    DEPENDS
      .posix_syscalls
      libc.src.__support.macros.attributes
      libc.src.__support.macros.config
  )
endif()
