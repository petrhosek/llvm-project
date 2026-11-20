//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_CLANG_TOOLS_EXTRA_CLANG_TIDY_LLVMLIBCMIGRATE_CPPSTDLIBCHECK_H
#define LLVM_CLANG_TOOLS_EXTRA_CLANG_TIDY_LLVMLIBCMIGRATE_CPPSTDLIBCHECK_H

#include "../ClangTidyCheck.h"
#include "HeaderMigrationUtils.h"
#include "llvm/ADT/DenseMap.h"
#include "llvm/ADT/DenseSet.h"
#include "llvm/ADT/SmallVector.h"
#include "llvm/ADT/StringMap.h"
#include "llvm/ADT/StringSet.h"
#include <string>

namespace clang::tidy::llvmlibcmigrate {

/// Migrates C, C++ standard library, `<lib/stdcompat/*>`, and POSIX headers,
/// types, functions, and macros to freestanding `llvm-libc` internal
/// equivalents.
///
/// For the user-facing documentation see:
/// https://clang.llvm.org/extra/clang-tidy/checks/llvmlibcmigrate/cpp-stdlib.html
class CppStdlibCheck : public ClangTidyCheck {
public:
  CppStdlibCheck(StringRef Name, ClangTidyContext *Context);

  bool isLanguageVersionSupported(const LangOptions &LangOpts) const override {
    return LangOpts.CPlusPlus;
  }

  void storeOptions(ClangTidyOptions::OptionMap &Opts) override;
  void registerPPCallbacks(const SourceManager &SM, Preprocessor *PP,
                           Preprocessor *ModuleExpanderPP) override;
  void registerMatchers(ast_matchers::MatchFinder *Finder) override;
  void check(const ast_matchers::MatchFinder::MatchResult &Result) override;
  void onEndOfTranslationUnit() override;

  enum class TrackedUsage {
    StdioFileType,
    Putc,
    Fprintf,
    Vasprintf,
    Memcpy,
    Memset,
    Memcmp,
    Strlen,
    Strerror,
    Free,
  };

  struct RecordedMacroUse {
    SourceLocation ExpansionLoc;
    SourceLocation ExpansionEndLoc;
    std::string MacroName;
  };

  void recordInclude(FileID FID, RecordedInclude Inc);
  void recordMacroUse(FileID FID, RecordedMacroUse Use);
  void requireHeader(FileID FID, StringRef Header);
  void markUsage(FileID FID, TrackedUsage Usage);

private:
  struct FileMigrationState {
    llvm::SmallVector<RecordedInclude, 8> Includes;
    llvm::SmallVector<RecordedMacroUse, 8> MacroUses;
    llvm::SmallVector<std::string, 4> RequiredHeaders;
    llvm::StringSet<> RequiredHeaderSet;
    bool UsesStdioFileType = false;
    bool UsesPutc = false;
    bool UsesFprintf = false;
    bool UsesVasprintf = false;
    bool UsesMemcpy = false;
    bool UsesMemset = false;
    bool UsesMemcmp = false;
    bool UsesStrlen = false;
    bool UsesStrerror = false;
    bool UsesFree = false;
  };

  std::string IncludeReplaceMapRaw;
  bool MigratePosixApis;
  llvm::StringMap<llvm::SmallVector<std::string, 2>> CustomIncludeReplaceMap;

  const ClangTidyContext *TidyContext = nullptr;
  const SourceManager *SM = nullptr;
  llvm::DenseSet<FileID> InlineDeclAttrFiles;
  llvm::DenseMap<FileID, FileMigrationState> FileStates;
};

} // namespace clang::tidy::llvmlibcmigrate

#endif // LLVM_CLANG_TOOLS_EXTRA_CLANG_TIDY_LLVMLIBCMIGRATE_CPPSTDLIBCHECK_H
