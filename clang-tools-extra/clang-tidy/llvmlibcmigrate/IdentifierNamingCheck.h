//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_CLANG_TOOLS_EXTRA_CLANG_TIDY_LLVMLIBCMIGRATE_IDENTIFIERNAMINGCHECK_H
#define LLVM_CLANG_TOOLS_EXTRA_CLANG_TIDY_LLVMLIBCMIGRATE_IDENTIFIERNAMINGCHECK_H

#include "../utils/RenamerClangTidyCheck.h"
#include "llvm/ADT/DenseMap.h"
#include "llvm/ADT/SmallPtrSet.h"
#include "llvm/ADT/StringMap.h"
#include "llvm/Support/Regex.h"
#include <optional>
#include <string>

namespace clang::tidy::llvmlibcmigrate {

/// Migrates identifier naming across concrete and C++20/23 dependent template
/// and concept ASTs to `llvm-libc` naming conventions with collision
/// resolution.
///
/// For the user-facing documentation see:
/// https://clang.llvm.org/extra/clang-tidy/checks/llvmlibcmigrate/identifier-naming.html
class IdentifierNamingCheck : public RenamerClangTidyCheck {
public:
  IdentifierNamingCheck(StringRef Name, ClangTidyContext *Context);
  ~IdentifierNamingCheck() override = default;

  bool isLanguageVersionSupported(const LangOptions &LangOpts) const override {
    return LangOpts.CPlusPlus;
  }

  void storeOptions(ClangTidyOptions::OptionMap &Opts) override;

  bool isLocationInTargetScope(SourceLocation Loc,
                               const SourceManager &SM) const;

  std::optional<FailureInfo>
  computeConstantFailureInfo(StringRef Name, const NamedDecl *ContextDecl,
                             StringRef KindName = "constexpr variable") const;

  std::optional<FailureInfo>
  computeFunctionFailureInfo(StringRef Name, const FunctionDecl *FD,
                             StringRef KindName = "function") const;

  using RenamerClangTidyCheck::addCustomUsage;
  using RenamerClangTidyCheck::hasRecordedUsage;

protected:
  bool shouldDeduplicateMatchingFixups() const override { return true; }

  std::optional<FailureInfo>
  getDeclFailureInfo(const NamedDecl *Decl,
                     const SourceManager &SM) const override;

  std::optional<FailureInfo>
  getMacroFailureInfo(const Token &MacroNameTok,
                      const SourceManager &SM) const override;

  DiagInfo getDiagInfo(const NamingCheckId &ID,
                       const NamingCheckFailure &Failure) const override;

  void checkAdditionalDeclsAndUsages(TranslationUnitDecl *TU,
                                     const SourceManager &SM,
                                     ASTContext &Context) override;

private:
  std::optional<FailureInfo>
  computeDeclFailureInfoImpl(const NamedDecl *Decl,
                             const SourceManager &SM) const;

  bool isMacroOrScopeCollision(StringRef Candidate,
                               const NamedDecl *ContextDecl) const;
  bool hasEnclosingTemplateParamNamed(const DeclContext *DC,
                                      StringRef Candidate) const;
  bool hasMemberCollisionInRecord(const RecordDecl *RD,
                                  const FieldDecl *SelfField,
                                  StringRef Candidate) const;
  bool hasOverlappingArityMethod(const CXXRecordDecl *RD,
                                 const CXXMethodDecl *SelfMD,
                                 StringRef Candidate) const;
  bool hasExistingLowerCaseMemberOrType(const CXXRecordDecl *RD,
                                        StringRef Candidate) const;
  std::optional<std::string>
  findRenamedMethodShadowCollision(const VarDecl *VD,
                                   StringRef Candidate) const;

  const bool StripConstantKPrefix;
  const bool LeadingUnderscoreOnMemberCollision;
  const bool RenameDependentTemplateUsages;
  const std::string ExtraFunctionMappingsRaw;
  llvm::StringMap<std::string> ExtraFunctionMappings;
  mutable std::optional<llvm::Regex> HeaderFilter;
  mutable std::optional<llvm::Regex> ExcludeHeaderFilter;
  mutable llvm::DenseMap<const NamedDecl *, std::optional<FailureInfo>>
      DeclFailureCache;
  mutable llvm::SmallPtrSet<const NamedDecl *, 8> ComputingDecls;
};

} // namespace clang::tidy::llvmlibcmigrate

#endif // LLVM_CLANG_TOOLS_EXTRA_CLANG_TIDY_LLVMLIBCMIGRATE_IDENTIFIERNAMINGCHECK_H
