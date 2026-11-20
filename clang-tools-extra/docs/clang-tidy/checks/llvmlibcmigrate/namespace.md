```{title} clang-tidy - llvmlibcmigrate-namespace
```

# llvmlibcmigrate-namespace

Wraps migrated namespaces and file-scope declarations in
`namespace LIBC_NAMESPACE_DECL` and migrates `std::hash` specializations to
`cpp::hash`.

Specifically, the check:

- Wraps top-level namespaces listed in {option}`MigratedNamespaces` (including
  C++17 nested `namespace a::b` and attribute-annotated
  `namespace [[gnu::visibility("hidden")]] a`) in
  `namespace LIBC_NAMESPACE_DECL { ... }`, while preserving explicit
  `[[gnu::visibility("protected")]]` visibility on non-`extern "C"`
  namespace-scope `extern` ABI variable declarations that carry an explicit
  `__asm__` symbol label.
- Normalizes `namespace LIBC_NAMESPACE { ... }` and C++17 nested
  `namespace LIBC_NAMESPACE::a::b { ... }` declarations to use
  `LIBC_NAMESPACE_DECL` without producing ill-formed C++17 nested namespace
  attributes.
- Migrates explicit and partial `std::hash<...>` specializations at translation
  unit scope to `namespace LIBC_NAMESPACE_DECL { namespace cpp { struct hash<...>; } }`.
- Wraps file-scope declarations and anonymous namespaces in implementation
  files inside `namespace LIBC_NAMESPACE_DECL { ... }`, while keeping global
  `operator new` and `operator delete` overloads in the global namespace per
  C++ `[basic.stc.dynamic.allocation]/1`, qualifying migrated types in their
  signatures with `LIBC_NAMESPACE::`, adding
  `// NOLINTNEXTLINE(llvmlibc-implementation-in-namespace)` on global
  `operator delete` definitions, and rewriting `.hidden _Zdl...` /
  `.hidden _Zda...` (and Mach-O `.private_extern`) file-scope inline assembly
  directives to hide `LIBC_NAMESPACE`-renamed `operator delete` symbols.
- Rewrites root-qualified references to migrated namespaces (`::foo::Bar`) to
  `LIBC_NAMESPACE::foo::Bar`.
- Inserts `#include "src/__support/macros/config.h"` when needed, respecting
  `#ifdef __ASSEMBLER__` / `#ifndef __ASSEMBLER__` guards in mixed
  C++/assembler headers.

## Options

```{option} MigratedNamespaces

A semicolon- or comma-separated list of top-level namespace names to wrap
inside `namespace LIBC_NAMESPACE_DECL` and rewrite when root-qualified. Default
is `""`.
```

```{option} NormalizeLibcNamespace

When `true`, rewrites `namespace LIBC_NAMESPACE` declarations to
`namespace LIBC_NAMESPACE_DECL`. Default is `true`.
```

```{option} WrapFileScopeDecls

When `true`, wraps top-level non-namespace declarations and anonymous
namespaces in main implementation files inside `namespace LIBC_NAMESPACE_DECL`.
Default is `true`.
```
