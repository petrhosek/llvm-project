//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_LIBC_SRC___SUPPORT_LD_DIAGNOSTICS_H
#define LLVM_LIBC_SRC___SUPPORT_LD_DIAGNOSTICS_H

#include "src/__support/macros/attributes.h"
#include "src/__support/macros/config.h"
#include "src/__support/elfldltl/diagnostics.h"
#include "src/__support/symbolizer_markup/writer.h"

#include "src/__support/CPP/string_view.h"
#include "src/__support/CPP/utility.h"
#include "src/__support/libc_assert.h"

namespace LIBC_NAMESPACE_DECL {
namespace ld {

// This produces symbolizer context markup describing one module.  The
// BufferSize template parameter is required and gives the size of a local
// stack buffer that will be used to minimize repeated calls to the Log
// function.  The Log object must be callable as `void(std::string_view)`.
// It will get one call per line (if `.back() == '\n'`) or for partial
// lines if the buffer fills.  The Module object can be an ld::LoadModule
// subclass or something that has similar `.name()`, `.module()`, and
// `.load_info()` methods with a `.module().build_id` and where the
// `.module().vaddr_start` is a final value including the load bias.
template <size_t BufferSize, typename Log, class Module>
LIBC_INLINE constexpr void module_symbolizer_context(Log&& log, const Module& module) {
  char buffer[BufferSize];
  size_t pos = 0;
  auto line_buffered_log = [&buffer, &pos, &log](cpp::string_view str) {
    while (!str.empty()) {
      size_t n = str.copy(&buffer[pos], sizeof(buffer) - pos);
      str.remove_prefix(n);
      pos += n;
      if (pos == sizeof(buffer) || buffer[pos - 1] == '\n') {
        log(cpp::string_view{buffer, pos});
        pos = 0;
      }
    }
  };

  cpp::string_view name = module.name().str();
  if (name.empty()) {
    name = "<application>";
  }

  symbolizer_markup::Writer writer(line_buffered_log);
  module.load_info().symbolizer_context(writer, module.module().symbolizer_modid, name,
                                       module.module().build_id, module.module().vaddr_start);

  // Since writer.Newline() is always called last, the last call to
  // line_buffered_log will always have been with a trailing newline so the
  // buffer will have been flushed.
  LIBC_ASSERT(pos == 0);
}

// This is a CRTP base class to define a Report type to use with the
// elfldltl::Diagnostics template (see <lib/elfldltl/diagnostics.h>).  It
// holds a current module name that can be changed; when set, it's used as a
// prefix on messages.  The derived class must define one method:
// ```
// class MyReport : public ld::ModuleDiagnosticsReportBase<MyReport> {
// public:
//   template <typename... Args>
//   bool Report(Args&&... args);
// };
// ```
// This is called just like the elfldltl::Diagnostics<...>::report() callable
// object gets called.  When the current module name is set, the Report method
// calls get leading std::string_view arguments of `module(), ": "`.
template <class Derived>
class ModuleDiagnosticsReportBase {
 public:
  LIBC_INLINE constexpr cpp::string_view module() const { return _module; }

  LIBC_INLINE constexpr void set_module(cpp::string_view module) { _module = module; }

  LIBC_INLINE constexpr void clear_module() { _module = {}; }

  template <typename... Args>
  LIBC_INLINE constexpr bool operator()(Args&&... args) {
    auto report = [&](auto... prefix) -> bool {
      Derived& self = *static_cast<Derived*>(this);
      return self.report(prefix..., cpp::forward<Args>(args)...);
    };
    return _module.empty() ? report() : report(_module, COLON);
  }

 private:
  static LIBC_INLINE_VAR constexpr cpp::string_view COLON = ": ";

  cpp::string_view _module;
};

// This is a specialized version of ModuleDiagnosticsReportBase for using
// elfldltl::PrintfDiagnosticsReport.  Instead of defining a Report method, the
// derived class must define the method `void Printf(const char*, ...);` taking
// arguments like printf:
// ```
// struct MyReport : ModuleDiagnosticsPrintfReportBase<MyReport> {
//   void Printf(const char* format, ...);
// };
// ```
template <class Derived>
struct ModuleDiagnosticsPrintfReportBase : ModuleDiagnosticsReportBase<Derived> {
  template <typename... Args>
  LIBC_INLINE constexpr bool report(Args&&... args) {
    Derived& self = *static_cast<Derived*>(this);
    auto printf = [&self](auto... args) { self.printf(args...); };
    auto report_fn = elfldltl::printf_diagnostics_report(printf);
    return report_fn(cpp::forward<Args>(args)...);
  }
};

// This is an RAII type for use with some Diagnostics type whose Report type is
// an ld::ModuleDiagnosticsReportBase subclass.  It exists to temporarily set
// the module name in the Diagnostics::report() object.  The report().module()
// must be empty when this is constructed; it's cleared when this is destroyed.
// So it's used as in:
// ```
// bool LinkingStuffForModule(Diagnostics& diag, Module& module) {
//   ld::ScopedModuleDiagnostics module_diag{diag, module.name().str()};
//   if (!DoSomeLinking(diag, module)) {
//     return false;
//   }
//   return DoSomeMoreLinking(diag, module);
// }
// ```
// That is, the `ld::ModuleDiagnostics` object is allowed to go out of scope
// and be destroyed before using the Diagnostics object for things that
// shouldn't be prefixed with this module name.
template <class Diagnostics>
class ScopedModuleDiagnostics {
 public:
  LIBC_INLINE constexpr explicit ScopedModuleDiagnostics(Diagnostics& diag, cpp::string_view name)
      : _diag(diag) {
    LIBC_ASSERT(_diag.report().module().empty());
    _diag.report().set_module(name);
  }

  LIBC_INLINE ~ScopedModuleDiagnostics() { _diag.report().clear_module(); }

 private:
  Diagnostics& _diag;
};

// Deduction guide.
template <class Diagnostics>
ScopedModuleDiagnostics(Diagnostics&, cpp::string_view) -> ScopedModuleDiagnostics<Diagnostics>;

}  // namespace ld
} // namespace LIBC_NAMESPACE_DECL

#endif // LLVM_LIBC_SRC___SUPPORT_LD_DIAGNOSTICS_H
