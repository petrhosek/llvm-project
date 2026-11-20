```{title} clang-tidy - llvmlibcmigrate-fuchsia-api
```

# llvmlibcmigrate-fuchsia-api

Migrates Fuchsia SDK and Zircon (`fit`, `fbl`, `zircon`, `<lib/arch/asm.h>`)
headers, types, functions, and macros to freestanding `llvm-libc` internal
equivalents.

The check performs the following migrations:

- Migrates `<lib/fit/result.h>` to `"src/__support/CPP/expected.h"`, removes
  unused `<lib/fit/defer.h>` and `<lib/fit/function.h>` includes, and rewrites
  `fit::result`:
  - `fit::result<E>` -> `cpp::expected<void, E>`.
  - `fit::result<E, V>` -> `cpp::expected<V, E>` (reversing template parameters
    and rewriting nested `std::*`, `cpp20::*`, `fit::*`, and `fbl::*` tokens in
    a single non-overlapping replacement).
  - `fit::ok(...)` -> `cpp::ok(...)`, `fit::error(...)` / `fit::error{...}` ->
    `cpp::unexpected(...)` / `cpp::unexpected{...}`, and `fit::failed` ->
    `cpp::failed` (`fit::failed()` -> `cpp::unexpected(cpp::failed{})`).
  - `.is_ok()` -> `.has_value()`, `.is_error()` -> `!...has_value()` (simplifying
    `!r.is_error()` to `r.has_value()`), `.error_value()` -> `.error()`,
    `.take_value()` -> `cpp::move(*...)`, and `.take_error()` ->
    `cpp::unexpected(cpp::move(...error()))` on `fit::result` receivers while
    leaving unrelated methods named `take_error()` untouched.
- Migrates `fbl` headers and types:
  - `<fbl/alloc_checker.h>` + `fbl::AllocChecker` -> `"src/__support/alloc-checker.h"`
    + `AllocChecker` (`LIBC_NAMESPACE::AllocChecker` inside global
    `operator new`/`delete` signatures), `ac.check()` -> contextual `bool` or
    `static_cast<bool>(ac)`, and `fbl::make_unique_checked` ->
    `make_unique_checked`.
  - `<fbl/vector.h>` + `fbl::Vector` -> `"src/__support/alloc_checker_vector.h"`
    + `AllocCheckerVector` (including template-template arguments).
  - `<fbl/array.h>` + `fbl::Array` / `fbl::MakeArray` ->
    `"src/__support/heap_array.h"` + `HeapArray` / `make_heap_array`.
  - `<fbl/intrusive_double_list.h>` / `<fbl/intrusive_single_list.h>` ->
    `"src/__support/intrusive_containers.h"` (stripping `fbl::` on
    `DoublyLinkedList`, `DoublyLinkedListable`, `SinglyLinkedList`,
    `SinglyLinkedListable`, `NodeState`, `DefaultObjectTag`, and `SizeOrder`).
  - `<fbl/unique_fd.h>` + `fbl::unique_fd` ->
    `"src/__support/OSUtil/unique_fd.h"` + `UniqueFd`.
- Migrates `<zircon/compiler.h>` (`__CONSTINIT`, `__NO_UNIQUE_ADDRESS`,
  `__EXPORT`, `__TA_*`) to `"src/__support/macros/attributes.h"` (`LIBC_CONSTINIT`,
  `LIBC_NO_UNIQUE_ADDRESS`, `LIBC_DL_EXPORT`, `LIBC_TA_*`), `<zircon/assert.h>`
  (`ZX_ASSERT`, `ZX_DEBUG_ASSERT`) to `"src/__support/libc_assert.h"`
  (`LIBC_ASSERT`), `<lib/arch/asm.h>` to `"src/__support/macros/asm.h"`, and
  `printf_core::Printf` / `PrintfNewline::kYes` to `printf_core::printf_to_callback`
  / `PrintfNewline::YES`.
- Strips dead `#ifdef __Fuchsia__` conditional blocks when `__Fuchsia__` is not
  defined, and migrates `extern "C"` passive dynamic-linker ABI declarations
  (`_ld_abi` and `_r_debug` inside `namespace ld`) to C++ linkage with explicit
  `LIBC_DL_EXPORT` default visibility and `__asm__` symbol labels so they link
  cleanly against mutable internal definitions without C-linkage type conflicts.

```cpp
// Before:
#include <fbl/alloc_checker.h>
#include <lib/fit/result.h>

fit::result<int, void *> allocate_checked(size_t n) {
  fbl::AllocChecker ac;
  void *p = new (ac) char[n];
  if (!ac.check())
    return fit::error{12};
  return fit::ok(p);
}

// After:
#include "src/__support/alloc-checker.h"
#include "src/__support/CPP/expected.h"

cpp::expected<void *, int> allocate_checked(size_t n) {
  AllocChecker ac;
  void *p = new (ac) char[n];
  if (!ac)
    return cpp::unexpected{12};
  return cpp::ok(p);
}
```

## Options

```{option} IncludePrefixMap

Semicolon-separated `from_prefix=to_prefix` rules rewriting matching `#include`
paths (including relative quoted `#include` directives whose resolved header
path matches `from_prefix`) to quoted `llvm-libc` internal header paths. Default
is `""`.
```

```{option} IncludeReplaceMap

Semicolon-separated `from=to1,to2` exact `#include` replacement rules (an empty
right-hand side `from=` removes matching `#include` directives). Default is `""`.
```
