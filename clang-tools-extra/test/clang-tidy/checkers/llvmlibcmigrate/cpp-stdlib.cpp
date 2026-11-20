// RUN: split-file %s %t
// RUN: %check_clang_tidy -std=c++20 %t/main.cpp llvmlibcmigrate-cpp-stdlib %t/main_out \
// RUN:   -- -- -isystem %t/sysinclude -I%t/include
// RUN: %check_clang_tidy -std=c++20 -assume-filename=tlsdesc.hpp %t/asm_delete.hpp \
// RUN:   llvmlibcmigrate-cpp-stdlib %t/asm_out \
// RUN:   -- -- -isystem %t/sysinclude -I%t/include
// RUN: %check_clang_tidy -std=c++20 %t/edge_cases.cpp llvmlibcmigrate-cpp-stdlib %t/edge_out \
// RUN:   -- -- -isystem %t/sysinclude -I%t/include
// RUN: %check_clang_tidy -std=c++20 %t/ndebug_assert.cpp llvmlibcmigrate-cpp-stdlib %t/ndebug_out \
// RUN:   -- -- -DNDEBUG=1 -isystem %t/sysinclude -I%t/include
// RUN: %check_clang_tidy -std=c++20 %t/options_test.cpp llvmlibcmigrate-cpp-stdlib %t/options_out \
// RUN:   -- --config="{CheckOptions: {llvmlibcmigrate-cpp-stdlib.IncludeReplaceMap: 'custom_legacy.h=src/__support/custom_new.h;obsolete_shim.h=', llvmlibcmigrate-cpp-stdlib.MigratePosixApis: false}}" \
// RUN:   -- -isystem %t/sysinclude -I%t/include

//--- sysinclude/bit
#pragma once
namespace std {
template <class To, class From>
constexpr To bit_cast(const From &src) noexcept {
  return __builtin_bit_cast(To, src);
}
template <class T>
constexpr bool has_single_bit(T x) noexcept {
  return x != 0 && (x & (x - 1)) == 0;
}
} // namespace std

//--- sysinclude/lib/stdcompat/bit.h
#pragma once
namespace cpp23 {
constexpr unsigned byteswap(unsigned v) noexcept { return v; }
} // namespace cpp23

//--- sysinclude/lib/stdcompat/inplace_vector.h
#pragma once
namespace cpp26 {
template <class T, decltype(sizeof(0)) N>
class inplace_vector {};
} // namespace cpp26

//--- sysinclude/version
#pragma once

//--- sysinclude/__verbose_abort
#pragma once
namespace std {
void __libcpp_verbose_abort(const char *format, ...) noexcept;
} // namespace std

//--- sysinclude/cassert
#pragma once
#ifdef NDEBUG
#define assert(x) ((void)0)
#else
#define assert(x) ((x) ? (void)0 : __builtin_trap())
#endif

//--- sysinclude/cstdarg
#pragma once
using va_list = __builtin_va_list;

//--- sysinclude/stdarg.h
#pragma once
using va_list = __builtin_va_list;

//--- sysinclude/cerrno
#pragma once
extern "C" int *__errno_location();
#define errno (*__errno_location())

//--- sysinclude/cstdint
#pragma once
using uint8_t = unsigned char;
using uint32_t = unsigned int;
using uintptr_t = unsigned long;
using size_t = decltype(sizeof(0));
using ptrdiff_t = decltype((char *)0 - (char *)0);
namespace std {
using ::ptrdiff_t;
using ::size_t;
using ::uint32_t;
using ::uint8_t;
using ::uintptr_t;
enum class byte : unsigned char {};
} // namespace std

//--- sysinclude/cstring
#pragma once
#include <cstdint>
extern "C" {
void *memcpy(void *dst, const void *src, size_t n);
void *memset(void *dst, int val, size_t n);
int memcmp(const void *a, const void *b, size_t n);
size_t strlen(const char *s);
char *strerror(int errnum);
}
namespace std {
using ::memcmp;
using ::memcpy;
using ::memset;
using ::strerror;
using ::strlen;
} // namespace std

//--- sysinclude/cstdlib
#pragma once
#include <cstdint>
extern "C" {
void free(void *p);
[[noreturn]] void abort();
}
namespace std {
using ::abort;
using ::free;
} // namespace std

//--- sysinclude/cstdio
#pragma once
struct FILE {};
using va_list = __builtin_va_list;
extern "C" int _IO_putc(int ch, FILE *fp);
#define putc(ch, fp) _IO_putc(ch, fp)
extern "C" int vasprintf(char **ret, const char *fmt, va_list args);

//--- sysinclude/new
#pragma once
#include <cstdint>
namespace std {
enum class align_val_t : size_t {};
} // namespace std
inline void *operator new(size_t, void *p) noexcept { return p; }

//--- sysinclude/atomic
#pragma once
namespace std {
enum memory_order {
  memory_order_relaxed,
  memory_order_seq_cst,
};
template <class T>
struct atomic {
  T load(memory_order = memory_order_seq_cst) const { return val; }
  T val{};
};
inline void atomic_signal_fence(memory_order) {}
} // namespace std

//--- sysinclude/mutex
#pragma once
namespace std {
struct mutex {};
} // namespace std

//--- sysinclude/span
#pragma once
#include <cstdint>
namespace std {
template <class T, size_t E = static_cast<size_t>(-1)>
struct span {
  T *data() const { return nullptr; }
  size_t size() const { return 0; }
};
} // namespace std

//--- sysinclude/optional
#pragma once
namespace std {
struct nullopt_t {};
inline constexpr nullopt_t nullopt{};
template <class T>
struct optional {
  constexpr optional() = default;
  constexpr optional(nullopt_t) {}
  constexpr optional(T) {}
};
} // namespace std

//--- sysinclude/string_view
#pragma once
#include <cstdint>
namespace std {
struct string_view {
  constexpr string_view() = default;
  constexpr string_view(const char *, size_t = 0) {}
};
inline namespace literals {
inline namespace string_view_literals {
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wuser-defined-literals"
constexpr string_view operator""sv(const char *s, size_t n) { return {s, n}; }
#pragma clang diagnostic pop
} // namespace string_view_literals
} // namespace literals
} // namespace std

//--- sysinclude/ranges
#pragma once
namespace std {
namespace ranges {
template <class R>
concept forward_range = true;
inline constexpr auto equal = [](const auto &, const auto &) { return true; };
namespace views {
inline constexpr int transform = 0;
} // namespace views
} // namespace ranges
namespace views = ranges::views;
} // namespace std

//--- sysinclude/concepts
#pragma once
namespace std {
template <class T, class U>
concept same_as = __is_same(T, U);
template <class From, class To>
concept convertible_to = __is_convertible_to(From, To);
template <class T>
concept unsigned_integral = true;
} // namespace std

//--- sysinclude/variant
#pragma once
namespace std {
template <class... Ts>
struct variant {};
} // namespace std

//--- sysinclude/functional
#pragma once
#include <cstdint>
namespace std {
template <class T>
struct hash;
} // namespace std

//--- sysinclude/utility
#pragma once
#include <variant>
namespace std {
template <class T>
constexpr T &&move(T &t) noexcept {
  return static_cast<T &&>(t);
}
} // namespace std

//--- sysinclude/dlfcn.h
#pragma once
#define RTLD_NOW 2
struct Dl_info {};

//--- sysinclude/link.h
#pragma once
struct dl_phdr_info {};
struct link_map {};

//--- sysinclude/inttypes.h
#pragma once
#define PRIx64 "lx"

//--- sysinclude/sys/mman.h
#pragma once
#include <cstdint>
using off_t = long;
#define PROT_READ 1
#define MAP_PRIVATE 2
extern "C" {
void *mmap(void *addr, size_t len, int prot, int flags, int fd, off_t off);
int munmap(void *addr, size_t len);
int mprotect(void *addr, size_t len, int prot);
}

//--- sysinclude/unistd.h
#pragma once
#include <cstdint>
using off_t = long;
using ssize_t = long;
#define _SC_PAGESIZE 30
#define _SC_PAGE_SIZE _SC_PAGESIZE
extern "C" {
ssize_t pread(int fd, void *buf, size_t n, off_t off);
long sysconf(int name);
}

//--- include/src/__support/macros/config.h
#pragma once
#define LIBC_NAMESPACE __llvm_libc_test
#define LIBC_NAMESPACE_DECL LIBC_NAMESPACE

//--- include/src/__support/libc_assert.h
#pragma once
#define LIBC_ASSERT(x) ((x) ? (void)0 : __builtin_trap())

//--- include/src/__support/libc_errno.h
#pragma once
namespace __llvm_libc_test {
inline int libc_errno = 0;
} // namespace __llvm_libc_test
using __llvm_libc_test::libc_errno;

//--- include/hdr/stdint_proxy.h
#pragma once
using uint8_t = unsigned char;
using uint32_t = unsigned int;
using uintptr_t = unsigned long;
using size_t = decltype(sizeof(0));
using ptrdiff_t = decltype((char *)0 - (char *)0);

//--- include/hdr/dlfcn_macros.h
#pragma once
#define RTLD_NOW 2

//--- include/hdr/types/dl_info.h
#pragma once
struct Dl_info {};

//--- include/hdr/link_macros.h
#pragma once

//--- include/src/__support/macros/attributes.h
#pragma once
#define LIBC_CONSTINIT constinit
#define LIBC_THREAD_LOCAL thread_local

//--- include/custom_legacy.h
#pragma once
constexpr int CUSTOM_MIGRATED_VAL = 42;

//--- include/obsolete_shim.h
#pragma once

//--- include/src/__support/custom_new.h
#pragma once
constexpr int CUSTOM_MIGRATED_VAL = 42;

//--- include/hdr/types/struct_dl_phdr_info.h
#pragma once
struct dl_phdr_info {};

//--- include/hdr/types/struct_link_map.h
#pragma once
struct link_map {};

//--- include/hdr/inttypes_macros.h
#pragma once
#define PRIx64 "lx"

//--- include/hdr/sys_mman_macros.h
#pragma once
#define PROT_READ 1
#define MAP_PRIVATE 2

//--- include/hdr/unistd_macros.h
#pragma once

//--- include/hdr/types/off_t.h
#pragma once
using off_t = long;

//--- include/hdr/types/ssize_t.h
#pragma once
using ssize_t = long;

//--- include/hdr/func/free.h
#pragma once
extern "C" void free(void *);

//--- include/hdr/types/FILE.h
#pragma once
struct FILE {};

//--- include/hdr/func/putc.h
#pragma once
#include "hdr/types/FILE.h"
extern "C" int putc(int, FILE *);

//--- include/src/__support/CPP/bit.h
#pragma once
namespace __llvm_libc_test::cpp {
template <class To, class From>
constexpr To bit_cast(const From &src) noexcept {
  return __builtin_bit_cast(To, src);
}
template <class T>
constexpr bool has_single_bit(T x) noexcept {
  return x != 0 && (x & (x - 1)) == 0;
}
constexpr unsigned byteswap(unsigned v) noexcept { return v; }
} // namespace __llvm_libc_test::cpp

//--- include/src/__support/CPP/inplace_vector.h
#pragma once
#include "hdr/stdint_proxy.h"
namespace __llvm_libc_test::cpp {
template <class T, size_t N>
class inplace_vector {};
} // namespace __llvm_libc_test::cpp

//--- include/src/__support/CPP/new.h
#pragma once
#include "hdr/stdint_proxy.h"
namespace std {
enum class align_val_t : size_t {};
} // namespace std
inline void *operator new(size_t, void *p) noexcept { return p; }
void operator delete[](void *) noexcept;

//--- include/src/__support/CPP/atomic.h
#pragma once
namespace __llvm_libc_test::cpp {
enum class MemoryOrder : int {
  RELAXED,
  SEQ_CST,
};
template <class T>
struct Atomic {
  T load(MemoryOrder = MemoryOrder::SEQ_CST) const { return val; }
  T val{};
};
inline void atomic_signal_fence(MemoryOrder) {}
} // namespace __llvm_libc_test::cpp

//--- include/src/__support/CPP/mutex.h
#pragma once

//--- include/src/__support/threads/mutex.h
#pragma once
namespace __llvm_libc_test {
struct Mutex {};
} // namespace __llvm_libc_test

//--- include/src/__support/CPP/span.h
#pragma once
#include "hdr/stdint_proxy.h"
namespace __llvm_libc_test::cpp {
enum class byte : unsigned char {};
template <class T, size_t E = static_cast<size_t>(-1)>
struct span {
  T *data() const { return nullptr; }
  size_t size() const { return 0; }
};
} // namespace __llvm_libc_test::cpp

//--- include/src/__support/CPP/optional.h
#pragma once
namespace __llvm_libc_test::cpp {
struct nullopt_t {};
inline constexpr nullopt_t nullopt{};
template <class T>
struct optional {
  constexpr optional() = default;
  constexpr optional(nullopt_t) {}
  constexpr optional(T) {}
};
} // namespace __llvm_libc_test::cpp

//--- include/src/__support/CPP/string_view.h
#pragma once
#include "hdr/stdint_proxy.h"
namespace __llvm_libc_test::cpp {
struct string_view {
  constexpr string_view() = default;
  constexpr string_view(const char *, size_t = 0) {}
};
inline namespace literals {
inline namespace string_view_literals {
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wuser-defined-literals"
constexpr string_view operator""sv(const char *s, size_t n) { return {s, n}; }
#pragma clang diagnostic pop
} // namespace string_view_literals
} // namespace literals
} // namespace __llvm_libc_test::cpp

//--- include/src/__support/CPP/ranges.h
#pragma once
namespace __llvm_libc_test::cpp {
namespace ranges {
template <class R>
concept forward_range = true;
inline constexpr auto equal = [](const auto &, const auto &) { return true; };
namespace views {
inline constexpr int transform = 0;
} // namespace views
} // namespace ranges
namespace views = ranges::views;
} // namespace __llvm_libc_test::cpp

//--- include/src/__support/CPP/concepts.h
#pragma once
namespace __llvm_libc_test::cpp {
template <class T, class U>
concept same_as = __is_same(T, U);
template <class From, class To>
concept convertible_to = __is_convertible_to(From, To);
template <class T>
concept unsigned_integral = true;
} // namespace __llvm_libc_test::cpp

//--- include/src/__support/CPP/variant.h
#pragma once
namespace __llvm_libc_test::cpp {
template <class... Ts>
struct variant {};
} // namespace __llvm_libc_test::cpp

//--- include/src/__support/CPP/functional.h
#pragma once
#include "hdr/stdint_proxy.h"
namespace std {
template <class T>
struct hash;
} // namespace std
namespace __llvm_libc_test::cpp {
template <class T>
struct hash;
} // namespace __llvm_libc_test::cpp

//--- include/src/__support/CPP/utility.h
#pragma once
namespace __llvm_libc_test::cpp {
template <class T>
constexpr T &&move(T &t) noexcept {
  return static_cast<T &&>(t);
}
} // namespace __llvm_libc_test::cpp

//--- include/src/string/memory_utils/inline_memcpy.h
#pragma once
#include "hdr/stdint_proxy.h"
namespace __llvm_libc_test {
inline void inline_memcpy(void *, const void *, size_t) {}
} // namespace __llvm_libc_test

//--- include/src/string/memory_utils/inline_memset.h
#pragma once
#include "hdr/stdint_proxy.h"
namespace __llvm_libc_test {
inline void inline_memset(void *, uint8_t, size_t) {}
} // namespace __llvm_libc_test

//--- include/src/string/memory_utils/inline_memcmp.h
#pragma once
#include "hdr/stdint_proxy.h"
namespace __llvm_libc_test {
inline int inline_memcmp(const void *, const void *, size_t) { return 0; }
} // namespace __llvm_libc_test

//--- include/src/string/string_length.h
#pragma once
#include "hdr/stdint_proxy.h"
namespace __llvm_libc_test::internal {
inline size_t string_length(const char *) { return 0; }
} // namespace __llvm_libc_test::internal

//--- include/src/__support/OSUtil/posix_syscalls.h
#pragma once
#include "hdr/stdint_proxy.h"
#include "hdr/types/off_t.h"
#include "hdr/types/ssize_t.h"
namespace __llvm_libc_test::posix_compat {
inline void *mmap(void *, size_t, int, int, int, off_t) { return nullptr; }
inline int munmap(void *, size_t) { return 0; }
inline int mprotect(void *, size_t, int) { return 0; }
inline ssize_t pread(int, void *, size_t, off_t) { return 0; }
inline const char *strerror(int) { return ""; }
inline size_t get_page_size() { return 4096; }
} // namespace __llvm_libc_test::posix_compat

//--- include/src/__support/printf_core/vasprintf_internal.h
#pragma once
using va_list = __builtin_va_list;
namespace __llvm_libc_test::printf_core {
inline int vasprintf_compat(char **, const char *, va_list) { return 0; }
} // namespace __llvm_libc_test::printf_core

//--- main.cpp
#include "src/__support/macros/config.h"
#include <__verbose_abort>
// CHECK-MESSAGES: :[[@LINE-1]]:1: warning: remove unneeded or duplicate standard library include '__verbose_abort' [llvmlibcmigrate-cpp-stdlib]
#include <atomic>
// CHECK-MESSAGES: :[[@LINE-1]]:1: warning: replace non-freestanding include 'atomic' with llvm-libc internal header [llvmlibcmigrate-cpp-stdlib]
// CHECK-FIXES: #include "src/__support/CPP/atomic.h"
#include <bit>
// CHECK-MESSAGES: :[[@LINE-1]]:1: warning: replace non-freestanding include 'bit' with llvm-libc internal header [llvmlibcmigrate-cpp-stdlib]
// CHECK-FIXES: #include "src/__support/CPP/bit.h"
#include <cassert>
// CHECK-MESSAGES: :[[@LINE-1]]:1: warning: replace non-freestanding include 'cassert' with llvm-libc internal header [llvmlibcmigrate-cpp-stdlib]
// CHECK-FIXES: #include "src/__support/libc_assert.h"
#include <cerrno>
// CHECK-MESSAGES: :[[@LINE-1]]:1: warning: replace non-freestanding include 'cerrno' with llvm-libc internal header [llvmlibcmigrate-cpp-stdlib]
// CHECK-FIXES: #include "src/__support/libc_errno.h"
#include <concepts>
// CHECK-MESSAGES: :[[@LINE-1]]:1: warning: replace non-freestanding include 'concepts' with llvm-libc internal header [llvmlibcmigrate-cpp-stdlib]
// CHECK-FIXES: #include "src/__support/CPP/concepts.h"
#include <cstdarg>
// CHECK-MESSAGES: :[[@LINE-1]]:1: warning: replace non-freestanding include 'cstdarg' with llvm-libc internal header [llvmlibcmigrate-cpp-stdlib]
// CHECK-FIXES: #include <stdarg.h>
#include <cstdint>
// CHECK-MESSAGES: :[[@LINE-1]]:1: warning: replace non-freestanding include 'cstdint' with llvm-libc internal header [llvmlibcmigrate-cpp-stdlib]
// CHECK-FIXES: #include "hdr/stdint_proxy.h"
#include <cstdio>
// CHECK-MESSAGES: :[[@LINE-1]]:1: warning: replace non-freestanding include 'cstdio' with llvm-libc internal header [llvmlibcmigrate-cpp-stdlib]
// CHECK-FIXES: #include "src/__support/printf_core/vasprintf_internal.h"
#include <cstdlib>
// CHECK-MESSAGES: :[[@LINE-1]]:1: warning: replace non-freestanding include 'cstdlib' with llvm-libc internal header [llvmlibcmigrate-cpp-stdlib]
// CHECK-FIXES: #include "hdr/func/free.h"
// CHECK-FIXES-NEXT: #include "src/__support/CPP/new.h"
#include <cstring>
// CHECK-MESSAGES: :[[@LINE-1]]:1: warning: replace non-freestanding include 'cstring' with llvm-libc internal header [llvmlibcmigrate-cpp-stdlib]
// CHECK-FIXES: #include "src/string/memory_utils/inline_memcpy.h"
// CHECK-FIXES-NEXT: #include "src/string/memory_utils/inline_memset.h"
// CHECK-FIXES-NEXT: #include "src/string/memory_utils/inline_memcmp.h"
// CHECK-FIXES-NEXT: #include "src/string/string_length.h"
// CHECK-FIXES-NEXT: #include "src/__support/OSUtil/posix_syscalls.h"
#include <dlfcn.h>
// CHECK-MESSAGES: :[[@LINE-1]]:1: warning: replace non-freestanding include 'dlfcn.h' with llvm-libc internal header [llvmlibcmigrate-cpp-stdlib]
// CHECK-FIXES: #include "hdr/dlfcn_macros.h"
// CHECK-FIXES-NEXT: #include "hdr/types/dl_info.h"
#include <functional>
// CHECK-MESSAGES: :[[@LINE-1]]:1: warning: replace non-freestanding include 'functional' with llvm-libc internal header [llvmlibcmigrate-cpp-stdlib]
// CHECK-FIXES: #include "src/__support/CPP/functional.h"
#include <inttypes.h>
// CHECK-MESSAGES: :[[@LINE-1]]:1: warning: replace non-freestanding include 'inttypes.h' with llvm-libc internal header [llvmlibcmigrate-cpp-stdlib]
// CHECK-FIXES: #include "hdr/inttypes_macros.h"
#include <lib/stdcompat/bit.h>
// CHECK-MESSAGES: :[[@LINE-1]]:1: warning: remove unneeded or duplicate standard library include 'lib/stdcompat/bit.h' [llvmlibcmigrate-cpp-stdlib]
#include <lib/stdcompat/inplace_vector.h>
// CHECK-MESSAGES: :[[@LINE-1]]:1: warning: replace non-freestanding include 'lib/stdcompat/inplace_vector.h' with llvm-libc internal header [llvmlibcmigrate-cpp-stdlib]
// CHECK-FIXES: #include "src/__support/CPP/inplace_vector.h"
#include <link.h>
// CHECK-MESSAGES: :[[@LINE-1]]:1: warning: replace non-freestanding include 'link.h' with llvm-libc internal header [llvmlibcmigrate-cpp-stdlib]
// CHECK-FIXES: #include "hdr/link_macros.h"
// CHECK-FIXES-NEXT: #include "hdr/types/struct_dl_phdr_info.h"
// CHECK-FIXES-NEXT: #include "hdr/types/struct_link_map.h"
#include <mutex>
// CHECK-MESSAGES: :[[@LINE-1]]:1: warning: replace non-freestanding include 'mutex' with llvm-libc internal header [llvmlibcmigrate-cpp-stdlib]
// CHECK-FIXES: #include "src/__support/CPP/mutex.h"
// CHECK-FIXES-NEXT: #include "src/__support/threads/mutex.h"
#include <new>
// CHECK-MESSAGES: :[[@LINE-1]]:1: warning: remove unneeded or duplicate standard library include 'new' [llvmlibcmigrate-cpp-stdlib]
#include <optional>
// CHECK-MESSAGES: :[[@LINE-1]]:1: warning: replace non-freestanding include 'optional' with llvm-libc internal header [llvmlibcmigrate-cpp-stdlib]
// CHECK-FIXES: #include "src/__support/CPP/optional.h"
#include <ranges>
// CHECK-MESSAGES: :[[@LINE-1]]:1: warning: replace non-freestanding include 'ranges' with llvm-libc internal header [llvmlibcmigrate-cpp-stdlib]
// CHECK-FIXES: #include "src/__support/CPP/ranges.h"
#include <span>
// CHECK-MESSAGES: :[[@LINE-1]]:1: warning: replace non-freestanding include 'span' with llvm-libc internal header [llvmlibcmigrate-cpp-stdlib]
// CHECK-FIXES: #include "src/__support/CPP/span.h"
#include <string_view>
// CHECK-MESSAGES: :[[@LINE-1]]:1: warning: replace non-freestanding include 'string_view' with llvm-libc internal header [llvmlibcmigrate-cpp-stdlib]
// CHECK-FIXES: #include "src/__support/CPP/string_view.h"
#include <sys/mman.h>
// CHECK-MESSAGES: :[[@LINE-1]]:1: warning: replace non-freestanding include 'sys/mman.h' with llvm-libc internal header [llvmlibcmigrate-cpp-stdlib]
// CHECK-FIXES: #include "hdr/sys_mman_macros.h"
#include <unistd.h>
// CHECK-MESSAGES: :[[@LINE-1]]:1: warning: replace non-freestanding include 'unistd.h' with llvm-libc internal header [llvmlibcmigrate-cpp-stdlib]
// CHECK-FIXES: #include "hdr/unistd_macros.h"
// CHECK-FIXES-NEXT: #include "hdr/types/off_t.h"
// CHECK-FIXES-NEXT: #include "hdr/types/ssize_t.h"
#include <utility>
// CHECK-MESSAGES: :[[@LINE-1]]:1: warning: replace non-freestanding include 'utility' with llvm-libc internal header [llvmlibcmigrate-cpp-stdlib]
// CHECK-FIXES: #include "src/__support/CPP/utility.h"
#include <version>
// CHECK-MESSAGES: :[[@LINE-1]]:1: warning: remove unneeded or duplicate standard library include 'version' [llvmlibcmigrate-cpp-stdlib]

void std::__libcpp_verbose_abort(const char *, ...) noexcept { __builtin_trap(); }
// CHECK-MESSAGES: :[[@LINE-1]]:1: warning: remove libc++-specific 'std::__libcpp_verbose_abort' declaration in freestanding llvm-libc [llvmlibcmigrate-cpp-stdlib]

template <class T>
struct MyKey {};

// Top-level std::hash partial specialization must keep `std::` here so
// `llvmlibcmigrate-namespace` owns wrapping it into `LIBC_NAMESPACE_DECL::cpp`.
template <class T>
struct std::hash<MyKey<T>> {
  std::size_t operator()(const MyKey<T> &) const { return 0; }
  // CHECK-MESSAGES: :[[@LINE-1]]:3: warning: use global C type 'size_t' instead of 'std::size_t' [llvmlibcmigrate-cpp-stdlib]
  // CHECK-FIXES: size_t operator()(const MyKey<T> &) const { return 0; }
};

namespace LIBC_NAMESPACE_DECL {

using namespace std::string_view_literals;
// CHECK-MESSAGES: :[[@LINE-1]]:17: warning: use 'cpp' namespace instead of 'std' [llvmlibcmigrate-cpp-stdlib]
// CHECK-FIXES: using namespace cpp::literals::string_view_literals;

namespace views = std::views;
// CHECK-MESSAGES: :[[@LINE-1]]:19: warning: use 'cpp' namespace instead of 'std' [llvmlibcmigrate-cpp-stdlib]
// CHECK-FIXES: namespace views = cpp::views;

template <std::unsigned_integral U>
// CHECK-MESSAGES: :[[@LINE-1]]:11: warning: use 'cpp' namespace instead of 'std' [llvmlibcmigrate-cpp-stdlib]
// CHECK-FIXES: template <cpp::unsigned_integral U>
constexpr U swap_bytes(U x) {
  return cpp23::byteswap(x);
  // CHECK-MESSAGES: :[[@LINE-1]]:10: warning: use 'cpp' namespace instead of 'cpp23' [llvmlibcmigrate-cpp-stdlib]
  // CHECK-FIXES: return cpp::byteswap(x);
}

void test_stdlib_and_posix(std::span<std::byte> buf, const char *name,
                           std::align_val_t align, int fill_val, va_list ap) {
  // CHECK-MESSAGES: :[[@LINE-2]]:28: warning: use 'cpp' namespace instead of 'std' [llvmlibcmigrate-cpp-stdlib]
  // CHECK-MESSAGES: :[[@LINE-3]]:38: warning: use 'cpp' namespace instead of 'std' [llvmlibcmigrate-cpp-stdlib]
  // CHECK-FIXES: void test_stdlib_and_posix(cpp::span<cpp::byte> buf, const char *name,
  // CHECK-FIXES-NEXT: std::align_val_t align, int fill_val, va_list ap) {
  (void)align;
  std::size_t len = std::strlen(name);
  // CHECK-MESSAGES: :[[@LINE-1]]:3: warning: use global C type 'size_t' instead of 'std::size_t' [llvmlibcmigrate-cpp-stdlib]
  // CHECK-MESSAGES: :[[@LINE-2]]:21: warning: use 'internal::string_length' instead of 'strlen' [llvmlibcmigrate-cpp-stdlib]
  // CHECK-FIXES: size_t len = internal::string_length(name);

  assert(len > 0);
  // CHECK-MESSAGES: :[[@LINE-1]]:3: warning: use 'LIBC_ASSERT' instead of 'assert' [llvmlibcmigrate-cpp-stdlib]
  // CHECK-FIXES: LIBC_ASSERT(len > 0);

  std::memcpy(buf.data(), name, len);
  // CHECK-MESSAGES: :[[@LINE-1]]:3: warning: use 'inline_memcpy' instead of 'memcpy' [llvmlibcmigrate-cpp-stdlib]
  // CHECK-FIXES: inline_memcpy(buf.data(), name, len);

  memset(buf.data(), fill_val, len);
  // CHECK-MESSAGES: :[[@LINE-1]]:3: warning: use 'inline_memset' instead of 'memset' [llvmlibcmigrate-cpp-stdlib]
  // CHECK-FIXES: inline_memset(buf.data(), static_cast<uint8_t>(fill_val), len);

  (void)memcmp(buf.data(), name, len);
  // CHECK-MESSAGES: :[[@LINE-1]]:9: warning: use 'inline_memcmp' instead of 'memcmp' [llvmlibcmigrate-cpp-stdlib]
  // CHECK-FIXES: (void)inline_memcmp(buf.data(), name, len);

  const char *err_str = strerror(errno);
  // CHECK-MESSAGES: :[[@LINE-1]]:25: warning: use 'posix_compat::strerror' instead of 'strerror' [llvmlibcmigrate-cpp-stdlib]
  // CHECK-MESSAGES: :[[@LINE-2]]:34: warning: use 'libc_errno' instead of 'errno' [llvmlibcmigrate-cpp-stdlib]
  // CHECK-FIXES: const char *err_str = posix_compat::strerror(libc_errno);
  (void)err_str;

  char *formatted = nullptr;
  if (vasprintf(&formatted, "%s", ap) < 0)
    // CHECK-MESSAGES: :[[@LINE-1]]:7: warning: use 'printf_core::vasprintf_compat' instead of 'vasprintf' [llvmlibcmigrate-cpp-stdlib]
    // CHECK-FIXES: if (printf_core::vasprintf_compat(&formatted, "%s", ap) < 0)
    abort();
  // CHECK-MESSAGES: :[[@LINE-1]]:5: warning: use '__builtin_trap' instead of 'abort' [llvmlibcmigrate-cpp-stdlib]
  // CHECK-FIXES: __builtin_trap();
  free(formatted);
  // CHECK-MESSAGES: :[[@LINE-1]]:3: warning: use '::free' instead of 'free' [llvmlibcmigrate-cpp-stdlib]
  // CHECK-FIXES: ::free(formatted);

  size_t ps1 = sysconf(_SC_PAGESIZE);
  // CHECK-MESSAGES: :[[@LINE-1]]:16: warning: use 'posix_compat::get_page_size()' instead of 'sysconf' [llvmlibcmigrate-cpp-stdlib]
  // CHECK-FIXES: size_t ps1 = posix_compat::get_page_size();
  size_t ps2 = sysconf(_SC_PAGE_SIZE);
  // CHECK-MESSAGES: :[[@LINE-1]]:16: warning: use 'posix_compat::get_page_size()' instead of 'sysconf' [llvmlibcmigrate-cpp-stdlib]
  // CHECK-FIXES: size_t ps2 = posix_compat::get_page_size();

  void *p = mmap(nullptr, ps1 + ps2, PROT_READ, MAP_PRIVATE, -1, 0);
  // CHECK-MESSAGES: :[[@LINE-1]]:13: warning: use 'posix_compat::mmap' instead of global POSIX 'mmap' [llvmlibcmigrate-cpp-stdlib]
  // CHECK-FIXES: void *p = posix_compat::mmap(nullptr, ps1 + ps2, PROT_READ, MAP_PRIVATE, -1, 0);
  (void)mprotect(p, ps1, PROT_READ);
  // CHECK-MESSAGES: :[[@LINE-1]]:9: warning: use 'posix_compat::mprotect' instead of global POSIX 'mprotect' [llvmlibcmigrate-cpp-stdlib]
  // CHECK-FIXES: (void)posix_compat::mprotect(p, ps1, PROT_READ);
  (void)pread(0, p, ps1, 0);
  // CHECK-MESSAGES: :[[@LINE-1]]:9: warning: use 'posix_compat::pread' instead of global POSIX 'pread' [llvmlibcmigrate-cpp-stdlib]
  // CHECK-FIXES: (void)posix_compat::pread(0, p, ps1, 0);
  (void)munmap(p, ps1);
  // CHECK-MESSAGES: :[[@LINE-1]]:9: warning: use 'posix_compat::munmap' instead of global POSIX 'munmap' [llvmlibcmigrate-cpp-stdlib]
  // CHECK-FIXES: (void)posix_compat::munmap(p, ps1);

  std::atomic<int> counter{1};
  // CHECK-MESSAGES: :[[@LINE-1]]:3: warning: use 'cpp::Atomic' instead of 'std::atomic' [llvmlibcmigrate-cpp-stdlib]
  // CHECK-FIXES: cpp::Atomic<int> counter{1};
  std::atomic_signal_fence(std::memory_order_seq_cst);
  // CHECK-MESSAGES: :[[@LINE-1]]:3: warning: use 'cpp' namespace instead of 'std' [llvmlibcmigrate-cpp-stdlib]
  // CHECK-MESSAGES: :[[@LINE-2]]:28: warning: use 'cpp::MemoryOrder::SEQ_CST' instead of 'std::memory_order_seq_cst' [llvmlibcmigrate-cpp-stdlib]
  // CHECK-FIXES: cpp::atomic_signal_fence(cpp::MemoryOrder::SEQ_CST);

  std::mutex lock;
  // CHECK-MESSAGES: :[[@LINE-1]]:3: warning: use 'Mutex' instead of 'std::mutex' [llvmlibcmigrate-cpp-stdlib]
  // CHECK-FIXES: Mutex lock;
  (void)lock;

  cpp26::inplace_vector<int, 4> inline_vec;
  // CHECK-MESSAGES: :[[@LINE-1]]:3: warning: use 'cpp' namespace instead of 'cpp26' [llvmlibcmigrate-cpp-stdlib]
  // CHECK-FIXES: cpp::inplace_vector<int, 4> inline_vec;
  (void)inline_vec;

  std::optional<std::string_view> opt = "abc"sv;
  // CHECK-MESSAGES: :[[@LINE-1]]:3: warning: use 'cpp' namespace instead of 'std' [llvmlibcmigrate-cpp-stdlib]
  // CHECK-MESSAGES: :[[@LINE-2]]:17: warning: use 'cpp' namespace instead of 'std' [llvmlibcmigrate-cpp-stdlib]
  // CHECK-FIXES: cpp::optional<cpp::string_view> opt = "abc"sv;
  (void)std::ranges::equal(opt, opt);
  // CHECK-MESSAGES: :[[@LINE-1]]:9: warning: use 'cpp' namespace instead of 'std' [llvmlibcmigrate-cpp-stdlib]
  // CHECK-FIXES: (void)cpp::ranges::equal(opt, opt);
  (void)counter;
}

} // namespace LIBC_NAMESPACE_DECL

//--- asm_delete.hpp
#ifndef TEST_ASM_DELETE_HPP
#define TEST_ASM_DELETE_HPP

#ifdef __ASSEMBLER__
.macro test_nop
  nop
.endm
#else
#include "src/__support/macros/config.h"
// CHECK-MESSAGES: :[[@LINE-1]]:1: warning: include llvm-libc internal support header 'src/__support/CPP/new.h' [llvmlibcmigrate-cpp-stdlib]
// CHECK-FIXES: #else
// CHECK-FIXES-NEXT: #include "src/__support/CPP/new.h"
// CHECK-FIXES-NEXT: #include "src/__support/macros/config.h"
namespace LIBC_NAMESPACE_DECL {
inline void destroy_buf(char *p) { delete[] p; }
} // namespace LIBC_NAMESPACE_DECL
#endif

#endif

//--- edge_cases.cpp
#include "src/__support/macros/config.h"
#include <bit>
// CHECK-MESSAGES: :[[@LINE-1]]:1: warning: replace non-freestanding include 'bit' with llvm-libc internal header [llvmlibcmigrate-cpp-stdlib]
// CHECK-FIXES: #include "src/__support/CPP/bit.h"
#include <cassert>
// CHECK-MESSAGES: :[[@LINE-1]]:1: warning: replace non-freestanding include 'cassert' with llvm-libc internal header [llvmlibcmigrate-cpp-stdlib]
// CHECK-FIXES: #include "src/__support/libc_assert.h"
#include <concepts>
// CHECK-MESSAGES: :[[@LINE-1]]:1: warning: replace non-freestanding include 'concepts' with llvm-libc internal header [llvmlibcmigrate-cpp-stdlib]
// CHECK-FIXES: #include "src/__support/CPP/concepts.h"
#include <cstdio>
// CHECK-MESSAGES: :[[@LINE-1]]:1: warning: replace non-freestanding include 'cstdio' with llvm-libc internal header [llvmlibcmigrate-cpp-stdlib]
// CHECK-FIXES: #include "hdr/types/FILE.h"
// CHECK-FIXES-NEXT: #include "hdr/func/putc.h"
#include <string_view>
// CHECK-MESSAGES: :[[@LINE-1]]:1: warning: replace non-freestanding include 'string_view' with llvm-libc internal header [llvmlibcmigrate-cpp-stdlib]
// CHECK-FIXES: #include "src/__support/CPP/string_view.h"
#include <unistd.h>
// CHECK-MESSAGES: :[[@LINE-1]]:1: warning: replace non-freestanding include 'unistd.h' with llvm-libc internal header [llvmlibcmigrate-cpp-stdlib]
// CHECK-FIXES: #include "hdr/unistd_macros.h"
// CHECK-FIXES-NEXT: #include "hdr/types/off_t.h"
// CHECK-FIXES-NEXT: #include "hdr/types/ssize_t.h"
// CHECK-FIXES-NEXT: #include "src/__support/OSUtil/posix_syscalls.h"
#include <utility>
// CHECK-MESSAGES: :[[@LINE-1]]:1: warning: replace non-freestanding include 'utility' with llvm-libc internal header [llvmlibcmigrate-cpp-stdlib]
// CHECK-FIXES: #include "src/__support/CPP/utility.h"
// CHECK-FIXES-NEXT: #include "src/__support/macros/attributes.h"
// CHECK-FIXES-NEXT: #include "src/__support/CPP/variant.h"
// CHECK-FIXES-NEXT: #include <stdarg.h>

namespace LIBC_NAMESPACE_DECL {

constinit thread_local int tls_slot = 0;
// CHECK-MESSAGES: :[[@LINE-1]]:1: warning: use 'LIBC_CONSTINIT' instead of 'constinit' [llvmlibcmigrate-cpp-stdlib]
// CHECK-MESSAGES: :[[@LINE-2]]:11: warning: use 'LIBC_THREAD_LOCAL' instead of 'thread_local' [llvmlibcmigrate-cpp-stdlib]
// CHECK-FIXES: LIBC_CONSTINIT LIBC_THREAD_LOCAL int tls_slot = 0;

struct SymbolName : std::string_view {
  // CHECK-MESSAGES: :[[@LINE-1]]:21: warning: use 'cpp' namespace instead of 'std' [llvmlibcmigrate-cpp-stdlib]
  // CHECK-FIXES: struct SymbolName : cpp::string_view {
  using std::string_view::string_view;
  // CHECK-MESSAGES: :[[@LINE-1]]:9: warning: use 'cpp' namespace instead of 'std' [llvmlibcmigrate-cpp-stdlib]
  // CHECK-FIXES: using cpp::string_view::string_view;
};

template <class T>
struct AbiPtr {
  T *ptr = nullptr;
  constexpr AbiPtr() = default;
  template <class U>
  constexpr explicit(!std::convertible_to<U *, T *>) AbiPtr(AbiPtr<U> other)
      // CHECK-MESSAGES: :[[@LINE-1]]:23: warning: use 'cpp' namespace instead of 'std' [llvmlibcmigrate-cpp-stdlib]
      // CHECK-FIXES: constexpr explicit(!cpp::convertible_to<U *, T *>) AbiPtr(AbiPtr<U> other)
      : ptr(other.ptr) {}
};

void test_edge_cases(FILE *f, unsigned page_size,
                     std::variant<int, char> v, va_list ap) {
  // CHECK-MESSAGES: :[[@LINE-1]]:22: warning: use 'cpp' namespace instead of 'std' [llvmlibcmigrate-cpp-stdlib]
  // CHECK-FIXES: void test_edge_cases(FILE *f, unsigned page_size,
  // CHECK-FIXES-NEXT: cpp::variant<int, char> v, va_list ap) {
  (void)v;
  (void)ap;
  putc('x', f);
  // CHECK-MESSAGES: :[[@LINE-1]]:3: warning: use '::putc' instead of 'putc' [llvmlibcmigrate-cpp-stdlib]
  // CHECK-FIXES: ::putc('x', f);
  long non_pagesize = sysconf(page_size ? _SC_PAGESIZE : 0);
  (void)non_pagesize;
  assert(std::has_single_bit(page_size));
  // CHECK-MESSAGES: :[[@LINE-1]]:3: warning: use 'LIBC_ASSERT' instead of 'assert' [llvmlibcmigrate-cpp-stdlib]
  // CHECK-MESSAGES: :[[@LINE-2]]:10: warning: use 'cpp' namespace instead of 'std' [llvmlibcmigrate-cpp-stdlib]
  // CHECK-FIXES: LIBC_ASSERT(cpp::has_single_bit(page_size));
}

} // namespace LIBC_NAMESPACE_DECL

//--- ndebug_assert.cpp
#include "src/__support/macros/config.h"
#include <cassert>
// CHECK-MESSAGES: :[[@LINE-1]]:1: warning: replace non-freestanding include 'cassert' with llvm-libc internal header [llvmlibcmigrate-cpp-stdlib]
// CHECK-FIXES: #include "src/__support/libc_assert.h"
// CHECK-FIXES-NEXT: #include "src/__support/CPP/bit.h"
// CHECK-FIXES-NEXT: #include "src/__support/CPP/concepts.h"

namespace LIBC_NAMESPACE_DECL {

template <class T>
void verify_pow2(unsigned n) {
  assert(std::has_single_bit(n));
  // CHECK-MESSAGES: :[[@LINE-1]]:3: warning: use 'LIBC_ASSERT' instead of 'assert' [llvmlibcmigrate-cpp-stdlib]
  // CHECK-MESSAGES: :[[@LINE-2]]:10: warning: use 'cpp' namespace instead of 'std' [llvmlibcmigrate-cpp-stdlib]
  // CHECK-FIXES: LIBC_ASSERT(cpp::has_single_bit(n));
  assert((std::same_as<T, int>));
  // CHECK-MESSAGES: :[[@LINE-1]]:3: warning: use 'LIBC_ASSERT' instead of 'assert' [llvmlibcmigrate-cpp-stdlib]
  // CHECK-MESSAGES: :[[@LINE-2]]:11: warning: use 'cpp' namespace instead of 'std' [llvmlibcmigrate-cpp-stdlib]
  // CHECK-FIXES: LIBC_ASSERT((cpp::same_as<T, int>));
}

} // namespace LIBC_NAMESPACE_DECL

//--- options_test.cpp
#include "src/__support/macros/config.h"
#include "custom_legacy.h"
// CHECK-MESSAGES: :[[@LINE-1]]:1: warning: replace non-freestanding include 'custom_legacy.h' with llvm-libc internal header [llvmlibcmigrate-cpp-stdlib]
// CHECK-FIXES: #include "src/__support/custom_new.h"
#include "obsolete_shim.h"
// CHECK-MESSAGES: :[[@LINE-1]]:1: warning: remove unneeded or duplicate standard library include 'obsolete_shim.h' [llvmlibcmigrate-cpp-stdlib]
#include <unistd.h>
#include <utility>
// CHECK-MESSAGES: :[[@LINE-1]]:1: warning: replace non-freestanding include 'utility' with llvm-libc internal header [llvmlibcmigrate-cpp-stdlib]
// CHECK-FIXES: #include <unistd.h>
// CHECK-FIXES-NEXT: #include "src/__support/CPP/utility.h"

namespace LIBC_NAMESPACE_DECL {

long query_posix_kept(int x) {
  int moved = std::move(x);
  // CHECK-MESSAGES: :[[@LINE-1]]:15: warning: use 'cpp' namespace instead of 'std' [llvmlibcmigrate-cpp-stdlib]
  // CHECK-FIXES: int moved = cpp::move(x);
  return sysconf(_SC_PAGESIZE) + moved + CUSTOM_MIGRATED_VAL;
}

} // namespace LIBC_NAMESPACE_DECL
