//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_CLANG_TOOLS_EXTRA_CLANG_TIDY_LLVMLIBCMIGRATE_NAMESPACECHECK_H
#define LLVM_CLANG_TOOLS_EXTRA_CLANG_TIDY_LLVMLIBCMIGRATE_NAMESPACECHECK_H

#include "../ClangTidyCheck.h"
#include "LLVMLibcMigrateUtils.h"
#include "llvm/ADT/StringSet.h"
#include <string>

namespace clang::tidy::llvmlibcmigrate {

/// Wraps migrated namespaces and file-scope declarations in
/// `namespace LIBC_NAMESPACE_DECL` and migrates `std::hash` specializations to
/// `cpp::hash`.
///
/// For the user-facing documentation see:
/// https://clang.llvm.org/extra/clang-tidy/checks/llvmlibcmigrate/namespace.html
class NamespaceCheck : public ClangTidyCheck {
public:
  NamespaceCheck(StringRef Name, ClangTidyContext *Context);

  bool isLanguageVersionSupported(const LangOptions &LangOpts) const override {
    return LangOpts.CPlusPlus;
  }

  void storeOptions(ClangTidyOptions::OptionMap &Opts) override;
  void registerMatchers(ast_matchers::MatchFinder *Finder) override;
  void check(const ast_matchers::MatchFinder::MatchResult &Result) override;
  void onEndOfTranslationUnit() override;

private:
  const std::string MigratedNamespacesOpt;
  const bool NormalizeLibcNamespace;
  const bool WrapFileScopeDecls;
  llvm::StringSet<> MigratedNsSet;
  CppIncludeInserter IncludeInserter;
};

} // namespace clang::tidy::llvmlibcmigrate

#endif // LLVM_CLANG_TOOLS_EXTRA_CLANG_TIDY_LLVMLIBCMIGRATE_NAMESPACECHECK_H
