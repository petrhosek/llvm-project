//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_LIBC_SRC_DLFCN_DL_ERROR_H
#define LLVM_LIBC_SRC_DLFCN_DL_ERROR_H

#include "src/__support/macros/attributes.h"
#include "src/__support/macros/config.h"
#include "src/__support/CPP/expected.h"

#include "src/__support/libc_assert.h"
#include "hdr/func/free.h"
#include "src/__support/CPP/new.h"
#include "src/__support/CPP/string_view.h"
#include "src/__support/CPP/utility.h"
#include <stdarg.h>

namespace LIBC_NAMESPACE_DECL {
namespace dl {

class DiagnosticsReport;  // diagnostics.h

// The dl::Error object is created to hold an error string.  It's not created
// at all if there's no error.
//
// It's movable, but not copyable.  For convenience it can be constructed with
// printf-like arguments directly.  Most often it's only move-constructed or
// default-constructed.  It's move-assignable only when in its initial state or
// its moved-from state.
//
// Once created, then the object must be "set" and then must be "taken" before
// it's destroyed to avoid assertion failures.
//
// It's set by a call to the Printf method, or by constructing with printf-like
// arguments instead of default-constructing.  It's an assertion failure to
// call Printf on an object not in its default-constructed state.  In that
// state, it's an assertion failure to destroy the object without calling
// Printf on it.  It's an assertion failure to do a Printf call or construction
// that produces no output (like Printf("%s", "")).  Printf cannot fail, but
// also will not crash if memory allocation fails; instead it will act as if
// Printf("out of memory") had been called.
//
// The object is "taken" by calling take_str() or take_c_str().  Both return a
// pointer that is valid only for the lifetime of this dl::Error object.  After
// this, the object can only be destroyed or moved-from.  It must be kept alive
// as long as the string pointer is being used.
class Error {
 public:
  LIBC_INLINE Error() = default;

  Error(const Error&) = delete;

  LIBC_INLINE Error(Error&& other) noexcept { *this = cpp::move(other); }

  // This is like default-constructing and calling Printf.
  [[gnu::format(printf, 2, 3)]] explicit Error(const char* format, ...);
  LIBC_INLINE explicit Error(const char* format, va_list args) { printf(format, args); }

  Error& operator=(const Error&) = delete;

  LIBC_INLINE Error& operator=(Error&& other) {
    if (_size != kUnused) {
      LIBC_ASSERT(_size >= kSpecialSize);
      LIBC_ASSERT(_size == kMovedFrom || _size == kTaken);
    }
    LIBC_ASSERT(!_buffer);
    _buffer = cpp::exchange(other._buffer, _buffer);
    _size = cpp::exchange(other._size, kMovedFrom);
    return *this;
  }

  // This must be called exactly once after default construction and before
  // anything else (except moving from or into the object).
  [[gnu::format(printf, 2, 3)]] void printf(const char* format, ...);
  void printf(const char* format, va_list args);

  // Construct an Error object specifically for an out-of-memory scenario. This
  // sets buffer & size values accordingly so that take_* methods will
  // recognize the allocation failure and return an appropriate error string.
  LIBC_INLINE static Error out_of_memory() { return Error{nullptr, kAllocationFailure}; }

  // This must be called exactly once after Printf has been called (or after
  // any non-default construction).  The returned string is valid only for the
  // lifetime of this Error object.  After this, the object can only be
  // destroyed, move-assigned (which also invalidates the string returned
  // here), or moved-from (which does not).
  LIBC_INLINE cpp::string_view take_str() {
    LIBC_ASSERT(_size != kUnused);
    LIBC_ASSERT(_size != kTaken);
    LIBC_ASSERT(_size != kMovedFrom);
    cpp::string_view str = "out of memory";
    if (_buffer) [[likely]] {
      LIBC_ASSERT(_size < kSpecialSize);
      str = {_buffer, _size};
    } else {
      LIBC_ASSERT(_size == kAllocationFailure);
    }
    _size = kTaken;
    return str;
  }

  // This is the same as take_str(), but with a NUL-terminated C string.  One
  // X-or the other of take_str() and take_c_str() must be called exactly once.
  LIBC_INLINE const char* take_c_str() { return take_str().data(); }

  // This just returns this object as an rvalue like std::move, but it's an
  // assertion failure if this object is in default-constructed, moved-from, or
  // taken state.  It must be set but not yet taken.
  [[nodiscard]] LIBC_INLINE Error&& take() && {
    LIBC_ASSERT(_size != kUnused);
    LIBC_ASSERT(_size != kTaken);
    LIBC_ASSERT(_size != kMovedFrom);
    if (_buffer) {
      LIBC_ASSERT(_size != kAllocationFailure);
      LIBC_ASSERT(_size < kSpecialSize);
    } else {
      LIBC_ASSERT(_size >= kSpecialSize);
    }
    return cpp::move(*this);
  }

  LIBC_INLINE ~Error() {
    // Must be taken or moved-from.  If moved-from, buffer_ must be nullptr.
    if (_size != kTaken) {
      // Redundant assertions make each failure give more specific information.
      if (_size < kSpecialSize) {
        LIBC_ASSERT(_size != kUnused);
        LIBC_ASSERT(_buffer);
      } else {
        LIBC_ASSERT(!_buffer);
        LIBC_ASSERT(_size != kAllocationFailure);
        LIBC_ASSERT(_size == kMovedFrom);
      }
    }
    // Note that if assertions are disabled this always avoids leaks anyway
    // even if other invariants have been violated (unless buffer_ has been
    // freed without being cleared).
    if (_buffer) {
      ::free(_buffer);
    }
  }

 private:
  friend DiagnosticsReport;

  // This constructor is only used by methods that need to explicitly create
  // an error object in a certain state (e.g. returning an out of memory error).
  LIBC_INLINE explicit Error(char* buffer, size_t size) : _buffer(buffer), _size(size) {}

  // One of these values must be in size_ when buffer_ is nullptr.  When
  // buffer_ is set, size_ may be kTaken instead of the string's length.
  enum SpecialSize : size_t {
    kUnused = 0,

    // All size_ values >= kSpecialSize are also reserved.
    kSpecialSize = static_cast<size_t>(-3),
    kMovedFrom = kSpecialSize,
    kTaken,
    kAllocationFailure,
  };

  LIBC_INLINE void disarm_and_assert_unused() {
    LIBC_ASSERT(_size == kUnused);
    LIBC_ASSERT(!_buffer);
    _size = kMovedFrom;
  }

  char* _buffer = nullptr;
  size_t _size = kUnused;
};

// This makes ostream << things like gtest macros take dl::Error destructively.
template <typename Ostream, typename T,
          typename = cpp::enable_if_t<cpp::is_same_v<Error, cpp::decay_t<T>>>>
LIBC_INLINE constexpr decltype(auto) operator<<(Ostream&& os, T&& error) {
  return cpp::forward<Ostream>(os) << error.take_str();
}

}  // namespace dl
} // namespace LIBC_NAMESPACE_DECL

#endif // LLVM_LIBC_SRC_DLFCN_DL_ERROR_H
