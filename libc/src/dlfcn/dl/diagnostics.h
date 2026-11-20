//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_LIBC_SRC_DLFCN_DL_DIAGNOSTICS_H
#define LLVM_LIBC_SRC_DLFCN_DL_DIAGNOSTICS_H

#include "src/__support/CPP/string_view.h"
#include "src/__support/CPP/utility.h"
#include "src/__support/macros/attributes.h"
#include "src/__support/macros/config.h"
#include "src/__support/CPP/expected.h"
#include "src/__support/ld/diagnostics.h"

#include "src/dlfcn/dl/error.h"

namespace LIBC_NAMESPACE_DECL {
namespace dl {

// dlerror() returns a single string that's not expected to contain newlines
// for multiple errors.  There's no facility for fetching or logging warnings
// at all, nor for enabling costly extra checking at runtime.  dl::Diagnostics
// will never keep going after an error.
struct DiagnosticsFlags {
  elfldltl::FixedBool<false, 0> multiple_errors;
  elfldltl::FixedBool<false, 1> warnings_are_errors;
  elfldltl::FixedBool<false, 2> extra_checking;
};

// The Report function uses dl::Error::Printf format and store the string.  It
// has rules similar to dl::Error about being used once constructed and checked
// after use.  In turn, the Diagnostics object (below) has such rules too.
class DiagnosticsReport : public ld::ModuleDiagnosticsPrintfReportBase<DiagnosticsReport> {
 public:
  LIBC_INLINE DiagnosticsReport() = default;
  LIBC_INLINE DiagnosticsReport(DiagnosticsReport&&) = default;
  LIBC_INLINE DiagnosticsReport& operator=(DiagnosticsReport&&) = default;

  void printf(const char* format, ...);

  // This is used via Diagnostics::take_error(), below.  The return value is
  // convertible to any fit::result<dl::Error, ...> type.  It's an assertion
  // failure unless exactly one Diagnostics API call has been made.  This
  // object should be considered moved-from after this, but it's not an rvalue
  // overload to follow the fit::result model and not require typing std::move
  // at every invocation.
  LIBC_INLINE auto take_error() { return cpp::unexpected<Error>{cpp::move(error).take()}; }

  // This is used in lieu of plain fit::ok(...) to indicate the state has been
  // checked and make it safe to destroy this object.  It's an assertion
  // failure if any Diagnostics API calls have been made.  This object should
  // be considered moved-from after this, as with take_error().
  template <typename... T>
  LIBC_INLINE auto ok(T&&... value) {
    error.disarm_and_assert_unused();
    return cpp::ok(cpp::forward<T>(value)...);
  }

 private:
  friend class Diagnostics;

  // Report an out of memory error in the event of an allocation failure.  As
  // in `ok(...)`, this asserts no prior Diagnostics API calls have been made.
  // However, the object is not moved-from because is returning to a caller of
  // the elfldltl::Diagnostics protocol.  The false return value should
  // propagate up error paths to the owner of a dl::Diagnostics object.
  LIBC_INLINE bool out_of_memory() {
    error.disarm_and_assert_unused();
    error = Error::out_of_memory();
    return false;
  }

  Error error;
};

// dl::Diagnostics can be used with ld::ScopedModuleDiagnostics.  It can only
// be default-constructed, and then it must be used.  It's an ephemeral object
// that should just be constructed when needed, at the top of a context where
// no module prefix is used.  Then it should be used by reference for
// operations on the root (relevant) module with ld::ScopedModuleDiagnostics
// used to set the module prefix when operating on a dependency module.  Before
// it goes out of scope, either take_error() or ok(...) must be called.
class Diagnostics : public elfldltl::Diagnostics<DiagnosticsReport, DiagnosticsFlags> {
 public:
  using Base = elfldltl::Diagnostics<DiagnosticsReport, DiagnosticsFlags>;

  LIBC_INLINE Diagnostics() : Base{DiagnosticsReport{}} {}

  Diagnostics(Diagnostics&&) = delete;

  // If something using the Diagnostics template API has returned false to
  // propagate a Diagnostics return, then this can be called to close out the
  // Diagnostics object as in DiagnosticsReport (above).
  LIBC_INLINE auto take_error() { return report().take_error(); }

  // This is used in lieu of plain fit::ok(...) to indicate the state has been
  // checked and make it safe to destroy this object, as in DiagnosticsReport.
  template <typename... T>
  LIBC_INLINE auto ok(T&&... value) {
    return report().ok(cpp::forward<T>(value)...);
  }

  // This overrides elfldltl::Diagnostics<...>::FormatWarning.  Warnings don't
  // cause an error.  They don't get stored for dlerror() to return.  There's
  // no other means of logging them.  So just ignore them.
  template <typename... Args>
  LIBC_INLINE cpp::true_type format_warning(Args&&... args) {
    return {};
  }

  LIBC_INLINE bool out_of_memory(cpp::string_view error, size_t bytes) { return report().out_of_memory(); }
};

}  // namespace dl
} // namespace LIBC_NAMESPACE_DECL

#endif // LLVM_LIBC_SRC_DLFCN_DL_DIAGNOSTICS_H
