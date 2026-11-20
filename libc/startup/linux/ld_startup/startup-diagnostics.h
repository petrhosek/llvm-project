//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_LIBC_STARTUP_LINUX_LD_STARTUP_STARTUP_DIAGNOSTICS_H
#define LLVM_LIBC_STARTUP_LINUX_LD_STARTUP_STARTUP_DIAGNOSTICS_H

#include "src/__support/macros/attributes.h"
#include "src/__support/macros/config.h"
#include "src/__support/ld/diagnostics.h"

#include "src/__support/libc_assert.h"
#include <stdarg.h>
#include "src/__support/CPP/string_view.h"
#include "src/__support/CPP/tuple.h"
#include "src/__support/CPP/type_traits.h"
#include "src/__support/CPP/utility.h"

namespace LIBC_NAMESPACE_DECL {
namespace [[gnu::visibility("hidden")]] ld {

// This is declared in the OS-specific header (posix.h or zircon.h).
struct StartupData;

// This is the version of the elfldltl::DiagnosticsFlags API always used in the
// startup dynamic linker: allow warnings; keep going after errors.  Before
// beginning relocation and before handing off control, the diagnostics
// object's error count will be checked to bail out safely after doing as much
// work as possible to report all the detailed errors that can be found.
struct StartupDiagnosticsFlags {
  [[no_unique_address]] elfldltl::FixedBool<true, 0> multiple_errors;
  [[no_unique_address]] elfldltl::FixedBool<false, 1> warnings_are_errors;
  [[no_unique_address]] elfldltl::FixedBool<false, 2> extra_checking;
};

// This provides the Report callable object for Diagnostics.  It uses the
// printf engine to ultimately call StartupMessage with the captured
// StartupData reference.
class DiagnosticsReport : public ModuleDiagnosticsPrintfReportBase<DiagnosticsReport> {
 public:
  LIBC_INLINE constexpr explicit DiagnosticsReport(StartupData& startup) : _startup(startup) {}

  // ModuleDiagnosticsPrintfReportBase calls this like it's printf.
  void printf(const char* format, ...) const;

  // That's just the varargs wrapper for this.
  void printf(const char* format, va_list args) const;

  // StartupModule is a typedef in the OS-specific header, so each one defines
  // the one explicit specialization that will be used.  This can't just use a
  // simple non-template forward declaration (as with StartupData) because
  // StartupModule is a typedef and not a class or struct.
  template <class StartupModule>
  void report_module_loaded(const StartupModule& module) const;

 private:
  StartupData& _startup;
};

// This is the main Diagnostics object for the startup dynamic linker.  It
// holds only the current-module state, so it can be constructed ephemerally.
struct Diagnostics : public elfldltl::Diagnostics<DiagnosticsReport, StartupDiagnosticsFlags> {
 public:
  using Base = elfldltl::Diagnostics<DiagnosticsReport, StartupDiagnosticsFlags>;

#if __has_feature(undefined_behavior_sanitizer) || LD_UBSAN
  static DiagnosticsReport* gReport_;
#else
  static LIBC_INLINE_VAR constexpr auto G_REPORT = cpp::ignore;
#endif

  Diagnostics(const Diagnostics&) = delete;
  Diagnostics(Diagnostics&&) = delete;

  LIBC_INLINE constexpr explicit Diagnostics(StartupData& startup) : Base{DiagnosticsReport{startup}} {
    G_REPORT = &report();
  }
};

// This is called before proceeding from loading to relocation / linking, and
// then again when proceeding from final cleanup to transferring control.
void check_errors(Diagnostics& diag);

}  // namespace ld
} // namespace LIBC_NAMESPACE_DECL

#endif // LLVM_LIBC_STARTUP_LINUX_LD_STARTUP_STARTUP_DIAGNOSTICS_H
