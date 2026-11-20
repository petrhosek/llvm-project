// RUN: split-file %s %t
// RUN: mkdir -p %t/elfldltl/include/lib/elfldltl %t/libc/src/dlfcn/dl
// RUN: %check_clang_tidy -assume-filename=alloc-checker-container.hpp \
// RUN:   %t/mapped_guard.hpp llvmlibcmigrate-header-guard \
// RUN:   %t/elfldltl/include/lib/elfldltl/alloc-checker-container \
// RUN:   -- -config="{CheckOptions: {llvmlibcmigrate-header-guard.HeaderPrefixMap: 'elfldltl/include/lib/elfldltl/=src/__support/elfldltl/;ld/include/lib/ld/=src/__support/ld/'}}"
// RUN: %check_clang_tidy -assume-filename=runtime-module.hpp \
// RUN:   %t/in_libc_tree.hpp llvmlibcmigrate-header-guard \
// RUN:   %t/libc/src/dlfcn/dl/runtime-module
// RUN: %check_clang_tidy -assume-filename=already_good.hpp \
// RUN:   %t/already_good.hpp llvmlibcmigrate-header-guard \
// RUN:   %t/already_good

//--- mapped_guard.hpp
#ifndef SRC_LIB_ELFLDLTL_INCLUDE_LIB_ELFLDLTL_ALLOC_CHECKER_CONTAINER_H_
// CHECK-MESSAGES: :[[@LINE-1]]:9: warning: header guard does not follow preferred style [llvmlibcmigrate-header-guard]
// CHECK-FIXES: #ifndef LLVM_LIBC_SRC___SUPPORT_ELFLDLTL_ALLOC_CHECKER_CONTAINER_HPP
#define SRC_LIB_ELFLDLTL_INCLUDE_LIB_ELFLDLTL_ALLOC_CHECKER_CONTAINER_H_
// CHECK-FIXES: #define LLVM_LIBC_SRC___SUPPORT_ELFLDLTL_ALLOC_CHECKER_CONTAINER_HPP

int mapped_guard_decl();

#endif  // SRC_LIB_ELFLDLTL_INCLUDE_LIB_ELFLDLTL_ALLOC_CHECKER_CONTAINER_H_
// CHECK-FIXES: #endif // LLVM_LIBC_SRC___SUPPORT_ELFLDLTL_ALLOC_CHECKER_CONTAINER_HPP

//--- in_libc_tree.hpp
#ifndef LIB_DL_RUNTIME_MODULE_H_
// CHECK-MESSAGES: :[[@LINE-1]]:9: warning: header guard does not follow preferred style [llvmlibcmigrate-header-guard]
// CHECK-FIXES: #ifndef LLVM_LIBC_SRC_DLFCN_DL_RUNTIME_MODULE_HPP
#define LIB_DL_RUNTIME_MODULE_H_
// CHECK-FIXES: #define LLVM_LIBC_SRC_DLFCN_DL_RUNTIME_MODULE_HPP

int runtime_module_decl();

#endif
// CHECK-FIXES: #endif // LLVM_LIBC_SRC_DLFCN_DL_RUNTIME_MODULE_HPP

//--- already_good.hpp
#ifndef LLVM_LIBC_ALREADY_GOOD_HPP
#define LLVM_LIBC_ALREADY_GOOD_HPP

int already_good_decl();

#endif // LLVM_LIBC_ALREADY_GOOD_HPP
