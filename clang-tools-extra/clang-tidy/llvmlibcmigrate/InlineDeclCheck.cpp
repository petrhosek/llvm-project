//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "InlineDeclCheck.h"

#include "../utils/FileExtensionsUtils.h"
#include "../utils/LexerUtils.h"
#include "clang/AST/ASTContext.h"
#include "clang/AST/Decl.h"
#include "clang/AST/DeclCXX.h"
#include "clang/AST/DeclTemplate.h"
#include "clang/AST/Expr.h"
#include "clang/ASTMatchers/ASTMatchFinder.h"
#include "clang/Lex/Lexer.h"

using namespace clang::ast_matchers;

namespace clang::tidy::llvmlibcmigrate {

static constexpr StringRef AttributesHeader =
    "src/__support/macros/attributes.h";

namespace {

struct SpecifierScanResult {
  SourceLocation ExistingMacroLoc;
  SourceLocation InlineKwLoc;
  SourceLocation StaticKwLoc;
};

} // namespace

static void
emitInsertionWithOptionalInclude(const DiagnosticBuilder &Diag,
                                 SourceLocation InsertLoc, StringRef Text,
                                 const std::optional<FixItHint> &Inc) {
  if (Inc && Inc->RemoveRange.getBegin() == InsertLoc &&
      Inc->RemoveRange.getEnd() == InsertLoc) {
    Diag << FixItHint::CreateInsertion(InsertLoc,
                                       (Inc->CodeToInsert + Text).str());
  } else {
    if (Inc)
      Diag << *Inc;
    Diag << FixItHint::CreateInsertion(InsertLoc, Text);
  }
}

static CharSourceRange getTokenAndTrailingHorizontalSpaceRange(
    SourceLocation TokLoc, const SourceManager &SM, const LangOptions &LO) {
  const SourceLocation TokEnd = Lexer::getLocForEndOfToken(TokLoc, 0, SM, LO);
  const auto [FID, EndOff] = SM.getDecomposedLoc(TokEnd);
  bool Invalid = false;
  const StringRef Buf = SM.getBufferData(FID, &Invalid);
  if (Invalid)
    return CharSourceRange::getCharRange(TokLoc, TokEnd);
  size_t Pos = EndOff;
  while (Pos < Buf.size() && (Buf[Pos] == ' ' || Buf[Pos] == '\t'))
    ++Pos;
  return CharSourceRange::getCharRange(
      TokLoc, SM.getLocForStartOfFile(FID).getLocWithOffset(Pos));
}

static SpecifierScanResult scanDeclSpecifiers(SourceLocation StartLoc,
                                              SourceLocation EndLoc,
                                              StringRef MacroName,
                                              const SourceManager &SM,
                                              const LangOptions &LangOpts) {
  SpecifierScanResult Res;
  if (StartLoc.isInvalid() || EndLoc.isInvalid())
    return Res;
  if (SM.getFileID(StartLoc) != SM.getFileID(EndLoc))
    return Res;

  SourceLocation Cur = StartLoc;
  while (Cur.isValid() &&
         (Cur == EndLoc || SM.isBeforeInTranslationUnit(Cur, EndLoc))) {
    if (Cur == EndLoc)
      break;
    Token Tok;
    if (Lexer::getRawToken(Cur, Tok, SM, LangOpts, /*IgnoreWhiteSpace=*/true))
      break;
    if (Tok.getLocation() == EndLoc ||
        SM.isBeforeInTranslationUnit(EndLoc, Tok.getLocation()))
      break;

    const bool IsInlineKw =
        Tok.is(tok::kw_inline) ||
        (Tok.is(tok::raw_identifier) && Tok.getRawIdentifier() == "inline");
    const bool IsStaticKw =
        Tok.is(tok::kw_static) ||
        (Tok.is(tok::raw_identifier) && Tok.getRawIdentifier() == "static");

    if (IsInlineKw && Res.InlineKwLoc.isInvalid()) {
      Res.InlineKwLoc = Tok.getLocation();
    } else if (IsStaticKw && Res.StaticKwLoc.isInvalid()) {
      Res.StaticKwLoc = Tok.getLocation();
    } else if (Tok.is(tok::raw_identifier) &&
               Tok.getRawIdentifier() == MacroName &&
               Res.ExistingMacroLoc.isInvalid()) {
      Res.ExistingMacroLoc = Tok.getLocation();
    }

    std::optional<Token> Next = utils::lexer::findNextTokenSkippingComments(
        Tok.getLocation(), SM, LangOpts);
    if (!Next)
      break;
    Cur = Next->getLocation();
  }
  return Res;
}

static SourceLocation getVariableInlineInsertLoc(const VarDecl *VD,
                                                 const SourceManager &SM,
                                                 const LangOptions &LangOpts) {
  SourceLocation SrcBegin = SM.getFileLoc(VD->getBeginLoc());

  const auto AdvancePastTpl = [&](const TemplateParameterList *TPL) {
    if (!TPL)
      return;
    SourceLocation EndLoc = SM.getFileLoc(TPL->getRAngleLoc());
    if (const Expr *RC = TPL->getRequiresClause()) {
      const SourceLocation RCEnd =
          SM.getExpansionRange(RC->getEndLoc()).getEnd();
      if (RCEnd.isValid() && SM.isBeforeInTranslationUnit(EndLoc, RCEnd))
        EndLoc = RCEnd;
    }
    if (EndLoc.isValid() && (SrcBegin.isInvalid() ||
                             SM.isBeforeInTranslationUnit(SrcBegin, EndLoc))) {
      if (std::optional<Token> Next =
              utils::lexer::findNextTokenSkippingComments(EndLoc, SM, LangOpts))
        SrcBegin = Next->getLocation();
    }
  };

  for (const TemplateParameterList *TPL : VD->getTemplateParameterLists())
    AdvancePastTpl(TPL);
  if (const VarTemplateDecl *VTD = VD->getDescribedVarTemplate())
    AdvancePastTpl(VTD->getTemplateParameters());
  if (const auto *VTPS = dyn_cast<VarTemplatePartialSpecializationDecl>(VD))
    AdvancePastTpl(VTPS->getTemplateParameters());

  return utils::lexer::skipLeadingAttributesAndFriend(SrcBegin, SM, LangOpts,
                                                      /*SkipFriend=*/false);
}

InlineDeclCheck::InlineDeclCheck(StringRef Name, ClangTidyContext *Context)
    : ClangTidyCheck(Name, Context),
      AnnotateVariables(Options.get("AnnotateVariables", true)) {}

void InlineDeclCheck::storeOptions(ClangTidyOptions::OptionMap &Opts) {
  Options.store(Opts, "AnnotateVariables", AnnotateVariables);
}

void InlineDeclCheck::registerMatchers(MatchFinder *Finder) {
  Finder->addMatcher(functionDecl(unless(isImplicit()),
                                  unless(isInstantiated()), unless(isDeleted()),
                                  unless(cxxDeductionGuideDecl()))
                         .bind("func"),
                     this);
  if (AnnotateVariables) {
    Finder->addMatcher(
        varDecl(unless(isImplicit()), unless(isInstantiated())).bind("var"),
        this);
  }
}

void InlineDeclCheck::onEndOfTranslationUnit() {
  IncludeInserter.clear();
  VisitedLocations.clear();
}

void InlineDeclCheck::check(const MatchFinder::MatchResult &Result) {
  const SourceManager &SM = *Result.SourceManager;
  const LangOptions &LangOpts = Result.Context->getLangOpts();

  if (const auto *FD = Result.Nodes.getNodeAs<FunctionDecl>("func")) {
    checkFunction(FD, SM, LangOpts);
    return;
  }
  if (const auto *VD = Result.Nodes.getNodeAs<VarDecl>("var"))
    checkVariable(VD, SM, LangOpts);
}

void InlineDeclCheck::checkFunction(const FunctionDecl *FD,
                                    const SourceManager &SM,
                                    const LangOptions &LangOpts) {
  if (FD->isImplicit() || isa<CXXDeductionGuideDecl>(FD) || FD->isDeleted() ||
      FD->isPureVirtual() || FD->isMain() || FD->isTemplateInstantiation())
    return;

  if (const auto *MD = dyn_cast<CXXMethodDecl>(FD);
      MD && MD->getParent()->isLambda())
    return;

  const bool IsTemplateWithBody =
      (FD->getDescribedFunctionTemplate() != nullptr ||
       !FD->getTemplateParameterLists().empty()) &&
      FD->doesThisDeclarationHaveABody();
  if (!FD->isInlined() && !IsTemplateWithBody)
    return;

  const SourceLocation InsertLoc =
      utils::lexer::getFunctionDeclSpecStartLoc(FD, SM, LangOpts);
  if (!isEditableLocation(InsertLoc, SM) || InsertLoc.isMacroID())
    return;
  if (!utils::isSpellingLocInHeaderFile(InsertLoc, SM,
                                        getHeaderFileExtensions()))
    return;
  if (!VisitedLocations.insert(InsertLoc).second)
    return;

  SourceLocation NameStartLoc =
      FD->getQualifierLoc() ? SM.getFileLoc(FD->getQualifierLoc().getBeginLoc())
                            : SM.getFileLoc(FD->getLocation());
  if (NameStartLoc.isInvalid())
    NameStartLoc = SM.getFileLoc(FD->getEndLoc());

  const SpecifierScanResult Scan =
      scanDeclSpecifiers(InsertLoc, NameStartLoc, "LIBC_INLINE", SM, LangOpts);

  if (Scan.ExistingMacroLoc.isValid()) {
    if (Scan.ExistingMacroLoc == InsertLoc && Scan.InlineKwLoc.isInvalid())
      return;

    const std::optional<FixItHint> Inc = IncludeInserter.createIncludeInsertion(
        SM.getFileID(InsertLoc), AttributesHeader, SM);
    const auto Diag =
        diag(InsertLoc, "header function %0 should start with 'LIBC_INLINE' "
                        "without redundant 'inline'")
        << FD;
    if (Scan.ExistingMacroLoc != InsertLoc) {
      emitInsertionWithOptionalInclude(Diag, InsertLoc, "LIBC_INLINE ", Inc);
      Diag << FixItHint::CreateReplacement(
          getTokenAndTrailingHorizontalSpaceRange(Scan.ExistingMacroLoc, SM,
                                                  LangOpts),
          "");
    } else if (Inc) {
      Diag << *Inc;
    }
    if (Scan.InlineKwLoc.isValid()) {
      Diag << FixItHint::CreateReplacement(
          getTokenAndTrailingHorizontalSpaceRange(Scan.InlineKwLoc, SM,
                                                  LangOpts),
          "");
    }
    return;
  }

  const std::optional<FixItHint> Inc = IncludeInserter.createIncludeInsertion(
      SM.getFileID(InsertLoc), AttributesHeader, SM);

  const auto Diag =
      diag(InsertLoc, "header function %0 must be annotated with 'LIBC_INLINE'")
      << FD;
  if (Scan.InlineKwLoc.isValid()) {
    if (Scan.InlineKwLoc == InsertLoc) {
      if (Inc)
        Diag << *Inc;
      Diag << FixItHint::CreateReplacement(
          CharSourceRange::getTokenRange(Scan.InlineKwLoc, Scan.InlineKwLoc),
          "LIBC_INLINE");
    } else {
      // Place `LIBC_INLINE` at `InsertLoc` (before `static` / `constexpr`) so
      // upstream `llvmlibc-inline-function-decl` passes cleanly.
      emitInsertionWithOptionalInclude(Diag, InsertLoc, "LIBC_INLINE ", Inc);
      Diag << FixItHint::CreateReplacement(
          getTokenAndTrailingHorizontalSpaceRange(Scan.InlineKwLoc, SM,
                                                  LangOpts),
          "");
    }
  } else {
    emitInsertionWithOptionalInclude(Diag, InsertLoc, "LIBC_INLINE ", Inc);
  }
}

void InlineDeclCheck::checkVariable(const VarDecl *VD, const SourceManager &SM,
                                    const LangOptions &LangOpts) {
  if (VD->isImplicit() || isa<ImplicitParamDecl>(VD) ||
      isa<DecompositionDecl>(VD) || VD->isLocalVarDeclOrParm() ||
      clang::isTemplateInstantiation(VD->getTemplateSpecializationKind()))
    return;

  if (!VD->isInline() && !VD->isConstexpr())
    return;

  const SourceLocation VarStartLoc =
      getVariableInlineInsertLoc(VD, SM, LangOpts);
  if (!isEditableLocation(VarStartLoc, SM) || VarStartLoc.isMacroID())
    return;
  if (!utils::isSpellingLocInHeaderFile(VarStartLoc, SM,
                                        getHeaderFileExtensions()))
    return;
  if (!VisitedLocations.insert(VarStartLoc).second)
    return;

  SourceLocation NameStartLoc =
      VD->getQualifierLoc() ? SM.getFileLoc(VD->getQualifierLoc().getBeginLoc())
                            : SM.getFileLoc(VD->getLocation());
  if (NameStartLoc.isInvalid())
    NameStartLoc = SM.getFileLoc(VD->getEndLoc());

  const SpecifierScanResult Scan = scanDeclSpecifiers(
      VarStartLoc, NameStartLoc, "LIBC_INLINE_VAR", SM, LangOpts);

  if (Scan.ExistingMacroLoc.isValid()) {
    if (Scan.InlineKwLoc.isValid()) {
      diag(Scan.InlineKwLoc,
           "redundant 'inline' specifier alongside 'LIBC_INLINE_VAR' on %0")
          << VD
          << FixItHint::CreateReplacement(
                 getTokenAndTrailingHorizontalSpaceRange(Scan.InlineKwLoc, SM,
                                                         LangOpts),
                 "");
    }
    return;
  }

  const std::optional<FixItHint> Inc = IncludeInserter.createIncludeInsertion(
      SM.getFileID(VarStartLoc), AttributesHeader, SM);
  const SourceLocation DiagLoc = VarStartLoc;
  const auto Diag = diag(DiagLoc, "header variable %0 must be annotated with "
                                  "'LIBC_INLINE_VAR'")
                    << VD;
  if (Scan.InlineKwLoc.isValid()) {
    if (Inc)
      Diag << *Inc;
    Diag << FixItHint::CreateReplacement(
        CharSourceRange::getTokenRange(Scan.InlineKwLoc, Scan.InlineKwLoc),
        "LIBC_INLINE_VAR");
  } else if (VD->isStaticDataMember() && Scan.StaticKwLoc.isValid()) {
    SourceLocation AfterStatic = VarStartLoc;
    if (std::optional<Token> Next = utils::lexer::findNextTokenSkippingComments(
            Scan.StaticKwLoc, SM, LangOpts)) {
      AfterStatic = Next->getLocation();
    }
    emitInsertionWithOptionalInclude(Diag, AfterStatic, "LIBC_INLINE_VAR ",
                                     Inc);
  } else {
    emitInsertionWithOptionalInclude(Diag, VarStartLoc, "LIBC_INLINE_VAR ",
                                     Inc);
  }
}

} // namespace clang::tidy::llvmlibcmigrate
