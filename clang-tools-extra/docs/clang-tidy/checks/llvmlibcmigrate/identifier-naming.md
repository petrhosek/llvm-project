```{title} clang-tidy - llvmlibcmigrate-identifier-naming
```

# llvmlibcmigrate-identifier-naming

Migrates identifier naming across concrete and C++20/23 dependent template
and concept ASTs to `llvm-libc` naming conventions with collision resolution.

The check enforces `CamelCase` classes, `lower_case` functions, methods,
fields, and variables, and `UPPER_CASE` `constexpr` and global/class constants:

- Resolves dependent member and scope references (`CXXDependentScopeMemberExpr`,
  `DependentScopeDeclRefExpr`, `UnresolvedLookupExpr`, `UnresolvedMemberExpr`,
  `UnresolvedUsingValueDecl`, `VarTemplatePartialSpecializationDecl`, and
  dependent designated initializers) against primary class templates first, and
  rewrites unconstrained `TemplateTypeParmType` protocol calls inside templates
  and C++20 `concept` `requires` clauses.
- Preserves C++23 explicit object parameter ("deducing `this`") member accesses
  (`this auto& self` -> `self.field_`).
- Strips Fuchsia/Google-style `k` prefixes on `UPPER_CASE` constants
  (`kPageSize` -> `PAGE_SIZE`), while keeping `K` when followed by a digit
  (`k32` -> `K32`, `k2Lsb` -> `K2_LSB`) or when stripping `k` would collide with
  an active preprocessor macro or in-scope declaration (`K_MACRO_NAME`).
- Falls back to a leading underscore (`_size`, matching `libc/.clang-tidy`'s
  `MemberIgnoredRegexp`) when stripping a trailing underscore from a field
  (`size_`) would collide with a method (`size()`), member, type, or C++
  keyword.
- Resolves C++ keyword and factory arity collisions deterministically (`New` ->
  `create`, `Delete` -> `destroy`, `Default` -> `make_default`, `Signed` ->
  `is_signed`, static `UndefinedWeak` alongside 0-arg `undefined_weak()` ->
  `make_undefined_weak`), as well as local-variable vs. newly-renamed-method
  shadowing (`auto report` inside `Report()` -> `report_fn`).
- Exempts `extern "C"` and `__asm__`-labeled ABI functions from renaming, adding
  `// NOLINT(readability-identifier-naming)` when needed.

```cpp
// Before:
template <class T>
concept MmapperApi = requires(T mmapper, unsigned long size) {
  { mmapper.Reserve(size) };
};

class BufferView {
public:
  static constexpr unsigned long kPageSize = 4096;
  static constexpr unsigned int k32 = 32;

  static BufferView New();
  constexpr unsigned long size() const { return size_; }

private:
  unsigned long size_ = 0;
  unsigned long capacity_ = 0;
};

// After:
template <class T>
concept MmapperApi = requires(T mmapper, unsigned long size) {
  { mmapper.reserve(size) };
};

class BufferView {
public:
  static constexpr unsigned long PAGE_SIZE = 4096;
  static constexpr unsigned int K32 = 32;

  static BufferView create();
  constexpr unsigned long size() const { return _size; }

private:
  unsigned long _size = 0;
  unsigned long capacity = 0;
};
```

## Options

```{option} AggressiveDependentMemberLookup
When `true`, inherited base-class dependent member lookup will inspect dependent
base class templates when resolving member references. Default is `false`
(while {option}`RenameDependentTemplateUsages` performs primary-template-first
dependent AST resolution directly).
```

```{option} StripConstantKPrefix
If `true`, strips leading `k` prefixes from `kPascalCase` constants when
converting to `UPPER_CASE` unless the remaining identifier begins with a digit
or collides with a macro or declaration in scope. Default is `true`.
```

```{option} LeadingUnderscoreOnMemberCollision
If `true`, renames trailing-underscore fields (`foo_`) to `_foo` instead of
`foo` when `foo` would collide with a method, field, type, or C++ keyword in the
enclosing record or its base classes. Default is `true`.
```

```{option} RenameDependentTemplateUsages
If `true`, traverses uninstantiated C++20/23 templates and `concept` /
`requires` expressions to rename dependent member and scope references. Default
is `true`.
```

```{option} ExtraFunctionMappings
Semicolon-separated list of explicit `OldName=new_name` function/method rename
overrides. Default is `""`.
```
