//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_CLANG_TOOLS_EXTRA_CLANG_TIDY_LLVMLIBCMIGRATE_HEADERMIGRATIONUTILS_H
#define LLVM_CLANG_TOOLS_EXTRA_CLANG_TIDY_LLVMLIBCMIGRATE_HEADERMIGRATIONUTILS_H

#include "../utils/FileExtensionsUtils.h"
#include "clang/Basic/SourceLocation.h"
#include "llvm/ADT/ArrayRef.h"
#include "llvm/ADT/DenseSet.h"
#include "llvm/ADT/STLFunctionalExtras.h"
#include "llvm/ADT/SmallVector.h"
#include "llvm/ADT/StringRef.h"
#include <optional>
#include <string>

namespace clang {
class LangOptions;
class SourceManager;
class TranslationUnitDecl;
namespace tidy {
class ClangTidyCheck;
class ClangTidyContext;
} // namespace tidy
} // namespace clang

namespace clang::tidy::llvmlibcmigrate {

struct RecordedInclude {
  SourceLocation HashLoc;
  CharSourceRange FilenameRange;
  std::string FileName;
  bool IsAngled = false;
  std::string ResolvedPath;
};

struct OffsetInterval {
  FileID FID;
  unsigned Begin = 0;
  unsigned End = 0;
};

/// Trims whitespace and outer `<...>` or `"..."` include delimiters from \p H,
/// setting \p ExplicitAngled to `true` when `<...>` delimiters were present.
StringRef stripIncludeDelimiters(StringRef H, bool &ExplicitAngled);

/// Resolves \p Loc to an editable file spelling location, unwrapping
/// macro-argument expansions and character-range token splits (`>>` / `>>>`)
/// while rejecting macro-body, system-header, and builtin locations.
SourceLocation getEditableSpellingLoc(SourceLocation Loc,
                                      const SourceManager &SM);

/// Returns `true` if \p Loc's file offset falls within any interval in
/// \p Intervals.
bool isOffsetInIntervals(SourceLocation Loc, const SourceManager &SM,
                         llvm::ArrayRef<OffsetInterval> Intervals);

/// Computes the full-line character range `[LineStart, NextLineStart)` spanning
/// `[HashLoc, EndLoc]` within a single file buffer, or an invalid range on
/// failure.
CharSourceRange getFullLineDeleteRange(SourceLocation HashLoc,
                                       SourceLocation EndLoc,
                                       const SourceManager &SM);

/// Returns `true` if \p Name is a C standard typedef/struct (`size_t`,
/// `uint32_t`, `uintptr_t`, `va_list`, `FILE`, etc.) whose `std::` qualifier
/// should be stripped in freestanding `llvm-libc`.
bool isStrippedGlobalCType(StringRef Name);

/// Maps unscoped `std::memory_order_*` constants to `cpp::MemoryOrder::*`.
std::optional<StringRef> mapMemoryOrderConstant(StringRef Name);

/// Maps C++20 scoped `std::memory_order::*` enumerators to `MemoryOrder` names.
std::optional<StringRef> mapScopedMemoryOrderEnumerator(StringRef Name);

/// Returns the set of header `FileID`s for which `llvmlibcmigrate-inline-decl`
/// (when enabled in \p TidyContext) will emit
/// `"src/__support/macros/attributes.h"`.
llvm::DenseSet<FileID> collectInlineDeclAttributesFiles(
    TranslationUnitDecl *TU, const SourceManager &SM,
    const LangOptions &LangOpts, const ClangTidyContext *TidyContext,
    const FileExtensionsSet &HeaderExts);

using IncludeClassifierFn =
    llvm::function_ref<bool(const RecordedInclude &Inc,
                            llvm::SmallVectorImpl<std::string> &OutTargets)>;

/// Plans and emits deduplicated `#include` replacements, line deletions, and
/// required support header insertions for \p FID.
void applyPlannedIncludeEdits(ClangTidyCheck &Check, FileID FID,
                              const SourceManager &SM,
                              llvm::ArrayRef<RecordedInclude> Includes,
                              llvm::ArrayRef<std::string> RequiredHeaders,
                              IncludeClassifierFn ClassifyInclude,
                              StringRef RemoveDiagMsg, StringRef ReplaceDiagMsg,
                              StringRef InsertDiagMsg,
                              bool AttributesHeaderProvidedExternally = false);

} // namespace clang::tidy::llvmlibcmigrate

#endif // LLVM_CLANG_TOOLS_EXTRA_CLANG_TIDY_LLVMLIBCMIGRATE_HEADERMIGRATIONUTILS_H
