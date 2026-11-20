```{title} clang-tidy - llvmlibcmigrate-license-header
```

# llvmlibcmigrate-license-header

Replaces non-LLVM leading copyright comments or missing headers with the
canonical LLVM `Apache-2.0 WITH LLVM-exception` license banner.

If a file begins with a non-LLVM copyright comment block (for example a BSD or
MIT copyright header), that leading comment block is replaced with the standard
7-line LLVM license banner while preserving any subsequent file-level
documentation comments separated by a blank line. If a file has no leading
comment block, the standard banner is inserted at the top of the file. Files
whose leading comments already contain
`SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception` are left unchanged.

Example:

```cpp
// Before:
// Copyright 2023 Example Authors.
// BSD-style license.

#ifndef LLVM_LIBC_SRC___SUPPORT_MEMORY_H
#define LLVM_LIBC_SRC___SUPPORT_MEMORY_H
#endif // LLVM_LIBC_SRC___SUPPORT_MEMORY_H

// After:
//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_LIBC_SRC___SUPPORT_MEMORY_H
#define LLVM_LIBC_SRC___SUPPORT_MEMORY_H
#endif // LLVM_LIBC_SRC___SUPPORT_MEMORY_H
```
