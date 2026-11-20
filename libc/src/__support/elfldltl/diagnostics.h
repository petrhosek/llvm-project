//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_LIBC_SRC___SUPPORT_ELFLDLTL_DIAGNOSTICS_H
#define LLVM_LIBC_SRC___SUPPORT_ELFLDLTL_DIAGNOSTICS_H

#include "src/__support/macros/attributes.h"
#include "src/__support/macros/config.h"
#include "hdr/types/FILE.h"
#include "src/stdio/fprintf.h"

#include "src/__support/CPP/string_view.h"
#include "src/__support/CPP/tuple.h"
#include "src/__support/CPP/type_traits.h"
#include "src/__support/CPP/utility.h"

#include "src/__support/elfldltl/field.h"
#include "src/__support/elfldltl/internal/const-string.h"
#include "src/__support/elfldltl/internal/diagnostics-printf.h"
#include "src/__support/elfldltl/internal/no_unique_address.h"

namespace LIBC_NAMESPACE_DECL {
namespace elfldltl {

using namespace cpp::literals;

// Various template APIs use a polymorphic "diagnostics object" argument.
//
// This object is responsible for reporting errors and for the policy on when
// to bail out of processing ELF data early.  All processing using this object
// is implicitly related to a single ELF file, so error details and locations
// always refer to that file.
//
// A diagnostics object must implement a few simple methods:
//
// * `bool FormatError(std::string_view error, ...)`
//
//   This is called to report a fatal error in the ELF data.  The return value
//   tells the caller whether to continue processing to the extent safely
//   possible after the error.
//
//   The first argument is a string constant with permanent extent which
//   describes the error and can be referred to indefinitely.  If there are
//   additional arguments they have one of three types:
//
//    * `size_type`, the address-sized unsigned integral type for the file.
//      This argument is a value from the file that the error complains about.
//      It's canonical to show these in decimal.
//
//    * `elfldltl::FileOffset<size_type>`
//      This argument is the offset in the ELF file, where the bad data is.
//      It's canonical to show these in hexadecimal.
//
//    * `elfldltl::FileAddress<size_type>`
//      This argument is the address relative to the load bias of the ELF file,
//      where the bad data is.  It's canonical to show these in hexadecimal.
//
//    * `std::string_view`, `const char*`, or string literals
//      These strings are just concatenated.  Note that while the integer-based
//      types are expected to be formatted with a leading space, strings are
//      expected to just be appended verbatim.  So a typical call might look
//      like `FormatError("bad value", 123, " in something indexed", 456)` to
//      yield a result like `"bad value 123 in something indexed 456"`.
//
//   The `elfldltl::FileOffset` and `elfldltl::FileAddress` types each provide
//   a `static constexpr std::string_view kDescription` with canonical text
//   to precede the integer value (usually shown in hexadecimal).
//
//   Essentially this is an input-dependent assertion failure.  FormatError is
//   called exclusively for anomalies that can be explained only by a corrupted
//   ELF file or memory image or by a linker bug.  Processing cannot succeed
//   and no code or data from this file should be used.  The diagnostics object
//   should return true only for the purpose of logging additional errors from
//   the same file before abandoning it.  The processor may attempt additional
//   work but will only do what it can do safely without assertion failures or
//   other risks of crashing.  The bad data it has already encountered could
//   lead to a cascade of additional errors with entirely bogus details, but it
//   might be possible to get coherent reports of multiple independent errors.
//
// * `bool FormatWarning(std::string_view error, ...)`
//
//   This is like FormatError, but for issues that are less problematic.  These
//   are anomalies that probably constitute bugs in the ELF file, but plausibly
//   could be the result of build-time errors or dubious practices by the
//   programmer rather than a bug in the tools or corrupted data per se.  It's
//   probably safe enough to ignore these issues and use the file regardless.
//
// * `<size_t MaxObjects> bool ResourceLimit(std::string_view error, size_t requested)`
// * bool ResourceLimit(size_t max, std::string_view error, size_t requested)`
//
//   The ResourceLimit methods are used to format errors related to imposed
//   resource limits, like with StaticVector. A ResourceLimit is not caused
//   by system pressure and is expected that the same call that yielded a
//   ResourceLimit error on an unchanged object will do so again. The templated
//   version is preferred and the non templated version should be used when
//   the limit of the resource are unknown at compile time like
//   PreallocatedVector with a dynamic extent.
//
// * `bool UndefinedSymbol(std::string_view sym_name)`
//
//    UndefinedSymbol is an error used when the current linking task cannot
//    be completed because of an undefined symbol.
//
// * `bool MissingDependency(std::string_view soname)`
//
//    MissingDependency is used when a DT_NEEDED dependency cannot be found.
//
// * `bool OutOfMemory(std::string_view error, size_t bytes)`
//
//    OutofMemory is used when a memory allocation failure occurs. In contrast
//    to a ResourceLimit error, an OutOfMemory error arises from memory pressure
//    on the system instead of a exceeding a predefined fixed limit capacity.
//
// * `bool SystemError(std::string_view error, ...)`
//
//    SystemError is used when the system cannot fulfill an otherwise valid
//    request likely unrelated to the contents of the ELF file. SystemError
//    can optionally take PosixError and ZirconError objects to give more
//    context to the error encountered. Those two types are found in posix.h
//    and zircon.h, and take either an errno value or zx_status_t respectively.
//
// * `bool extra_checking() const`
//
//   If this returns true, the processor may do some extra work that is not
//   necessary for its correct operation but just offers an opportunity to
//   notice anomalies in the ELF data and report errors or warnings that might
//   otherwise go unnoticed.  Extra checking can be avoided if the use case is
//   optimized for performance over maximal format strictness, or if the
//   diagnostics object is ignoring warnings, etc.
//

// This wraps an unsigned integral type to represent an offset in the ELF file.
template <typename size_type>
struct FileOffset {
  static_assert(cpp::is_integral_v<size_type>);
  static_assert(cpp::is_unsigned_v<size_type>);

  using value_type = size_type;

  LIBC_INLINE constexpr value_type operator*() const { return offset; }

  LIBC_INLINE constexpr bool operator==(const FileOffset& other) const { return offset == other.offset; }
  LIBC_INLINE constexpr bool operator!=(const FileOffset& other) const { return offset != other.offset; }

  static LIBC_INLINE_VAR constexpr cpp::string_view DESCRIPTION = "file offset";

  value_type offset;
};

// Deduction guides.

template <typename size_type>
FileOffset(size_type) -> FileOffset<size_type>;

template <typename size_type, bool kSwap>
FileOffset(UnsignedField<size_type, kSwap>) -> FileOffset<size_type>;

// Helper to discover if T is a FileOffset type.
template <typename T>
LIBC_INLINE_VAR constexpr bool IS_FILE_OFFSET = false;

template <typename size_type>
LIBC_INLINE_VAR constexpr bool IS_FILE_OFFSET<FileOffset<size_type>> = true;

// This wraps an unsigned integral type to represent an address in the ELF
// file's load image, i.e. such that the p_vaddr of the first PT_LOAD segment
// corresponds to that segment's p_offset in the file.
template <typename size_type>
struct FileAddress {
  static_assert(cpp::is_integral_v<size_type>);
  static_assert(cpp::is_unsigned_v<size_type>);

  using value_type = size_type;

  LIBC_INLINE constexpr value_type operator*() const { return address; }

  LIBC_INLINE constexpr bool operator==(const FileAddress& other) const { return address == other.address; }
  LIBC_INLINE constexpr bool operator!=(const FileAddress& other) const { return address != other.address; }

  static LIBC_INLINE_VAR constexpr cpp::string_view DESCRIPTION = "file-relative address";

  value_type address;
};

// Deduction guides.
template <typename size_type>
FileAddress(size_type) -> FileAddress<size_type>;

template <typename size_type, bool kSwap>
FileAddress(UnsignedField<size_type, kSwap>) -> FileAddress<size_type>;

// Helper to discover if T is a FileAddress type.
template <typename T>
LIBC_INLINE_VAR constexpr bool IS_FILE_ADDRESS = false;

template <typename size_type>
LIBC_INLINE_VAR constexpr bool IS_FILE_ADDRESS<FileAddress<size_type>> = true;

// These flags are used by the elfldltl::Diagnostics template implementation.
// This is the default for its template parameter.  Any other class can be used
// as long as it provides members that are contextually convertible to bool
// with these names.
struct DiagnosticsFlags {
  // If true, keep going after errors so more errors can be diagnosed.
  bool multiple_errors = false;

  // If true, then warnings are treated like errors and obey the multiple_errors
  // setting too.  If false, then always keep going after a warning.
  bool warnings_are_errors = true;

  // If true, do extra work to diagnose more errors that could be ignored.
  bool extra_checking = false;
};

// This is an empty subclass of std::true_type or std::false_type, but
// different Index values yield distinct subclass types.  This is necessary for
// [[no_unique_address]] semantics to achieve an empty struct if two adjacent
// fields have the same Value.
template <bool Value, size_t Index>
struct FixedBool : cpp::integral_constant<bool, Value> {};

// An alternative Flags type can be defined like this one to make one or more
// of the values fixed, or to change the default value of a mutable flag.
struct DiagnosticsPanicFlags {
  ELFLDLTL_NO_UNIQUE_ADDRESS FixedBool<false, 0> multiple_errors;
  ELFLDLTL_NO_UNIQUE_ADDRESS FixedBool<true, 1> warnings_are_errors;
  ELFLDLTL_NO_UNIQUE_ADDRESS FixedBool<false, 2> extra_checking;
};

// elfldltl::Diagnostics provides a canonical implementation of a diagnostics
// object.  It wraps any callable object that takes the std::string_view and
// other arguments passed to FormatError.
//
// The Flags type can be DiagnosticsFlags or any type with those three member
// names having types convertible to bool.  The Flags object passed to the
// constructor (or default-constructed) determines the behavior.  The flags()
// method returns the Flags copy in the diagnostics object, which can then be
// changed in place.  The diagnostics object tracks the numbers of errors and
// warnings reported, unless Flags::multiple_errors is std::false_type.
//
// Convenience functions below return some canonical specializations of this.
//
template <typename Report, class Flags = DiagnosticsFlags>
class Diagnostics {
 public:
  LIBC_INLINE constexpr Diagnostics(const Diagnostics&) = default;
  LIBC_INLINE constexpr Diagnostics(Diagnostics&&) noexcept = default;

  LIBC_INLINE explicit constexpr Diagnostics(Report report) : _report(cpp::move(report)) {}

  LIBC_INLINE constexpr Diagnostics(Report report, Flags flags)
      : _report(cpp::move(report)), _flags(cpp::move(flags)) {}

  LIBC_INLINE constexpr Flags& flags() { return _flags; }
  LIBC_INLINE constexpr const Flags& flags() const { return _flags; }

  LIBC_INLINE constexpr Report& report() { return _report; }
  LIBC_INLINE constexpr const Report& report() const { return _report; }

  LIBC_INLINE constexpr unsigned int errors() const { return _errors; }

  LIBC_INLINE constexpr unsigned int warnings() const { return _warnings; }

  // Reset the counters.
  // This doesn't do anything to the state of the Report object.
  LIBC_INLINE constexpr void reset() {
    _errors = {};
    _warnings = {};
  }

  // The following methods are the actual "diagnostics" API as described above.

  template <typename... Args>
  LIBC_INLINE constexpr bool format_error(cpp::string_view error, Args&&... args) {
    ++_errors;
    return _report(error, cpp::forward<Args>(args)...) && _flags.multiple_errors;
  }

  template <typename... Args>
  LIBC_INLINE constexpr bool format_warning(cpp::string_view error, Args&&... args) {
    ++_warnings;
    return _report(error, cpp::forward<Args>(args)...) &&
           (_flags.multiple_errors || !_flags.warnings_are_errors);
  }

  LIBC_INLINE constexpr bool extra_checking() const { return _flags.extra_checking; }

  template <size_t MaxObjects>
  LIBC_INLINE constexpr bool resource_limit(cpp::string_view error, size_t requested) {
    constexpr internal::ConstString MSG{
        []() { return ": maximum "s + internal::to_string(MaxObjects) + " < requested "s; }};
    return format_error(error, static_cast<const cpp::string_view&>(MSG), requested);
  }

  LIBC_INLINE constexpr bool resource_limit(size_t max, cpp::string_view error, size_t requested) {
    return format_error(error, ": maximum"sv, max, " < requested"sv, requested);
  }

  template <typename... Args>
  LIBC_INLINE constexpr bool system_error(cpp::string_view error, Args&&... args) {
    return format_error(error, args...);
  }

  LIBC_INLINE constexpr bool undefined_symbol(cpp::string_view sym_name) {
    return format_error("undefined symbol: ", sym_name);
  }

  LIBC_INLINE constexpr bool missing_dependency(cpp::string_view soname) {
    return system_error("cannot open dependency: ", soname);
  }

  LIBC_INLINE constexpr bool out_of_memory(cpp::string_view error, size_t bytes) {
    return system_error("cannot allocate ", bytes, " bytes for ", error);
  }

 private:
  // This is either a wrapper around an integer, or is an empty object.
  // The tag is unused but makes the two Count types always distinct so
  // that adjacent empty members with [[no_unique_address]] can be elided.
  template <bool Counting, auto Tag>
  struct Count;

  // When counting, a trivial wrapper around an integer.
  template <auto Tag>
  struct Count<true, Tag> {
    LIBC_INLINE constexpr Count& operator++() {
      ++value;
      return *this;
    }

    LIBC_INLINE constexpr operator unsigned int() const noexcept { return value; }

    unsigned int value = 0;
  };

  // When not counting, increments are no-ops and the count is always one.
  template <auto Tag>
  struct Count<false, Tag> {
    LIBC_INLINE constexpr Count& operator++() { return *this; }

    LIBC_INLINE constexpr operator unsigned int() const noexcept { return 1; }
  };

  // If multiple_errors is actually std::false_type, then use the empty objects
  // so we don't bother to keep counts at all.
  static LIBC_INLINE_VAR constexpr bool COUNT =
      !cpp::is_base_of_v<cpp::false_type, decltype(cpp::declval<Flags>().multiple_errors)>;

  ELFLDLTL_NO_UNIQUE_ADDRESS Report _report;
  ELFLDLTL_NO_UNIQUE_ADDRESS Flags _flags;
  ELFLDLTL_NO_UNIQUE_ADDRESS Count<COUNT, &Flags::multiple_errors> _errors;
  ELFLDLTL_NO_UNIQUE_ADDRESS Count<COUNT, &Flags::warnings_are_errors> _warnings;
};

// This creates a callable object to use as the Report function in a
// Diagnostics object; it calls the printer function like calling printf.  The
// remaining prefix arguments are treated like initial arguments passed to
// every Diagnostics::FormatError call.  The printer is called with a format
// string literal, followed by various argument types corresponding to the '%'
// formats used therein.  That format and argument sequence is generated based
// on the argument types as passed to FormatError.
template <typename Printer, typename... Prefix>
LIBC_INLINE constexpr auto printf_diagnostics_report(Printer&& printer, Prefix&&... prefix) {
  return [printer = cpp::forward<Printer>(printer),
          prefix = cpp::make_tuple(cpp::forward<Prefix>(prefix)...)](auto&&... args) {
    internal::printf(printer, prefix, cpp::forward<decltype(args)>(args)...);
    return true;
  };
}

// This is just PrintfDiagnosticsReport with a printer function that calls
// fprintf with the given FILE* argument.
template <typename... Prefix>
LIBC_INLINE constexpr auto fprintf_diagnostics_report(FILE* stream, Prefix&&... prefix) {
  auto printer = [stream](auto&&... args) {
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wformat-nonliteral"
    fprintf(stream, cpp::forward<decltype(args)>(args)...);
#pragma GCC diagnostic pop
  };
  return printf_diagnostics_report(printer, cpp::forward<Prefix>(prefix)...);
}

// This returns a Diagnostics object that crashes immediately for any error or
// warning.  There are no library dependencies of any kind.  This behavior is
// appropriate only for self-relocation and bootstrapping cases where if there
// is anything wrong in the ELF data then something went wrong in building this
// program itself and it shouldn't be running at all.
LIBC_INLINE constexpr auto trap_diagnostics() {
  constexpr auto TRAP = [](auto&&... args) -> bool {
    __builtin_trap();
    return false;
  };
  return Diagnostics(TRAP, DiagnosticsPanicFlags());
}

// This returns a Diagnostics object that simply stores a single error or
// warning message string.  It always request early bail-out for errors on the
// expectation that only one error will be reported.  But if the same object is
// indeed called again for another failure, the new error message will replace
// the old one.
template <typename T, typename... Flags>
LIBC_INLINE constexpr auto one_string_diagnostics(T& holder, Flags&&... flags) {
  auto set_error = [&holder](cpp::string_view error, auto&&... args) {
    holder = error;
    return false;
  };
  return Diagnostics(set_error, cpp::forward<Flags>(flags)...);
}

// This returns a Diagnostics object that collects a container of messages.
template <typename T, typename... Flags>
LIBC_INLINE constexpr auto collect_strings_diagnostics(T& container, Flags&&... flags) {
  auto add_error = [&container](cpp::string_view error, auto&&... args) {
    container.emplace_back(error);
    return true;
  };
  return Diagnostics(add_error, cpp::forward<Flags>(flags)...);
}

}  // namespace elfldltl
} // namespace LIBC_NAMESPACE_DECL

#endif // LLVM_LIBC_SRC___SUPPORT_ELFLDLTL_DIAGNOSTICS_H
