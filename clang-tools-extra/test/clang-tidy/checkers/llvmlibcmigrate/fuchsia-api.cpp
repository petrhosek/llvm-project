// RUN: split-file %s %t
// RUN: %check_clang_tidy -std=c++20 %t/dlfcn/main.cpp llvmlibcmigrate-fuchsia-api %t/main_out \
// RUN:   -- --config="{CheckOptions: { \
// RUN:     llvmlibcmigrate-fuchsia-api.IncludePrefixMap: 'lib/elfldltl/=src/__support/elfldltl/;lib/ld/=src/__support/ld/', \
// RUN:     llvmlibcmigrate-fuchsia-api.IncludeReplaceMap: '../ld/ld-abi.h=src/__support/ld/ld-abi.h;stdio/printf_core/wrapper.h=src/__support/printf_core/printf_to_callback.h' \
// RUN:   }}" \
// RUN:   -- -isystem %t/sysinclude -I%t/include
// RUN: %check_clang_tidy -std=c++20 %t/composed.cpp llvmlibcmigrate-cpp-stdlib,llvmlibcmigrate-fuchsia-api %t/composed_out \
// RUN:   -- --config="{CheckOptions: { \
// RUN:     llvmlibcmigrate-cpp-stdlib.IncludeReplaceMap: 'cpp_custom.h=src/__support/cpp_custom.h;shared_custom.h=wrong_target.h', \
// RUN:     llvmlibcmigrate-fuchsia-api.IncludeReplaceMap: 'shared_custom.h=src/__support/shared_custom.h' \
// RUN:   }}" \
// RUN:   -- -isystem %t/sysinclude -I%t/include
// RUN: %check_clang_tidy -std=c++20 %t/lib/elfldltl/internal/rel_include.cpp llvmlibcmigrate-fuchsia-api %t/lib/elfldltl/internal/rel_out \
// RUN:   -- --config="{CheckOptions: {llvmlibcmigrate-fuchsia-api.IncludePrefixMap: 'lib/elfldltl/=src/__support/elfldltl/'}}" \
// RUN:   -- -isystem %t/sysinclude -I%t/include

//--- sysinclude/atomic
#pragma once
namespace std {
enum memory_order {
  memory_order_relaxed,
  memory_order_seq_cst
};
} // namespace std

//--- sysinclude/optional
#pragma once
namespace std {
template <class T>
struct optional {
  constexpr optional() = default;
  constexpr optional(T) {}
  constexpr explicit operator bool() const { return true; }
  constexpr T &operator*() { return val; }
  T val{};
};
} // namespace std

//--- sysinclude/concepts
#pragma once
namespace std {
template <class T, class U>
concept same_as = __is_same(T, U);
} // namespace std

//--- sysinclude/utility
#pragma once
namespace std {
template <class T>
constexpr T &&move(T &t) noexcept {
  return static_cast<T &&>(t);
}
} // namespace std

//--- sysinclude/lib/fit/result.h
#pragma once
namespace fit {
struct failed {};

template <class E>
struct error {
  constexpr explicit error(E e) : err(static_cast<E &&>(e)) {}
  E err;
};
template <class E>
error(E) -> error<E>;

struct ok_void {};
template <class T>
struct ok_val {
  T val;
};
constexpr ok_void ok() { return {}; }
template <class T>
constexpr ok_val<T> ok(T v) {
  return {static_cast<T &&>(v)};
}

template <class E, class... Ts>
class result;

template <class E>
class result<E> {
public:
  constexpr result(ok_void) {}
  constexpr result(error<E>) {}
  constexpr result(failed) {}
  constexpr bool is_ok() const { return true; }
  constexpr bool is_error() const { return false; }
  constexpr E error_value() const { return E{}; }
  constexpr error<E> take_error() { return error<E>{E{}}; }
};

template <class E, class V>
class result<E, V> {
public:
  using value_type = V;
  template <class U>
  constexpr result(ok_val<U> o) : val(static_cast<U &&>(o.val)) {}
  constexpr result(error<E>) {}
  constexpr result(failed) {}
  constexpr bool is_ok() const { return true; }
  constexpr bool is_error() const { return false; }
  constexpr V &value() { return val; }
  constexpr V &operator*() { return val; }
  constexpr E error_value() const { return E{}; }
  constexpr V take_value() { return static_cast<V &&>(val); }
  constexpr error<E> take_error() { return error<E>{E{}}; }
  V val{};
};
} // namespace fit

//--- sysinclude/lib/fit/defer.h
#pragma once

//--- sysinclude/lib/fit/function.h
#pragma once

//--- sysinclude/fbl/alloc_checker.h
#pragma once
using size_t = decltype(sizeof(0));
namespace fbl {
class AllocChecker {
public:
  bool check() const { return ok; }
  void arm(size_t, bool r) { ok = r; }
  bool ok = true;
};
template <class T, class... Args>
T *make_unique_checked(AllocChecker *ac, Args &&...) {
  ac->arm(sizeof(T), true);
  return nullptr;
}
} // namespace fbl
inline void *operator new(size_t, fbl::AllocChecker &) noexcept {
  return nullptr;
}

//--- sysinclude/fbl/vector.h
#pragma once
namespace fbl {
template <class T>
class Vector {};
} // namespace fbl

//--- sysinclude/fbl/array.h
#pragma once
using size_t = decltype(sizeof(0));
namespace fbl {
class AllocChecker;
template <class T>
class Array {};
template <class T>
Array<T> MakeArray(AllocChecker *, size_t) {
  return {};
}
} // namespace fbl

//--- sysinclude/fbl/intrusive_double_list.h
#pragma once
namespace fbl {
struct DefaultObjectTag {};
enum class SizeOrder { N, Constant };
template <class Ptr, class Tag = DefaultObjectTag>
struct DoublyLinkedListable {};
template <class Ptr, class Tag = DefaultObjectTag,
          SizeOrder Order = SizeOrder::N>
struct DoublyLinkedList {};
} // namespace fbl

//--- sysinclude/fbl/intrusive_single_list.h
#pragma once
namespace fbl {
template <class Ptr>
struct SinglyLinkedListable {};
template <class Ptr>
struct SinglyLinkedList {};
} // namespace fbl

//--- sysinclude/fbl/unique_fd.h
#pragma once
namespace fbl {
struct unique_fd {
  explicit unique_fd(int = -1) {}
};
} // namespace fbl

//--- sysinclude/zircon/compiler.h
#pragma once
#define __CONSTINIT constinit
#define __NO_UNIQUE_ADDRESS [[no_unique_address]]
#define __EXPORT [[gnu::visibility("default")]]
#define __TA_EXCLUDES(...)

//--- sysinclude/zircon/assert.h
#pragma once
#define ZX_ASSERT(x) ((x) ? (void)0 : __builtin_trap())
#define ZX_DEBUG_ASSERT(x) ((x) ? (void)0 : __builtin_trap())

//--- sysinclude/lib/arch/asm.h
#pragma once

//--- sysinclude/lib/elfldltl/memory.h
#pragma once

//--- sysinclude/lib/ld/log-posix.h
#pragma once

//--- sysinclude/stdio/printf_core/wrapper.h
#pragma once
using size_t = decltype(sizeof(0));
using va_list = __builtin_va_list;
namespace __llvm_libc_test::printf_core {
enum class PrintfNewline : bool { kNo, kYes };
template <size_t BufferSize, PrintfNewline AddNewline = PrintfNewline::kNo,
          class T>
inline int Printf(T &&, const char *, va_list) {
  return 0;
}
} // namespace __llvm_libc_test::printf_core

//--- ld/ld-abi.h
#pragma once

//--- include/src/__support/macros/config.h
#pragma once
#define LIBC_NAMESPACE __llvm_libc_test
#define LIBC_NAMESPACE_DECL LIBC_NAMESPACE

//--- include/src/__support/macros/attributes.h
#pragma once
#define LIBC_CONSTINIT constinit
#define LIBC_NO_UNIQUE_ADDRESS [[no_unique_address]]
#define LIBC_DL_EXPORT [[gnu::visibility("default")]]
#define LIBC_TA_EXCLUDES(...)

//--- include/src/__support/macros/asm.h
#pragma once

//--- include/src/__support/libc_assert.h
#pragma once
#define LIBC_ASSERT(x) ((x) ? (void)0 : __builtin_trap())

//--- include/src/__support/elfldltl/memory.h
#pragma once

//--- include/src/__support/elfldltl/constants.h
#pragma once
constexpr int ELFLDLTL_CONST = 7;

//--- lib/elfldltl/constants.h
#pragma once
constexpr int ELFLDLTL_CONST = 7;

//--- include/cpp_custom.h
#pragma once

//--- include/shared_custom.h
#pragma once

//--- include/src/__support/cpp_custom.h
#pragma once

//--- include/src/__support/shared_custom.h
#pragma once

//--- include/src/__support/CPP/atomic.h
#pragma once
namespace __llvm_libc_test::cpp {
enum class MemoryOrder : int {
  RELAXED,
  SEQ_CST,
};
} // namespace __llvm_libc_test::cpp

//--- include/src/__support/ld/log-posix.h
#pragma once

//--- include/src/__support/ld/ld-abi.h
#pragma once

//--- include/src/__support/printf_core/printf_to_callback.h
#pragma once
using size_t = decltype(sizeof(0));
using va_list = __builtin_va_list;
namespace __llvm_libc_test::printf_core {
enum class PrintfNewline : bool { NO, YES };
template <size_t BufferSize, PrintfNewline AddNewline = PrintfNewline::NO,
          class T>
inline int printf_to_callback(T &&, const char *, va_list) {
  return 0;
}
} // namespace __llvm_libc_test::printf_core

//--- include/src/__support/CPP/concepts.h
#pragma once
namespace __llvm_libc_test::cpp {
template <class T, class U>
concept same_as = __is_same(T, U);
} // namespace __llvm_libc_test::cpp

//--- include/src/__support/CPP/utility.h
#pragma once
namespace __llvm_libc_test::cpp {
template <class T>
constexpr T &&move(T &t) noexcept {
  return static_cast<T &&>(t);
}
} // namespace __llvm_libc_test::cpp

//--- include/src/__support/CPP/optional.h
#pragma once
namespace __llvm_libc_test::cpp {
template <class T>
struct optional {
  constexpr optional() = default;
  constexpr optional(T) {}
  constexpr explicit operator bool() const { return true; }
  constexpr T &operator*() { return val; }
  T val{};
};
} // namespace __llvm_libc_test::cpp

//--- include/src/__support/CPP/expected.h
#pragma once
#include "src/__support/CPP/utility.h"
namespace __llvm_libc_test::cpp {
struct failed {};

template <class E>
struct unexpected {
  constexpr explicit unexpected(E e) : err(static_cast<E &&>(e)) {}
  E err;
};
template <class E>
unexpected(E) -> unexpected<E>;

template <class T = void>
struct ok_t {
  T val;
};
template <>
struct ok_t<void> {};

constexpr ok_t<void> ok() { return {}; }
template <class T>
constexpr ok_t<T> ok(T v) {
  return {static_cast<T &&>(v)};
}

template <class T, class E>
class expected {
public:
  using value_type = T;
  using error_type = E;
  constexpr expected() = default;
  constexpr expected(T v) : val(static_cast<T &&>(v)) {}
  template <class U>
  constexpr expected(ok_t<U> o) : val(static_cast<U &&>(o.val)) {}
  constexpr expected(unexpected<E>) {}
  constexpr bool has_value() const { return true; }
  constexpr T &value() { return val; }
  constexpr T &operator*() { return val; }
  constexpr E &error() { return err; }
  T val{};
  E err{};
};

template <class E>
class expected<void, E> {
public:
  using value_type = void;
  using error_type = E;
  constexpr expected() = default;
  constexpr expected(ok_t<void>) {}
  constexpr expected(unexpected<E>) {}
  constexpr bool has_value() const { return true; }
  constexpr E &error() { return err; }
  E err{};
};
} // namespace __llvm_libc_test::cpp

//--- include/src/__support/alloc-checker.h
#pragma once
using size_t = decltype(sizeof(0));
namespace __llvm_libc_test {
class AllocChecker {
public:
  operator bool() const { return ok; }
  void arm(size_t, bool r) { ok = r; }
  bool ok = true;
};
template <class T, class... Args>
T *make_unique_checked(AllocChecker *ac, Args &&...) {
  ac->arm(sizeof(T), true);
  return nullptr;
}
} // namespace __llvm_libc_test
inline void *operator new(size_t, __llvm_libc_test::AllocChecker &) noexcept {
  return nullptr;
}

//--- include/src/__support/alloc_checker_vector.h
#pragma once
namespace __llvm_libc_test {
template <class T>
class AllocCheckerVector {};
} // namespace __llvm_libc_test

//--- include/src/__support/heap_array.h
#pragma once
#include "src/__support/alloc-checker.h"
namespace __llvm_libc_test {
template <class T>
class HeapArray {};
template <class T>
HeapArray<T> make_heap_array(AllocChecker *, size_t) {
  return {};
}
} // namespace __llvm_libc_test

//--- include/src/__support/intrusive_containers.h
#pragma once
namespace __llvm_libc_test {
struct DefaultObjectTag {};
enum class SizeOrder { N, Constant };
template <class Ptr, class Tag = DefaultObjectTag>
struct DoublyLinkedListable {};
template <class Ptr, class Tag = DefaultObjectTag,
          SizeOrder Order = SizeOrder::N>
struct DoublyLinkedList {};
template <class Ptr>
struct SinglyLinkedListable {};
template <class Ptr>
struct SinglyLinkedList {};
} // namespace __llvm_libc_test

//--- include/src/__support/OSUtil/unique_fd.h
#pragma once
namespace __llvm_libc_test {
struct UniqueFd {
  explicit UniqueFd(int = -1) {}
};
} // namespace __llvm_libc_test

//--- dlfcn/main.cpp
#include "src/__support/macros/config.h"
#include "../ld/ld-abi.h"
// CHECK-MESSAGES: :[[@LINE-1]]:1: warning: replace Fuchsia include '../ld/ld-abi.h' with llvm-libc internal header [llvmlibcmigrate-fuchsia-api]
// CHECK-FIXES: #include "src/__support/ld/ld-abi.h"
#include "lib/ld/log-posix.h"
// CHECK-MESSAGES: :[[@LINE-1]]:1: warning: replace Fuchsia include 'lib/ld/log-posix.h' with llvm-libc internal header [llvmlibcmigrate-fuchsia-api]
// CHECK-FIXES: #include "src/__support/ld/log-posix.h"
#include "stdio/printf_core/wrapper.h"
// CHECK-MESSAGES: :[[@LINE-1]]:1: warning: replace Fuchsia include 'stdio/printf_core/wrapper.h' with llvm-libc internal header [llvmlibcmigrate-fuchsia-api]
// CHECK-FIXES: #include "src/__support/printf_core/printf_to_callback.h"
#include <fbl/alloc_checker.h>
// CHECK-MESSAGES: :[[@LINE-1]]:1: warning: replace Fuchsia include 'fbl/alloc_checker.h' with llvm-libc internal header [llvmlibcmigrate-fuchsia-api]
// CHECK-FIXES: #include "src/__support/alloc-checker.h"
#include <fbl/array.h>
// CHECK-MESSAGES: :[[@LINE-1]]:1: warning: replace Fuchsia include 'fbl/array.h' with llvm-libc internal header [llvmlibcmigrate-fuchsia-api]
// CHECK-FIXES: #include "src/__support/heap_array.h"
#include <fbl/intrusive_double_list.h>
// CHECK-MESSAGES: :[[@LINE-1]]:1: warning: replace Fuchsia include 'fbl/intrusive_double_list.h' with llvm-libc internal header [llvmlibcmigrate-fuchsia-api]
// CHECK-FIXES: #include "src/__support/intrusive_containers.h"
#include <fbl/intrusive_single_list.h>
// CHECK-MESSAGES: :[[@LINE-1]]:1: warning: remove unused or duplicate Fuchsia include 'fbl/intrusive_single_list.h' [llvmlibcmigrate-fuchsia-api]
#include <fbl/unique_fd.h>
// CHECK-MESSAGES: :[[@LINE-1]]:1: warning: replace Fuchsia include 'fbl/unique_fd.h' with llvm-libc internal header [llvmlibcmigrate-fuchsia-api]
// CHECK-FIXES: #include "src/__support/OSUtil/unique_fd.h"
#include <fbl/vector.h>
// CHECK-MESSAGES: :[[@LINE-1]]:1: warning: replace Fuchsia include 'fbl/vector.h' with llvm-libc internal header [llvmlibcmigrate-fuchsia-api]
// CHECK-FIXES: #include "src/__support/alloc_checker_vector.h"
#include <lib/arch/asm.h>
// CHECK-MESSAGES: :[[@LINE-1]]:1: warning: replace Fuchsia include 'lib/arch/asm.h' with llvm-libc internal header [llvmlibcmigrate-fuchsia-api]
// CHECK-FIXES: #include "src/__support/macros/asm.h"
#include <lib/elfldltl/memory.h>
// CHECK-MESSAGES: :[[@LINE-1]]:1: warning: replace Fuchsia include 'lib/elfldltl/memory.h' with llvm-libc internal header [llvmlibcmigrate-fuchsia-api]
// CHECK-FIXES: #include "src/__support/elfldltl/memory.h"
#include <lib/fit/defer.h>
// CHECK-MESSAGES: :[[@LINE-1]]:1: warning: remove unused or duplicate Fuchsia include 'lib/fit/defer.h' [llvmlibcmigrate-fuchsia-api]
#include <lib/fit/function.h>
// CHECK-MESSAGES: :[[@LINE-1]]:1: warning: remove unused or duplicate Fuchsia include 'lib/fit/function.h' [llvmlibcmigrate-fuchsia-api]
#include <lib/fit/result.h>
// CHECK-MESSAGES: :[[@LINE-1]]:1: warning: replace Fuchsia include 'lib/fit/result.h' with llvm-libc internal header [llvmlibcmigrate-fuchsia-api]
// CHECK-FIXES: #include "src/__support/CPP/expected.h"
#include <zircon/assert.h>
// CHECK-MESSAGES: :[[@LINE-1]]:1: warning: replace Fuchsia include 'zircon/assert.h' with llvm-libc internal header [llvmlibcmigrate-fuchsia-api]
// CHECK-FIXES: #include "src/__support/libc_assert.h"
#include <zircon/compiler.h>
// CHECK-MESSAGES: :[[@LINE-1]]:1: warning: replace Fuchsia include 'zircon/compiler.h' with llvm-libc internal header [llvmlibcmigrate-fuchsia-api]
// CHECK-FIXES: #include "src/__support/macros/attributes.h"

#ifdef __Fuchsia__
// CHECK-MESSAGES: :[[@LINE-1]]:2: warning: remove dead '#ifdef __Fuchsia__' conditional block [llvmlibcmigrate-fuchsia-api]
#include "zircon-only-missing.h"
#else
constexpr int HOST_BRANCH_KEPT = 1;
#endif
// CHECK-FIXES: constexpr int HOST_BRANCH_KEPT = 1;

struct BumpArena {};

// Global operator new must qualify AllocChecker with LIBC_NAMESPACE::.
void *operator new(size_t sz, BumpArena &, fbl::AllocChecker &ac) noexcept {
  // CHECK-MESSAGES: :[[@LINE-1]]:44: warning: use 'LIBC_NAMESPACE::AllocChecker' instead of 'fbl::AllocChecker' [llvmlibcmigrate-fuchsia-api]
  // CHECK-FIXES: void *operator new(size_t sz, BumpArena &, LIBC_NAMESPACE::AllocChecker &ac) noexcept {
  ac.arm(sz, false);
  return nullptr;
}

namespace LIBC_NAMESPACE_DECL {

template <template <class...> class C>
struct ContainerWrap {
  using Type = C<int>;
};

using WrappedVec = ContainerWrap<fbl::Vector>::Type;
// CHECK-MESSAGES: :[[@LINE-1]]:34: warning: use 'AllocCheckerVector' instead of 'fbl::Vector' [llvmlibcmigrate-fuchsia-api]
// CHECK-FIXES: using WrappedVec = ContainerWrap<AllocCheckerVector>::Type;

struct Node : fbl::DoublyLinkedListable<Node *> {};
// CHECK-MESSAGES: :[[@LINE-1]]:15: warning: remove 'fbl::' qualifier on migrated intrusive container [llvmlibcmigrate-fuchsia-api]
// CHECK-FIXES: struct Node : DoublyLinkedListable<Node *> {};

using NodeList = fbl::DoublyLinkedList<Node *, fbl::DefaultObjectTag, fbl::SizeOrder::Constant>;
// CHECK-MESSAGES: :[[@LINE-1]]:18: warning: remove 'fbl::' qualifier on migrated intrusive container [llvmlibcmigrate-fuchsia-api]
// CHECK-MESSAGES: :[[@LINE-2]]:48: warning: remove 'fbl::' qualifier on migrated intrusive container [llvmlibcmigrate-fuchsia-api]
// CHECK-MESSAGES: :[[@LINE-3]]:71: warning: remove 'fbl::' qualifier on migrated intrusive container [llvmlibcmigrate-fuchsia-api]
// CHECK-FIXES: using NodeList = DoublyLinkedList<Node *, DefaultObjectTag, SizeOrder::Constant>;

struct Diagnostics {
  // Must NOT be rewritten: this is Diagnostics::take_error(), not fit::result!
  auto take_error() { return fit::error<int>{7}; }
  // CHECK-MESSAGES: :[[@LINE-1]]:30: warning: use 'cpp::unexpected' instead of 'fit::error' [llvmlibcmigrate-fuchsia-api]
  // CHECK-FIXES: auto take_error() { return cpp::unexpected<int>{7}; }
};

__CONSTINIT int g_abi_state = 0;
// CHECK-MESSAGES: :[[@LINE-1]]:1: warning: use 'LIBC_CONSTINIT' instead of Fuchsia macro '__CONSTINIT' [llvmlibcmigrate-fuchsia-api]
// CHECK-FIXES: LIBC_CONSTINIT int g_abi_state = 0;

struct EmptyOpt {
  __NO_UNIQUE_ADDRESS BumpArena tag;
  // CHECK-MESSAGES: :[[@LINE-1]]:3: warning: use 'LIBC_NO_UNIQUE_ADDRESS' instead of Fuchsia macro '__NO_UNIQUE_ADDRESS' [llvmlibcmigrate-fuchsia-api]
  // CHECK-FIXES: LIBC_NO_UNIQUE_ADDRESS BumpArena tag;
};

__EXPORT void exported_hook() __TA_EXCLUDES(g_abi_state) {
  // CHECK-MESSAGES: :[[@LINE-1]]:1: warning: use 'LIBC_DL_EXPORT' instead of Fuchsia macro '__EXPORT' [llvmlibcmigrate-fuchsia-api]
  // CHECK-MESSAGES: :[[@LINE-2]]:31: warning: use 'LIBC_TA_EXCLUDES' instead of Fuchsia macro '__TA_EXCLUDES' [llvmlibcmigrate-fuchsia-api]
  // CHECK-FIXES: LIBC_DL_EXPORT void exported_hook() LIBC_TA_EXCLUDES(g_abi_state) {
  ZX_ASSERT(g_abi_state == 0);
  // CHECK-MESSAGES: :[[@LINE-1]]:3: warning: use 'LIBC_ASSERT' instead of Fuchsia macro 'ZX_ASSERT' [llvmlibcmigrate-fuchsia-api]
  // CHECK-FIXES: LIBC_ASSERT(g_abi_state == 0);
}

template <class Elf>
fit::result<bool, const typename Elf::Sym *> lookup_sym(const typename Elf::Sym *s) {
  // CHECK-MESSAGES: :[[@LINE-1]]:1: warning: use 'cpp::expected<T, E>' instead of 'fit::result<E, T>' [llvmlibcmigrate-fuchsia-api]
  // CHECK-FIXES: cpp::expected<const typename Elf::Sym *, bool> lookup_sym(const typename Elf::Sym *s) {
  if (!s)
    return fit::error{false};
  // CHECK-MESSAGES: :[[@LINE-1]]:12: warning: use 'cpp::unexpected' instead of 'fit::error' [llvmlibcmigrate-fuchsia-api]
  // CHECK-FIXES: return cpp::unexpected{false};
  return fit::ok(s);
  // CHECK-MESSAGES: :[[@LINE-1]]:10: warning: use 'cpp::ok' instead of 'fit::ok' [llvmlibcmigrate-fuchsia-api]
  // CHECK-FIXES: return cpp::ok(s);
}

template <class Loader>
fit::result<int> dependent_template_test(Loader &loader) {
  // CHECK-MESSAGES: :[[@LINE-1]]:1: warning: use 'cpp::expected<void, E>' instead of 'fit::result<E>' [llvmlibcmigrate-fuchsia-api]
  // CHECK-FIXES: cpp::expected<void, int> dependent_template_test(Loader &loader) {
  auto r = loader.open();
  if (r.is_error()) {
    // CHECK-MESSAGES: :[[@LINE-1]]:9: warning: use '!has_value()' instead of 'is_error()' [llvmlibcmigrate-fuchsia-api]
    // CHECK-FIXES: if (!r.has_value()) {
    return r.take_error();
    // CHECK-MESSAGES: :[[@LINE-1]]:14: warning: use 'cpp::unexpected(cpp::move(...error()))' instead of 'take_error()' [llvmlibcmigrate-fuchsia-api]
    // CHECK-FIXES: return cpp::unexpected(cpp::move(r.error()));
  }
  return fit::ok();
  // CHECK-MESSAGES: :[[@LINE-1]]:10: warning: use 'cpp::ok' instead of 'fit::ok' [llvmlibcmigrate-fuchsia-api]
  // CHECK-FIXES: return cpp::ok();
}

fit::result<fit::failed, int> parse_note(bool valid, Diagnostics &diag) {
  // CHECK-MESSAGES: :[[@LINE-1]]:1: warning: use 'cpp::expected<T, E>' instead of 'fit::result<E, T>' [llvmlibcmigrate-fuchsia-api]
  // CHECK-FIXES: cpp::expected<int, cpp::failed> parse_note(bool valid, Diagnostics &diag) {
  (void)diag.take_error();
  if (!valid)
    return fit::failed();
  // CHECK-MESSAGES: :[[@LINE-1]]:12: warning: use 'cpp::unexpected(cpp::failed{})' instead of 'fit::failed()' [llvmlibcmigrate-fuchsia-api]
  // CHECK-FIXES: return cpp::unexpected(cpp::failed{});

  fit::result<int, int> r = fit::ok(42);
  // CHECK-MESSAGES: :[[@LINE-1]]:3: warning: use 'cpp::expected<T, E>' instead of 'fit::result<E, T>' [llvmlibcmigrate-fuchsia-api]
  // CHECK-MESSAGES: :[[@LINE-2]]:29: warning: use 'cpp::ok' instead of 'fit::ok' [llvmlibcmigrate-fuchsia-api]
  // CHECK-FIXES: cpp::expected<int, int> r = cpp::ok(42);

  if (r.is_ok() && !r.is_error()) {
    // CHECK-MESSAGES: :[[@LINE-1]]:9: warning: use 'has_value()' instead of 'is_ok()' [llvmlibcmigrate-fuchsia-api]
    // CHECK-MESSAGES: :[[@LINE-2]]:23: warning: use 'has_value()' instead of '!is_error()' [llvmlibcmigrate-fuchsia-api]
    // CHECK-FIXES: if (r.has_value() && r.has_value()) {
    return fit::ok(r.take_value());
    // CHECK-MESSAGES: :[[@LINE-1]]:12: warning: use 'cpp::ok' instead of 'fit::ok' [llvmlibcmigrate-fuchsia-api]
    // CHECK-MESSAGES: :[[@LINE-2]]:22: warning: use 'cpp::move(*...)' instead of 'take_value()' [llvmlibcmigrate-fuchsia-api]
    // CHECK-FIXES: return cpp::ok(cpp::move(*r));
  }
  (void)r.error_value();
  // CHECK-MESSAGES: :[[@LINE-1]]:11: warning: use 'error()' instead of 'error_value()' [llvmlibcmigrate-fuchsia-api]
  // CHECK-FIXES: (void)r.error();
  ZX_DEBUG_ASSERT(r.is_ok());
  // CHECK-MESSAGES: :[[@LINE-1]]:3: warning: use 'LIBC_ASSERT' instead of Fuchsia macro 'ZX_DEBUG_ASSERT' [llvmlibcmigrate-fuchsia-api]
  // CHECK-MESSAGES: :[[@LINE-2]]:21: warning: use 'has_value()' instead of 'is_ok()' [llvmlibcmigrate-fuchsia-api]
  // CHECK-FIXES: LIBC_ASSERT(r.has_value());
  return fit::failed();
  // CHECK-MESSAGES: :[[@LINE-1]]:10: warning: use 'cpp::unexpected(cpp::failed{})' instead of 'fit::failed()' [llvmlibcmigrate-fuchsia-api]
  // CHECK-FIXES: return cpp::unexpected(cpp::failed{});
}

void test_fbl_and_printf(va_list args) {
  fbl::AllocChecker ac;
  // CHECK-MESSAGES: :[[@LINE-1]]:3: warning: use 'AllocChecker' instead of 'fbl::AllocChecker' [llvmlibcmigrate-fuchsia-api]
  // CHECK-FIXES: AllocChecker ac;
  fbl::Array<int> arr = fbl::MakeArray<int>(&ac, 4);
  // CHECK-MESSAGES: :[[@LINE-1]]:3: warning: use 'HeapArray' instead of 'fbl::Array' [llvmlibcmigrate-fuchsia-api]
  // CHECK-MESSAGES: :[[@LINE-2]]:25: warning: use 'make_heap_array' instead of 'fbl::MakeArray' [llvmlibcmigrate-fuchsia-api]
  // CHECK-FIXES: HeapArray<int> arr = make_heap_array<int>(&ac, 4);
  (void)arr;
  (void)fbl::make_unique_checked<int>(&ac, 1);
  // CHECK-MESSAGES: :[[@LINE-1]]:9: warning: use 'make_unique_checked' instead of 'fbl::make_unique_checked' [llvmlibcmigrate-fuchsia-api]
  // CHECK-FIXES: (void)make_unique_checked<int>(&ac, 1);
  if (!ac.check())
    // CHECK-MESSAGES: :[[@LINE-1]]:10: warning: use 'AllocChecker::operator bool()' instead of 'check()' [llvmlibcmigrate-fuchsia-api]
    // CHECK-FIXES: if (!ac)
    return;
  bool status = ac.check();
  // CHECK-MESSAGES: :[[@LINE-1]]:19: warning: use 'static_cast<bool>(...)' instead of 'check()' [llvmlibcmigrate-fuchsia-api]
  // CHECK-FIXES: bool status = static_cast<bool>(ac);
  (void)status;

  fbl::unique_fd fd{3};
  // CHECK-MESSAGES: :[[@LINE-1]]:3: warning: use 'UniqueFd' instead of 'fbl::unique_fd' [llvmlibcmigrate-fuchsia-api]
  // CHECK-FIXES: UniqueFd fd{3};
  (void)fd;

  using LIBC_NAMESPACE::printf_core::Printf;
  // CHECK-MESSAGES: :[[@LINE-1]]:38: warning: use 'printf_to_callback' instead of 'printf_core::Printf' [llvmlibcmigrate-fuchsia-api]
  // CHECK-FIXES: using LIBC_NAMESPACE::printf_core::printf_to_callback;
  using LIBC_NAMESPACE::printf_core::PrintfNewline;
  auto sink = [](auto...) { return 0; };
  Printf<64, PrintfNewline::kYes>(sink, "%d", args);
  // CHECK-MESSAGES: :[[@LINE-1]]:3: warning: use 'printf_to_callback' instead of 'printf_core::Printf' [llvmlibcmigrate-fuchsia-api]
  // CHECK-MESSAGES: :[[@LINE-2]]:14: warning: use 'PrintfNewline::YES' instead of 'kYes' [llvmlibcmigrate-fuchsia-api]
  // CHECK-FIXES: printf_to_callback<64, PrintfNewline::YES>(sink, "%d", args);
  Printf<64, PrintfNewline::kNo>(sink, "%d", args);
  // CHECK-MESSAGES: :[[@LINE-1]]:3: warning: use 'printf_to_callback' instead of 'printf_core::Printf' [llvmlibcmigrate-fuchsia-api]
  // CHECK-MESSAGES: :[[@LINE-2]]:14: warning: use 'PrintfNewline::NO' instead of 'kNo' [llvmlibcmigrate-fuchsia-api]
  // CHECK-FIXES: printf_to_callback<64, PrintfNewline::NO>(sink, "%d", args);
}

namespace ld::abi {

template <class T = int>
struct Abi {
  struct RDebug {};
};

extern "C" {
// CHECK-MESSAGES: :[[@LINE-1]]:1: warning: export passive ABI symbols in C++ linkage with explicit '__asm__' labels and default visibility [llvmlibcmigrate-fuchsia-api]

extern const Abi<> _ld_abi;
// CHECK-FIXES: LIBC_DL_EXPORT extern const Abi<> _ld_abi __asm__("_ld_abi");

extern const Abi<>::RDebug _r_debug;
// CHECK-FIXES: LIBC_DL_EXPORT extern const Abi<>::RDebug _r_debug __asm__("_r_debug");

} // extern "C"

} // namespace ld::abi

} // namespace LIBC_NAMESPACE_DECL

//--- composed.cpp
#include "src/__support/macros/config.h"
#include "cpp_custom.h"
// CHECK-MESSAGES: :[[@LINE-1]]:1: warning: replace non-freestanding include 'cpp_custom.h' with llvm-libc internal header [llvmlibcmigrate-cpp-stdlib]
// CHECK-FIXES: #include "src/__support/cpp_custom.h"
#include "shared_custom.h"
// CHECK-MESSAGES: :[[@LINE-1]]:1: warning: replace Fuchsia include 'shared_custom.h' with llvm-libc internal header [llvmlibcmigrate-fuchsia-api]
// CHECK-FIXES: #include "src/__support/shared_custom.h"
#include <atomic>
// CHECK-MESSAGES: :[[@LINE-1]]:1: warning: replace non-freestanding include 'atomic' with llvm-libc internal header [llvmlibcmigrate-cpp-stdlib]
// CHECK-FIXES: #include "src/__support/CPP/atomic.h"
#include <concepts>
// CHECK-MESSAGES: :[[@LINE-1]]:1: warning: replace non-freestanding include 'concepts' with llvm-libc internal header [llvmlibcmigrate-cpp-stdlib]
// CHECK-FIXES: #include "src/__support/CPP/concepts.h"
#include <fbl/unique_fd.h>
// CHECK-MESSAGES: :[[@LINE-1]]:1: warning: replace Fuchsia include 'fbl/unique_fd.h' with llvm-libc internal header [llvmlibcmigrate-fuchsia-api]
// CHECK-FIXES: #include "src/__support/OSUtil/unique_fd.h"
#include <lib/fit/result.h>
// CHECK-MESSAGES: :[[@LINE-1]]:1: warning: replace Fuchsia include 'lib/fit/result.h' with llvm-libc internal header [llvmlibcmigrate-fuchsia-api]
// CHECK-FIXES: #include "src/__support/CPP/expected.h"
#include <optional>
// CHECK-MESSAGES: :[[@LINE-1]]:1: warning: replace non-freestanding include 'optional' with llvm-libc internal header [llvmlibcmigrate-cpp-stdlib]
// CHECK-FIXES: #include "src/__support/CPP/optional.h"
#include <utility>
// CHECK-MESSAGES: :[[@LINE-1]]:1: warning: replace non-freestanding include 'utility' with llvm-libc internal header [llvmlibcmigrate-cpp-stdlib]
// CHECK-FIXES: #include "src/__support/CPP/utility.h"

namespace LIBC_NAMESPACE_DECL {

struct Error {};

template <auto Order>
struct OrderTag {};

fit::result<Error, OrderTag<std::memory_order_relaxed>> query_order();
// CHECK-MESSAGES: :[[@LINE-1]]:1: warning: use 'cpp::expected<T, E>' instead of 'fit::result<E, T>' [llvmlibcmigrate-fuchsia-api]
// CHECK-FIXES: cpp::expected<OrderTag<cpp::MemoryOrder::RELAXED>, Error> query_order();

// Single-pass composition: `fit::result<std::optional<Error>, fbl::unique_fd>`
// must reverse args AND rewrite inner `std::optional` + `fbl::unique_fd`
// without dropping diagnostics due to overlapping FixIt ranges!
fit::result<std::optional<Error>, fbl::unique_fd> retrieve_file(fbl::unique_fd fd) {
  // CHECK-MESSAGES: :[[@LINE-1]]:1: warning: use 'cpp::expected<T, E>' instead of 'fit::result<E, T>' [llvmlibcmigrate-fuchsia-api]
  // CHECK-MESSAGES: :[[@LINE-2]]:65: warning: use 'UniqueFd' instead of 'fbl::unique_fd' [llvmlibcmigrate-fuchsia-api]
  // CHECK-FIXES: cpp::expected<UniqueFd, cpp::optional<Error>> retrieve_file(UniqueFd fd) {
  return fit::ok(std::move(fd));
  // CHECK-MESSAGES: :[[@LINE-1]]:10: warning: use 'cpp::ok' instead of 'fit::ok' [llvmlibcmigrate-fuchsia-api]
  // CHECK-MESSAGES: :[[@LINE-2]]:18: warning: use 'cpp' namespace instead of 'std' [llvmlibcmigrate-cpp-stdlib]
  // CHECK-FIXES: return cpp::ok(cpp::move(fd));
}

template <class T>
concept MmapperApi = requires(T m, unsigned n) {
  { m.reserve(n) } -> std::same_as<fit::result<int, void *>>;
  // CHECK-MESSAGES: :[[@LINE-1]]:23: warning: use 'cpp' namespace instead of 'std' [llvmlibcmigrate-cpp-stdlib]
  // CHECK-MESSAGES: :[[@LINE-2]]:36: warning: use 'cpp::expected<T, E>' instead of 'fit::result<E, T>' [llvmlibcmigrate-fuchsia-api]
  // CHECK-FIXES: { m.reserve(n) } -> cpp::same_as<cpp::expected<void *, int>>;
  { m.zero(n) } -> std::same_as<fit::result<int>>;
  // CHECK-MESSAGES: :[[@LINE-1]]:20: warning: use 'cpp' namespace instead of 'std' [llvmlibcmigrate-cpp-stdlib]
  // CHECK-MESSAGES: :[[@LINE-2]]:33: warning: use 'cpp::expected<void, E>' instead of 'fit::result<E>' [llvmlibcmigrate-fuchsia-api]
  // CHECK-FIXES: { m.zero(n) } -> cpp::same_as<cpp::expected<void, int>>;
};

template <class T, class Elf, int Machine>
concept TlsDescApi = requires(const T &defn) {
  { defn.tls_desc() } -> std::same_as<fit::result<bool, typename Elf::template TlsDescGot<Machine>>>;
  // CHECK-MESSAGES: :[[@LINE-1]]:26: warning: use 'cpp' namespace instead of 'std' [llvmlibcmigrate-cpp-stdlib]
  // CHECK-MESSAGES: :[[@LINE-2]]:39: warning: use 'cpp::expected<T, E>' instead of 'fit::result<E, T>' [llvmlibcmigrate-fuchsia-api]
  // CHECK-FIXES: { defn.tls_desc() } -> cpp::same_as<cpp::expected<typename Elf::template TlsDescGot<Machine>, bool>>;
};

template <class T>
concept ResolverResultApi = std::same_as<T, fit::result<bool, typename T::value_type>>;
// CHECK-MESSAGES: :[[@LINE-1]]:29: warning: use 'cpp' namespace instead of 'std' [llvmlibcmigrate-cpp-stdlib]
// CHECK-MESSAGES: :[[@LINE-2]]:45: warning: use 'cpp::expected<T, E>' instead of 'fit::result<E, T>' [llvmlibcmigrate-fuchsia-api]
// CHECK-FIXES: concept ResolverResultApi = cpp::same_as<T, cpp::expected<typename T::value_type, bool>>;

} // namespace LIBC_NAMESPACE_DECL

//--- lib/elfldltl/internal/rel_include.cpp
#include "src/__support/macros/config.h"
#include "../constants.h"
// CHECK-MESSAGES: :[[@LINE-1]]:1: warning: replace Fuchsia include '../constants.h' with llvm-libc internal header [llvmlibcmigrate-fuchsia-api]
// CHECK-FIXES: #include "src/__support/elfldltl/constants.h"

namespace LIBC_NAMESPACE_DECL {
constexpr int read_rel_const() { return ELFLDLTL_CONST; }
} // namespace LIBC_NAMESPACE_DECL
