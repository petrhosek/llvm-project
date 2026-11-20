//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "NamespaceCheck.h"

#include "../utils/FileExtensionsUtils.h"
#include "../utils/LexerUtils.h"
#include "clang/AST/ASTContext.h"
#include "clang/AST/Attr.h"
#include "clang/AST/Decl.h"
#include "clang/AST/DeclCXX.h"
#include "clang/AST/DeclTemplate.h"
#include "clang/AST/Expr.h"
#include "clang/AST/NestedNameSpecifier.h"
#include "clang/AST/RecursiveASTVisitor.h"
#include "clang/ASTMatchers/ASTMatchFinder.h"
#include "clang/Lex/Lexer.h"
#include "llvm/ADT/ArrayRef.h"
#include "llvm/ADT/DenseSet.h"
#include "llvm/ADT/StringSwitch.h"

using namespace clang::ast_matchers;

namespace clang::tidy::llvmlibcmigrate {

static constexpr StringRef ConfigHeader = "src/__support/macros/config.h";
static constexpr StringRef MacroUtilsHeader =
    "src/__support/macros/macro-utils.h";

static StringRef getFileEOL(FileID FID, const SourceManager &SM) {
  bool Invalid = false;
  const StringRef Buf = SM.getBufferData(FID, &Invalid);
  return Invalid ? "\n" : Buf.detectEOL();
}

static SourceLocation getEndOfLineLoc(SourceLocation Loc,
                                      const SourceManager &SM) {
  Loc = SM.getExpansionRange(Loc).getEnd();
  const auto [FID, Offset] = SM.getDecomposedLoc(Loc);
  bool Invalid = false;
  const StringRef Buf = SM.getBufferData(FID, &Invalid);
  if (Invalid)
    return Loc;
  size_t EOLPos = Buf.find_first_of("\r\n", Offset);
  if (EOLPos == StringRef::npos)
    EOLPos = Buf.size();
  return SM.getLocForStartOfFile(FID).getLocWithOffset(EOLPos);
}

static SourceLocation getStartOfLineLoc(SourceLocation Loc,
                                        const SourceManager &SM) {
  Loc = SM.getExpansionLoc(Loc);
  const auto [FID, Offset] = SM.getDecomposedLoc(Loc);
  bool Invalid = false;
  const StringRef Buf = SM.getBufferData(FID, &Invalid);
  if (Invalid)
    return Loc;
  size_t Pos = Offset;
  while (Pos > 0 && Buf[Pos - 1] != '\n')
    --Pos;
  return SM.getLocForStartOfFile(FID).getLocWithOffset(Pos);
}

static SourceLocation getDeclStatementEndLoc(const Decl *D,
                                             const SourceManager &SM,
                                             const LangOptions &LangOpts) {
  SourceLocation EndLoc = SM.getExpansionRange(D->getEndLoc()).getEnd();
  if (EndLoc.isInvalid())
    return EndLoc;
  if (D->hasAttrs()) {
    for (const Attr *A : D->attrs()) {
      if (A->isInherited() || A->isImplicit())
        continue;
      const SourceLocation AttrEnd =
          SM.getExpansionRange(A->getRange().getEnd()).getEnd();
      if (AttrEnd.isValid() && SM.getFileID(AttrEnd) == SM.getFileID(EndLoc) &&
          SM.isBeforeInTranslationUnit(EndLoc, AttrEnd)) {
        EndLoc = AttrEnd;
      }
    }
  }

  Token CurTok;
  if (!Lexer::getRawToken(EndLoc, CurTok, SM, LangOpts,
                          /*IgnoreWhiteSpace=*/true)) {
    if (CurTok.is(tok::semi))
      return Lexer::getLocForEndOfToken(CurTok.getLocation(), 0, SM, LangOpts);
    if (CurTok.is(tok::r_brace) &&
        (isa<FunctionDecl>(D) || isa<FunctionTemplateDecl>(D) ||
         isa<NamespaceDecl>(D) || isa<LinkageSpecDecl>(D))) {
      return Lexer::getLocForEndOfToken(CurTok.getLocation(), 0, SM, LangOpts);
    }
  }

  if (std::optional<Token> Next =
          utils::lexer::findNextTokenSkippingComments(EndLoc, SM, LangOpts)) {
    if (Next->is(tok::semi))
      return Lexer::getLocForEndOfToken(Next->getLocation(), 0, SM, LangOpts);
  }
  return Lexer::getLocForEndOfToken(EndLoc, 0, SM, LangOpts);
}

static bool hasPreprocessorDirectiveBetween(SourceLocation EndFirst,
                                            SourceLocation BeginSecond,
                                            const SourceManager &SM) {
  const auto [FID1, Off1] = SM.getDecomposedLoc(SM.getFileLoc(EndFirst));
  const auto [FID2, Off2] = SM.getDecomposedLoc(SM.getFileLoc(BeginSecond));
  if (FID1 != FID2 || Off2 <= Off1)
    return true;
  bool Invalid = false;
  const StringRef FullBuf = SM.getBufferData(FID1, &Invalid);
  if (Invalid)
    return true;
  const StringRef Slice = FullBuf.slice(Off1, Off2);
  size_t Pos = 0;
  while (Pos < Slice.size()) {
    const size_t NL = Slice.find('\n', Pos);
    const StringRef Line =
        (NL == StringRef::npos) ? Slice.substr(Pos) : Slice.slice(Pos, NL);
    if (Line.ltrim(" \t").starts_with("#"))
      return true;
    if (NL == StringRef::npos)
      break;
    Pos = NL + 1;
  }
  return false;
}

static bool hasPrecedingNoLintForImplNamespace(SourceLocation DeclLineStart,
                                               const SourceManager &SM) {
  const auto [FID, Offset] = SM.getDecomposedLoc(DeclLineStart);
  if (Offset == 0)
    return false;
  bool Invalid = false;
  const StringRef Buf = SM.getBufferData(FID, &Invalid);
  if (Invalid)
    return false;
  size_t EndPrev = Offset;
  if (EndPrev > 0 && Buf[EndPrev - 1] == '\n')
    --EndPrev;
  if (EndPrev > 0 && Buf[EndPrev - 1] == '\r')
    --EndPrev;
  size_t StartPrev = EndPrev;
  while (StartPrev > 0 && Buf[StartPrev - 1] != '\n')
    --StartPrev;
  const StringRef PrevLine = Buf.slice(StartPrev, EndPrev);
  return PrevLine.contains("NOLINT") &&
         PrevLine.contains("llvmlibc-implementation-in-namespace");
}

static bool isSemanticStdContext(const Decl *D) {
  for (const DeclContext *DC = D->getDeclContext(); DC; DC = DC->getParent())
    if (const auto *ND = dyn_cast<NamespaceDecl>(DC);
        ND && ND->isStdNamespace())
      return true;
  return false;
}

static bool isStdHashSpecializationAtTUScope(const Decl *D) {
  const auto *Spec = dyn_cast<ClassTemplateSpecializationDecl>(D);
  if (!Spec || !Spec->isThisDeclarationADefinition())
    return false;
  if (Spec->getSpecializationKind() == TSK_ImplicitInstantiation)
    return false;
  const ClassTemplateDecl *Tpl = Spec->getSpecializedTemplate();
  if (!Tpl || Tpl->getName() != "hash")
    return false;
  const auto *StdNS = dyn_cast<NamespaceDecl>(Tpl->getDeclContext());
  return StdNS && StdNS->isStdNamespace() && Spec->getQualifierLoc();
}

static bool isHiddenDeleteFileScopeAsm(const FileScopeAsmDecl *AsmD) {
  const auto *SL = dyn_cast_or_null<StringLiteral>(AsmD->getAsmStringExpr());
  if (!SL)
    return false;
  const StringRef Asm = SL->getString();
  return (Asm.contains(".hidden") || Asm.contains(".private_extern")) &&
         (Asm.contains("_Zdl") || Asm.contains("_Zda"));
}

static std::optional<StringRef>
getHiddenDeleteSuffix(const FileScopeAsmDecl *AsmD) {
  const auto *SL = dyn_cast_or_null<StringLiteral>(AsmD->getAsmStringExpr());
  if (!SL)
    return std::nullopt;
  StringRef Asm = SL->getString().trim();
  if (Asm.consume_front(".hidden")) {
    Asm = Asm.trim();
  } else if (Asm.consume_front(".private_extern")) {
    Asm = Asm.trim();
    if (Asm.starts_with("__Z"))
      Asm = Asm.drop_front(1);
  } else {
    return std::nullopt;
  }
  return llvm::StringSwitch<std::optional<StringRef>>(Asm)
      .Case("_ZdlPv", StringRef("delete"))
      .Cases({"_ZdlPvj", "_ZdlPvm", "_ZdlPvy"}, StringRef("delete_sized"))
      .Case("_ZdlPvSt11align_val_t", StringRef("delete_aligned"))
      .Cases({"_ZdlPvjSt11align_val_t", "_ZdlPvmSt11align_val_t",
              "_ZdlPvySt11align_val_t"},
             StringRef("delete_sized_aligned"))
      .Case("_ZdaPv", StringRef("delete_array"))
      .Cases({"_ZdaPvj", "_ZdaPvm", "_ZdaPvy"}, StringRef("delete_array_sized"))
      .Case("_ZdaPvSt11align_val_t", StringRef("delete_array_aligned"))
      .Cases({"_ZdaPvjSt11align_val_t", "_ZdaPvmSt11align_val_t",
              "_ZdaPvySt11align_val_t"},
             StringRef("delete_array_sized_aligned"))
      .Default(std::nullopt);
}

static void appendMergedIncludeText(std::string &Acc, StringRef Next,
                                    StringRef EOL) {
  if (Acc.empty()) {
    Acc.assign(Next.begin(), Next.end());
    return;
  }
  const std::string DoubleEOL = (EOL + EOL).str();
  if (StringRef(Acc).ends_with(DoubleEOL))
    Acc.resize(Acc.size() - EOL.size());
  if (Next.starts_with(EOL))
    Next = Next.drop_front(EOL.size());
  Acc.append(Next.begin(), Next.end());
}

static bool isDirectLibcNamespaceMember(const NamedDecl *ND) {
  if (!ND)
    return false;
  const auto *NS = dyn_cast<NamespaceDecl>(ND->getDeclContext());
  if (!NS || NS->isAnonymousNamespace())
    return false;
  const StringRef Name = NS->getName();
  return Name.starts_with("__llvm_libc") || Name == "LIBC_NAMESPACE" ||
         Name == "LIBC_NAMESPACE_DECL";
}

namespace {

class QualifierMigrationVisitor
    : public RecursiveASTVisitor<QualifierMigrationVisitor> {
public:
  QualifierMigrationVisitor(NamespaceCheck &Check, const SourceManager &SM,
                            const LangOptions &LangOpts,
                            const llvm::StringSet<> &MigratedNsSet,
                            const llvm::DenseSet<const Decl *> &WrappedTopDecls,
                            CppIncludeInserter &IncludeInserter)
      : Check(Check), SM(SM), LangOpts(LangOpts), MigratedNsSet(MigratedNsSet),
        WrappedTopDecls(WrappedTopDecls), IncludeInserter(IncludeInserter) {}

  bool shouldVisitTemplateInstantiations() const { return false; }

  bool TraverseDecl(Decl *D) {
    if (!D)
      return true;

    const bool PrevInLibcScope = InLibcScope;
    const bool PrevInGlobalAlloc = InGlobalAlloc;
    const bool PrevInWrappedTopDecl = InWrappedTopDecl;

    if (WrappedTopDecls.contains(D)) {
      InLibcScope = true;
      InWrappedTopDecl = true;
    } else if (const auto *ND = dyn_cast<NamespaceDecl>(D)) {
      if (!ND->isAnonymousNamespace()) {
        const StringRef Name = ND->getName();
        if (Name.starts_with("__llvm_libc") || Name == "LIBC_NAMESPACE" ||
            Name == "LIBC_NAMESPACE_DECL" || MigratedNsSet.contains(Name))
          InLibcScope = true;
      }
    } else if (isStdHashSpecializationAtTUScope(D)) {
      InLibcScope = true;
    } else if (isGlobalAllocationFunction(D)) {
      InGlobalAlloc = true;
      InLibcScope = false;
      InWrappedTopDecl = false;
    }

    const bool Res = RecursiveASTVisitor::TraverseDecl(D);
    InLibcScope = PrevInLibcScope;
    InGlobalAlloc = PrevInGlobalAlloc;
    InWrappedTopDecl = PrevInWrappedTopDecl;
    return Res;
  }

  bool VisitVarDecl(VarDecl *VD) {
    if (!InWrappedTopDecl || !VD || VD->getStorageClass() != SC_Extern ||
        VD->isThisDeclarationADefinition() != VarDecl::DeclarationOnly ||
        VD->isExternC() || VD->isInExternCContext())
      return true;
    const auto *LexNS = dyn_cast<NamespaceDecl>(VD->getLexicalDeclContext());
    if (!LexNS || LexNS->isAnonymousNamespace())
      return true;
    const auto *Asm = VD->getAttr<AsmLabelAttr>();
    if (!Asm || Asm->isInherited() || VD->hasAttr<VisibilityAttr>())
      return true;
    const SourceLocation InsertLoc = getEarliestDeclFileLoc(VD, SM);
    if (!isEditableLocation(InsertLoc, SM) || InsertLoc.isMacroID() ||
        !RewrittenLocs.insert(InsertLoc).second)
      return true;
    Check.diag(VD->getLocation(),
               "external ABI variable %0 with explicit asm label requires "
               "explicit visibility when enclosed within "
               "'LIBC_NAMESPACE_DECL'")
        << VD
        << FixItHint::CreateInsertion(InsertLoc,
                                      "[[gnu::visibility(\"protected\")]] ");
    return true;
  }

  bool TraverseNestedNameSpecifierLoc(NestedNameSpecifierLoc NNSLoc) {
    if (!NNSLoc)
      return true;

    const NestedNameSpecifier NNS = NNSLoc.getNestedNameSpecifier();
    if (NNS.getKind() == NestedNameSpecifier::Kind::Namespace) {
      auto [NSBase, PrefixLoc] = NNSLoc.castAsNamespaceAndPrefix();
      const NamespaceDecl *ND = NSBase ? NSBase->getNamespace() : nullptr;
      if (ND && MigratedNsSet.contains(ND->getName())) {
        const SourceLocation LocalBegin = NNSLoc.getLocalBeginLoc();
        if (isEditableLocation(LocalBegin, SM) && !LocalBegin.isMacroID()) {
          if (PrefixLoc && PrefixLoc.getNestedNameSpecifier().getKind() ==
                               NestedNameSpecifier::Kind::Global) {
            // Rewrite `::elfldltl::` -> `LIBC_NAMESPACE::elfldltl::`.
            const SourceLocation GlobalLoc = PrefixLoc.getLocalBeginLoc();
            if (isEditableLocation(GlobalLoc, SM) && !GlobalLoc.isMacroID() &&
                RewrittenLocs.insert(GlobalLoc).second) {
              const auto Diag =
                  Check.diag(
                      GlobalLoc,
                      "global qualifier on migrated namespace %0 must use "
                      "'LIBC_NAMESPACE::'")
                  << ND
                  << FixItHint::CreateReplacement(
                         CharSourceRange::getTokenRange(
                             PrefixLoc.getLocalSourceRange()),
                         "LIBC_NAMESPACE::");
              attachConfigIncludeIfNeeded(SM.getFileID(GlobalLoc), Diag);
            }
          } else if (!PrefixLoc && !InLibcScope) {
            // Qualify `trivial_allocator::` ->
            // `LIBC_NAMESPACE::trivial_allocator::` in global allocation
            // functions or other un-wrapped global contexts.
            if (RewrittenLocs.insert(LocalBegin).second) {
              const auto Diag =
                  Check.diag(LocalBegin, "reference to migrated namespace %0 "
                                         "at global scope must be "
                                         "qualified with 'LIBC_NAMESPACE::'")
                  << ND
                  << FixItHint::CreateInsertion(LocalBegin, "LIBC_NAMESPACE::");
              attachConfigIncludeIfNeeded(SM.getFileID(LocalBegin), Diag);
            }
          }
        }
      }
    }

    return RecursiveASTVisitor::TraverseNestedNameSpecifierLoc(NNSLoc);
  }

  bool VisitTagTypeLoc(TagTypeLoc TTL) {
    if (InGlobalAlloc && !InLibcScope && !TTL.getQualifierLoc()) {
      // If a global `operator new` / `operator delete` references a type
      // declared directly in `LIBC_NAMESPACE` without a qualifier (e.g.
      // `AllocChecker` after `fbl::` was stripped), prepend `LIBC_NAMESPACE::`.
      const TagDecl *TD = TTL.getDecl();
      const SourceLocation NameLoc = TTL.getNameLoc();
      if (isDirectLibcNamespaceMember(TD) && isEditableLocation(NameLoc, SM) &&
          !NameLoc.isMacroID() && !isPrecededByScopeColonColon(NameLoc) &&
          RewrittenLocs.insert(NameLoc).second) {
        const auto Diag =
            Check.diag(NameLoc, "reference to %0 in global allocation "
                                "function must be qualified "
                                "with 'LIBC_NAMESPACE::'")
            << TD << FixItHint::CreateInsertion(NameLoc, "LIBC_NAMESPACE::");
        attachConfigIncludeIfNeeded(SM.getFileID(NameLoc), Diag);
      }
    }
    return true;
  }

private:
  bool isPrecededByScopeColonColon(SourceLocation Loc) const {
    std::optional<Token> Prev =
        utils::lexer::getPreviousToken(Loc, SM, LangOpts);
    return Prev && Prev->is(tok::coloncolon);
  }

  void attachConfigIncludeIfNeeded(FileID FID, const DiagnosticBuilder &Diag) {
    if (std::optional<FixItHint> Inc =
            IncludeInserter.createIncludeInsertion(FID, ConfigHeader, SM))
      Diag << *Inc;
  }

  NamespaceCheck &Check;
  const SourceManager &SM;
  const LangOptions &LangOpts;
  const llvm::StringSet<> &MigratedNsSet;
  const llvm::DenseSet<const Decl *> &WrappedTopDecls;
  CppIncludeInserter &IncludeInserter;
  llvm::DenseSet<SourceLocation> RewrittenLocs;
  bool InLibcScope = false;
  bool InGlobalAlloc = false;
  bool InWrappedTopDecl = false;
};

} // namespace

NamespaceCheck::NamespaceCheck(StringRef Name, ClangTidyContext *Context)
    : ClangTidyCheck(Name, Context),
      MigratedNamespacesOpt(Options.get("MigratedNamespaces", "")),
      NormalizeLibcNamespace(Options.get("NormalizeLibcNamespace", true)),
      WrapFileScopeDecls(Options.get("WrapFileScopeDecls", true)) {
  for (const std::string &NS : parseListOption(MigratedNamespacesOpt))
    MigratedNsSet.insert(NS);
}

void NamespaceCheck::storeOptions(ClangTidyOptions::OptionMap &Opts) {
  Options.store(Opts, "MigratedNamespaces", MigratedNamespacesOpt);
  Options.store(Opts, "NormalizeLibcNamespace", NormalizeLibcNamespace);
  Options.store(Opts, "WrapFileScopeDecls", WrapFileScopeDecls);
}

void NamespaceCheck::registerMatchers(MatchFinder *Finder) {
  Finder->addMatcher(translationUnitDecl().bind("tu"), this);
}

void NamespaceCheck::onEndOfTranslationUnit() { IncludeInserter.clear(); }

void NamespaceCheck::check(const MatchFinder::MatchResult &Result) {
  const auto *TU = Result.Nodes.getNodeAs<TranslationUnitDecl>("tu");
  if (!TU)
    return;

  const SourceManager &SM = *Result.SourceManager;
  const LangOptions &LangOpts = Result.Context->getLangOpts();

  llvm::DenseSet<FileID> FilesNeedingMacroUtils;
  for (const Decl *D : TU->decls()) {
    if (const auto *AsmD = dyn_cast_or_null<FileScopeAsmDecl>(D);
        AsmD && isHiddenDeleteFileScopeAsm(AsmD) &&
        getHiddenDeleteSuffix(AsmD).has_value()) {
      const SourceLocation Loc = getEarliestDeclFileLoc(AsmD, SM);
      if (isEditableLocation(Loc, SM))
        FilesNeedingMacroUtils.insert(SM.getFileID(Loc));
    }
  }

  const StringRef ConfigOnlyHeaders[] = {ConfigHeader};
  const StringRef ConfigAndMacroHeaders[] = {ConfigHeader, MacroUtilsHeader};
  const auto GetRequiredHeaders = [&](FileID FID) -> llvm::ArrayRef<StringRef> {
    if (FilesNeedingMacroUtils.contains(FID))
      return ConfigAndMacroHeaders;
    return ConfigOnlyHeaders;
  };

  const auto EmitRangeReplacementWithIncludes =
      [&](FileID FID, const DiagnosticBuilder &Diag, CharSourceRange Range,
          StringRef ReplacementText, llvm::ArrayRef<StringRef> Headers) {
        const StringRef EOL = getFileEOL(FID, SM);
        std::string Prefix;
        std::optional<SourceLocation> PendingIncLoc;
        std::string PendingIncText;
        const bool IsZeroLengthInsert =
            !Range.isTokenRange() && Range.getBegin() == Range.getEnd();
        for (StringRef H : Headers) {
          const std::optional<FixItHint> Inc =
              IncludeInserter.createIncludeInsertion(FID, H, SM);
          if (!Inc)
            continue;
          const SourceLocation IncLoc = Inc->RemoveRange.getBegin();
          if (IncLoc == Range.getBegin() &&
              Inc->RemoveRange.getEnd() == Range.getBegin()) {
            appendMergedIncludeText(Prefix, Inc->CodeToInsert, EOL);
          } else if (PendingIncLoc && *PendingIncLoc == IncLoc) {
            appendMergedIncludeText(PendingIncText, Inc->CodeToInsert, EOL);
          } else {
            if (PendingIncLoc)
              Diag << FixItHint::CreateInsertion(*PendingIncLoc,
                                                 PendingIncText);
            PendingIncLoc = IncLoc;
            PendingIncText = Inc->CodeToInsert;
          }
        }
        if (PendingIncLoc)
          Diag << FixItHint::CreateInsertion(*PendingIncLoc, PendingIncText);
        if (IsZeroLengthInsert) {
          Diag << FixItHint::CreateInsertion(Range.getBegin(),
                                             (Prefix + ReplacementText).str());
        } else {
          Diag << FixItHint::CreateReplacement(
              Range, (Prefix + ReplacementText).str());
        }
      };

  const auto AttachConfigInclude = [&](FileID FID,
                                       const DiagnosticBuilder &Diag) {
    const StringRef EOL = getFileEOL(FID, SM);
    std::optional<SourceLocation> PendingIncLoc;
    std::string PendingIncText;
    for (StringRef H : GetRequiredHeaders(FID)) {
      const std::optional<FixItHint> Inc =
          IncludeInserter.createIncludeInsertion(FID, H, SM);
      if (!Inc)
        continue;
      const SourceLocation IncLoc = Inc->RemoveRange.getBegin();
      if (PendingIncLoc && *PendingIncLoc == IncLoc) {
        appendMergedIncludeText(PendingIncText, Inc->CodeToInsert, EOL);
      } else {
        if (PendingIncLoc)
          Diag << FixItHint::CreateInsertion(*PendingIncLoc, PendingIncText);
        PendingIncLoc = IncLoc;
        PendingIncText = Inc->CodeToInsert;
      }
    }
    if (PendingIncLoc)
      Diag << FixItHint::CreateInsertion(*PendingIncLoc, PendingIncText);
  };

  const auto EmitOpenInsertWithConfigInclude =
      [&](FileID FID, const DiagnosticBuilder &Diag, SourceLocation OpenLoc,
          StringRef OpenText) {
        EmitRangeReplacementWithIncludes(
            FID, Diag, CharSourceRange::getCharRange(OpenLoc, OpenLoc),
            OpenText, GetRequiredHeaders(FID));
      };

  llvm::DenseSet<const Decl *> WrappedTopDecls;
  llvm::SmallVector<const Decl *, 8> PendingMainFileGroup;
  llvm::SmallVector<const FileScopeAsmDecl *, 12> PendingHiddenDeleteAsms;

  const auto FlushMainFileGroup = [&]() {
    if (PendingMainFileGroup.empty())
      return;
    const Decl *First = PendingMainFileGroup.front();
    const Decl *Last = PendingMainFileGroup.back();
    const SourceLocation EarliestFirst = getEarliestDeclFileLoc(First, SM);
    const SourceLocation InsertOpenLoc = getStartOfLineLoc(EarliestFirst, SM);
    const SourceLocation LastStmtEnd =
        getDeclStatementEndLoc(Last, SM, LangOpts);
    const SourceLocation InsertCloseLoc = getEndOfLineLoc(LastStmtEnd, SM);
    const FileID FID = SM.getFileID(InsertOpenLoc);
    const StringRef EOL = getFileEOL(FID, SM);

    const auto Diag =
        diag(EarliestFirst, "file-scope declaration must be enclosed within "
                            "'LIBC_NAMESPACE_DECL'");
    EmitOpenInsertWithConfigInclude(
        FID, Diag, InsertOpenLoc,
        ("namespace LIBC_NAMESPACE_DECL {" + EOL).str());
    Diag << FixItHint::CreateInsertion(
        InsertCloseLoc, (EOL + "} // namespace LIBC_NAMESPACE_DECL").str());
    PendingMainFileGroup.clear();
  };

  const auto FlushHiddenDeleteAsmGroup = [&]() {
    if (PendingHiddenDeleteAsms.empty())
      return;
    const FileScopeAsmDecl *First = PendingHiddenDeleteAsms.front();
    const FileScopeAsmDecl *Last = PendingHiddenDeleteAsms.back();
    const SourceLocation EarliestFirst = getEarliestDeclFileLoc(First, SM);
    const SourceLocation BlockStart = getStartOfLineLoc(EarliestFirst, SM);
    const SourceLocation BlockEnd =
        getEndOfLineLoc(getDeclStatementEndLoc(Last, SM, LangOpts), SM);
    const FileID FID = SM.getFileID(BlockStart);
    const StringRef EOL = getFileEOL(FID, SM);

    llvm::SmallVector<StringRef, 8> Suffixes;
    llvm::StringSet<> SeenSuffixes;
    for (const FileScopeAsmDecl *AsmD : PendingHiddenDeleteAsms) {
      if (std::optional<StringRef> Suffix = getHiddenDeleteSuffix(AsmD)) {
        if (SeenSuffixes.insert(*Suffix).second)
          Suffixes.push_back(*Suffix);
      }
    }
    PendingHiddenDeleteAsms.clear();

    if (!Suffixes.empty()) {
      std::string Replacement;
      Replacement.reserve((Suffixes.size() * 140) + 128);
      Replacement.append("namespace LIBC_NAMESPACE_DECL {");
      Replacement.append(EOL);
      Replacement.append("#if defined(__ELF__)");
      Replacement.append(EOL);
      for (StringRef Suffix : Suffixes) {
        Replacement.append(
            R"(__asm__(".hidden " LLVM_LIBC_STRINGIFY(LIBC_NAMESPACE) "_)");
        Replacement.append(Suffix);
        Replacement.append("\");");
        Replacement.append(EOL);
      }
      Replacement.append("#elif defined(__MACH__)");
      Replacement.append(EOL);
      for (StringRef Suffix : Suffixes) {
        Replacement.append(
            R"(__asm__(".private_extern _" LLVM_LIBC_STRINGIFY(LIBC_NAMESPACE) "_)");
        Replacement.append(Suffix);
        Replacement.append("\");");
        Replacement.append(EOL);
      }
      Replacement.append("#endif");
      Replacement.append(EOL);
      Replacement.append("} // namespace LIBC_NAMESPACE_DECL");

      const auto Diag =
          diag(EarliestFirst,
               "hidden visibility asm directives for global operator delete "
               "must target 'LIBC_NAMESPACE'-renamed symbols");
      const StringRef RequiredHeaders[] = {ConfigHeader, MacroUtilsHeader};
      EmitRangeReplacementWithIncludes(
          FID, Diag, CharSourceRange::getCharRange(BlockStart, BlockEnd),
          Replacement, RequiredHeaders);
      return;
    }

    const auto [AsmFID, EndOff] = SM.getDecomposedLoc(BlockEnd);
    bool Invalid = false;
    const StringRef Buf = SM.getBufferData(AsmFID, &Invalid);
    if (Invalid)
      return;
    size_t CutOff = EndOff;
    if (CutOff < Buf.size() && Buf[CutOff] == '\r')
      ++CutOff;
    if (CutOff < Buf.size() && Buf[CutOff] == '\n')
      ++CutOff;
    const SourceLocation CutLoc =
        SM.getLocForStartOfFile(AsmFID).getLocWithOffset(CutOff);
    diag(EarliestFirst,
         "obsolete hidden visibility asm directive for global operator "
         "delete should be removed")
        << FixItHint::CreateReplacement(
               CharSourceRange::getCharRange(BlockStart, CutLoc), "");
  };

  const FileID MainFID = SM.getMainFileID();
  const bool MainFileIsHeader = utils::isSpellingLocInHeaderFile(
      SM.getLocForStartOfFile(MainFID), SM, getHeaderFileExtensions());

  for (const Decl *D : TU->decls()) {
    if (!D || D->isImplicit() || isa<EmptyDecl>(D) ||
        isa<PragmaCommentDecl>(D) || isa<PragmaDetectMismatchDecl>(D))
      continue;

    const SourceLocation EarliestLoc = getEarliestDeclFileLoc(D, SM);
    if (!isEditableLocation(EarliestLoc, SM))
      continue;

    const FileID FID = SM.getFileID(EarliestLoc);
    const StringRef EOL = getFileEOL(FID, SM);
    const bool InNonHeaderMainFile = (FID == MainFID && !MainFileIsHeader);

    if (!PendingHiddenDeleteAsms.empty()) {
      const auto *AsmD = dyn_cast<FileScopeAsmDecl>(D);
      const bool IsHiddenDelete = AsmD && isHiddenDeleteFileScopeAsm(AsmD);
      const SourceLocation PrevEnd =
          getDeclStatementEndLoc(PendingHiddenDeleteAsms.back(), SM, LangOpts);
      if (!IsHiddenDelete ||
          SM.getFileID(getEarliestDeclFileLoc(PendingHiddenDeleteAsms.back(),
                                              SM)) != FID ||
          hasPreprocessorDirectiveBetween(PrevEnd, EarliestLoc, SM)) {
        FlushHiddenDeleteAsmGroup();
      }
    }

    // If we have a pending main-file group and this declaration is either in a
    // different file or separated by a preprocessor directive, flush first.
    if (!PendingMainFileGroup.empty()) {
      const Decl *Prev = PendingMainFileGroup.back();
      const SourceLocation PrevEnd = getDeclStatementEndLoc(Prev, SM, LangOpts);
      if (!InNonHeaderMainFile ||
          hasPreprocessorDirectiveBetween(PrevEnd, EarliestLoc, SM)) {
        FlushMainFileGroup();
      }
    }

    // 1 & 2. Top-level NamespaceDecl handling.
    if (const auto *ND = dyn_cast<NamespaceDecl>(D)) {
      if (ND->isNested())
        continue;

      if (ND->isAnonymousNamespace()) {
        if (WrapFileScopeDecls && InNonHeaderMainFile) {
          WrappedTopDecls.insert(D);
          PendingMainFileGroup.push_back(D);
        }
        continue;
      }

      const SourceLocation NameExpLoc = SM.getExpansionLoc(ND->getLocation());
      const StringRef WrittenName = Lexer::getSourceText(
          CharSourceRange::getTokenRange(NameExpLoc, NameExpLoc), SM, LangOpts);

      if (WrittenName == "LIBC_NAMESPACE_DECL") {
        FlushMainFileGroup();
        continue;
      }

      if (NormalizeLibcNamespace &&
          (WrittenName == "LIBC_NAMESPACE" ||
           ND->getName().starts_with("__llvm_libc"))) {
        FlushMainFileGroup();
        const SourceLocation NsBeginLoc = SM.getFileLoc(ND->getBeginLoc());
        const SourceLocation RBraceLoc = SM.getFileLoc(ND->getRBraceLoc());
        if (NsBeginLoc.isInvalid() || RBraceLoc.isInvalid())
          continue;
        WrappedTopDecls.insert(D);

        std::optional<Token> AfterName =
            utils::lexer::findNextTokenSkippingComments(NameExpLoc, SM,
                                                        LangOpts);
        if (AfterName && AfterName->is(tok::coloncolon)) {
          // C++17 `namespace LIBC_NAMESPACE::ld::abi { ... }`: attributes are
          // ill-formed in nested `namespace [[attr]] A::B`, so expand into
          // `namespace LIBC_NAMESPACE_DECL { namespace ld::abi { ... } }`.
          const SourceLocation ColonColonEnd = Lexer::getLocForEndOfToken(
              AfterName->getLocation(), 0, SM, LangOpts);
          const SourceLocation CloseLineEnd = getEndOfLineLoc(RBraceLoc, SM);
          const auto Diag =
              diag(NameExpLoc,
                   "namespace 'LIBC_NAMESPACE' must use 'LIBC_NAMESPACE_DECL'")
              << FixItHint::CreateReplacement(
                     CharSourceRange::getCharRange(NsBeginLoc, ColonColonEnd),
                     ("namespace LIBC_NAMESPACE_DECL {" + EOL + "namespace ")
                         .str());

          const StringRef Trailing = Lexer::getSourceText(
              CharSourceRange::getCharRange(RBraceLoc, CloseLineEnd), SM,
              LangOpts);
          if (Trailing.contains("LIBC_NAMESPACE::")) {
            std::string UpdatedTrailing = Trailing.str();
            const size_t Pos = UpdatedTrailing.find("LIBC_NAMESPACE::");
            UpdatedTrailing.erase(Pos, StringRef("LIBC_NAMESPACE::").size());
            UpdatedTrailing.append(EOL);
            UpdatedTrailing.append("} // namespace LIBC_NAMESPACE_DECL");
            Diag << FixItHint::CreateReplacement(
                CharSourceRange::getCharRange(RBraceLoc, CloseLineEnd),
                UpdatedTrailing);
          } else {
            Diag << FixItHint::CreateInsertion(
                CloseLineEnd,
                (EOL + "} // namespace LIBC_NAMESPACE_DECL").str());
          }
          AttachConfigInclude(FID, Diag);
        } else {
          const SourceLocation NameEnd =
              Lexer::getLocForEndOfToken(NameExpLoc, 0, SM, LangOpts);
          const auto Diag =
              diag(NameExpLoc,
                   "namespace 'LIBC_NAMESPACE' must use 'LIBC_NAMESPACE_DECL'")
              << FixItHint::CreateReplacement(
                     CharSourceRange::getCharRange(NsBeginLoc, NameEnd),
                     "namespace LIBC_NAMESPACE_DECL");

          // Update trailing `// namespace LIBC_NAMESPACE` comment if present.
          const SourceLocation CloseEnd = getEndOfLineLoc(RBraceLoc, SM);
          const StringRef Trailing = Lexer::getSourceText(
              CharSourceRange::getCharRange(RBraceLoc, CloseEnd), SM, LangOpts);
          if (Trailing.contains("LIBC_NAMESPACE") &&
              !Trailing.contains("LIBC_NAMESPACE_DECL")) {
            std::string UpdatedTrailing = Trailing.str();
            const size_t Pos = UpdatedTrailing.find("LIBC_NAMESPACE");
            UpdatedTrailing.replace(Pos, StringRef("LIBC_NAMESPACE").size(),
                                    "LIBC_NAMESPACE_DECL");
            Diag << FixItHint::CreateReplacement(
                CharSourceRange::getCharRange(RBraceLoc, CloseEnd),
                UpdatedTrailing);
          }
          AttachConfigInclude(FID, Diag);
        }
        continue;
      }

      if (MigratedNsSet.contains(ND->getName())) {
        FlushMainFileGroup();
        const SourceLocation NsBeginLoc = SM.getFileLoc(ND->getBeginLoc());
        const SourceLocation RBraceLoc = SM.getFileLoc(ND->getRBraceLoc());
        if (NsBeginLoc.isInvalid() || RBraceLoc.isInvalid())
          continue;

        const SourceLocation CloseLineEnd = getEndOfLineLoc(RBraceLoc, SM);
        WrappedTopDecls.insert(D);
        const auto Diag =
            diag(NsBeginLoc,
                 "namespace %0 must be enclosed within 'LIBC_NAMESPACE_DECL'")
            << ND;
        EmitOpenInsertWithConfigInclude(
            FID, Diag, NsBeginLoc,
            ("namespace LIBC_NAMESPACE_DECL {" + EOL).str());
        Diag << FixItHint::CreateInsertion(
            CloseLineEnd, (EOL + "} // namespace LIBC_NAMESPACE_DECL").str());
        continue;
      }

      // Any other named namespace (such as `namespace std`) is left untouched.
      FlushMainFileGroup();
      continue;
    }

    // 3. Explicit or partial specialization of `::std::hash` at TU scope.
    if (isStdHashSpecializationAtTUScope(D)) {
      FlushMainFileGroup();
      const auto *Spec = cast<ClassTemplateSpecializationDecl>(D);
      SourceLocation SpecStartLoc =
          SM.getFileLoc(Spec->getTemplateKeywordLoc());
      if (const auto *Partial =
              dyn_cast<ClassTemplatePartialSpecializationDecl>(Spec)) {
        SpecStartLoc =
            SM.getFileLoc(Partial->getTemplateParameters()->getTemplateLoc());
      }
      if (SpecStartLoc.isInvalid())
        SpecStartLoc = EarliestLoc;

      const NestedNameSpecifierLoc QLoc = Spec->getQualifierLoc();
      const SourceLocation SpecEndLoc =
          getEndOfLineLoc(getDeclStatementEndLoc(Spec, SM, LangOpts), SM);

      WrappedTopDecls.insert(D);
      const auto Diag = diag(Spec->getLocation(),
                             "'std::hash' specialization must be migrated to "
                             "'LIBC_NAMESPACE_DECL::cpp::hash'");
      EmitOpenInsertWithConfigInclude(
          FID, Diag, SpecStartLoc,
          ("namespace LIBC_NAMESPACE_DECL {" + EOL + "namespace cpp {" + EOL)
              .str());
      if (QLoc) {
        Diag << FixItHint::CreateReplacement(
            CharSourceRange::getTokenRange(QLoc.getBeginLoc(),
                                           QLoc.getEndLoc()),
            "");
      }
      Diag << FixItHint::CreateInsertion(SpecEndLoc,
                                         (EOL + "} // namespace cpp" + EOL +
                                          "} // namespace LIBC_NAMESPACE_DECL")
                                             .str());
      continue;
    }

    // 4. Global `operator new` / `operator delete` must stay in the global
    // namespace ([basic.stc.dynamic.allocation]/1).
    if (isGlobalAllocationFunction(D)) {
      FlushMainFileGroup();
      const auto *FD = dyn_cast<FunctionDecl>(D);
      if (const auto *FTD = dyn_cast<FunctionTemplateDecl>(D))
        FD = FTD->getTemplatedDecl();

      if (InNonHeaderMainFile && FD && FD->doesThisDeclarationHaveABody()) {
        const SourceLocation LineStart = getStartOfLineLoc(EarliestLoc, SM);
        if (!hasPrecedingNoLintForImplNamespace(LineStart, SM)) {
          diag(FD->getLocation(),
               "global allocation function %0 requires a NOLINT suppression "
               "for 'llvmlibc-implementation-in-namespace'")
              << FD
              << FixItHint::CreateInsertion(
                     LineStart,
                     ("// "
                      "NOLINTNEXTLINE(llvmlibc-implementation-in-namespace)" +
                      EOL)
                         .str());
        }
      }
      continue;
    }

    // 5. Rewrite file-scope `.hidden _Zdl...` / `.hidden _Zda...` asm
    // directives (`stub-delete.cc`) to target `LIBC_NAMESPACE`-renamed
    // replacement `operator delete` symbols inside `LIBC_NAMESPACE_DECL`.
    if (const auto *AsmD = dyn_cast<FileScopeAsmDecl>(D);
        AsmD && isHiddenDeleteFileScopeAsm(AsmD)) {
      FlushMainFileGroup();
      PendingHiddenDeleteAsms.push_back(AsmD);
      continue;
    }

    // 6. Never wrap out-of-line `std::*` definitions inside
    // `LIBC_NAMESPACE_DECL`.
    if (isSemanticStdContext(D)) {
      FlushMainFileGroup();
      continue;
    }

    // 7. Wrap remaining file-scope declarations in non-header main `.cpp`/`.cc`
    // files.
    if (WrapFileScopeDecls && InNonHeaderMainFile) {
      WrappedTopDecls.insert(D);
      PendingMainFileGroup.push_back(D);
    }
  }

  FlushHiddenDeleteAsmGroup();
  FlushMainFileGroup();

  // Traverse AST expressions and TypeLocs for `::migrated_ns::` and global
  // allocation function qualifications.
  QualifierMigrationVisitor Visitor(*this, SM, LangOpts, MigratedNsSet,
                                    WrappedTopDecls, IncludeInserter);
  Visitor.TraverseDecl(Result.Context->getTranslationUnitDecl());
}

} // namespace clang::tidy::llvmlibcmigrate
