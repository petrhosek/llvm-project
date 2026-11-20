// RUN: split-file %s %t
// RUN: %check_clang_tidy -std=c++20 -assume-filename=soname.hpp \
// RUN:   %t/header_cases.hpp llvmlibcmigrate-namespace %t/soname \
// RUN:   -- -config="{CheckOptions: {llvmlibcmigrate-namespace.MigratedNamespaces: 'elfldltl;ld;dl;trivial_allocator'}}" \
// RUN:   -- -I%t/include
// RUN: %check_clang_tidy -std=c++20 -assume-filename=tlsdesc.hpp \
// RUN:   %t/assembler_guard.hpp llvmlibcmigrate-namespace %t/tlsdesc \
// RUN:   -- -config="{CheckOptions: {llvmlibcmigrate-namespace.MigratedNamespaces: 'ld'}}" \
// RUN:   -- -I%t/include
// RUN: %check_clang_tidy -std=c++20 %t/stub_delete.cpp llvmlibcmigrate-namespace %t/stub_delete_out \
// RUN:   -- -config="{CheckOptions: {llvmlibcmigrate-namespace.MigratedNamespaces: 'ld;trivial_allocator'}}" \
// RUN:   -- -I%t/include

//--- include/src/__support/macros/config.h
#ifndef LLVM_LIBC_SRC___SUPPORT_MACROS_CONFIG_H
#define LLVM_LIBC_SRC___SUPPORT_MACROS_CONFIG_H
#define LIBC_NAMESPACE __llvm_libc_test
#define LIBC_NAMESPACE_DECL [[gnu::visibility("hidden")]] LIBC_NAMESPACE
namespace LIBC_NAMESPACE_DECL {
namespace cpp {
template <class T>
struct hash;
} // namespace cpp
} // namespace LIBC_NAMESPACE_DECL
#endif

//--- include/src/__support/macros/macro-utils.h
#ifndef LLVM_LIBC_SRC___SUPPORT_MACROS_MACRO_UTILS_H
#define LLVM_LIBC_SRC___SUPPORT_MACROS_MACRO_UTILS_H
#define LLVM_LIBC_STRINGIFY_INTERNAL(x) #x
#define LLVM_LIBC_STRINGIFY(x) LLVM_LIBC_STRINGIFY_INTERNAL(x)
#endif

//--- header_cases.hpp
#ifndef TEST_HEADER_CASES_HPP
#define TEST_HEADER_CASES_HPP

#include "src/__support/macros/config.h"

namespace std {
using size_t = decltype(sizeof(0));
template <class T>
struct hash;
} // namespace std

namespace LIBC_NAMESPACE_DECL {
class AllocChecker {};
// CHECK-FIXES: class AllocChecker {};
} // namespace LIBC_NAMESPACE_DECL

namespace elfldltl {
// CHECK-MESSAGES: :[[@LINE-1]]:1: warning: namespace 'elfldltl' must be enclosed within 'LIBC_NAMESPACE_DECL' [llvmlibcmigrate-namespace]
// CHECK-FIXES: namespace LIBC_NAMESPACE_DECL {
// CHECK-FIXES-NEXT: namespace elfldltl {
template <class Elf>
struct Soname {};
} // namespace elfldltl
// CHECK-FIXES: } // namespace elfldltl
// CHECK-FIXES-NEXT: } // namespace LIBC_NAMESPACE_DECL

namespace [[gnu::visibility("hidden")]] ld {
// CHECK-MESSAGES: :[[@LINE-1]]:1: warning: namespace 'ld' must be enclosed within 'LIBC_NAMESPACE_DECL' [llvmlibcmigrate-namespace]
// CHECK-FIXES: namespace LIBC_NAMESPACE_DECL {
// CHECK-FIXES-NEXT: namespace {{[[][[]}}gnu::visibility("hidden")]] ld {
using SonameAlias = ::elfldltl::Soname<int>;
// CHECK-MESSAGES: :[[@LINE-1]]:21: warning: global qualifier on migrated namespace 'elfldltl' must use 'LIBC_NAMESPACE::' [llvmlibcmigrate-namespace]
// CHECK-FIXES: using SonameAlias = LIBC_NAMESPACE::elfldltl::Soname<int>;
} // namespace ld
// CHECK-FIXES: } // namespace ld
// CHECK-FIXES-NEXT: } // namespace LIBC_NAMESPACE_DECL

namespace ld::abi {
// CHECK-MESSAGES: :[[@LINE-1]]:1: warning: namespace 'ld' must be enclosed within 'LIBC_NAMESPACE_DECL' [llvmlibcmigrate-namespace]
// CHECK-FIXES: namespace LIBC_NAMESPACE_DECL {
// CHECK-FIXES-NEXT: namespace ld::abi {
struct Abi {};
extern Abi mutable_abi __asm__("_ld_abi");
// CHECK-MESSAGES: :[[@LINE-1]]:12: warning: external ABI variable 'mutable_abi' with explicit asm label requires explicit visibility when enclosed within 'LIBC_NAMESPACE_DECL' [llvmlibcmigrate-namespace]
// CHECK-FIXES: {{[[][[]}}gnu::visibility("protected")]] extern Abi mutable_abi __asm__("_ld_abi");
[[gnu::visibility("hidden")]] extern Abi internal_abi __asm__("_internal_abi");
// CHECK-FIXES: {{[[][[]}}gnu::visibility("hidden")]] extern Abi internal_abi __asm__("_internal_abi");
extern "C" {
extern const Abi _ld_abi;
// CHECK-FIXES: extern const Abi _ld_abi;
} // extern "C"
} // namespace ld::abi
// CHECK-FIXES: } // namespace ld::abi
// CHECK-FIXES-NEXT: } // namespace LIBC_NAMESPACE_DECL

namespace LIBC_NAMESPACE::dl::internal {
// CHECK-MESSAGES: :[[@LINE-1]]:11: warning: namespace 'LIBC_NAMESPACE' must use 'LIBC_NAMESPACE_DECL' [llvmlibcmigrate-namespace]
// CHECK-FIXES: namespace LIBC_NAMESPACE_DECL {
// CHECK-FIXES-NEXT: namespace dl::internal {
inline int helper() { return 0; }
} // namespace LIBC_NAMESPACE::dl::internal
// CHECK-FIXES: } // namespace dl::internal
// CHECK-FIXES-NEXT: } // namespace LIBC_NAMESPACE_DECL

namespace trivial_allocator {
// CHECK-MESSAGES: :[[@LINE-1]]:1: warning: namespace 'trivial_allocator' must be enclosed within 'LIBC_NAMESPACE_DECL' [llvmlibcmigrate-namespace]
// CHECK-FIXES: namespace LIBC_NAMESPACE_DECL {
// CHECK-FIXES-NEXT: namespace trivial_allocator {
template <typename T>
struct BasicLeakyAllocator {
  void *allocate(std::size_t) { return nullptr; }
};
} // namespace trivial_allocator
// CHECK-FIXES: } // namespace trivial_allocator
// CHECK-FIXES-NEXT: } // namespace LIBC_NAMESPACE_DECL

// Global placement operator new must remain at global scope, with migrated
// namespace references qualified via LIBC_NAMESPACE::.
template <typename T>
[[nodiscard]] void *operator new(std::size_t sz,
                                 trivial_allocator::BasicLeakyAllocator<T> &alloc,
                                 __llvm_libc_test::AllocChecker &) noexcept {
// CHECK-MESSAGES: :[[@LINE-2]]:34: warning: reference to migrated namespace 'trivial_allocator' at global scope must be qualified with 'LIBC_NAMESPACE::' [llvmlibcmigrate-namespace]
// CHECK-FIXES: template <typename T>
// CHECK-FIXES-NEXT: {{[[][[]}}nodiscard]] void *operator new(std::size_t sz,
// CHECK-FIXES-NEXT:                                  LIBC_NAMESPACE::trivial_allocator::BasicLeakyAllocator<T> &alloc,
  return alloc.allocate(sz);
}

// Partial specialization of std::hash must migrate to LIBC_NAMESPACE_DECL::cpp::hash.
template <class Elf>
struct std::hash<elfldltl::Soname<Elf>> {
// CHECK-MESSAGES: :[[@LINE-1]]:13: warning: 'std::hash' specialization must be migrated to 'LIBC_NAMESPACE_DECL::cpp::hash' [llvmlibcmigrate-namespace]
// CHECK-FIXES: namespace LIBC_NAMESPACE_DECL {
// CHECK-FIXES-NEXT: namespace cpp {
// CHECK-FIXES-NEXT: template <class Elf>
// CHECK-FIXES-NEXT: struct hash<elfldltl::Soname<Elf>> {
  constexpr unsigned operator()(const elfldltl::Soname<Elf> &) const {
    return 0;
  }
};
// CHECK-FIXES: };
// CHECK-FIXES-NEXT: } // namespace cpp
// CHECK-FIXES-NEXT: } // namespace LIBC_NAMESPACE_DECL

#endif // TEST_HEADER_CASES_HPP

//--- assembler_guard.hpp
#ifndef TEST_ASSEMBLER_GUARD_HPP
#define TEST_ASSEMBLER_GUARD_HPP

#define ASM_SHARED_CONST 1

#ifdef __ASSEMBLER__
.macro .tlsdesc.cfi
.endm
#else
// CHECK-FIXES: #ifdef __ASSEMBLER__
// CHECK-FIXES-NEXT: .macro .tlsdesc.cfi
// CHECK-FIXES-NEXT: .endm
// CHECK-FIXES-NEXT: #else
// CHECK-FIXES-EMPTY:
// CHECK-FIXES-NEXT: #include "src/__support/macros/config.h"

namespace [[gnu::visibility("hidden")]] ld {
// CHECK-MESSAGES: :[[@LINE-1]]:1: warning: namespace 'ld' must be enclosed within 'LIBC_NAMESPACE_DECL' [llvmlibcmigrate-namespace]
// CHECK-FIXES: namespace LIBC_NAMESPACE_DECL {
// CHECK-FIXES-NEXT: namespace {{[[][[]}}gnu::visibility("hidden")]] ld {
struct TlsDescGot {};
} // namespace ld
// CHECK-FIXES: } // namespace ld
// CHECK-FIXES-NEXT: } // namespace LIBC_NAMESPACE_DECL

#endif // __ASSEMBLER__
#endif // TEST_ASSEMBLER_GUARD_HPP

//--- stub_delete.cpp
// Leading file comment.
namespace {
// CHECK-MESSAGES: :[[@LINE-1]]:1: warning: file-scope declaration must be enclosed within 'LIBC_NAMESPACE_DECL' [llvmlibcmigrate-namespace]
// CHECK-FIXES: #include "src/__support/macros/config.h"
// CHECK-FIXES-NEXT: #include "src/__support/macros/macro-utils.h"
// CHECK-FIXES-EMPTY:
// CHECK-FIXES-NEXT: namespace LIBC_NAMESPACE_DECL {
// CHECK-FIXES-NEXT: namespace {
int internal_helper() { return 7; }
} // namespace

int file_scope_func() { return internal_helper(); }
// CHECK-FIXES: int file_scope_func() { return internal_helper(); }
// CHECK-FIXES-NEXT: } // namespace LIBC_NAMESPACE_DECL

void operator delete(void *) noexcept {}
// CHECK-MESSAGES: :[[@LINE-1]]:6: warning: global allocation function 'operator delete' requires a NOLINT suppression for 'llvmlibc-implementation-in-namespace' [llvmlibcmigrate-namespace]
// CHECK-FIXES: // NOLINTNEXTLINE(llvmlibc-implementation-in-namespace)
// CHECK-FIXES-NEXT: void operator delete(void *) noexcept {}

void abort() __asm__("abort");
// CHECK-MESSAGES: :[[@LINE-1]]:1: warning: file-scope declaration must be enclosed within 'LIBC_NAMESPACE_DECL' [llvmlibcmigrate-namespace]
// CHECK-FIXES: namespace LIBC_NAMESPACE_DECL {
// CHECK-FIXES-NEXT: void abort() __asm__("abort");
void abort() { __builtin_trap(); }
// CHECK-FIXES: void abort() { __builtin_trap(); }
// CHECK-FIXES-NEXT: } // namespace LIBC_NAMESPACE_DECL

#define HIDDEN(name) __asm__(".hidden " #name)
HIDDEN(_ZdlPv);
// CHECK-MESSAGES: :[[@LINE-1]]:1: warning: hidden visibility asm directives for global operator delete must target 'LIBC_NAMESPACE'-renamed symbols [llvmlibcmigrate-namespace]
HIDDEN(_ZdlPvj);
HIDDEN(_ZdlPvm);
HIDDEN(_ZdaPv);
// CHECK-FIXES: namespace LIBC_NAMESPACE_DECL {
// CHECK-FIXES-NEXT: #if defined(__ELF__)
// CHECK-FIXES-NEXT: __asm__(".hidden " LLVM_LIBC_STRINGIFY(LIBC_NAMESPACE) "_delete");
// CHECK-FIXES-NEXT: __asm__(".hidden " LLVM_LIBC_STRINGIFY(LIBC_NAMESPACE) "_delete_sized");
// CHECK-FIXES-NEXT: __asm__(".hidden " LLVM_LIBC_STRINGIFY(LIBC_NAMESPACE) "_delete_array");
// CHECK-FIXES-NEXT: #elif defined(__MACH__)
// CHECK-FIXES-NEXT: __asm__(".private_extern _" LLVM_LIBC_STRINGIFY(LIBC_NAMESPACE) "_delete");
// CHECK-FIXES-NEXT: __asm__(".private_extern _" LLVM_LIBC_STRINGIFY(LIBC_NAMESPACE) "_delete_sized");
// CHECK-FIXES-NEXT: __asm__(".private_extern _" LLVM_LIBC_STRINGIFY(LIBC_NAMESPACE) "_delete_array");
// CHECK-FIXES-NEXT: #endif
// CHECK-FIXES-NEXT: } // namespace LIBC_NAMESPACE_DECL
