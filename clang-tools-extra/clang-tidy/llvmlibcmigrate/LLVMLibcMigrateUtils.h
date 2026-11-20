//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_CLANG_TOOLS_EXTRA_CLANG_TIDY_LLVMLIBCMIGRATE_LLVMLIBCMIGRATEUTILS_H
#define LLVM_CLANG_TOOLS_EXTRA_CLANG_TIDY_LLVMLIBCMIGRATE_LLVMLIBCMIGRATEUTILS_H

#include "clang/Basic/Diagnostic.h"
#include "clang/Basic/SourceLocation.h"
#include "llvm/ADT/DenseMap.h"
#include "llvm/ADT/SmallVector.h"
#include "llvm/ADT/StringRef.h"
#include "llvm/ADT/StringSet.h"
#include <optional>
#include <string>
#include <utility>

namespace clang {
class Decl;
class SourceManager;
} // namespace clang

namespace clang::tidy::llvmlibcmigrate {

/// Parses a semicolon-separated list of `from=to` key-value mappings.
llvm::SmallVector<std::pair<std::string, std::string>, 8>
parseMappingOption(StringRef OptionValue);

/// Parses a semicolon- or comma-separated list of trimmed non-empty strings.
llvm::SmallVector<std::string, 8> parseListOption(StringRef OptionValue);

/// Returns true if \p Loc is a valid non-system, non-builtin source location.
bool isEditableLocation(SourceLocation Loc, const SourceManager &SM);

/// Returns true if \p D is a global-scope `operator new`, `operator new[]`,
/// `operator delete`, or `operator delete[]` declaration or function template.
/// Per C++ [basic.stc.dynamic.allocation]/1, these must remain in the global
/// namespace and must never be enclosed in `LIBC_NAMESPACE_DECL`.
bool isGlobalAllocationFunction(const Decl *D);

/// Finds the source location where a new C++ `#include` directive for \p Header
/// should be inserted in \p FID, or returns `std::nullopt` if \p Header is
/// already included in \p FID.
///
/// Handles headers shared with assembly (`#ifdef __ASSEMBLER__` /
/// `#ifndef __ASSEMBLER__`, such as `tlsdesc.h`) by anchoring C++ includes
/// inside the non-assembler (`!__ASSEMBLER__`) branch, and handles files with
/// no prior `#include` directives by anchoring after the header guard `#define`
/// or leading file comments rather than at byte offset 0.
std::optional<FixItHint> createCppIncludeInsertion(FileID FID, StringRef Header,
                                                   const SourceManager &SM,
                                                   bool IsAngled = false);

/// Per-check deduplicating wrapper around `createCppIncludeInsertion` so a
/// check never emits duplicate `#include` FixItHints for the same file within
/// a translation unit.
class CppIncludeInserter {
public:
  void clear() { InsertedHeaders.clear(); }

  std::optional<FixItHint> createIncludeInsertion(FileID FID, StringRef Header,
                                                  const SourceManager &SM,
                                                  bool IsAngled = false);

private:
  llvm::DenseMap<FileID, llvm::StringSet<>> InsertedHeaders;
};

/// Computes the earliest file location of a top-level declaration \p D,
/// accounting for outer template parameter lists and leading attributes/macros
/// that may precede `D->getBeginLoc()`.
SourceLocation getEarliestDeclFileLoc(const Decl *D, const SourceManager &SM);

} // namespace clang::tidy::llvmlibcmigrate

#endif // LLVM_CLANG_TOOLS_EXTRA_CLANG_TIDY_LLVMLIBCMIGRATE_LLVMLIBCMIGRATEUTILS_H
