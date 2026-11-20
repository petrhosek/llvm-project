```{title} clang-tidy - llvmlibc-inline-function-decl
```

# llvmlibc-inline-function-decl

Checks that all implicitly and explicitly inline functions in header files are
tagged with the `LIBC_INLINE` macro, except for functions implicit to classes,
deleted functions, or C++17 class template deduction guides.

The `LIBC_INLINE` macro must be placed at the start of the declaration
specifier sequence, immediately after any explicit `template <...>` parameter
lists, C++20 template-head `requires` clauses, leading C++11 `[[...]]`
attributes, and `friend` specifiers.

See the [libc style guide](https://libc.llvm.org/dev/code_style.html) for more
information about this macro.
