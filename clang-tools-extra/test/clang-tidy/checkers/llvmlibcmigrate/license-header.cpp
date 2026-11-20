// RUN: split-file %s %t
// RUN: %check_clang_tidy -assume-filename=memory.hpp %t/bsd_header.hpp llvmlibcmigrate-license-header %t/memory
// RUN: %check_clang_tidy %t/no_header.cpp llvmlibcmigrate-license-header %t/source
// RUN: %check_clang_tidy -assume-filename=already_llvm.hpp %t/already_llvm.hpp llvmlibcmigrate-license-header %t/already_llvm

//--- bsd_header.hpp
// Copyright 2023 The Fuchsia Authors. All rights reserved.
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.
// CHECK-MESSAGES: :[[@LINE-3]]:1: warning: file does not start with the standard LLVM libc license header [llvmlibcmigrate-license-header]
// CHECK-FIXES: //===----------------------------------------------------------------------===//
// CHECK-FIXES-NEXT: //
// CHECK-FIXES-NEXT: // Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// CHECK-FIXES-NEXT: // See https://llvm.org/LICENSE.txt for license information.
// CHECK-FIXES-NEXT: // SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
// CHECK-FIXES-NEXT: //
// CHECK-FIXES-NEXT: //===----------------------------------------------------------------------===//

// Explanatory file documentation comment after blank line must be preserved.
// CHECK-FIXES: // Explanatory file documentation comment after blank line must be preserved.
#ifndef MEMORY_HPP_
#define MEMORY_HPP_
inline int get_zero() { return 0; }
#endif

//--- no_header.cpp
int global_val = 42;
// CHECK-MESSAGES: :[[@LINE-1]]:1: warning: file does not start with the standard LLVM libc license header [llvmlibcmigrate-license-header]
// CHECK-FIXES: //===----------------------------------------------------------------------===//
// CHECK-FIXES-NEXT: //
// CHECK-FIXES-NEXT: // Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// CHECK-FIXES-NEXT: // See https://llvm.org/LICENSE.txt for license information.
// CHECK-FIXES-NEXT: // SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
// CHECK-FIXES-NEXT: //
// CHECK-FIXES-NEXT: //===----------------------------------------------------------------------===//
// CHECK-FIXES-EMPTY:
// CHECK-FIXES-NEXT: int global_val = 42;

//--- already_llvm.hpp
//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef ALREADY_LLVM_HPP
#define ALREADY_LLVM_HPP
inline int ok_fn() { return 1; }
#endif // ALREADY_LLVM_HPP
