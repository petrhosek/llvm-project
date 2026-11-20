//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_CLANG_TOOLS_EXTRA_CLANG_TIDY_LLVMLIBCMIGRATE_INLINEDECLCHECK_H
#define LLVM_CLANG_TOOLS_EXTRA_CLANG_TIDY_LLVMLIBCMIGRATE_INLINEDECLCHECK_H

#include "../ClangTidyCheck.h"
#include "LLVMLibcMigrateUtils.h"
#include "llvm/ADT/DenseSet.h"

namespace clang::tidy::llvmlibcmigrate {

/// Annotates header functions and variables with `LIBC_INLINE` and
/// `LIBC_INLINE_VAR`.
///
/// For the user-facing documentation see:
/// https://clang.llvm.org/extra/clang-tidy/checks/llvmlibcmigrate/inline-decl.html
class InlineDeclCheck : public ClangTidyCheck {
public:
  InlineDeclCheck(StringRef Name, ClangTidyContext *Context);

  bool isLanguageVersionSupported(const LangOptions &LangOpts) const override {
    return LangOpts.CPlusPlus;
  }

  void storeOptions(ClangTidyOptions::OptionMap &Opts) override;
  void registerMatchers(ast_matchers::MatchFinder *Finder) override;
  void check(const ast_matchers::MatchFinder::MatchResult &Result) override;
  void onEndOfTranslationUnit() override;

private:
  void checkFunction(const FunctionDecl *FD, const SourceManager &SM,
                     const LangOptions &LangOpts);
  void checkVariable(const VarDecl *VD, const SourceManager &SM,
                     const LangOptions &LangOpts);

  const bool AnnotateVariables;
  CppIncludeInserter IncludeInserter;
  llvm::DenseSet<SourceLocation> VisitedLocations;
};

} // namespace clang::tidy::llvmlibcmigrate

#endif // LLVM_CLANG_TOOLS_EXTRA_CLANG_TIDY_LLVMLIBCMIGRATE_INLINEDECLCHECK_H
