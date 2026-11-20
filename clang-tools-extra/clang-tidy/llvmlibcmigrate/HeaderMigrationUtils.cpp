//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "HeaderMigrationUtils.h"

#include "../ClangTidyCheck.h"
#include "../ClangTidyDiagnosticConsumer.h"
#include "../utils/LexerUtils.h"
#include "LLVMLibcMigrateUtils.h"
#include "clang/AST/Decl.h"
#include "clang/AST/DeclCXX.h"
#include "clang/AST/DeclTemplate.h"
#include "clang/AST/Expr.h"
#include "clang/AST/RecursiveASTVisitor.h"
#include "clang/Basic/SourceManager.h"
#include "clang/Lex/Lexer.h"
#include "llvm/ADT/STLExtras.h"
#include "llvm/ADT/StringSet.h"
#include "llvm/ADT/StringSwitch.h"
#include <utility>

namespace clang::tidy::llvmlibcmigrate {

StringRef stripIncludeDelimiters(StringRef H, bool &ExplicitAngled) {
  H = H.trim();
  ExplicitAngled = false;
  if (H.consume_front("<") && H.consume_back(">"))
    ExplicitAngled = true;
  else if (H.consume_front("\"") && H.consume_back("\""))
    ExplicitAngled = false;
  return H;
}

SourceLocation getEditableSpellingLoc(SourceLocation Loc,
                                      const SourceManager &SM) {
  if (Loc.isInvalid())
    return {};
  while (Loc.isMacroID()) {
    if (SM.isMacroArgExpansion(Loc)) {
      Loc = SM.getImmediateSpellingLoc(Loc);
      continue;
    }
    const CharSourceRange ExpRange = SM.getImmediateExpansionRange(Loc);
    if (ExpRange.isCharRange()) {
      Loc = ExpRange.getBegin();
      continue;
    }
    return {};
  }
  return isEditableLocation(Loc, SM) ? Loc : SourceLocation();
}

bool isOffsetInIntervals(SourceLocation Loc, const SourceManager &SM,
                         llvm::ArrayRef<OffsetInterval> Intervals) {
  if (Loc.isInvalid() || Intervals.empty())
    return false;
  const std::pair<FileID, unsigned> Decomp =
      SM.getDecomposedLoc(SM.getFileLoc(Loc));
  const FileID FID = Decomp.first;
  const unsigned Off = Decomp.second;
  return llvm::any_of(Intervals, [FID, Off](const OffsetInterval &I) {
    return I.FID == FID && I.Begin <= Off && Off <= I.End;
  });
}

CharSourceRange getFullLineDeleteRange(SourceLocation HashLoc,
                                       SourceLocation EndLoc,
                                       const SourceManager &SM) {
  const auto [FID, HashOff] = SM.getDecomposedLoc(SM.getFileLoc(HashLoc));
  const auto [EndFID, EndOff] = SM.getDecomposedLoc(SM.getFileLoc(EndLoc));
  if (FID.isInvalid() || FID != EndFID)
    return {};
  bool Invalid = false;
  const StringRef Buf = SM.getBufferData(FID, &Invalid);
  if (Invalid)
    return {};
  const size_t PrevNL = Buf.rfind('\n', HashOff);
  const size_t LineStart = (PrevNL == StringRef::npos) ? 0 : (PrevNL + 1);
  const size_t NextNL = Buf.find('\n', EndOff);
  const size_t LineEnd =
      (NextNL == StringRef::npos) ? Buf.size() : (NextNL + 1);
  const SourceLocation FileStart = SM.getLocForStartOfFile(FID);
  return CharSourceRange::getCharRange(FileStart.getLocWithOffset(LineStart),
                                       FileStart.getLocWithOffset(LineEnd));
}

bool isStrippedGlobalCType(StringRef Name) {
  return llvm::StringSwitch<bool>(Name)
      .Cases({"size_t", "ptrdiff_t", "nullptr_t", "max_align_t", "va_list"},
             true)
      .Cases({"intptr_t", "uintptr_t", "intmax_t", "uintmax_t", "FILE"}, true)
      .Cases({"int8_t", "int16_t", "int32_t", "int64_t"}, true)
      .Cases({"uint8_t", "uint16_t", "uint32_t", "uint64_t"}, true)
      .Cases(
          {"int_least8_t", "int_least16_t", "int_least32_t", "int_least64_t"},
          true)
      .Cases({"uint_least8_t", "uint_least16_t", "uint_least32_t",
              "uint_least64_t"},
             true)
      .Cases({"int_fast8_t", "int_fast16_t", "int_fast32_t", "int_fast64_t"},
             true)
      .Cases(
          {"uint_fast8_t", "uint_fast16_t", "uint_fast32_t", "uint_fast64_t"},
          true)
      .Default(false);
}

std::optional<StringRef> mapMemoryOrderConstant(StringRef Name) {
  return llvm::StringSwitch<std::optional<StringRef>>(Name)
      .Case("memory_order_relaxed", "cpp::MemoryOrder::RELAXED")
      .Case("memory_order_consume", "cpp::MemoryOrder::CONSUME")
      .Case("memory_order_acquire", "cpp::MemoryOrder::ACQUIRE")
      .Case("memory_order_release", "cpp::MemoryOrder::RELEASE")
      .Case("memory_order_acq_rel", "cpp::MemoryOrder::ACQ_REL")
      .Case("memory_order_seq_cst", "cpp::MemoryOrder::SEQ_CST")
      .Default(std::nullopt);
}

std::optional<StringRef> mapScopedMemoryOrderEnumerator(StringRef Name) {
  return llvm::StringSwitch<std::optional<StringRef>>(Name)
      .Case("relaxed", "RELAXED")
      .Case("consume", "CONSUME")
      .Case("acquire", "ACQUIRE")
      .Case("release", "RELEASE")
      .Case("acq_rel", "ACQ_REL")
      .Case("seq_cst", "SEQ_CST")
      .Default(std::nullopt);
}

static std::string formatIncludeTarget(StringRef RawTarget) {
  bool IsAngled = false;
  const StringRef Clean = stripIncludeDelimiters(RawTarget, IsAngled);
  if (IsAngled)
    return ("<" + Clean + ">").str();
  return ("\"" + Clean + "\"").str();
}

static StringRef getCanonicalHeaderKey(StringRef RawTarget) {
  bool Dummy = false;
  return stripIncludeDelimiters(RawTarget, Dummy);
}

static bool scanInlineSpecifiersNeedsInsert(SourceLocation StartLoc,
                                            SourceLocation EndLoc,
                                            StringRef MacroName,
                                            bool RequireMacroAtStart,
                                            const SourceManager &SM,
                                            const LangOptions &LangOpts) {
  if (StartLoc.isInvalid() || EndLoc.isInvalid() ||
      SM.getFileID(StartLoc) != SM.getFileID(EndLoc))
    return false;

  SourceLocation ExistingMacroLoc;
  SourceLocation InlineKwLoc;
  SourceLocation Cur = StartLoc;
  while (Cur.isValid() && SM.isBeforeInTranslationUnit(Cur, EndLoc)) {
    Token Tok;
    if (Lexer::getRawToken(Cur, Tok, SM, LangOpts, /*IgnoreWhiteSpace=*/true))
      break;
    if (Tok.getLocation() == EndLoc ||
        SM.isBeforeInTranslationUnit(EndLoc, Tok.getLocation()))
      break;

    const bool IsInlineKw =
        Tok.is(tok::kw_inline) ||
        (Tok.is(tok::raw_identifier) && Tok.getRawIdentifier() == "inline");
    if (IsInlineKw && InlineKwLoc.isInvalid()) {
      InlineKwLoc = Tok.getLocation();
    } else if (Tok.is(tok::raw_identifier) &&
               Tok.getRawIdentifier() == MacroName &&
               ExistingMacroLoc.isInvalid()) {
      ExistingMacroLoc = Tok.getLocation();
    }

    const std::optional<Token> Next =
        utils::lexer::findNextTokenSkippingComments(Tok.getLocation(), SM,
                                                    LangOpts);
    if (!Next)
      break;
    Cur = Next->getLocation();
  }

  if (ExistingMacroLoc.isValid()) {
    if (RequireMacroAtStart)
      return !(ExistingMacroLoc == StartLoc && InlineKwLoc.isInvalid());
    return false;
  }
  return true;
}

static SourceLocation computeVarInlineStartLoc(const VarDecl *VD,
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
      if (const std::optional<Token> Next =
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

namespace {

class InlineDeclAttrFileCollector
    : public RecursiveASTVisitor<InlineDeclAttrFileCollector> {
public:
  InlineDeclAttrFileCollector(const SourceManager &SM,
                              const LangOptions &LangOpts,
                              const FileExtensionsSet &HeaderExts,
                              bool AnnotateVariables)
      : SM(SM), LangOpts(LangOpts), HeaderExts(HeaderExts),
        AnnotateVariables(AnnotateVariables) {}

  bool shouldVisitTemplateInstantiations() const { return false; }

  bool VisitFunctionDecl(FunctionDecl *FD) {
    if (FD->isImplicit() || isa<CXXDeductionGuideDecl>(FD) || FD->isDeleted() ||
        FD->isPureVirtual() || FD->isMain() || FD->isTemplateInstantiation())
      return true;
    if (const auto *MD = dyn_cast<CXXMethodDecl>(FD);
        MD && MD->getParent()->isLambda())
      return true;

    const bool IsTemplateWithBody =
        (FD->getDescribedFunctionTemplate() != nullptr ||
         !FD->getTemplateParameterLists().empty()) &&
        FD->doesThisDeclarationHaveABody();
    if (!FD->isInlined() && !IsTemplateWithBody)
      return true;

    const SourceLocation InsertLoc =
        utils::lexer::getFunctionDeclSpecStartLoc(FD, SM, LangOpts);
    if (!isEditableLocation(InsertLoc, SM) || InsertLoc.isMacroID() ||
        !utils::isSpellingLocInHeaderFile(InsertLoc, SM, HeaderExts))
      return true;

    SourceLocation NameStartLoc =
        FD->getQualifierLoc()
            ? SM.getFileLoc(FD->getQualifierLoc().getBeginLoc())
            : SM.getFileLoc(FD->getLocation());
    if (NameStartLoc.isInvalid())
      NameStartLoc = SM.getFileLoc(FD->getEndLoc());

    if (scanInlineSpecifiersNeedsInsert(InsertLoc, NameStartLoc, "LIBC_INLINE",
                                        /*RequireMacroAtStart=*/true, SM,
                                        LangOpts)) {
      FIDs.insert(SM.getFileID(InsertLoc));
    }
    return true;
  }

  bool VisitVarDecl(VarDecl *VD) {
    if (!AnnotateVariables)
      return true;
    if (VD->isImplicit() || isa<ImplicitParamDecl>(VD) ||
        isa<DecompositionDecl>(VD) || VD->isLocalVarDeclOrParm() ||
        clang::isTemplateInstantiation(VD->getTemplateSpecializationKind()))
      return true;
    if (!VD->isInline() && !VD->isConstexpr())
      return true;

    const SourceLocation VarStartLoc =
        computeVarInlineStartLoc(VD, SM, LangOpts);
    if (!isEditableLocation(VarStartLoc, SM) || VarStartLoc.isMacroID() ||
        !utils::isSpellingLocInHeaderFile(VarStartLoc, SM, HeaderExts))
      return true;

    SourceLocation NameStartLoc =
        VD->getQualifierLoc()
            ? SM.getFileLoc(VD->getQualifierLoc().getBeginLoc())
            : SM.getFileLoc(VD->getLocation());
    if (NameStartLoc.isInvalid())
      NameStartLoc = SM.getFileLoc(VD->getEndLoc());

    if (scanInlineSpecifiersNeedsInsert(
            VarStartLoc, NameStartLoc, "LIBC_INLINE_VAR",
            /*RequireMacroAtStart=*/false, SM, LangOpts)) {
      FIDs.insert(SM.getFileID(VarStartLoc));
    }
    return true;
  }

  llvm::DenseSet<FileID> FIDs;

private:
  const SourceManager &SM;
  const LangOptions &LangOpts;
  const FileExtensionsSet &HeaderExts;
  bool AnnotateVariables;
};

} // namespace

llvm::DenseSet<FileID> collectInlineDeclAttributesFiles(
    TranslationUnitDecl *TU, const SourceManager &SM,
    const LangOptions &LangOpts, const ClangTidyContext *TidyContext,
    const FileExtensionsSet &HeaderExts) {
  if (!TU || !TidyContext ||
      !TidyContext->isCheckEnabled("llvmlibcmigrate-inline-decl"))
    return {};

  bool AnnotateVariables = true;
  const auto &Opts = TidyContext->getOptions().CheckOptions;
  if (const auto It =
          Opts.find("llvmlibcmigrate-inline-decl.AnnotateVariables");
      It != Opts.end()) {
    const StringRef Val = StringRef(It->second.Value).trim();
    if (Val.equals_insensitive("false") || Val == "0")
      AnnotateVariables = false;
  }

  InlineDeclAttrFileCollector Collector(SM, LangOpts, HeaderExts,
                                        AnnotateVariables);
  Collector.TraverseDecl(TU);
  return std::move(Collector.FIDs);
}

void applyPlannedIncludeEdits(ClangTidyCheck &Check, FileID FID,
                              const SourceManager &SM,
                              llvm::ArrayRef<RecordedInclude> Includes,
                              llvm::ArrayRef<std::string> RequiredHeaders,
                              IncludeClassifierFn ClassifyInclude,
                              StringRef RemoveDiagMsg, StringRef ReplaceDiagMsg,
                              StringRef InsertDiagMsg,
                              bool AttributesHeaderProvidedExternally) {
  if (FID.isInvalid())
    return;
  bool Invalid = false;
  const StringRef Buffer = SM.getBufferData(FID, &Invalid);
  if (Invalid)
    return;
  const StringRef EOL = Buffer.detectEOL();

  llvm::StringSet<> PresentHeaders;
  if (AttributesHeaderProvidedExternally)
    PresentHeaders.insert("src/__support/macros/attributes.h");
  struct PlannedIncludeEdit {
    const RecordedInclude *Inc = nullptr;
    llvm::SmallVector<std::string, 3> Targets;
  };
  llvm::SmallVector<PlannedIncludeEdit, 8> PlannedEdits;

  for (const RecordedInclude &Inc : Includes) {
    llvm::SmallVector<std::string, 3> Targets;
    if (ClassifyInclude(Inc, Targets))
      PlannedEdits.push_back({&Inc, std::move(Targets)});
    else
      PresentHeaders.insert(Inc.FileName);
  }

  struct FinalIncludeEdit {
    const RecordedInclude *Inc = nullptr;
    llvm::SmallVector<std::string, 3> FilteredTargets;
  };
  llvm::SmallVector<FinalIncludeEdit, 8> FinalEdits;
  int LastNonEmptyEditIdx = -1;

  for (const PlannedIncludeEdit &Edit : PlannedEdits) {
    llvm::SmallVector<std::string, 3> Filtered;
    for (const std::string &T : Edit.Targets) {
      const StringRef Key = getCanonicalHeaderKey(T);
      if (!Key.empty() && PresentHeaders.insert(Key).second)
        Filtered.push_back(T);
    }
    if (!Filtered.empty())
      LastNonEmptyEditIdx = static_cast<int>(FinalEdits.size());
    FinalEdits.push_back({Edit.Inc, std::move(Filtered)});
  }

  llvm::SmallVector<std::string, 4> RemainingExtra;
  for (const std::string &Req : RequiredHeaders) {
    const StringRef Key = getCanonicalHeaderKey(Req);
    if (!Key.empty() && PresentHeaders.insert(Key).second)
      RemainingExtra.push_back(Req);
  }

  llvm::SmallVector<std::string, 4> TopInsertExtras;
  if (!RemainingExtra.empty() && LastNonEmptyEditIdx >= 0 &&
      !Buffer.contains("push_macro") && !Buffer.contains("__ASSEMBLER__")) {
    for (const std::string &Req : RemainingExtra)
      FinalEdits[LastNonEmptyEditIdx].FilteredTargets.push_back(Req);
  } else {
    TopInsertExtras.append(RemainingExtra.begin(), RemainingExtra.end());
  }

  for (const FinalIncludeEdit &Edit : FinalEdits) {
    const RecordedInclude &Inc = *Edit.Inc;
    if (Edit.FilteredTargets.empty()) {
      const CharSourceRange LineRange =
          getFullLineDeleteRange(Inc.HashLoc, Inc.FilenameRange.getEnd(), SM);
      if (LineRange.isValid()) {
        Check.diag(Inc.HashLoc, RemoveDiagMsg)
            << Inc.FileName << FixItHint::CreateReplacement(LineRange, "");
      }
      continue;
    }

    std::string ReplacementText = formatIncludeTarget(Edit.FilteredTargets[0]);
    for (size_t I = 1; I < Edit.FilteredTargets.size(); ++I) {
      ReplacementText += EOL;
      ReplacementText += "#include ";
      ReplacementText += formatIncludeTarget(Edit.FilteredTargets[I]);
    }

    Check.diag(Inc.HashLoc, ReplaceDiagMsg)
        << Inc.FileName
        << FixItHint::CreateReplacement(Inc.FilenameRange, ReplacementText);
  }

  if (!TopInsertExtras.empty()) {
    bool FirstIsAngled = false;
    const StringRef FirstClean =
        stripIncludeDelimiters(TopInsertExtras[0], FirstIsAngled);
    if (const std::optional<FixItHint> FirstHint =
            createCppIncludeInsertion(FID, FirstClean, SM, FirstIsAngled)) {
      std::string CombinedText = FirstHint->CodeToInsert;
      for (size_t I = 1; I < TopInsertExtras.size(); ++I) {
        CombinedText += "#include ";
        CombinedText += formatIncludeTarget(TopInsertExtras[I]);
        CombinedText += EOL;
      }
      const SourceLocation InsertLoc = FirstHint->RemoveRange.getBegin();
      Check.diag(InsertLoc, InsertDiagMsg)
          << FirstClean << FixItHint::CreateInsertion(InsertLoc, CombinedText);
    }
  }
}

} // namespace clang::tidy::llvmlibcmigrate
