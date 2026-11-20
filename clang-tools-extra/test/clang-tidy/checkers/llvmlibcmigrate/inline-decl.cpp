// RUN: split-file %s %t
// RUN: %check_clang_tidy -std=c++20 -assume-filename=inline_cases.hpp \
// RUN:   %t/inline_cases.hpp llvmlibcmigrate-inline-decl %t/inline_cases_out \
// RUN:   -- -- -I%t/include
// RUN: %check_clang_tidy -std=c++20 -assume-filename=asm_inline.hpp \
// RUN:   %t/asm_inline.hpp llvmlibcmigrate-inline-decl %t/asm_inline_out \
// RUN:   -- -- -I%t/include
// RUN: %check_clang_tidy -std=c++20 -assume-filename=guardless.hpp \
// RUN:   %t/guardless.hpp llvmlibcmigrate-inline-decl %t/guardless_out \
// RUN:   -- -- -I%t/include
// RUN: %check_clang_tidy -std=c++20 -assume-filename=existing_macros.hpp \
// RUN:   %t/existing_macros.hpp llvmlibcmigrate-inline-decl %t/existing_macros_out \
// RUN:   -- -- -I%t/include
// RUN: %check_clang_tidy -std=c++20 -assume-filename=no_vars.hpp \
// RUN:   %t/no_vars.hpp llvmlibcmigrate-inline-decl %t/no_vars_out \
// RUN:   -- -config="{CheckOptions: {llvmlibcmigrate-inline-decl.AnnotateVariables: false}}" \
// RUN:   -- -I%t/include

//--- include/src/__support/macros/attributes.h
#ifndef LLVM_LIBC_SRC___SUPPORT_MACROS_ATTRIBUTES_H
#define LLVM_LIBC_SRC___SUPPORT_MACROS_ATTRIBUTES_H
#define LIBC_INLINE inline
#define LIBC_INLINE_VAR inline
#endif

//--- inline_cases.hpp
#ifndef TEST_INLINE_CASES_HPP
#define TEST_INLINE_CASES_HPP
// CHECK-FIXES: #ifndef TEST_INLINE_CASES_HPP
// CHECK-FIXES-NEXT: #define TEST_INLINE_CASES_HPP
// CHECK-FIXES-EMPTY:
// CHECK-FIXES-NEXT: #include "src/__support/macros/attributes.h"

namespace test_ns {

inline int plain_inline(int x) { return x + 1; }
// CHECK-MESSAGES: :[[@LINE-1]]:1: warning: header function 'plain_inline' must be annotated with 'LIBC_INLINE' [llvmlibcmigrate-inline-decl]
// CHECK-FIXES: LIBC_INLINE int plain_inline(int x) { return x + 1; }

static inline int static_inline_fn(int x) { return x * 2; }
// CHECK-MESSAGES: :[[@LINE-1]]:1: warning: header function 'static_inline_fn' must be annotated with 'LIBC_INLINE' [llvmlibcmigrate-inline-decl]
// CHECK-FIXES: LIBC_INLINE static int static_inline_fn(int x) { return x * 2; }

constexpr int constexpr_fn(int x) { return x - 1; }
// CHECK-MESSAGES: :[[@LINE-1]]:1: warning: header function 'constexpr_fn' must be annotated with 'LIBC_INLINE' [llvmlibcmigrate-inline-decl]
// CHECK-FIXES: LIBC_INLINE constexpr int constexpr_fn(int x) { return x - 1; }

consteval int consteval_fn(int x) { return x + 3; }
// CHECK-MESSAGES: :[[@LINE-1]]:1: warning: header function 'consteval_fn' must be annotated with 'LIBC_INLINE' [llvmlibcmigrate-inline-decl]
// CHECK-FIXES: LIBC_INLINE consteval int consteval_fn(int x) { return x + 3; }

template <typename T>
  requires (sizeof(T) >= 1)
[[nodiscard]] constexpr T constrained_fn(T v) { return v; }
// CHECK-MESSAGES: :[[@LINE-1]]:15: warning: header function 'constrained_fn' must be annotated with 'LIBC_INLINE' [llvmlibcmigrate-inline-decl]
// CHECK-FIXES: {{[[][[]}}nodiscard]] LIBC_INLINE constexpr T constrained_fn(T v) { return v; }

constexpr auto abbreviated_fn(auto ptr) { return ptr; }
// CHECK-MESSAGES: :[[@LINE-1]]:1: warning: header function 'abbreviated_fn' must be annotated with 'LIBC_INLINE' [llvmlibcmigrate-inline-decl]
// CHECK-FIXES: LIBC_INLINE constexpr auto abbreviated_fn(auto ptr) { return ptr; }

template <typename U>
constexpr auto mixed_abbreviated_fn(U u, auto ptr) { return u + ptr; }
// CHECK-MESSAGES: :[[@LINE-1]]:1: warning: header function 'mixed_abbreviated_fn' must be annotated with 'LIBC_INLINE' [llvmlibcmigrate-inline-decl]
// CHECK-FIXES: LIBC_INLINE constexpr auto mixed_abbreviated_fn(U u, auto ptr) { return u + ptr; }

template <typename T>
T body_template_fn(T v) {
// CHECK-MESSAGES: :[[@LINE-1]]:1: warning: header function 'body_template_fn' must be annotated with 'LIBC_INLINE' [llvmlibcmigrate-inline-decl]
// CHECK-FIXES: LIBC_INLINE T body_template_fn(T v) {
  auto lam = [](T x) { return x; };
  return lam(v);
}

// Forward declarations without inline/constexpr must not be touched.
int non_inline_decl(int x);
template <typename T>
T template_forward_decl(T v);

// C++17 deduction guide must never be marked inline / LIBC_INLINE.
template <typename T>
struct Holder {
  T value;
  constexpr explicit Holder(T v) : value(v) {}
  // CHECK-MESSAGES: :[[@LINE-1]]:3: warning: header function 'Holder<T>' must be annotated with 'LIBC_INLINE' [llvmlibcmigrate-inline-decl]
  // CHECK-FIXES:   LIBC_INLINE constexpr explicit Holder(T v) : value(v) {}

  ~Holder() = delete;

  static inline int static_method() { return 0; }
  // CHECK-MESSAGES: :[[@LINE-1]]:3: warning: header function 'static_method' must be annotated with 'LIBC_INLINE' [llvmlibcmigrate-inline-decl]
  // CHECK-FIXES:   LIBC_INLINE static int static_method() { return 0; }

  friend constexpr bool operator==(const Holder &a, const Holder &b) {
  // CHECK-MESSAGES: :[[@LINE-1]]:10: warning: header function 'operator==' must be annotated with 'LIBC_INLINE' [llvmlibcmigrate-inline-decl]
  // CHECK-FIXES:   friend LIBC_INLINE constexpr bool operator==(const Holder &a, const Holder &b) {
    return a.value == b.value;
  }

  static constexpr int kClassConst = 9;
  // CHECK-MESSAGES: :[[@LINE-1]]:3: warning: header variable 'kClassConst' must be annotated with 'LIBC_INLINE_VAR' [llvmlibcmigrate-inline-decl]
  // CHECK-FIXES:   static LIBC_INLINE_VAR constexpr int kClassConst = 9;

  // Non-inline static member declaration (like SelfBase::kImage) must NOT get LIBC_INLINE_VAR!
  static unsigned char kImage[];
};

template <typename T>
Holder(T) -> Holder<T>;

inline constexpr int kInlineGlobal = 10;
// CHECK-MESSAGES: :[[@LINE-1]]:1: warning: header variable 'kInlineGlobal' must be annotated with 'LIBC_INLINE_VAR' [llvmlibcmigrate-inline-decl]
// CHECK-FIXES: LIBC_INLINE_VAR constexpr int kInlineGlobal = 10;

constexpr int kConstexprGlobal = 20;
// CHECK-MESSAGES: :[[@LINE-1]]:1: warning: header variable 'kConstexprGlobal' must be annotated with 'LIBC_INLINE_VAR' [llvmlibcmigrate-inline-decl]
// CHECK-FIXES: LIBC_INLINE_VAR constexpr int kConstexprGlobal = 20;

template <typename T>
constexpr int kVarTemplate = sizeof(T);
// CHECK-MESSAGES: :[[@LINE-1]]:1: warning: header variable 'kVarTemplate' must be annotated with 'LIBC_INLINE_VAR' [llvmlibcmigrate-inline-decl]
// CHECK-FIXES: template <typename T>
// CHECK-FIXES-NEXT: LIBC_INLINE_VAR constexpr int kVarTemplate = sizeof(T);

// Instantiate Holder<int> and kVarTemplate<int> to verify template instantiations do not emit duplicate fixes.
inline int use_holder() {
// CHECK-MESSAGES: :[[@LINE-1]]:1: warning: header function 'use_holder' must be annotated with 'LIBC_INLINE' [llvmlibcmigrate-inline-decl]
// CHECK-FIXES: LIBC_INLINE int use_holder() {
  int local_non_inline = Holder<int>::kClassConst + kVarTemplate<int>;
  return body_template_fn(local_non_inline);
}

} // namespace test_ns

#endif // TEST_INLINE_CASES_HPP

//--- asm_inline.hpp
#ifndef TEST_ASM_INLINE_HPP
#define TEST_ASM_INLINE_HPP

#ifdef __ASSEMBLER__
.macro foo
.endm
#else
// CHECK-FIXES: #ifdef __ASSEMBLER__
// CHECK-FIXES-NEXT: .macro foo
// CHECK-FIXES-NEXT: .endm
// CHECK-FIXES-NEXT: #else
// CHECK-FIXES-EMPTY:
// CHECK-FIXES-NEXT: #include "src/__support/macros/attributes.h"
inline int cpp_branch_fn() { return 5; }
// CHECK-MESSAGES: :[[@LINE-1]]:1: warning: header function 'cpp_branch_fn' must be annotated with 'LIBC_INLINE' [llvmlibcmigrate-inline-decl]
// CHECK-FIXES: LIBC_INLINE int cpp_branch_fn() { return 5; }
#endif

#endif // TEST_ASM_INLINE_HPP

//--- guardless.hpp
constexpr int kGuardlessVar = 1;
// CHECK-MESSAGES: :[[@LINE-1]]:1: warning: header variable 'kGuardlessVar' must be annotated with 'LIBC_INLINE_VAR' [llvmlibcmigrate-inline-decl]
// CHECK-FIXES: #include "src/__support/macros/attributes.h"
// CHECK-FIXES: LIBC_INLINE_VAR constexpr int kGuardlessVar = 1;

constexpr int guardless_fn() { return kGuardlessVar; }
// CHECK-MESSAGES: :[[@LINE-1]]:1: warning: header function 'guardless_fn' must be annotated with 'LIBC_INLINE' [llvmlibcmigrate-inline-decl]
// CHECK-FIXES: LIBC_INLINE constexpr int guardless_fn() { return kGuardlessVar; }

//--- existing_macros.hpp
#ifndef TEST_EXISTING_MACROS_HPP
#define TEST_EXISTING_MACROS_HPP

#include "src/__support/macros/attributes.h"

void LIBC_INLINE misplaced_macro_fn() {}
// CHECK-MESSAGES: :[[@LINE-1]]:1: warning: header function 'misplaced_macro_fn' should start with 'LIBC_INLINE' without redundant 'inline' [llvmlibcmigrate-inline-decl]
// CHECK-FIXES: LIBC_INLINE void misplaced_macro_fn() {}

LIBC_INLINE inline void redundant_inline_fn() {}
// CHECK-MESSAGES: :[[@LINE-1]]:1: warning: header function 'redundant_inline_fn' should start with 'LIBC_INLINE' without redundant 'inline' [llvmlibcmigrate-inline-decl]
// CHECK-FIXES: LIBC_INLINE void redundant_inline_fn() {}

LIBC_INLINE_VAR inline constexpr int kRedundantInlineVar = 2;
// CHECK-MESSAGES: :[[@LINE-1]]:17: warning: redundant 'inline' specifier alongside 'LIBC_INLINE_VAR' on 'kRedundantInlineVar' [llvmlibcmigrate-inline-decl]
// CHECK-FIXES: LIBC_INLINE_VAR constexpr int kRedundantInlineVar = 2;

#endif // TEST_EXISTING_MACROS_HPP

//--- no_vars.hpp
#ifndef TEST_NO_VARS_HPP
#define TEST_NO_VARS_HPP

constexpr int kUntouchedVar = 42;
// CHECK-FIXES: constexpr int kUntouchedVar = 42;

constexpr int annotated_fn_only() { return kUntouchedVar; }
// CHECK-MESSAGES: :[[@LINE-1]]:1: warning: header function 'annotated_fn_only' must be annotated with 'LIBC_INLINE' [llvmlibcmigrate-inline-decl]
// CHECK-FIXES: LIBC_INLINE constexpr int annotated_fn_only() { return kUntouchedVar; }

#endif // TEST_NO_VARS_HPP
