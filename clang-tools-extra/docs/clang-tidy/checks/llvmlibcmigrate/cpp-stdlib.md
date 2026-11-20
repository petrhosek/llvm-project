```{title} clang-tidy - llvmlibcmigrate-cpp-stdlib
```

# llvmlibcmigrate-cpp-stdlib

Migrates C, C++ standard library, `<lib/stdcompat/*>`, and POSIX headers,
types, functions, and macros to freestanding `llvm-libc` internal equivalents.

The check performs the following migrations:

- Replaces C++ standard library `#include` directives (`<algorithm>`, `<array>`,
  `<atomic>`, `<bit>`, `<compare>`, `<concepts>`, `<cassert>`, `<cerrno>`,
  `<climits>`, `<cstdarg>`, `<cstddef>`, `<cstdint>`, `<cstdio>`, `<cstdlib>`,
  `<cstring>`, `<functional>`, `<initializer_list>`, `<inplace_vector>`,
  `<iterator>`, `<limits>`, `<memory>`, `<mutex>`, `<new>`, `<optional>`,
  `<ranges>`, `<span>`, `<sstream>`, `<string>`, `<string_view>`, `<tuple>`,
  `<type_traits>`, `<utility>`, `<variant>`) and `<lib/stdcompat/*>` shims with
  their freestanding `llvm-libc` internal headers (`"src/__support/CPP/*"`,
  including `"src/__support/CPP/stringstream.h"` for `<sstream>`, `<stdarg.h>`
  for `<cstdarg>`, and `hdr/*`), deduplicating repeated target includes and
  removing unneeded feature-test or `libc++` abort headers (`<version>`,
  `<__verbose_abort>`).
- Rewrites `std::*`, `std::ranges::*`, `std::views::*`, `cpp20::*`, `cpp23::*`,
  and `cpp26::*` namespace qualifiers to `cpp::*` while:
  - Preserving compiler/ABI-mandated `std::align_val_t` and `std::nothrow_t`.
  - Stripping `std::` on global C integer/pointer typedefs (`size_t`,
    `ptrdiff_t`, `uintptr_t`, `uint32_t`, `nullptr_t`, `va_list`, etc.).
  - Mapping `std::atomic` to `cpp::Atomic`, `std::memory_order*` to
    `cpp::MemoryOrder*`, and `std::mutex` to `Mutex`.
  - Skipping `struct std::hash<...>` specializations at translation-unit scope
    (handled by `llvmlibcmigrate-namespace`) and nested qualifiers inside 2-arg
    `fit::result<E, V>` specializations when `llvmlibcmigrate-fuchsia-api` is
    enabled so all checks compose in a single pass without overlapping FixIts.
- Rewrites `assert(...)` to `LIBC_ASSERT(...)`, `errno` to `libc_errno`,
  `constinit` to `LIBC_CONSTINIT` and `thread_local` to `LIBC_THREAD_LOCAL`
  (`"src/__support/macros/attributes.h"`), `memcpy`/`memset`/`memcmp` to
  `inline_memcpy`/`inline_memset`/`inline_memcmp`, `strlen` to
  `internal::string_length` (`"src/string/string_length.h"`), `abort` to
  `__builtin_trap`, `free` to `::free` (`"hdr/func/free.h"`), `putc` to
  `::putc` (`"hdr/func/putc.h"`), and ensures files using `delete` or placement
  `new` include `"src/__support/CPP/new.h"`.
- When {option}`MigratePosixApis` is enabled, replaces POSIX and Linux syscall
  headers (`<dlfcn.h>`, `<link.h>` including `"hdr/types/struct_link_map.h"`,
  `<elf.h>`, `<inttypes.h>`, `<fcntl.h>`, `<sys/mman.h>`, `<sys/uio.h>`,
  `<sys/stat.h>`, `<sys/types.h>`, `<sys/auxv.h>`, `<unistd.h>`,
  `<linux-syscall-support/linux_syscall_support.h>`, and
  `"linux_syscall_support.h"`) with `hdr/*` proxy headers and
  `"src/__support/OSUtil/{syscall,posix_syscalls}.h"`, and rewrites global
  POSIX calls (`mmap`, `munmap`, `mprotect`, `open`, `close`, `read`, `pread`,
  `write`, `writev`, `fstat`, `_exit`, `strerror`, `sysconf(_SC_PAGESIZE)`),
  plus `vasprintf` to `printf_core::vasprintf_compat`.

```cpp
// Before:
#include <cassert>
#include <cstring>
#include <span>

void copy_bytes(std::span<std::byte> dst, const char *src) {
  assert(dst.size() >= std::strlen(src));
  std::memcpy(dst.data(), src, std::strlen(src));
}

// After:
#include "src/__support/libc_assert.h"
#include "src/string/memory_utils/inline_memcpy.h"
#include "src/string/string_length.h"
#include "src/__support/CPP/span.h"

void copy_bytes(cpp::span<cpp::byte> dst, const char *src) {
  LIBC_ASSERT(dst.size() >= internal::string_length(src));
  inline_memcpy(dst.data(), src, internal::string_length(src));
}
```

## Options

```{option} IncludeReplaceMap

Semicolon-separated `from=to1,to2` mappings overriding or extending built-in
include replacements (an empty right-hand side `from=` deletes matching
`#include` directives). Default is `""`.
```

```{option} MigratePosixApis

When `true`, also migrates POSIX/system headers (`<dlfcn.h>`, `<link.h>`,
`<sys/mman.h>`, `<unistd.h>`, `linux_syscall_support.h`, etc.) and global POSIX
syscall/library functions to `llvm-libc` `hdr/*` and `posix_compat::*`
wrappers. Default is `true`.
```
