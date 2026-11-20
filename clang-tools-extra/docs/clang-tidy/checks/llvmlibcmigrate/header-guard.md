```{title} clang-tidy - llvmlibcmigrate-header-guard
```

# llvmlibcmigrate-header-guard

Rewrites header guards to follow the `LLVM_LIBC_<PATH>_H` convention with
configurable path prefix mappings.

When migrating external headers from a staging directory layout that differs
from the final `libc/` directory structure, {option}`HeaderPrefixMap` maps
staged directory prefixes to target `libc/`-relative paths before computing the
canonical guard macro. When a file already resides under a `/libc/` path, the
path relative to `libc/` is used automatically.

Example (with `HeaderPrefixMap` set to `include/foo/=src/__support/foo/`):

```cpp
// Before (include/foo/bar-baz.h):
#ifndef FOO_BAR_BAZ_H_
#define FOO_BAR_BAZ_H_
#endif  // FOO_BAR_BAZ_H_

// After:
#ifndef LLVM_LIBC_SRC___SUPPORT_FOO_BAR_BAZ_H
#define LLVM_LIBC_SRC___SUPPORT_FOO_BAR_BAZ_H
#endif // LLVM_LIBC_SRC___SUPPORT_FOO_BAR_BAZ_H
```

## Options

```{option} HeaderPrefixMap

A semicolon-separated list of `from=to` path prefix mappings applied to header
file paths before generating the `LLVM_LIBC_*` guard macro (for example
`include/foo/=src/__support/foo/;bar/=src/bar/`). Default is `""`.
```
