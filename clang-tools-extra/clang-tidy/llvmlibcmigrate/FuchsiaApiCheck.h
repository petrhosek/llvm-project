//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_CLANG_TOOLS_EXTRA_CLANG_TIDY_LLVMLIBCMIGRATE_FUCHSIAAPICHECK_H
#define LLVM_CLANG_TOOLS_EXTRA_CLANG_TIDY_LLVMLIBCMIGRATE_FUCHSIAAPICHECK_H

#include "../ClangTidyCheck.h"
#include "HeaderMigrationUtils.h"
#include "llvm/ADT/DenseMap.h"
#include "llvm/ADT/DenseSet.h"
#include "llvm/ADT/SmallVector.h"
#include "llvm/ADT/StringMap.h"
#include "llvm/ADT/StringSet.h"
#include <string>
#include <utility>

namespace clang::tidy::llvmlibcmigrate {

/// Migrates Fuchsia SDK and Zircon (`fit`, `fbl`, `zircon`, `<lib/arch/asm.h>`)
/// headers, types, functions, and macros to freestanding `llvm-libc` internal
/// equivalents.
///
/// For the user-facing documentation see:
/// https://clang.llvm.org/extra/clang-tidy/checks/llvmlibcmigrate/fuchsia-api.html
class FuchsiaApiCheck : public ClangTidyCheck {
public:
  FuchsiaApiCheck(StringRef Name, ClangTidyContext *Context);

  bool isLanguageVersionSupported(const LangOptions &LangOpts) const override {
    return LangOpts.CPlusPlus;
  }

  void storeOptions(ClangTidyOptions::OptionMap &Opts) override;
  void registerPPCallbacks(const SourceManager &SM, Preprocessor *PP,
                           Preprocessor *ModuleExpanderPP) override;
  void registerMatchers(ast_matchers::MatchFinder *Finder) override;
  void check(const ast_matchers::MatchFinder::MatchResult &Result) override;
  void onEndOfTranslationUnit() override;

  struct RecordedMacroUse {
    SourceLocation ExpansionLoc;
    std::string MacroName;
    std::string Replacement;
    std::string RequiredHeader;
  };

  struct RecordedDeadIfdef {
    SourceLocation IfLoc;
    SourceLocation ElseLoc;
    SourceLocation EndifLoc;
  };

  void recordInclude(FileID FID, RecordedInclude Inc);
  void recordMacroUse(FileID FID, RecordedMacroUse Use);
  void recordDeadIfdef(FileID FID, RecordedDeadIfdef Dead);
  void requireHeader(FileID FID, StringRef Header);

private:
  struct FileMigrationState {
    llvm::SmallVector<RecordedInclude, 8> Includes;
    llvm::SmallVector<RecordedMacroUse, 8> MacroUses;
    llvm::SmallVector<RecordedDeadIfdef, 2> DeadIfdefs;
    llvm::SmallVector<std::string, 4> RequiredHeaders;
    llvm::StringSet<> RequiredHeaderSet;
  };

  std::string IncludePrefixMapRaw;
  std::string IncludeReplaceMapRaw;
  llvm::SmallVector<std::pair<std::string, std::string>, 8> IncludePrefixMap;
  llvm::StringMap<llvm::SmallVector<std::string, 2>> IncludeReplaceMap;

  const ClangTidyContext *TidyContext = nullptr;
  const SourceManager *SM = nullptr;
  llvm::DenseSet<FileID> InlineDeclAttrFiles;
  llvm::DenseMap<FileID, FileMigrationState> FileStates;
};

} // namespace clang::tidy::llvmlibcmigrate

#endif // LLVM_CLANG_TOOLS_EXTRA_CLANG_TIDY_LLVMLIBCMIGRATE_FUCHSIAAPICHECK_H
