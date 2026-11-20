//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "FuchsiaApiCheck.h"

#include "../utils/LexerUtils.h"
#include "HeaderMigrationUtils.h"
#include "LLVMLibcMigrateUtils.h"
#include "clang/AST/ASTContext.h"
#include "clang/AST/ASTTypeTraits.h"
#include "clang/AST/Attr.h"
#include "clang/AST/Decl.h"
#include "clang/AST/DeclCXX.h"
#include "clang/AST/DeclTemplate.h"
#include "clang/AST/Expr.h"
#include "clang/AST/ExprCXX.h"
#include "clang/AST/NestedNameSpecifier.h"
#include "clang/AST/ParentMapContext.h"
#include "clang/AST/RecursiveASTVisitor.h"
#include "clang/AST/TypeLoc.h"
#include "clang/ASTMatchers/ASTMatchFinder.h"
#include "clang/ASTMatchers/ASTMatchers.h"
#include "clang/Lex/Lexer.h"
#include "clang/Lex/PPCallbacks.h"
#include "clang/Lex/Preprocessor.h"
#include "llvm/ADT/DenseSet.h"
#include "llvm/ADT/STLExtras.h"
#include "llvm/ADT/SmallString.h"
#include "llvm/ADT/StringSwitch.h"
#include "llvm/Support/Path.h"
#include <algorithm>

using namespace clang::ast_matchers;

namespace clang::tidy::llvmlibcmigrate {

static bool isInNamedTopNamespace(const Decl *D, StringRef TargetNS) {
  if (!D)
    return false;
  for (const DeclContext *DC = D->getDeclContext(); DC; DC = DC->getParent()) {
    if (const auto *ND = dyn_cast<NamespaceDecl>(DC)) {
      if (ND->isInline())
        continue;
      const DeclContext *Parent = ND->getParent();
      if (Parent && Parent->getRedeclContext()->isTranslationUnit() &&
          ND->getName() == TargetNS)
        return true;
    }
  }
  return false;
}

static bool isInEnclosingNamespaceNamed(const Decl *D, StringRef TargetNS) {
  if (!D)
    return false;
  for (const DeclContext *DC = D->getDeclContext(); DC; DC = DC->getParent())
    if (const auto *ND = dyn_cast<NamespaceDecl>(DC);
        ND && !ND->isInline() && ND->getName() == TargetNS)
      return true;
  return false;
}

static bool isInPrintfCoreNamespace(const Decl *D) {
  if (!D)
    return false;
  for (const DeclContext *DC = D->getDeclContext(); DC; DC = DC->getParent())
    if (const auto *ND = dyn_cast<NamespaceDecl>(DC);
        ND && ND->getName() == "printf_core")
      return true;
  return false;
}

static bool isFitResultTemplate(TemplateName TN) {
  const TemplateDecl *TD = TN.getAsTemplateDecl();
  return TD && TD->getName() == "result" && isInNamedTopNamespace(TD, "fit");
}

static bool isFblIntrusiveSymbol(StringRef Name) {
  return llvm::StringSwitch<bool>(Name)
      .Cases({"DoublyLinkedList", "DoublyLinkedListable", "SinglyLinkedList",
              "SinglyLinkedListable"},
             true)
      .Cases({"NodeState", "DefaultObjectTag", "SizeOrder"}, true)
      .Default(false);
}

static std::optional<std::pair<StringRef, StringRef>>
classifyFuchsiaMacro(StringRef MacroName) {
  if (MacroName == "ZX_ASSERT" || MacroName == "ZX_DEBUG_ASSERT")
    return std::pair<StringRef, StringRef>("LIBC_ASSERT",
                                           "src/__support/libc_assert.h");

  const StringRef Mapped =
      llvm::StringSwitch<StringRef>(MacroName)
          .Case("__CONSTINIT", "LIBC_CONSTINIT")
          .Case("__NO_UNIQUE_ADDRESS", "LIBC_NO_UNIQUE_ADDRESS")
          .Case("__EXPORT", "LIBC_DL_EXPORT")
          .Case("__TA_CAPABILITY", "LIBC_TA_CAPABILITY")
          .Case("__TA_SCOPED_CAPABILITY", "LIBC_TA_SCOPED_CAPABILITY")
          .Case("__TA_GUARDED", "LIBC_TA_GUARDED")
          .Case("__TA_PT_GUARDED", "LIBC_TA_PT_GUARDED")
          .Case("__TA_ACQUIRE", "LIBC_TA_ACQUIRE")
          .Case("__TA_ACQUIRE_SHARED", "LIBC_TA_ACQUIRE_SHARED")
          .Case("__TA_TRY_ACQUIRE", "LIBC_TA_TRY_ACQUIRE")
          .Case("__TA_TRY_ACQUIRE_SHARED", "LIBC_TA_TRY_ACQUIRE_SHARED")
          .Case("__TA_RELEASE", "LIBC_TA_RELEASE")
          .Case("__TA_RELEASE_SHARED", "LIBC_TA_RELEASE_SHARED")
          .Case("__TA_RELEASE_GENERIC", "LIBC_TA_RELEASE_GENERIC")
          .Case("__TA_REQUIRES", "LIBC_TA_REQUIRES")
          .Case("__TA_REQUIRES_SHARED", "LIBC_TA_REQUIRES_SHARED")
          .Case("__TA_EXCLUDES", "LIBC_TA_EXCLUDES")
          .Case("__TA_RETURN_CAPABILITY", "LIBC_TA_RETURN_CAPABILITY")
          .Case("__TA_ASSERT", "LIBC_TA_ASSERT")
          .Case("__TA_ASSERT_SHARED", "LIBC_TA_ASSERT_SHARED")
          .Case("__TA_NO_THREAD_SAFETY_ANALYSIS",
                "LIBC_TA_NO_THREAD_SAFETY_ANALYSIS")
          .Default("");
  if (!Mapped.empty())
    return std::pair<StringRef, StringRef>(Mapped,
                                           "src/__support/macros/attributes.h");
  return std::nullopt;
}

/// Splits the interior `[0, Inner.size())` of `<Arg0, Arg1>` at the single
/// top-level comma (respecting nested `<>`, `()`, `[]`, `{}`).
static bool splitTwoTemplateArgs(StringRef Inner, const LangOptions &LangOpts,
                                 StringRef &Arg0Out, StringRef &Arg1Out) {
  const std::string NullTerm(Inner);
  Lexer RawLex(SourceLocation::getFromRawEncoding(1), LangOpts,
               NullTerm.c_str(), NullTerm.c_str(),
               NullTerm.c_str() + NullTerm.size());
  RawLex.SetCommentRetentionState(false);

  int AngleDepth = 0;
  int ParenDepth = 0;
  int SquareDepth = 0;
  int BraceDepth = 0;
  std::optional<unsigned> CommaOffset;

  Token Tok;
  bool Done = false;
  while (!Done) {
    Done = RawLex.LexFromRawLexer(Tok);
    if (Tok.is(tok::eof))
      break;
    const unsigned Off = Tok.getLocation().getRawEncoding() - 1;
    switch (Tok.getKind()) {
    case tok::l_paren:
      ++ParenDepth;
      break;
    case tok::r_paren:
      if (ParenDepth > 0)
        --ParenDepth;
      break;
    case tok::l_square:
      ++SquareDepth;
      break;
    case tok::r_square:
      if (SquareDepth > 0)
        --SquareDepth;
      break;
    case tok::l_brace:
      ++BraceDepth;
      break;
    case tok::r_brace:
      if (BraceDepth > 0)
        --BraceDepth;
      break;
    case tok::less:
      if (ParenDepth == 0 && SquareDepth == 0 && BraceDepth == 0)
        ++AngleDepth;
      break;
    case tok::greater:
      if (ParenDepth == 0 && SquareDepth == 0 && BraceDepth == 0 &&
          AngleDepth > 0)
        --AngleDepth;
      break;
    case tok::greatergreater:
      if (ParenDepth == 0 && SquareDepth == 0 && BraceDepth == 0)
        AngleDepth = std::max(0, AngleDepth - 2);
      break;
    case tok::comma:
      if (AngleDepth == 0 && ParenDepth == 0 && SquareDepth == 0 &&
          BraceDepth == 0) {
        if (CommaOffset)
          return false; // More than 2 top-level args.
        CommaOffset = Off;
      }
      break;
    default:
      break;
    }
  }

  if (!CommaOffset)
    return false;
  Arg0Out = Inner.substr(0, *CommaOffset).trim();
  Arg1Out = Inner.substr(*CommaOffset + 1).trim();
  return !Arg0Out.empty() && !Arg1Out.empty();
}

/// Token-accurate rewriter for template argument text swapped inside 2-arg
/// `fit::result<E, V>` -> `cpp::expected<V, E>`, so inner `std::*`,
/// `cpp20::*`, `fit::*`, and `fbl::*` references are migrated in a single pass
/// without overlapping FixIt ranges.
static std::string rewriteSwappedTemplateArgText(StringRef Text,
                                                 const LangOptions &LangOpts,
                                                 FileID FID,
                                                 FuchsiaApiCheck &Check) {
  struct RawTok {
    tok::TokenKind Kind;
    unsigned Begin;
    unsigned End;
    StringRef Spelling;
  };

  llvm::SmallVector<RawTok, 32> Toks;
  const std::string NullTerm(Text);
  Lexer RawLex(SourceLocation::getFromRawEncoding(1), LangOpts,
               NullTerm.c_str(), NullTerm.c_str(),
               NullTerm.c_str() + NullTerm.size());
  RawLex.SetCommentRetentionState(false);
  Token T;
  bool Done = false;
  while (!Done) {
    Done = RawLex.LexFromRawLexer(T);
    if (T.is(tok::eof))
      break;
    const unsigned B = T.getLocation().getRawEncoding() - 1;
    const unsigned E = B + T.getLength();
    Toks.push_back({T.getKind(), B, E, Text.slice(B, E)});
  }
  if (Toks.empty())
    return Text.str();

  std::string Out;
  Out.reserve(Text.size() + 16);
  unsigned Cursor = 0;

  for (size_t I = 0; I < Toks.size(); ++I) {
    if (Toks[I].Begin < Cursor)
      continue;

    const bool HasLeadingGlobal = Toks[I].Kind == tok::coloncolon &&
                                  I + 2 < Toks.size() &&
                                  Toks[I + 1].Kind == tok::raw_identifier &&
                                  Toks[I + 2].Kind == tok::coloncolon;
    const size_t NSIdx = HasLeadingGlobal ? (I + 1) : I;

    if (Toks[NSIdx].Kind == tok::raw_identifier && NSIdx + 2 < Toks.size() &&
        Toks[NSIdx + 1].Kind == tok::coloncolon) {
      const StringRef NS = Toks[NSIdx].Spelling;
      size_t IdentIdx = NSIdx + 2;
      if (Toks[IdentIdx].Kind == tok::raw_identifier &&
          Toks[IdentIdx].Spelling == "template" && IdentIdx + 1 < Toks.size())
        ++IdentIdx;
      const StringRef Sym = (Toks[IdentIdx].Kind == tok::raw_identifier)
                                ? Toks[IdentIdx].Spelling
                                : StringRef();

      if (NS == "std" || NS == "cpp20" || NS == "cpp23" || NS == "cpp26") {
        Out.append(Text.slice(Cursor, Toks[I].Begin));
        if (NS == "std" &&
            (Sym == "align_val_t" || Sym == "nothrow_t" || Sym == "nothrow")) {
          Out.append(Text.slice(Toks[I].Begin, Toks[IdentIdx].End));
          Cursor = Toks[IdentIdx].End;
          I = IdentIdx;
          continue;
        }
        if (NS == "std" && isStrippedGlobalCType(Sym)) {
          Cursor = Toks[NSIdx + 1].End;
          I = NSIdx + 1;
          continue;
        }
        if (NS == "std" && Sym == "atomic") {
          Out.append("cpp::Atomic");
          Cursor = Toks[IdentIdx].End;
          I = IdentIdx;
          continue;
        }
        if (NS == "std" && Sym == "atomic_ref") {
          Out.append("cpp::AtomicRef");
          Cursor = Toks[IdentIdx].End;
          I = IdentIdx;
          continue;
        }
        if (NS == "std" && Sym == "memory_order") {
          if (IdentIdx + 2 < Toks.size() &&
              Toks[IdentIdx + 1].Kind == tok::coloncolon &&
              Toks[IdentIdx + 2].Kind == tok::raw_identifier) {
            if (const std::optional<StringRef> Scoped =
                    mapScopedMemoryOrderEnumerator(
                        Toks[IdentIdx + 2].Spelling)) {
              Out.append("cpp::MemoryOrder::");
              Out.append(*Scoped);
              Cursor = Toks[IdentIdx + 2].End;
              I = IdentIdx + 2;
              continue;
            }
          }
          Out.append("cpp::MemoryOrder");
          Cursor = Toks[IdentIdx].End;
          I = IdentIdx;
          continue;
        }
        if (NS == "std") {
          if (const std::optional<StringRef> MappedOrder =
                  mapMemoryOrderConstant(Sym)) {
            Out.append(*MappedOrder);
            Cursor = Toks[IdentIdx].End;
            I = IdentIdx;
            continue;
          }
        }
        if (NS == "std" && Sym == "mutex") {
          Out.append("Mutex");
          Cursor = Toks[IdentIdx].End;
          I = IdentIdx;
          continue;
        }
        Out.append("cpp");
        Cursor = Toks[NSIdx].End;
        I = NSIdx;
        continue;
      }

      if (NS == "fit") {
        if (Sym == "result" && IdentIdx + 1 < Toks.size() &&
            Toks[IdentIdx + 1].Kind == tok::less) {
          // Find matching '>' for nested fit::result<...>.
          int Depth = 1;
          size_t CloseIdx = IdentIdx + 2;
          int PDepth = 0;
          for (; CloseIdx < Toks.size(); ++CloseIdx) {
            if (Toks[CloseIdx].Kind == tok::l_paren) {
              ++PDepth;
            } else if (Toks[CloseIdx].Kind == tok::r_paren && PDepth > 0) {
              --PDepth;
            } else if (PDepth == 0 && Toks[CloseIdx].Kind == tok::less) {
              ++Depth;
            } else if (PDepth == 0 && Toks[CloseIdx].Kind == tok::greater &&
                       --Depth == 0) {
              break;
            }
          }
          if (Depth == 0 && CloseIdx < Toks.size()) {
            Out.append(Text.slice(Cursor, Toks[I].Begin));
            const StringRef NestedInner =
                Text.slice(Toks[IdentIdx + 1].End, Toks[CloseIdx].Begin);
            StringRef Sub0;
            StringRef Sub1;
            if (splitTwoTemplateArgs(NestedInner, LangOpts, Sub0, Sub1)) {
              Out.append("cpp::expected<");
              Out.append(
                  rewriteSwappedTemplateArgText(Sub1, LangOpts, FID, Check));
              Out.append(", ");
              Out.append(
                  rewriteSwappedTemplateArgText(Sub0, LangOpts, FID, Check));
              Out.append(">");
            } else {
              Out.append("cpp::expected<void, ");
              Out.append(rewriteSwappedTemplateArgText(NestedInner.trim(),
                                                       LangOpts, FID, Check));
              Out.append(">");
            }
            Check.requireHeader(FID, "src/__support/CPP/expected.h");
            Cursor = Toks[CloseIdx].End;
            I = CloseIdx;
            continue;
          }
        }
        if (Sym == "failed" || Sym == "ok") {
          Out.append(Text.slice(Cursor, Toks[I].Begin));
          Out.append("cpp");
          Check.requireHeader(FID, "src/__support/CPP/expected.h");
          Cursor = Toks[NSIdx].End;
          I = NSIdx;
          continue;
        }
        if (Sym == "error") {
          Out.append(Text.slice(Cursor, Toks[I].Begin));
          Out.append("cpp::unexpected");
          Check.requireHeader(FID, "src/__support/CPP/expected.h");
          Cursor = Toks[IdentIdx].End;
          I = IdentIdx;
          continue;
        }
      }

      if (NS == "fbl") {
        Out.append(Text.slice(Cursor, Toks[I].Begin));
        if (Sym == "unique_fd") {
          Out.append("UniqueFd");
          Check.requireHeader(FID, "src/__support/OSUtil/unique_fd.h");
          Cursor = Toks[IdentIdx].End;
          I = IdentIdx;
          continue;
        }
        if (Sym == "Vector") {
          Out.append("AllocCheckerVector");
          Check.requireHeader(FID, "src/__support/alloc_checker_vector.h");
          Cursor = Toks[IdentIdx].End;
          I = IdentIdx;
          continue;
        }
        if (Sym == "Array") {
          Out.append("HeapArray");
          Check.requireHeader(FID, "src/__support/heap_array.h");
          Cursor = Toks[IdentIdx].End;
          I = IdentIdx;
          continue;
        }
        if (Sym == "AllocChecker") {
          Check.requireHeader(FID, "src/__support/alloc-checker.h");
          Cursor = Toks[NSIdx + 1].End;
          I = NSIdx + 1;
          continue;
        }
        if (isFblIntrusiveSymbol(Sym)) {
          Check.requireHeader(FID, "src/__support/intrusive_containers.h");
          Cursor = Toks[NSIdx + 1].End;
          I = NSIdx + 1;
          continue;
        }
      }
    }
  }

  Out.append(Text.substr(Cursor));
  return Out;
}

namespace {

class FuchsiaApiPPCallbacks : public PPCallbacks {
public:
  FuchsiaApiPPCallbacks(FuchsiaApiCheck &Check, const SourceManager &SM,
                        const LangOptions &LangOpts)
      : Check(Check), SM(SM), LangOpts(LangOpts) {}

  void InclusionDirective(SourceLocation HashLoc, const Token & /*IncludeTok*/,
                          StringRef FileName, bool IsAngled,
                          CharSourceRange FilenameRange,
                          OptionalFileEntryRef File, StringRef /*SearchPath*/,
                          StringRef /*RelativePath*/,
                          const Module * /*SuggestedModule*/,
                          bool /*ModuleImported*/,
                          SrcMgr::CharacteristicKind /*FileType*/) override {
    if (!isEditableLocation(HashLoc, SM))
      return;
    std::string ResolvedPath;
    if (File) {
      llvm::SmallString<256> CleanPath(File->getName());
      llvm::sys::path::remove_dots(CleanPath, /*remove_dot_dot=*/true);
      ResolvedPath = llvm::sys::path::convert_to_slash(CleanPath);
    }
    const FileID FID = SM.getFileID(SM.getFileLoc(HashLoc));
    Check.recordInclude(FID, {HashLoc, FilenameRange, FileName.str(), IsAngled,
                              std::move(ResolvedPath)});
  }

  void Ifdef(SourceLocation Loc, const Token &MacroNameTok,
             const MacroDefinition &MD) override {
    if (MD || !isEditableLocation(Loc, SM))
      return;
    const IdentifierInfo *II = MacroNameTok.getIdentifierInfo();
    if (II && II->getName() == "__Fuchsia__")
      PendingFuchsiaIfdefs[Loc] = SourceLocation();
  }

  void Elif(SourceLocation /*Loc*/, SourceRange /*ConditionRange*/,
            ConditionValueKind /*ConditionValue*/,
            SourceLocation IfLoc) override {
    PendingFuchsiaIfdefs.erase(IfLoc);
  }

  void Elifdef(SourceLocation Loc, const Token & /*MacroNameTok*/,
               const MacroDefinition & /*MD*/) override {
    eraseEnclosingPendingIfdef(Loc);
  }

  void Elifdef(SourceLocation /*Loc*/, SourceRange /*ConditionRange*/,
               SourceLocation IfLoc) override {
    PendingFuchsiaIfdefs.erase(IfLoc);
  }

  void Elifndef(SourceLocation Loc, const Token & /*MacroNameTok*/,
                const MacroDefinition & /*MD*/) override {
    eraseEnclosingPendingIfdef(Loc);
  }

  void Elifndef(SourceLocation /*Loc*/, SourceRange /*ConditionRange*/,
                SourceLocation IfLoc) override {
    PendingFuchsiaIfdefs.erase(IfLoc);
  }

  void Else(SourceLocation Loc, SourceLocation IfLoc) override {
    if (const auto It = PendingFuchsiaIfdefs.find(IfLoc);
        It != PendingFuchsiaIfdefs.end())
      It->second = Loc;
  }

  void Endif(SourceLocation Loc, SourceLocation IfLoc) override {
    const auto It = PendingFuchsiaIfdefs.find(IfLoc);
    if (It == PendingFuchsiaIfdefs.end())
      return;
    const SourceLocation ElseLoc = It->second;
    PendingFuchsiaIfdefs.erase(It);
    if (!isEditableLocation(Loc, SM))
      return;
    const FileID FID = SM.getFileID(SM.getFileLoc(IfLoc));
    Check.recordDeadIfdef(FID, {IfLoc, ElseLoc, Loc});
  }

  void MacroExpands(const Token &MacroNameTok, const MacroDefinition & /*MD*/,
                    SourceRange Range, const MacroArgs * /*Args*/) override {
    const IdentifierInfo *II = MacroNameTok.getIdentifierInfo();
    if (!II)
      return;
    const StringRef Name = II->getName();
    const std::optional<std::pair<StringRef, StringRef>> Mapped =
        classifyFuchsiaMacro(Name);
    if (!Mapped)
      return;

    const SourceLocation ExpLoc = SM.getExpansionLoc(Range.getBegin());
    if (!isEditableLocation(ExpLoc, SM))
      return;
    if (Lexer::getSourceText(CharSourceRange::getTokenRange(ExpLoc, ExpLoc), SM,
                             LangOpts) != Name)
      return;

    const FileID FID = SM.getFileID(ExpLoc);
    Check.recordMacroUse(
        FID, {ExpLoc, Name.str(), Mapped->first.str(), Mapped->second.str()});
  }

private:
  void eraseEnclosingPendingIfdef(SourceLocation Loc) {
    const FileID FID = SM.getFileID(SM.getFileLoc(Loc));
    SourceLocation BestIfLoc;
    for (const auto &[CandIf, _] : PendingFuchsiaIfdefs) {
      if (SM.getFileID(SM.getFileLoc(CandIf)) != FID ||
          !SM.isBeforeInTranslationUnit(CandIf, Loc))
        continue;
      if (BestIfLoc.isInvalid() ||
          SM.isBeforeInTranslationUnit(BestIfLoc, CandIf))
        BestIfLoc = CandIf;
    }
    if (BestIfLoc.isValid())
      PendingFuchsiaIfdefs.erase(BestIfLoc);
  }

  FuchsiaApiCheck &Check;
  const SourceManager &SM;
  const LangOptions &LangOpts;
  llvm::DenseMap<SourceLocation, SourceLocation> PendingFuchsiaIfdefs;
};

class FuchsiaApiASTVisitor : public RecursiveASTVisitor<FuchsiaApiASTVisitor> {
public:
  FuchsiaApiASTVisitor(FuchsiaApiCheck &Check, ASTContext &Ctx,
                       const SourceManager &SM, const LangOptions &LangOpts)
      : Check(Check), Ctx(Ctx), SM(SM), LangOpts(LangOpts) {}

  bool shouldVisitTemplateInstantiations() const { return false; }

  bool TraverseDecl(Decl *D) {
    const bool WasInGlobalAlloc = InGlobalAllocFunction;
    if (isGlobalAllocationFunction(D))
      InGlobalAllocFunction = true;
    const bool Res = RecursiveASTVisitor::TraverseDecl(D);
    InGlobalAllocFunction = WasInGlobalAlloc;
    return Res;
  }

  bool TraverseCXXConstructorDecl(CXXConstructorDecl *D) {
    if (Expr *E = D->isCanonicalDecl() ? D->getExplicitSpecifier().getExpr()
                                       : nullptr;
        E && !TraverseStmt(E))
      return false;
    return RecursiveASTVisitor::TraverseCXXConstructorDecl(D);
  }

  bool TraverseCXXConversionDecl(CXXConversionDecl *D) {
    if (Expr *E = D->isCanonicalDecl() ? D->getExplicitSpecifier().getExpr()
                                       : nullptr;
        E && !TraverseStmt(E))
      return false;
    return RecursiveASTVisitor::TraverseCXXConversionDecl(D);
  }

  bool TraverseCXXDeductionGuideDecl(CXXDeductionGuideDecl *D) {
    if (Expr *E = D->isCanonicalDecl() ? D->getExplicitSpecifier().getExpr()
                                       : nullptr;
        E && !TraverseStmt(E))
      return false;
    return RecursiveASTVisitor::TraverseCXXDeductionGuideDecl(D);
  }

  bool TraverseTemplateSpecializationTypeLoc(TemplateSpecializationTypeLoc TSTL,
                                             bool TraverseQualifier = true) {
    if (!TSTL)
      return true;
    const SourceLocation BeginLoc =
        getEditableSpellingLoc(TSTL.getBeginLoc(), SM);
    if (BeginLoc.isValid() &&
        !isOffsetInIntervals(BeginLoc, SM, HandledRanges) &&
        isFitResultTemplate(TSTL.getTypePtr()->getTemplateName()) &&
        handleFitResultTypeLoc(TSTL)) {
      return true;
    }

    // Handle template-template arguments such as
    // `AllocCheckerContainer<fbl::Vector>`.
    for (unsigned I = 0; I < TSTL.getNumArgs(); ++I) {
      const TemplateArgumentLoc ArgLoc = TSTL.getArgLoc(I);
      const auto Kind = ArgLoc.getArgument().getKind();
      if (Kind != TemplateArgument::Template &&
          Kind != TemplateArgument::TemplateExpansion)
        continue;
      const NestedNameSpecifierLoc QLoc = ArgLoc.getTemplateQualifierLoc();
      const SourceLocation NameLoc =
          getEditableSpellingLoc(ArgLoc.getTemplateNameLoc(), SM);
      if (!QLoc || NameLoc.isInvalid() ||
          isOffsetInIntervals(NameLoc, SM, HandledRanges))
        continue;
      const TemplateDecl *TD = ArgLoc.getArgument()
                                   .getAsTemplateOrTemplatePattern()
                                   .getAsTemplateDecl();
      if (!TD || !isInNamedTopNamespace(TD, "fbl"))
        continue;
      const SourceLocation FullBegin =
          getEditableSpellingLoc(QLoc.getBeginLoc(), SM);
      if (FullBegin.isInvalid())
        continue;
      markAllNNSHandled(QLoc);
      const FileID FID = SM.getFileID(FullBegin);
      if (TD->getName() == "Vector") {
        emitTokenReplace(FullBegin, NameLoc, "AllocCheckerVector",
                         "use 'AllocCheckerVector' instead of 'fbl::Vector'");
        Check.requireHeader(FID, "src/__support/alloc_checker_vector.h");
      } else if (TD->getName() == "Array") {
        emitTokenReplace(FullBegin, NameLoc, "HeapArray",
                         "use 'HeapArray' instead of 'fbl::Array'");
        Check.requireHeader(FID, "src/__support/heap_array.h");
      } else if (isFblIntrusiveSymbol(TD->getName())) {
        const SourceLocation LocalEnd =
            getEditableSpellingLoc(QLoc.getLocalEndLoc(), SM);
        if (LocalEnd.isValid()) {
          emitTokenReplace(
              FullBegin, LocalEnd, "",
              "remove 'fbl::' qualifier on migrated intrusive container");
          Check.requireHeader(FID, "src/__support/intrusive_containers.h");
        }
      }
    }

    return RecursiveASTVisitor::TraverseTemplateSpecializationTypeLoc(
        TSTL, TraverseQualifier);
  }

  bool VisitCXXTemporaryObjectExpr(CXXTemporaryObjectExpr *TOE) {
    const SourceLocation BeginLoc =
        getEditableSpellingLoc(TOE->getBeginLoc(), SM);
    const SourceLocation EndTok = getEditableSpellingLoc(TOE->getEndLoc(), SM);
    if (BeginLoc.isInvalid() || EndTok.isInvalid() ||
        isOffsetInIntervals(BeginLoc, SM, HandledRanges))
      return true;

    const CXXRecordDecl *RD = TOE->getType()->getAsCXXRecordDecl();
    if (!RD || RD->getName() != "failed" || !isInNamedTopNamespace(RD, "fit"))
      return true;

    const SourceLocation AfterEnd =
        Lexer::getLocForEndOfToken(EndTok, 0, SM, LangOpts);
    const auto [FID0, Off0] = SM.getDecomposedLoc(BeginLoc);
    const auto [FID1, Off1] = SM.getDecomposedLoc(AfterEnd);
    if (FID0 == FID1 && Off0 < Off1) {
      HandledRanges.push_back({FID0, Off0, Off1});
      const StringRef Target = isDirectlyInsideFitError(TOE)
                                   ? "cpp::failed{}"
                                   : "cpp::unexpected(cpp::failed{})";
      if (EmittedLocs.insert(BeginLoc).second) {
        Check.diag(BeginLoc, "use '%0' instead of 'fit::failed()'")
            << Target
            << FixItHint::CreateReplacement(
                   CharSourceRange::getCharRange(BeginLoc, AfterEnd), Target);
        Check.requireHeader(FID0, "src/__support/CPP/expected.h");
      }
    }
    return true;
  }

  bool VisitLinkageSpecDecl(LinkageSpecDecl *LSD) {
    if (LSD->getLanguage() != LinkageSpecLanguageIDs::C || !LSD->hasBraces())
      return true;
    if (!isInEnclosingNamespaceNamed(LSD, "ld"))
      return true;
    if (!isEditableLocation(LSD->getExternLoc(), SM) ||
        !isEditableLocation(LSD->getRBraceLoc(), SM))
      return true;

    const SourceLocation RBraceLoc = SM.getFileLoc(LSD->getRBraceLoc());
    struct TargetAbiVar {
      const VarDecl *VD = nullptr;
      SourceLocation StartLoc;
      SourceLocation SemiLoc;
    };
    llvm::SmallVector<TargetAbiVar, 2> TargetVars;

    for (const Decl *D : LSD->decls()) {
      if (D->isImplicit() || isa<EmptyDecl>(D))
        continue;
      const auto *VD = dyn_cast<VarDecl>(D);
      if (!VD || VD->getStorageClass() != SC_Extern || !VD->getIdentifier() ||
          VD->hasAttr<AsmLabelAttr>())
        return true;
      const StringRef Name = VD->getName();
      if (Name != "_ld_abi" && Name != "_r_debug")
        return true;

      const SourceLocation StartLoc = getEarliestDeclFileLoc(VD, SM);
      if (!isEditableLocation(StartLoc, SM))
        return true;

      SourceLocation Cur = SM.getFileLoc(VD->getEndLoc());
      SourceLocation SemiLoc;
      while (Cur.isValid() && SM.isBeforeInTranslationUnit(Cur, RBraceLoc)) {
        const std::optional<Token> Next =
            utils::lexer::findNextTokenSkippingComments(Cur, SM, LangOpts);
        if (!Next)
          break;
        if (Next->is(tok::semi)) {
          SemiLoc = Next->getLocation();
          break;
        }
        Cur = Next->getLocation();
      }
      if (SemiLoc.isInvalid())
        return true;

      TargetVars.push_back({VD, StartLoc, SemiLoc});
    }

    if (TargetVars.empty())
      return true;

    SourceLocation LBraceLoc = LSD->getExternLoc();
    for (int Step = 0; Step < 3; ++Step) {
      const std::optional<Token> Next =
          utils::lexer::findNextTokenSkippingComments(LBraceLoc, SM, LangOpts);
      if (!Next)
        break;
      LBraceLoc = Next->getLocation();
      if (Next->is(tok::l_brace))
        break;
    }

    const CharSourceRange OpenLineRange =
        getFullLineDeleteRange(LSD->getExternLoc(), LBraceLoc, SM);
    const CharSourceRange CloseLineRange =
        getFullLineDeleteRange(LSD->getRBraceLoc(), LSD->getRBraceLoc(), SM);
    if (OpenLineRange.isInvalid() || CloseLineRange.isInvalid() ||
        !EmittedLocs.insert(OpenLineRange.getBegin()).second)
      return true;

    const SourceLocation DiagLoc = SM.getFileLoc(LSD->getExternLoc());
    const FileID FID = SM.getFileID(DiagLoc);
    const auto Diag =
        Check.diag(DiagLoc,
                   "export passive ABI symbols in C++ linkage with explicit "
                   "'__asm__' labels and default visibility")
        << FixItHint::CreateReplacement(OpenLineRange, "");

    for (const TargetAbiVar &Item : TargetVars) {
      if (!Item.VD->hasAttr<VisibilityAttr>())
        Diag << FixItHint::CreateInsertion(Item.StartLoc, "LIBC_DL_EXPORT ");
      Diag << FixItHint::CreateInsertion(
          Item.SemiLoc, (" __asm__(\"" + Item.VD->getName() + "\")").str());
    }

    Diag << FixItHint::CreateReplacement(CloseLineRange, "");
    Check.requireHeader(FID, "src/__support/macros/attributes.h");
    return true;
  }

  bool VisitUsingDecl(UsingDecl *UD) {
    const SourceLocation Loc = getEditableSpellingLoc(UD->getLocation(), SM);
    if (Loc.isInvalid() || isOffsetInIntervals(Loc, SM, HandledRanges))
      return true;

    for (const UsingShadowDecl *Shadow : UD->shadows()) {
      const NamedDecl *Target = Shadow->getTargetDecl();
      if (!isInPrintfCoreNamespace(Target) || !Target->getIdentifier())
        continue;
      const StringRef Name = Target->getName();
      if (Name == "Printf") {
        emitTokenReplace(
            Loc, Loc, "printf_to_callback",
            "use 'printf_to_callback' instead of 'printf_core::Printf'");
      } else if (Name == "MakePrintf") {
        emitTokenReplace(Loc, Loc, "make_printf_to_callback",
                         "use 'make_printf_to_callback' instead of "
                         "'printf_core::MakePrintf'");
      }
      break;
    }
    return true;
  }

  bool VisitDeclRefExpr(DeclRefExpr *DRE) {
    const SourceLocation NameLoc =
        getEditableSpellingLoc(DRE->getLocation(), SM);
    const SourceLocation BeginLoc =
        getEditableSpellingLoc(DRE->getBeginLoc(), SM);
    if (NameLoc.isInvalid() || BeginLoc.isInvalid() ||
        isOffsetInIntervals(NameLoc, SM, HandledRanges))
      return true;

    const ValueDecl *VD = DRE->getDecl();
    if (isInPrintfCoreNamespace(VD) && VD->getIdentifier()) {
      const StringRef Name = VD->getName();
      if (Name == "Printf") {
        emitTokenReplace(
            NameLoc, NameLoc, "printf_to_callback",
            "use 'printf_to_callback' instead of 'printf_core::Printf'");
      } else if (Name == "MakePrintf") {
        emitTokenReplace(NameLoc, NameLoc, "make_printf_to_callback",
                         "use 'make_printf_to_callback' instead of "
                         "'printf_core::MakePrintf'");
      } else if (isa<EnumConstantDecl>(VD) &&
                 (Name == "kYes" || Name == "kNo")) {
        // Replace the full qualified range (e.g. `PrintfNewline::kYes` ->
        // `PrintfNewline::YES`) rather than emitting bare `YES` / `NO`, which
        // YAML 1.1 parsers (such as PyYAML SafeLoader) coerce to booleans.
        if (const NestedNameSpecifierLoc QLoc = DRE->getQualifierLoc())
          markAllNNSHandled(QLoc);
        const StringRef FullEnum =
            (Name == "kYes") ? "PrintfNewline::YES" : "PrintfNewline::NO";
        const StringRef Msg = (Name == "kYes")
                                  ? "use 'PrintfNewline::YES' instead of 'kYes'"
                                  : "use 'PrintfNewline::NO' instead of 'kNo'";
        emitTokenReplace(BeginLoc, NameLoc, FullEnum, Msg);
      }
    }
    return true;
  }

  bool VisitUnresolvedLookupExpr(UnresolvedLookupExpr *ULE) {
    const SourceLocation NameLoc =
        getEditableSpellingLoc(ULE->getNameLoc(), SM);
    const SourceLocation BeginLoc =
        getEditableSpellingLoc(ULE->getBeginLoc(), SM);
    if (NameLoc.isInvalid() || BeginLoc.isInvalid() ||
        isOffsetInIntervals(NameLoc, SM, HandledRanges))
      return true;

    for (const NamedDecl *ND : ULE->decls()) {
      if (!isInPrintfCoreNamespace(ND) || !ND->getIdentifier())
        continue;
      const StringRef Name = ND->getName();
      if (Name == "Printf") {
        emitTokenReplace(
            NameLoc, NameLoc, "printf_to_callback",
            "use 'printf_to_callback' instead of 'printf_core::Printf'");
        break;
      }
      if (Name == "MakePrintf") {
        emitTokenReplace(NameLoc, NameLoc, "make_printf_to_callback",
                         "use 'make_printf_to_callback' instead of "
                         "'printf_core::MakePrintf'");
        break;
      }
    }
    return true;
  }

  bool VisitCallExpr(CallExpr *CE) {
    if (getEditableSpellingLoc(CE->getBeginLoc(), SM).isInvalid())
      return true;

    if (const auto *MCE = dyn_cast<CXXMemberCallExpr>(CE)) {
      const auto *ME = dyn_cast<MemberExpr>(MCE->getCallee()->IgnoreParens());
      const CXXMethodDecl *MD = MCE->getMethodDecl();
      if (!ME || !MD || !MD->getIdentifier())
        return true;

      const CXXRecordDecl *ParentRD = MD->getParent();
      const SourceLocation MemberLoc =
          getEditableSpellingLoc(ME->getMemberLoc(), SM);
      if (MemberLoc.isInvalid() ||
          isOffsetInIntervals(MemberLoc, SM, HandledRanges))
        return true;

      if (isInNamedTopNamespace(ParentRD, "fit")) {
        handleFitResultMemberCall(CE, ME->getBase(), ME->isArrow(),
                                  ME->getOperatorLoc(), MemberLoc,
                                  MD->getName());
        return true;
      }

      if (ParentRD && ParentRD->getName() == "AllocChecker" &&
          isInNamedTopNamespace(ParentRD, "fbl") && MD->getName() == "check" &&
          CE->getNumArgs() == 0) {
        handleAllocCheckerCheckCall(CE, ME->getBase(), ME->getOperatorLoc());
        return true;
      }
      return true;
    }

    // Dependent member calls inside uninstantiated templates
    // (e.g. `file.is_error()`, `file.error_value()`, `addend.take_error()`).
    const auto *DSME = dyn_cast<CXXDependentScopeMemberExpr>(
        CE->getCallee()->IgnoreParenImpCasts());
    if (!DSME || DSME->isImplicitAccess() ||
        !DSME->getMember().isIdentifier() || CE->getNumArgs() != 0)
      return true;

    const StringRef MemberName =
        DSME->getMember().getAsIdentifierInfo()->getName();
    if (MemberName != "is_ok" && MemberName != "is_error" &&
        MemberName != "error_value" && MemberName != "take_value" &&
        MemberName != "take_error")
      return true;

    // Exclude non-fit template classes if they explicitly declare this member.
    const QualType BaseQT = DSME->getBaseType();
    if (!BaseQT.isNull()) {
      const QualType Pointee =
          BaseQT->isPointerType() ? BaseQT->getPointeeType() : BaseQT;
      if (const auto *TST = Pointee->getAs<TemplateSpecializationType>()) {
        if (const TemplateDecl *TD = TST->getTemplateName().getAsTemplateDecl();
            TD && !isInNamedTopNamespace(TD, "fit")) {
          if (const auto *CTD = dyn_cast<ClassTemplateDecl>(TD)) {
            if (const CXXRecordDecl *Pat = CTD->getTemplatedDecl();
                Pat && Pat->hasDefinition() &&
                !Pat->lookup(DSME->getMember()).empty())
              return true;
          }
        }
      }
    }

    const SourceLocation MemberLoc =
        getEditableSpellingLoc(DSME->getMemberLoc(), SM);
    if (MemberLoc.isInvalid() ||
        isOffsetInIntervals(MemberLoc, SM, HandledRanges))
      return true;

    handleFitResultMemberCall(CE, DSME->getBase(), DSME->isArrow(),
                              DSME->getOperatorLoc(), MemberLoc, MemberName);
    return true;
  }

  bool TraverseNestedNameSpecifierLoc(NestedNameSpecifierLoc NNS) {
    if (!NNS)
      return true;

    if (NNS.getNestedNameSpecifier().getKind() ==
        NestedNameSpecifier::Kind::Namespace) {
      auto [NSBase, Prefix] = NNS.castAsNamespaceAndPrefix();
      if (NSBase && (!Prefix || Prefix.getNestedNameSpecifier().getKind() ==
                                    NestedNameSpecifier::Kind::Global)) {
        const NamespaceDecl *Canon = NSBase->getNamespace();
        if (Canon && Canon->getParent() &&
            Canon->getParent()->getRedeclContext()->isTranslationUnit()) {
          const StringRef NSName = Canon->getName();
          if (NSName == "fit" || NSName == "fbl")
            handleFuchsiaNNS(NNS, NSName);
        }
      }
    }

    return RecursiveASTVisitor::TraverseNestedNameSpecifierLoc(NNS);
  }

private:
  bool handleFitResultTypeLoc(TemplateSpecializationTypeLoc TSTL) {
    const unsigned NumArgs = TSTL.getNumArgs();
    if (NumArgs != 1 && NumArgs != 2)
      return false;

    const NestedNameSpecifierLoc QLoc = TSTL.getQualifierLoc();
    const SourceLocation FullBegin = getEditableSpellingLoc(
        QLoc ? QLoc.getBeginLoc() : TSTL.getTemplateNameLoc(), SM);
    const SourceLocation NameLoc =
        getEditableSpellingLoc(TSTL.getTemplateNameLoc(), SM);
    const SourceLocation LAngle =
        getEditableSpellingLoc(TSTL.getLAngleLoc(), SM);
    const SourceLocation RAngle =
        getEditableSpellingLoc(TSTL.getRAngleLoc(), SM);
    if (FullBegin.isInvalid() || NameLoc.isInvalid() || LAngle.isInvalid() ||
        RAngle.isInvalid())
      return false;

    const auto [FID, LAngleOff] = SM.getDecomposedLoc(LAngle);
    const auto [RFID, RAngleOff] = SM.getDecomposedLoc(RAngle);
    if (FID.isInvalid() || FID != RFID || LAngleOff + 1 > RAngleOff)
      return false;

    if (QLoc)
      markAllNNSHandled(QLoc);
    Check.requireHeader(FID, "src/__support/CPP/expected.h");

    if (NumArgs == 1) {
      if (!EmittedLocs.insert(FullBegin).second)
        return true;
      const SourceLocation AfterLAngle =
          SM.getLocForStartOfFile(FID).getLocWithOffset(LAngleOff + 1);
      Check.diag(FullBegin,
                 "use 'cpp::expected<void, E>' instead of 'fit::result<E>'")
          << FixItHint::CreateReplacement(
                 CharSourceRange::getTokenRange(FullBegin, NameLoc),
                 "cpp::expected")
          << FixItHint::CreateInsertion(AfterLAngle, "void, ");
      return false; // Let visitor still rewrite inner Arg0 tokens in-place!
    }

    // NumArgs == 2: reverse `<E, V>` -> `<V, E>` and rewrite inner tokens.
    bool Invalid = false;
    const StringRef Buf = SM.getBufferData(FID, &Invalid);
    const unsigned InnerBegin = LAngleOff + 1;
    const unsigned InnerEnd = RAngleOff;
    if (Invalid || InnerEnd > Buf.size())
      return false;
    const StringRef InnerText = Buf.slice(InnerBegin, InnerEnd);

    StringRef Arg0Raw;
    StringRef Arg1Raw;
    if (!splitTwoTemplateArgs(InnerText, LangOpts, Arg0Raw, Arg1Raw))
      return false;

    HandledRanges.push_back({FID, InnerBegin, InnerEnd});
    if (!EmittedLocs.insert(FullBegin).second)
      return true;

    const std::string NewArg1 =
        rewriteSwappedTemplateArgText(Arg1Raw, LangOpts, FID, Check);
    const std::string NewArg0 =
        rewriteSwappedTemplateArgText(Arg0Raw, LangOpts, FID, Check);
    const std::string Swapped = NewArg1 + ", " + NewArg0;

    const SourceLocation FileStart = SM.getLocForStartOfFile(FID);
    Check.diag(FullBegin,
               "use 'cpp::expected<T, E>' instead of 'fit::result<E, T>'")
        << FixItHint::CreateReplacement(
               CharSourceRange::getTokenRange(FullBegin, NameLoc),
               "cpp::expected")
        << FixItHint::CreateReplacement(
               CharSourceRange::getCharRange(
                   FileStart.getLocWithOffset(InnerBegin),
                   FileStart.getLocWithOffset(InnerEnd)),
               Swapped);
    return true;
  }

  bool isDirectlyInsideFitError(const Stmt *S) const {
    DynTypedNode Cur = DynTypedNode::create(*S);
    for (unsigned Depth = 0; Depth < 6; ++Depth) {
      const auto Parents = Ctx.getParents(Cur);
      if (Parents.empty())
        break;
      const DynTypedNode &P = Parents[0];
      if (const auto *CE = P.get<CallExpr>()) {
        if (const FunctionDecl *FD = CE->getDirectCallee();
            FD && FD->getName() == "error" && isInNamedTopNamespace(FD, "fit"))
          return true;
      }
      if (const auto *CXXCE = P.get<CXXConstructExpr>()) {
        const CXXRecordDecl *RD = CXXCE->getConstructor()->getParent();
        if (RD && RD->getName() == "error" && isInNamedTopNamespace(RD, "fit"))
          return true;
      }
      if (P.get<ImplicitCastExpr>() || P.get<MaterializeTemporaryExpr>() ||
          P.get<CXXBindTemporaryExpr>() || P.get<InitListExpr>() ||
          P.get<ParenExpr>()) {
        Cur = P;
        continue;
      }
      break;
    }
    return false;
  }

  void handleFitResultMemberCall(CallExpr *CE, const Expr *Base, bool IsArrow,
                                 SourceLocation OpLoc, SourceLocation MemberLoc,
                                 StringRef MemberName) {
    const SourceLocation BaseBegin =
        getEditableSpellingLoc(Base->getBeginLoc(), SM);
    const SourceLocation FileOpLoc = getEditableSpellingLoc(OpLoc, SM);
    const SourceLocation RParenLoc =
        getEditableSpellingLoc(CE->getRParenLoc(), SM);
    if (BaseBegin.isInvalid() || FileOpLoc.isInvalid() || RParenLoc.isInvalid())
      return;

    Check.requireHeader(SM.getFileID(MemberLoc),
                        "src/__support/CPP/expected.h");

    if (MemberName == "is_ok") {
      emitTokenReplace(MemberLoc, MemberLoc, "has_value",
                       "use 'has_value()' instead of 'is_ok()'");
      return;
    }

    if (MemberName == "error_value") {
      emitTokenReplace(MemberLoc, MemberLoc, "error",
                       "use 'error()' instead of 'error_value()'");
      return;
    }

    if (MemberName == "is_error") {
      if (!EmittedLocs.insert(MemberLoc).second)
        return;
      // Check if parent is logical-NOT `!r.is_error()`.
      const auto Parents = Ctx.getParents(*CE);
      if (!Parents.empty()) {
        if (const auto *UO = Parents[0].get<UnaryOperator>();
            UO && UO->getOpcode() == UO_LNot) {
          const SourceLocation BangLoc =
              getEditableSpellingLoc(UO->getOperatorLoc(), SM);
          if (BangLoc.isValid()) {
            Check.diag(MemberLoc, "use 'has_value()' instead of '!is_error()'")
                << FixItHint::CreateReplacement(
                       CharSourceRange::getTokenRange(BangLoc, BangLoc), "")
                << FixItHint::CreateReplacement(
                       CharSourceRange::getTokenRange(MemberLoc, MemberLoc),
                       "has_value");
            return;
          }
        }
      }

      const bool NeedsParens = isa<BinaryOperator>(Base->IgnoreImpCasts()) ||
                               isa<ConditionalOperator>(Base->IgnoreImpCasts());
      const auto Builder =
          Check.diag(MemberLoc, "use '!has_value()' instead of 'is_error()'");
      if (NeedsParens) {
        const SourceLocation AfterCall =
            Lexer::getLocForEndOfToken(RParenLoc, 0, SM, LangOpts);
        Builder << FixItHint::CreateInsertion(BaseBegin, "!(")
                << FixItHint::CreateReplacement(
                       CharSourceRange::getTokenRange(MemberLoc, MemberLoc),
                       "has_value")
                << FixItHint::CreateInsertion(AfterCall, ")");
      } else {
        Builder << FixItHint::CreateInsertion(BaseBegin, "!")
                << FixItHint::CreateReplacement(
                       CharSourceRange::getTokenRange(MemberLoc, MemberLoc),
                       "has_value");
      }
      return;
    }

    if (MemberName == "take_value") {
      if (!EmittedLocs.insert(MemberLoc).second)
        return;
      const bool IsPrvalue = !Base->isTypeDependent() && !Base->isGLValue();
      if (IsPrvalue) {
        Check.diag(MemberLoc, "dereference expected directly instead of "
                              "'take_value()'")
            << FixItHint::CreateInsertion(BaseBegin, IsArrow ? "**" : "*")
            << FixItHint::CreateReplacement(
                   CharSourceRange::getTokenRange(FileOpLoc, RParenLoc), "");
      } else {
        Check.diag(MemberLoc, "use 'cpp::move(*...)' instead of 'take_value()'")
            << FixItHint::CreateInsertion(BaseBegin, IsArrow ? "cpp::move(**"
                                                             : "cpp::move(*")
            << FixItHint::CreateReplacement(
                   CharSourceRange::getTokenRange(FileOpLoc, RParenLoc), ")");
      }
      return;
    }

    if (MemberName == "take_error") {
      if (!EmittedLocs.insert(MemberLoc).second)
        return;
      Check.diag(MemberLoc,
                 "use 'cpp::unexpected(cpp::move(...error()))' instead of "
                 "'take_error()'")
          << FixItHint::CreateInsertion(BaseBegin, "cpp::unexpected(cpp::move(")
          << FixItHint::CreateReplacement(
                 CharSourceRange::getTokenRange(FileOpLoc, RParenLoc),
                 IsArrow ? "->error()))" : ".error()))");
      return;
    }
  }

  bool isInContextualBool(const Expr *E) const {
    DynTypedNode Cur = DynTypedNode::create(*E);
    for (unsigned Depth = 0; Depth < 5; ++Depth) {
      const auto Parents = Ctx.getParents(Cur);
      if (Parents.empty())
        break;
      const DynTypedNode &P = Parents[0];
      if (const auto *UO = P.get<UnaryOperator>();
          UO && UO->getOpcode() == UO_LNot)
        return true;
      if (const auto *BO = P.get<BinaryOperator>(); BO && BO->isLogicalOp())
        return true;
      if (const auto *IF = P.get<IfStmt>();
          IF && IF->getCond() &&
          IF->getCond()->IgnoreParenImpCasts() == E->IgnoreParenImpCasts())
        return true;
      if (const auto *WS = P.get<WhileStmt>();
          WS && WS->getCond() &&
          WS->getCond()->IgnoreParenImpCasts() == E->IgnoreParenImpCasts())
        return true;
      if (const auto *DS = P.get<DoStmt>();
          DS && DS->getCond() &&
          DS->getCond()->IgnoreParenImpCasts() == E->IgnoreParenImpCasts())
        return true;
      if (const auto *FS = P.get<ForStmt>();
          FS && FS->getCond() &&
          FS->getCond()->IgnoreParenImpCasts() == E->IgnoreParenImpCasts())
        return true;
      if (const auto *CO = P.get<ConditionalOperator>();
          CO && CO->getCond() &&
          CO->getCond()->IgnoreParenImpCasts() == E->IgnoreParenImpCasts())
        return true;
      if (P.get<ExprWithCleanups>() || P.get<ParenExpr>() ||
          P.get<ImplicitCastExpr>()) {
        Cur = P;
        continue;
      }
      break;
    }
    return false;
  }

  void handleAllocCheckerCheckCall(CallExpr *CE, const Expr *Base,
                                   SourceLocation OpLoc) {
    const SourceLocation BaseBegin =
        getEditableSpellingLoc(Base->getBeginLoc(), SM);
    const SourceLocation FileOpLoc = getEditableSpellingLoc(OpLoc, SM);
    const SourceLocation RParenLoc =
        getEditableSpellingLoc(CE->getRParenLoc(), SM);
    if (BaseBegin.isInvalid() || FileOpLoc.isInvalid() || RParenLoc.isInvalid())
      return;
    if (!EmittedLocs.insert(FileOpLoc).second)
      return;

    if (isInContextualBool(CE)) {
      Check.diag(FileOpLoc,
                 "use 'AllocChecker::operator bool()' instead of 'check()'")
          << FixItHint::CreateReplacement(
                 CharSourceRange::getTokenRange(FileOpLoc, RParenLoc), "");
    } else {
      Check.diag(FileOpLoc, "use 'static_cast<bool>(...)' instead of 'check()'")
          << FixItHint::CreateInsertion(BaseBegin, "static_cast<bool>(")
          << FixItHint::CreateReplacement(
                 CharSourceRange::getTokenRange(FileOpLoc, RParenLoc), ")");
    }
  }

  void handleFuchsiaNNS(NestedNameSpecifierLoc NNS, StringRef NSName) {
    const SourceLocation LocalBegin =
        getEditableSpellingLoc(NNS.getLocalBeginLoc(), SM);
    const SourceLocation FullBegin =
        getEditableSpellingLoc(NNS.getBeginLoc(), SM);
    const SourceLocation ColonColonEnd =
        getEditableSpellingLoc(NNS.getLocalEndLoc(), SM);
    if (LocalBegin.isInvalid() || FullBegin.isInvalid() ||
        ColonColonEnd.isInvalid())
      return;
    if (HandledNNSLocs.contains(LocalBegin) ||
        isOffsetInIntervals(LocalBegin, SM, HandledRanges))
      return;
    if (Lexer::getSourceText(
            CharSourceRange::getTokenRange(LocalBegin, LocalBegin), SM,
            LangOpts) != NSName)
      return;

    const FileID FID = SM.getFileID(LocalBegin);

    std::optional<Token> NextTok = utils::lexer::findNextTokenSkippingComments(
        ColonColonEnd, SM, LangOpts);
    if (NextTok && NextTok->is(tok::kw_template)) {
      NextTok = utils::lexer::findNextTokenSkippingComments(
          NextTok->getLocation(), SM, LangOpts);
    }
    if (!NextTok || !NextTok->isAnyIdentifier())
      return;

    const StringRef Sym = NextTok->getRawIdentifier();
    const SourceLocation SymLoc = NextTok->getLocation();

    if (NSName == "fit") {
      if (Sym == "error") {
        HandledNNSLocs.insert(LocalBegin);
        emitTokenReplace(FullBegin, SymLoc, "cpp::unexpected",
                         "use 'cpp::unexpected' instead of 'fit::error'");
        Check.requireHeader(FID, "src/__support/CPP/expected.h");
        return;
      }
      if (Sym == "ok") {
        HandledNNSLocs.insert(LocalBegin);
        emitTokenReplace(FullBegin, SymLoc, "cpp::ok",
                         "use 'cpp::ok' instead of 'fit::ok'");
        Check.requireHeader(FID, "src/__support/CPP/expected.h");
        return;
      }
      if (Sym == "failed") {
        HandledNNSLocs.insert(LocalBegin);
        emitTokenReplace(FullBegin, LocalBegin, "cpp",
                         "use 'cpp::failed' instead of 'fit::failed'");
        Check.requireHeader(FID, "src/__support/CPP/expected.h");
        return;
      }
      return;
    }

    if (NSName == "fbl") {
      if (Sym == "AllocChecker") {
        HandledNNSLocs.insert(LocalBegin);
        if (InGlobalAllocFunction) {
          emitTokenReplace(FullBegin, LocalBegin, "LIBC_NAMESPACE",
                           "use 'LIBC_NAMESPACE::AllocChecker' instead of "
                           "'fbl::AllocChecker'");
        } else {
          emitTokenReplace(FullBegin, ColonColonEnd, "",
                           "use 'AllocChecker' instead of 'fbl::AllocChecker'");
        }
        Check.requireHeader(FID, "src/__support/alloc-checker.h");
        return;
      }
      if (Sym == "make_unique_checked") {
        HandledNNSLocs.insert(LocalBegin);
        emitTokenReplace(
            FullBegin, ColonColonEnd, "",
            "use 'make_unique_checked' instead of 'fbl::make_unique_checked'");
        Check.requireHeader(FID, "src/__support/alloc-checker.h");
        return;
      }
      if (Sym == "Vector") {
        HandledNNSLocs.insert(LocalBegin);
        emitTokenReplace(FullBegin, SymLoc, "AllocCheckerVector",
                         "use 'AllocCheckerVector' instead of 'fbl::Vector'");
        Check.requireHeader(FID, "src/__support/alloc_checker_vector.h");
        return;
      }
      if (Sym == "Array") {
        HandledNNSLocs.insert(LocalBegin);
        emitTokenReplace(FullBegin, SymLoc, "HeapArray",
                         "use 'HeapArray' instead of 'fbl::Array'");
        Check.requireHeader(FID, "src/__support/heap_array.h");
        return;
      }
      if (Sym == "MakeArray") {
        HandledNNSLocs.insert(LocalBegin);
        emitTokenReplace(FullBegin, SymLoc, "make_heap_array",
                         "use 'make_heap_array' instead of 'fbl::MakeArray'");
        Check.requireHeader(FID, "src/__support/heap_array.h");
        return;
      }
      if (Sym == "unique_fd") {
        HandledNNSLocs.insert(LocalBegin);
        emitTokenReplace(FullBegin, SymLoc, "UniqueFd",
                         "use 'UniqueFd' instead of 'fbl::unique_fd'");
        Check.requireHeader(FID, "src/__support/OSUtil/unique_fd.h");
        return;
      }
      if (isFblIntrusiveSymbol(Sym)) {
        HandledNNSLocs.insert(LocalBegin);
        emitTokenReplace(
            FullBegin, ColonColonEnd, "",
            "remove 'fbl::' qualifier on migrated intrusive container");
        Check.requireHeader(FID, "src/__support/intrusive_containers.h");
        return;
      }
    }
  }

  void markAllNNSHandled(NestedNameSpecifierLoc NNS) {
    for (NestedNameSpecifierLoc Cur = NNS; Cur;) {
      const SourceLocation Loc =
          getEditableSpellingLoc(Cur.getLocalBeginLoc(), SM);
      if (Loc.isValid())
        HandledNNSLocs.insert(Loc);
      const auto Kind = Cur.getNestedNameSpecifier().getKind();
      if (Kind == NestedNameSpecifier::Kind::Namespace)
        Cur = Cur.castAsNamespaceAndPrefix().Prefix;
      else if (Kind == NestedNameSpecifier::Kind::Type)
        Cur = Cur.castAsTypeLoc().getPrefix();
      else
        break;
    }
  }

  void emitTokenReplace(SourceLocation BeginTok, SourceLocation EndTok,
                        StringRef Replacement, StringRef Msg) {
    if (!EmittedLocs.insert(BeginTok).second)
      return;
    Check.diag(BeginTok, Msg) << FixItHint::CreateReplacement(
        CharSourceRange::getTokenRange(BeginTok, EndTok), Replacement);
  }

  FuchsiaApiCheck &Check;
  ASTContext &Ctx;
  const SourceManager &SM;
  const LangOptions &LangOpts;
  bool InGlobalAllocFunction = false;
  llvm::SmallVector<OffsetInterval, 8> HandledRanges;
  llvm::DenseSet<SourceLocation> HandledNNSLocs;
  llvm::DenseSet<SourceLocation> EmittedLocs;
};

} // namespace

FuchsiaApiCheck::FuchsiaApiCheck(StringRef Name, ClangTidyContext *Context)
    : ClangTidyCheck(Name, Context),
      IncludePrefixMapRaw(Options.get("IncludePrefixMap", "")),
      IncludeReplaceMapRaw(Options.get("IncludeReplaceMap", "")),
      TidyContext(Context) {
  IncludePrefixMap = parseMappingOption(IncludePrefixMapRaw);
  for (const auto &[FromRaw, ToRaw] :
       parseMappingOption(IncludeReplaceMapRaw)) {
    bool DummyAngled = false;
    const StringRef CleanFrom = stripIncludeDelimiters(FromRaw, DummyAngled);
    if (CleanFrom.empty())
      continue;
    llvm::SmallVector<std::string, 2> Targets;
    for (const std::string &Item : parseListOption(ToRaw))
      Targets.push_back(Item);
    IncludeReplaceMap[CleanFrom] = std::move(Targets);
  }
}

void FuchsiaApiCheck::storeOptions(ClangTidyOptions::OptionMap &Opts) {
  Options.store(Opts, "IncludePrefixMap", IncludePrefixMapRaw);
  Options.store(Opts, "IncludeReplaceMap", IncludeReplaceMapRaw);
}

void FuchsiaApiCheck::recordInclude(FileID FID, RecordedInclude Inc) {
  FileStates[FID].Includes.push_back(std::move(Inc));
}

void FuchsiaApiCheck::recordMacroUse(FileID FID, RecordedMacroUse Use) {
  FileStates[FID].MacroUses.push_back(std::move(Use));
}

void FuchsiaApiCheck::recordDeadIfdef(FileID FID, RecordedDeadIfdef Dead) {
  FileStates[FID].DeadIfdefs.push_back(Dead);
}

void FuchsiaApiCheck::requireHeader(FileID FID, StringRef Header) {
  if (FID.isInvalid())
    return;
  FileMigrationState &State = FileStates[FID];
  if (State.RequiredHeaderSet.insert(Header).second)
    State.RequiredHeaders.push_back(Header.str());
}

void FuchsiaApiCheck::registerPPCallbacks(const SourceManager &SM,
                                          Preprocessor *PP,
                                          Preprocessor * /*ModuleExpanderPP*/) {
  this->SM = &SM;
  InlineDeclAttrFiles.clear();
  FileStates.clear();
  PP->addPPCallbacks(
      std::make_unique<FuchsiaApiPPCallbacks>(*this, SM, getLangOpts()));
}

void FuchsiaApiCheck::registerMatchers(MatchFinder *Finder) {
  Finder->addMatcher(translationUnitDecl().bind("tu"), this);
}

void FuchsiaApiCheck::check(const MatchFinder::MatchResult &Result) {
  if (!Result.Nodes.getNodeAs<TranslationUnitDecl>("tu"))
    return;
  this->SM = Result.SourceManager;
  TranslationUnitDecl *TU = Result.Context->getTranslationUnitDecl();
  InlineDeclAttrFiles =
      collectInlineDeclAttributesFiles(TU, *Result.SourceManager, getLangOpts(),
                                       TidyContext, getHeaderFileExtensions());
  FuchsiaApiASTVisitor Visitor(*this, *Result.Context, *Result.SourceManager,
                               getLangOpts());
  Visitor.TraverseDecl(TU);
}

void FuchsiaApiCheck::onEndOfTranslationUnit() {
  if (!SM)
    return;

  const auto ClassifyInclude =
      [this](const RecordedInclude &Inc,
             llvm::SmallVectorImpl<std::string> &OutTargets) -> bool {
    // 1. Exact IncludeReplaceMap match (takes precedence).
    if (const auto It = IncludeReplaceMap.find(Inc.FileName);
        It != IncludeReplaceMap.end()) {
      OutTargets.append(It->second.begin(), It->second.end());
      return true;
    }

    // 2. Built-in Fuchsia SDK / Zircon header replacements.
    const StringRef H = Inc.FileName;
    if (H == "lib/fit/result.h") {
      OutTargets.push_back("src/__support/CPP/expected.h");
      return true;
    }
    if (H == "lib/fit/defer.h" || H == "lib/fit/function.h")
      return true; // Delete dead Fuchsia fit headers.
    if (H == "fbl/alloc_checker.h") {
      OutTargets.push_back("src/__support/alloc-checker.h");
      return true;
    }
    if (H == "fbl/vector.h") {
      OutTargets.push_back("src/__support/alloc_checker_vector.h");
      return true;
    }
    if (H == "fbl/array.h") {
      OutTargets.push_back("src/__support/heap_array.h");
      return true;
    }
    if (H == "fbl/intrusive_double_list.h" ||
        H == "fbl/intrusive_single_list.h" ||
        H == "fbl/intrusive_container_utils.h") {
      OutTargets.push_back("src/__support/intrusive_containers.h");
      return true;
    }
    if (H == "fbl/unique_fd.h") {
      OutTargets.push_back("src/__support/OSUtil/unique_fd.h");
      return true;
    }
    if (H == "zircon/compiler.h") {
      OutTargets.push_back("src/__support/macros/attributes.h");
      return true;
    }
    if (H == "zircon/assert.h") {
      OutTargets.push_back("src/__support/libc_assert.h");
      return true;
    }
    if (H == "lib/arch/asm.h") {
      OutTargets.push_back("src/__support/macros/asm.h");
      return true;
    }

    // 3. Configurable IncludePrefixMap match (both angled and quoted).
    for (const auto &[FromPrefix, ToPrefix] : IncludePrefixMap) {
      if (H.starts_with(FromPrefix)) {
        OutTargets.push_back((ToPrefix + H.substr(FromPrefix.size())).str());
        return true;
      }
    }

    // 4. Relative quoted `#include` resolved against IncludePrefixMap.
    if (!Inc.IsAngled && !Inc.ResolvedPath.empty()) {
      const bool AlreadyMapped =
          llvm::any_of(IncludePrefixMap, [H](const auto &Entry) {
            return !Entry.second.empty() && H.starts_with(Entry.second);
          });
      if (!AlreadyMapped) {
        const StringRef Res(Inc.ResolvedPath);
        for (const auto &[FromPrefix, ToPrefix] : IncludePrefixMap) {
          if (FromPrefix.empty())
            continue;
          std::string Suffix;
          const std::string SlashPrefix = "/" + FromPrefix;
          if (const size_t Pos = Res.rfind(SlashPrefix); Pos != StringRef::npos)
            Suffix = Res.substr(Pos + SlashPrefix.size()).str();
          else if (Res.starts_with(FromPrefix))
            Suffix = Res.substr(FromPrefix.size()).str();
          else
            continue;
          const std::string Mapped = ToPrefix + Suffix;
          if (Mapped != H) {
            OutTargets.push_back(Mapped);
            return true;
          }
        }
      }
    }

    return false;
  };

  llvm::SmallVector<FileID, 16> SortedFIDs;
  SortedFIDs.reserve(FileStates.size());
  for (const auto &[FID, _] : FileStates)
    SortedFIDs.push_back(FID);
  llvm::sort(SortedFIDs);

  for (const FileID FID : SortedFIDs) {
    if (FID.isInvalid())
      continue;

    llvm::DenseSet<SourceLocation> SeenDeadIfdefs;
    const llvm::SmallVector<RecordedDeadIfdef, 2> DeadIfdefs =
        FileStates[FID].DeadIfdefs;
    for (const RecordedDeadIfdef &D : DeadIfdefs) {
      if (!SeenDeadIfdefs.insert(D.IfLoc).second)
        continue;
      if (D.ElseLoc.isValid()) {
        const CharSourceRange DeadBranchRange =
            getFullLineDeleteRange(D.IfLoc, D.ElseLoc, *SM);
        const CharSourceRange EndifRange =
            getFullLineDeleteRange(D.EndifLoc, D.EndifLoc, *SM);
        if (DeadBranchRange.isValid() && EndifRange.isValid()) {
          diag(D.IfLoc, "remove dead '#ifdef __Fuchsia__' conditional block")
              << FixItHint::CreateReplacement(DeadBranchRange, "")
              << FixItHint::CreateReplacement(EndifRange, "");
        }
      } else {
        const CharSourceRange WholeBlockRange =
            getFullLineDeleteRange(D.IfLoc, D.EndifLoc, *SM);
        if (WholeBlockRange.isValid()) {
          diag(D.IfLoc, "remove dead '#ifdef __Fuchsia__' conditional block")
              << FixItHint::CreateReplacement(WholeBlockRange, "");
        }
      }
    }

    llvm::DenseSet<SourceLocation> SeenMacros;
    const llvm::SmallVector<RecordedMacroUse, 8> MacroUses =
        FileStates[FID].MacroUses;
    for (const RecordedMacroUse &M : MacroUses) {
      if (!SeenMacros.insert(M.ExpansionLoc).second)
        continue;
      diag(M.ExpansionLoc, "use '%0' instead of Fuchsia macro '%1'")
          << M.Replacement << M.MacroName
          << FixItHint::CreateReplacement(
                 CharSourceRange::getTokenRange(M.ExpansionLoc, M.ExpansionLoc),
                 M.Replacement);
      if (!M.RequiredHeader.empty())
        requireHeader(FID, M.RequiredHeader);
    }

    const FileMigrationState &State = FileStates[FID];
    applyPlannedIncludeEdits(
        *this, FID, *SM, State.Includes, State.RequiredHeaders, ClassifyInclude,
        "remove unused or duplicate Fuchsia include '%0'",
        "replace Fuchsia include '%0' with llvm-libc internal header",
        "include llvm-libc internal support header '%0'",
        InlineDeclAttrFiles.contains(FID));
  }
}

} // namespace clang::tidy::llvmlibcmigrate
