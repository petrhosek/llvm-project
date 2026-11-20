```{title} clang-tidy - llvmlibcmigrate-inline-decl
```

# llvmlibcmigrate-inline-decl

Annotates header functions and variables with `LIBC_INLINE` and
`LIBC_INLINE_VAR`.

For header functions (`inline`, `constexpr`, `consteval`, in-class member
definitions, and template definitions), the check:

- Places `LIBC_INLINE` at the start of the declaration specifier sequence—after
  any `template <...>` parameter lists, C++20 `requires` clauses, leading C++11
  `[[...]]` attributes, and `friend` specifiers—and removes any redundant
  `inline` keyword (including converting `static inline` to
  `LIBC_INLINE static`).
- Skips C++17 class template deduction guides, deleted functions, pure virtual
  functions, and lambda call operators.

For header variables (when {option}`AnnotateVariables` is enabled), the check
annotates `inline` and `constexpr` namespace-scope variables, variable
templates, and `static constexpr` data members with `LIBC_INLINE_VAR` while
leaving non-inline `static` data member declarations and local variables
unchanged.

Inserts `#include "src/__support/macros/attributes.h"` when needed, respecting
`#ifdef __ASSEMBLER__` / `#ifndef __ASSEMBLER__` guards in mixed C++/assembler
headers.

## Options

```{option} AnnotateVariables

When `true`, also annotates header `inline` and `constexpr` variables with
`LIBC_INLINE_VAR`. Default is `true`.
```
