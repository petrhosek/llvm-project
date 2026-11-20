//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "CppStdlibCheck.h"

#include "../utils/LexerUtils.h"
#include "HeaderMigrationUtils.h"
#include "LLVMLibcMigrateUtils.h"
#include "clang/AST/ASTContext.h"
#include "clang/AST/Decl.h"
#include "clang/AST/DeclCXX.h"
#include "clang/AST/DeclTemplate.h"
#include "clang/AST/Expr.h"
#include "clang/AST/ExprCXX.h"
#include "clang/AST/NestedNameSpecifier.h"
#include "clang/AST/RecursiveASTVisitor.h"
#include "clang/AST/TypeLoc.h"
#include "clang/ASTMatchers/ASTMatchFinder.h"
#include "clang/ASTMatchers/ASTMatchers.h"
#include "clang/Lex/Lexer.h"
#include "clang/Lex/PPCallbacks.h"
#include "clang/Lex/Preprocessor.h"
#include "llvm/ADT/DenseSet.h"
#include "llvm/ADT/STLExtras.h"
#include "llvm/ADT/StringSwitch.h"
#include <utility>

using namespace clang::ast_matchers;

namespace clang::tidy::llvmlibcmigrate {

static bool isRedirectedStdLikeNamespace(const NamespaceBaseDecl *ND) {
  if (!ND)
    return false;
  const NamespaceDecl *Canon = ND->getNamespace();
  if (!Canon)
    return false;
  const DeclContext *Parent = Canon->getParent();
  if (!Parent || !Parent->getRedeclContext()->isTranslationUnit())
    return false;
  const StringRef Name = Canon->getName();
  return Name == "std" || Name == "cpp20" || Name == "cpp23" || Name == "cpp26";
}

static bool isPreservedStdIdentifier(StringRef Name) {
  return Name == "align_val_t" || Name == "nothrow_t" || Name == "nothrow";
}

static std::optional<StringRef> mapStdSymbolToHeader(StringRef Sym) {
  return llvm::StringSwitch<std::optional<StringRef>>(Sym)
      // variant.h
      .Cases({"variant", "monostate", "visit", "holds_alternative", "get_if"},
             "src/__support/CPP/variant.h")
      .Cases({"variant_size", "variant_size_v", "variant_alternative",
              "variant_alternative_t", "variant_npos"},
             "src/__support/CPP/variant.h")
      .Cases({"in_place_type", "in_place_type_t", "in_place_index",
              "in_place_index_t"},
             "src/__support/CPP/variant.h")
      // array.h
      .Cases({"array", "to_array"}, "src/__support/CPP/array.h")
      // limits.h
      .Case("numeric_limits", "src/__support/CPP/limits.h")
      // memory.h
      .Cases({"unique_ptr", "make_unique", "make_unique_for_overwrite",
              "default_delete", "addressof", "construct_at", "destroy_at"},
             "src/__support/CPP/memory.h")
      // bit.h
      .Cases({"bit_cast", "byteswap", "has_single_bit", "bit_width", "bit_ceil",
              "bit_floor"},
             "src/__support/CPP/bit.h")
      .Cases({"countl_zero", "countl_one", "countr_zero", "countr_one",
              "popcount", "rotl", "rotr", "endian"},
             "src/__support/CPP/bit.h")
      // optional.h
      .Cases({"optional", "nullopt", "nullopt_t", "make_optional"},
             "src/__support/CPP/optional.h")
      // span.h
      .Cases({"span", "dynamic_extent", "as_bytes", "as_writable_bytes"},
             "src/__support/CPP/span.h")
      // string_view.h & string.h
      .Cases({"string_view", "basic_string_view"},
             "src/__support/CPP/string_view.h")
      .Cases({"string", "to_string"}, "src/__support/CPP/string.h")
      // inplace_vector.h
      .Case("inplace_vector", "src/__support/CPP/inplace_vector.h")
      // concepts.h
      .Cases({"same_as", "derived_from", "convertible_to",
              "common_reference_with", "common_with"},
             "src/__support/CPP/concepts.h")
      .Cases({"integral", "signed_integral", "unsigned_integral",
              "floating_point", "assignable_from"},
             "src/__support/CPP/concepts.h")
      .Cases({"swappable", "swappable_with", "destructible",
              "constructible_from", "default_initializable"},
             "src/__support/CPP/concepts.h")
      .Cases({"move_constructible", "copy_constructible", "equality_comparable",
              "equality_comparable_with"},
             "src/__support/CPP/concepts.h")
      .Cases({"totally_ordered", "totally_ordered_with", "movable", "copyable",
              "semiregular", "regular"},
             "src/__support/CPP/concepts.h")
      .Cases({"invocable", "regular_invocable", "predicate", "relation",
              "equivalence_relation", "strict_weak_order"},
             "src/__support/CPP/concepts.h")
      // ranges.h
      .Cases({"ranges", "views"}, "src/__support/CPP/ranges.h")
      // algorithm.h
      .Cases({"max", "min", "minmax", "clamp", "fill", "fill_n", "copy",
              "copy_n", "copy_backward", "move_backward"},
             "src/__support/CPP/algorithm.h")
      .Cases({"find", "find_if", "find_if_not", "all_of", "any_of", "none_of",
              "count", "count_if", "equal"},
             "src/__support/CPP/algorithm.h")
      .Cases({"lexicographical_compare", "lower_bound", "upper_bound", "sort",
              "is_sorted", "reverse", "transform"},
             "src/__support/CPP/algorithm.h")
      // compare.h
      .Cases({"strong_ordering", "weak_ordering", "partial_ordering",
              "compare_three_way", "three_way_comparable",
              "three_way_comparable_with"},
             "src/__support/CPP/compare.h")
      // tuple.h
      .Cases({"tuple", "make_tuple", "tie", "forward_as_tuple", "tuple_cat",
              "tuple_size", "tuple_size_v", "tuple_element", "tuple_element_t",
              "apply"},
             "src/__support/CPP/tuple.h")
      // functional.h
      .Cases({"function", "invoke", "identity", "plus", "minus", "multiplies",
              "equal_to", "not_equal_to", "less", "less_equal", "greater",
              "greater_equal", "reference_wrapper", "ref", "cref"},
             "src/__support/CPP/functional.h")
      // iterator.h
      .Cases({"reverse_iterator", "make_reverse_iterator",
              "back_insert_iterator", "back_inserter", "begin", "end", "cbegin",
              "cend", "rbegin", "rend", "size", "ssize", "empty", "data",
              "next", "prev", "distance", "advance"},
             "src/__support/CPP/iterator.h")
      .Cases({"contiguous_iterator", "forward_iterator",
              "bidirectional_iterator", "random_access_iterator",
              "input_iterator", "output_iterator", "input_or_output_iterator",
              "sentinel_for"},
             "src/__support/CPP/iterator.h")
      // initializer_list.h
      .Case("initializer_list", "src/__support/CPP/initializer_list.h")
      // utility.h
      .Cases({"move",
              "forward",
              "exchange",
              "swap",
              "pair",
              "make_pair",
              "in_place",
              "in_place_t",
              "integer_sequence",
              "index_sequence",
              "make_integer_sequence",
              "make_index_sequence",
              "index_sequence_for",
              "declval",
              "as_const",
              "cmp_equal",
              "cmp_not_equal",
              "cmp_less",
              "cmp_greater",
              "cmp_less_equal",
              "cmp_greater_equal",
              "in_range"},
             "src/__support/CPP/utility.h")
      .Default(std::nullopt);
}

static bool isPosixSyscallName(StringRef Name) {
  return llvm::StringSwitch<bool>(Name)
      .Cases({"mmap", "munmap", "mprotect", "open", "close"}, true)
      .Cases({"read", "pread", "write", "writev", "fstat"}, true)
      .Case("_exit", true)
      .Default(false);
}

static bool isExactPageSizeSysconfArg(StringRef RawArg,
                                      const LangOptions &LangOpts) {
  struct RawTok {
    tok::TokenKind Kind;
    StringRef Spelling;
  };

  llvm::SmallVector<RawTok, 4> Toks;
  const std::string NullTerm(RawArg);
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
    Toks.push_back({T.getKind(), RawArg.slice(B, B + T.getLength())});
  }

  size_t Begin = 0;
  size_t End = Toks.size();
  while (Begin + 2 <= End && Toks[Begin].Kind == tok::l_paren &&
         Toks[End - 1].Kind == tok::r_paren) {
    int Depth = 0;
    bool ClosesBeforeEnd = false;
    for (size_t I = Begin; I + 1 < End; ++I) {
      if (Toks[I].Kind == tok::l_paren) {
        ++Depth;
      } else if (Toks[I].Kind == tok::r_paren && --Depth == 0) {
        ClosesBeforeEnd = true;
        break;
      }
    }
    if (ClosesBeforeEnd)
      break;
    ++Begin;
    --End;
  }

  if (End - Begin != 1 || Toks[Begin].Kind != tok::raw_identifier)
    return false;
  const StringRef Ident = Toks[Begin].Spelling;
  return Ident == "_SC_PAGESIZE" || Ident == "_SC_PAGE_SIZE";
}

static bool isFitResultTemplate(TemplateName TN) {
  const TemplateDecl *TD = TN.getAsTemplateDecl();
  if (!TD || TD->getName() != "result")
    return false;
  for (const DeclContext *DC = TD->getDeclContext(); DC; DC = DC->getParent())
    if (const auto *ND = dyn_cast<NamespaceDecl>(DC);
        ND && ND->getName() == "fit")
      return true;
  return false;
}

static void recordTransitiveStdHeadersInText(StringRef Text,
                                             const LangOptions &LangOpts,
                                             FileID FID,
                                             CppStdlibCheck &Check) {
  struct RawTok {
    tok::TokenKind Kind;
    StringRef Spelling;
  };

  llvm::SmallVector<RawTok, 16> Toks;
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
    Toks.push_back({T.getKind(), Text.slice(B, B + T.getLength())});
  }

  for (size_t I = 0; I + 2 < Toks.size(); ++I) {
    if (Toks[I].Kind != tok::raw_identifier ||
        Toks[I + 1].Kind != tok::coloncolon)
      continue;
    const StringRef NS = Toks[I].Spelling;
    if (NS != "std" && NS != "cpp20" && NS != "cpp23" && NS != "cpp26")
      continue;
    size_t IdentIdx = I + 2;
    if (Toks[IdentIdx].Kind == tok::raw_identifier &&
        Toks[IdentIdx].Spelling == "template" && IdentIdx + 1 < Toks.size())
      ++IdentIdx;
    if (Toks[IdentIdx].Kind != tok::raw_identifier)
      continue;
    const StringRef Sym = Toks[IdentIdx].Spelling;
    if (Sym == "va_list")
      Check.requireHeader(FID, "<stdarg.h>");
    else if (Sym == "atomic" || Sym == "atomic_ref" || Sym == "memory_order" ||
             mapMemoryOrderConstant(Sym))
      Check.requireHeader(FID, "src/__support/CPP/atomic.h");
    else if (Sym == "mutex")
      Check.requireHeader(FID, "src/__support/threads/mutex.h");
    else if (const std::optional<StringRef> Hdr = mapStdSymbolToHeader(Sym))
      Check.requireHeader(FID, *Hdr);
  }
}

namespace {

class CppStdlibPPCallbacks : public PPCallbacks {
public:
  CppStdlibPPCallbacks(CppStdlibCheck &Check, const SourceManager &SM,
                       const LangOptions &LangOpts)
      : Check(Check), SM(SM), LangOpts(LangOpts) {}

  void InclusionDirective(SourceLocation HashLoc, const Token & /*IncludeTok*/,
                          StringRef FileName, bool IsAngled,
                          CharSourceRange FilenameRange,
                          OptionalFileEntryRef /*File*/,
                          StringRef /*SearchPath*/, StringRef /*RelativePath*/,
                          const Module * /*SuggestedModule*/,
                          bool /*ModuleImported*/,
                          SrcMgr::CharacteristicKind /*FileType*/) override {
    if (!isEditableLocation(HashLoc, SM))
      return;
    const FileID FID = SM.getFileID(SM.getFileLoc(HashLoc));
    Check.recordInclude(FID,
                        {HashLoc, FilenameRange, FileName.str(), IsAngled, {}});
  }

  void MacroExpands(const Token &MacroNameTok, const MacroDefinition & /*MD*/,
                    SourceRange Range, const MacroArgs * /*Args*/) override {
    const IdentifierInfo *II = MacroNameTok.getIdentifierInfo();
    if (!II)
      return;
    const StringRef Name = II->getName();
    if (Name != "assert" && Name != "errno" && Name != "putc")
      return;

    const SourceLocation ExpLoc = SM.getExpansionLoc(Range.getBegin());
    if (!isEditableLocation(ExpLoc, SM))
      return;

    // Verify the spelling at the expansion location is literally the macro name
    // so expansions inside wrapper macros like LIBC_ASSERT or libc_errno are
    // never rewritten.
    if (Lexer::getSourceText(CharSourceRange::getTokenRange(ExpLoc, ExpLoc), SM,
                             LangOpts) != Name)
      return;

    const FileID FID = SM.getFileID(ExpLoc);
    if (Name == "putc") {
      Check.markUsage(FID, CppStdlibCheck::TrackedUsage::StdioFileType);
      Check.markUsage(FID, CppStdlibCheck::TrackedUsage::Putc);
      Check.requireHeader(FID, "hdr/types/FILE.h");
      Check.requireHeader(FID, "hdr/func/putc.h");
    }

    const SourceLocation ExpEndLoc =
        SM.getExpansionRange(Range).getAsRange().getEnd();
    Check.recordMacroUse(FID, {ExpLoc, ExpEndLoc, Name.str()});
  }

private:
  CppStdlibCheck &Check;
  const SourceManager &SM;
  const LangOptions &LangOpts;
};

class SkippedRangeCollector
    : public RecursiveASTVisitor<SkippedRangeCollector> {
public:
  SkippedRangeCollector(CppStdlibCheck &Check, const SourceManager &SM,
                        const LangOptions &LangOpts, bool SkipTwoArgFitResult)
      : Check(Check), SM(SM), LangOpts(LangOpts),
        SkipTwoArgFitResult(SkipTwoArgFitResult) {}

  bool shouldVisitTemplateInstantiations() const { return false; }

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

  bool
  VisitClassTemplateSpecializationDecl(ClassTemplateSpecializationDecl *CTSD) {
    if (!isEditableLocation(CTSD->getLocation(), SM))
      return true;
    const ClassTemplateDecl *Tpl = CTSD->getSpecializedTemplate();
    if (Tpl && Tpl->getName() == "hash" && Tpl->isInStdNamespace() &&
        CTSD->getLexicalDeclContext()->isTranslationUnit()) {
      const NestedNameSpecifierLoc QLoc = CTSD->getQualifierLoc();
      if (QLoc) {
        for (NestedNameSpecifierLoc Cur = QLoc; Cur;) {
          SkippedNNSLocs.insert(SM.getFileLoc(Cur.getLocalBeginLoc()));
          if (Cur.getNestedNameSpecifier().getKind() ==
              NestedNameSpecifier::Kind::Namespace)
            Cur = Cur.castAsNamespaceAndPrefix().Prefix;
          else
            break;
        }
      }
    }
    return true;
  }

  bool VisitTemplateSpecializationTypeLoc(TemplateSpecializationTypeLoc TSTL) {
    const SourceLocation BeginLoc =
        getEditableSpellingLoc(TSTL.getBeginLoc(), SM);
    if (!SkipTwoArgFitResult || BeginLoc.isInvalid())
      return true;
    if (TSTL.getNumArgs() != 2)
      return true;
    if (!isFitResultTemplate(TSTL.getTypePtr()->getTemplateName()))
      return true;

    const SourceLocation LAngle =
        getEditableSpellingLoc(TSTL.getLAngleLoc(), SM);
    const SourceLocation RAngle =
        getEditableSpellingLoc(TSTL.getRAngleLoc(), SM);
    if (LAngle.isInvalid() || RAngle.isInvalid())
      return true;
    const auto [FID0, Off0] = SM.getDecomposedLoc(LAngle);
    const auto [FID1, Off1] = SM.getDecomposedLoc(RAngle);
    if (FID0 == FID1 && Off0 <= Off1) {
      SkippedRanges.push_back({FID0, Off0, Off1});
      bool Invalid = false;
      const StringRef Buf = SM.getBufferData(FID0, &Invalid);
      if (!Invalid && Off0 + 1 <= Off1 && Off1 <= Buf.size()) {
        recordTransitiveStdHeadersInText(Buf.slice(Off0 + 1, Off1), LangOpts,
                                         FID0, Check);
      }
    }
    return true;
  }

  llvm::DenseSet<SourceLocation> SkippedNNSLocs;
  llvm::SmallVector<OffsetInterval, 8> SkippedRanges;

private:
  CppStdlibCheck &Check;
  const SourceManager &SM;
  const LangOptions &LangOpts;
  bool SkipTwoArgFitResult;
};

class CppStdlibASTVisitor : public RecursiveASTVisitor<CppStdlibASTVisitor> {
public:
  CppStdlibASTVisitor(CppStdlibCheck &Check, const SourceManager &SM,
                      const LangOptions &LangOpts, bool MigratePosixApis,
                      llvm::DenseSet<SourceLocation> &SkippedNNSLocs,
                      llvm::SmallVectorImpl<OffsetInterval> &SkippedRanges)
      : Check(Check), SM(SM), LangOpts(LangOpts),
        MigratePosixApis(MigratePosixApis), SkippedNNSLocs(SkippedNNSLocs),
        SkippedRanges(SkippedRanges) {}

  bool shouldVisitTemplateInstantiations() const { return false; }

  bool isNNSHandled(SourceLocation Loc) const {
    return HandledNNSLocs.contains(Loc) || SkippedNNSLocs.contains(Loc);
  }

  bool isLocEmitted(SourceLocation Loc) const {
    return EmittedLocs.contains(Loc);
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

  bool VisitFunctionDecl(FunctionDecl *FD) {
    if (!FD->getIdentifier() || FD->getName() != "__libcpp_verbose_abort" ||
        !FD->isInStdNamespace())
      return true;
    if (!FD->getLexicalDeclContext()->isTranslationUnit())
      return true;
    const SourceLocation StartLoc = getEarliestDeclFileLoc(FD, SM);
    if (!isEditableLocation(StartLoc, SM))
      return true;

    SourceLocation EndLoc = SM.getFileLoc(FD->getEndLoc());
    if (!FD->doesThisDeclarationHaveABody()) {
      if (const std::optional<Token> Next =
              utils::lexer::findNextTokenSkippingComments(EndLoc, SM, LangOpts);
          Next && Next->is(tok::semi))
        EndLoc = Next->getLocation();
    }
    const SourceLocation AfterEnd =
        Lexer::getLocForEndOfToken(EndLoc, 0, SM, LangOpts);
    const auto [FID0, Off0] = SM.getDecomposedLoc(StartLoc);
    const auto [FID1, Off1] = SM.getDecomposedLoc(AfterEnd);
    if (FID0 == FID1 && Off0 < Off1) {
      SkippedRanges.push_back({FID0, Off0, Off1});
      const CharSourceRange LineRange =
          getFullLineDeleteRange(StartLoc, EndLoc, SM);
      Check.diag(StartLoc,
                 "remove libc++-specific 'std::__libcpp_verbose_abort' "
                 "declaration in freestanding llvm-libc")
          << FixItHint::CreateReplacement(
                 LineRange.isValid()
                     ? LineRange
                     : CharSourceRange::getCharRange(StartLoc, AfterEnd),
                 "");
    }
    return true;
  }

  bool VisitVarDecl(VarDecl *VD) {
    if (VD->isImplicit() || isa<ParmVarDecl>(VD))
      return true;
    if (VD->getTSCSpec() != TSCS_thread_local && !VD->hasAttrs())
      return true;

    const SourceLocation StartLoc = getEarliestDeclFileLoc(VD, SM);
    const SourceLocation EndLoc = getEditableSpellingLoc(VD->getLocation(), SM);
    if (StartLoc.isInvalid() || EndLoc.isInvalid() ||
        !isEditableLocation(StartLoc, SM))
      return true;

    const auto [FID, StartOff] = SM.getDecomposedLoc(SM.getFileLoc(StartLoc));
    const auto [EndFID, EndOff] = SM.getDecomposedLoc(EndLoc);
    if (FID.isInvalid() || FID != EndFID || StartOff >= EndOff)
      return true;

    bool Invalid = false;
    const StringRef Buf = SM.getBufferData(FID, &Invalid);
    if (Invalid || EndOff > Buf.size())
      return true;

    const StringRef Slice = Buf.slice(StartOff, EndOff);
    const std::string NullTerm(Slice);
    Lexer RawLex(SourceLocation::getFromRawEncoding(1), LangOpts,
                 NullTerm.c_str(), NullTerm.c_str(),
                 NullTerm.c_str() + NullTerm.size());
    RawLex.SetCommentRetentionState(false);

    const SourceLocation FileStart = SM.getLocForStartOfFile(FID);
    int ParenDepth = 0;
    int AngleDepth = 0;
    int SquareDepth = 0;
    int BraceDepth = 0;
    Token Tok;
    bool Done = false;
    while (!Done) {
      Done = RawLex.LexFromRawLexer(Tok);
      if (Tok.is(tok::eof))
        break;
      switch (Tok.getKind()) {
      case tok::l_paren:
        ++ParenDepth;
        continue;
      case tok::r_paren:
        if (ParenDepth > 0)
          --ParenDepth;
        continue;
      case tok::l_square:
        ++SquareDepth;
        continue;
      case tok::r_square:
        if (SquareDepth > 0)
          --SquareDepth;
        continue;
      case tok::l_brace:
        ++BraceDepth;
        continue;
      case tok::r_brace:
        if (BraceDepth > 0)
          --BraceDepth;
        continue;
      case tok::less:
        if (ParenDepth == 0 && SquareDepth == 0 && BraceDepth == 0)
          ++AngleDepth;
        continue;
      case tok::greater:
        if (ParenDepth == 0 && SquareDepth == 0 && BraceDepth == 0 &&
            AngleDepth > 0)
          --AngleDepth;
        continue;
      case tok::greatergreater:
        if (ParenDepth == 0 && SquareDepth == 0 && BraceDepth == 0)
          AngleDepth = AngleDepth >= 2 ? AngleDepth - 2 : 0;
        continue;
      default:
        break;
      }

      if (ParenDepth != 0 || AngleDepth != 0 || SquareDepth != 0 ||
          BraceDepth != 0 || !Tok.is(tok::raw_identifier))
        continue;

      const unsigned RelOff = Tok.getLocation().getRawEncoding() - 1;
      const StringRef Spelling = Slice.slice(RelOff, RelOff + Tok.getLength());
      if (Spelling != "constinit" && Spelling != "thread_local")
        continue;

      const SourceLocation TokLoc =
          FileStart.getLocWithOffset(StartOff + RelOff);
      if (isOffsetInIntervals(TokLoc, SM, SkippedRanges) ||
          !EmittedLocs.insert(TokLoc).second)
        continue;

      const StringRef MacroReplacement =
          (Spelling == "constinit") ? "LIBC_CONSTINIT" : "LIBC_THREAD_LOCAL";
      Check.diag(TokLoc, "use '%0' instead of '%1'")
          << MacroReplacement << Spelling
          << FixItHint::CreateReplacement(
                 CharSourceRange::getTokenRange(TokLoc, TokLoc),
                 MacroReplacement);
      Check.requireHeader(FID, "src/__support/macros/attributes.h");
    }
    return true;
  }

  bool VisitUsingDirectiveDecl(UsingDirectiveDecl *UDD) {
    const SourceLocation Loc = getEditableSpellingLoc(UDD->getLocation(), SM);
    if (Loc.isInvalid() || isOffsetInIntervals(Loc, SM, SkippedRanges))
      return true;

    const NestedNameSpecifierLoc QLoc = UDD->getQualifierLoc();
    if (!QLoc)
      return true;

    const NestedNameSpecifierLoc Root = findRedirectedRootNNS(QLoc);
    if (!Root)
      return true;

    markAllNNSHandled(QLoc);
    const SourceLocation RootBegin =
        getEditableSpellingLoc(Root.getBeginLoc(), SM);
    const SourceLocation RootIdent =
        getEditableSpellingLoc(Root.getLocalBeginLoc(), SM);
    if (RootBegin.isInvalid() || RootIdent.isInvalid() ||
        !EmittedLocs.insert(RootIdent).second)
      return true;

    const NamedDecl *Nom = UDD->getNominatedNamespaceAsWritten();
    const StringRef NomName =
        (Nom && Nom->getIdentifier()) ? Nom->getName() : StringRef();
    const bool DirectRoot = (QLoc == Root);

    StringRef Replacement = "cpp";
    if (DirectRoot &&
        (NomName == "string_view_literals" || NomName == "string_literals")) {
      Replacement = "cpp::literals";
      Check.requireHeader(SM.getFileID(RootIdent),
                          NomName == "string_view_literals"
                              ? "src/__support/CPP/string_view.h"
                              : "src/__support/CPP/string.h");
    }

    Check.diag(RootIdent, "use 'cpp' namespace instead of '%0'")
        << getNamespacePrintedName(Root)
        << FixItHint::CreateReplacement(
               CharSourceRange::getTokenRange(RootBegin, RootIdent),
               Replacement);
    return true;
  }

  bool VisitUsingDecl(UsingDecl *UD) {
    const SourceLocation Loc = getEditableSpellingLoc(UD->getLocation(), SM);
    if (Loc.isInvalid() || isOffsetInIntervals(Loc, SM, SkippedRanges))
      return true;

    const NestedNameSpecifierLoc QLoc = UD->getQualifierLoc();
    if (!QLoc)
      return true;

    const NestedNameSpecifierLoc Root = findRedirectedRootNNS(QLoc);
    if (!Root)
      return true;

    const StringRef TargetName = UD->getNameInfo().getName().isIdentifier()
                                     ? UD->getName()
                                     : StringRef();
    if (QLoc == Root) {
      if (isPreservedStdIdentifier(TargetName)) {
        markAllNNSHandled(QLoc);
        return true;
      }
      if (isStrippedGlobalCType(TargetName)) {
        markAllNNSHandled(QLoc);
        const SourceLocation Begin =
            getEditableSpellingLoc(Root.getBeginLoc(), SM);
        const SourceLocation End =
            getEditableSpellingLoc(Root.getLocalEndLoc(), SM);
        if (Begin.isValid() && End.isValid() &&
            EmittedLocs.insert(Begin).second) {
          if (TargetName == "va_list")
            Check.requireHeader(SM.getFileID(Begin), "<stdarg.h>");
          Check.diag(Begin, "use global C type '%0' instead of 'std::%0'")
              << TargetName
              << FixItHint::CreateReplacement(
                     CharSourceRange::getTokenRange(Begin, End), "::");
        }
        return true;
      }
    }
    return true;
  }

  bool VisitTypedefTypeLoc(TypedefTypeLoc TTL) {
    checkTrackedCType(TTL.getTypePtr()->getDecl(), TTL.getNameLoc());
    return true;
  }

  bool VisitUsingTypeLoc(UsingTypeLoc UTL) {
    checkTrackedCType(UTL.getTypePtr()->getDecl(), UTL.getNameLoc());
    return true;
  }

  bool VisitRecordTypeLoc(RecordTypeLoc RTL) {
    checkTrackedCType(RTL.getDecl(), RTL.getNameLoc());
    return true;
  }

  bool VisitCXXDeleteExpr(CXXDeleteExpr *DE) {
    const SourceLocation Loc = getEditableSpellingLoc(DE->getBeginLoc(), SM);
    if (Loc.isValid())
      Check.requireHeader(SM.getFileID(Loc), "src/__support/CPP/new.h");
    return true;
  }

  bool VisitCXXNewExpr(CXXNewExpr *NE) {
    const SourceLocation Loc = getEditableSpellingLoc(NE->getBeginLoc(), SM);
    if (Loc.isValid() && NE->getNumPlacementArgs() > 0)
      Check.requireHeader(SM.getFileID(Loc), "src/__support/CPP/new.h");
    return true;
  }

  bool VisitCallExpr(CallExpr *CE) {
    const Expr *Callee = CE->getCallee()->IgnoreParenImpCasts();
    const SourceLocation CalleeBegin =
        getEditableSpellingLoc(Callee->getBeginLoc(), SM);
    const SourceLocation CallBegin =
        getEditableSpellingLoc(CE->getBeginLoc(), SM);
    if (CalleeBegin.isInvalid() || CallBegin.isInvalid() ||
        isOffsetInIntervals(CalleeBegin, SM, SkippedRanges))
      return true;

    const FileID FID = SM.getFileID(CalleeBegin);

    // Ensure explicit operator new / delete calls pull in CPP/new.h.
    if (const FunctionDecl *DirectFD = CE->getDirectCallee()) {
      switch (DirectFD->getOverloadedOperator()) {
      case OO_New:
      case OO_Array_New:
      case OO_Delete:
      case OO_Array_Delete:
        Check.requireHeader(FID, "src/__support/CPP/new.h");
        return true;
      default:
        break;
      }
    }

    NestedNameSpecifierLoc CalleeQLoc;
    SourceLocation CalleeEnd = getEditableSpellingLoc(Callee->getEndLoc(), SM);
    const FunctionDecl *ResolvedFD = nullptr;

    if (const auto *DRE = dyn_cast<DeclRefExpr>(Callee)) {
      CalleeQLoc = DRE->getQualifierLoc();
      CalleeEnd = getEditableSpellingLoc(DRE->getNameInfo().getEndLoc(), SM);
      ResolvedFD = dyn_cast<FunctionDecl>(DRE->getDecl());
    } else if (const auto *ULE = dyn_cast<UnresolvedLookupExpr>(Callee)) {
      CalleeQLoc = ULE->getQualifierLoc();
      CalleeEnd = getEditableSpellingLoc(ULE->getNameInfo().getEndLoc(), SM);
      for (const NamedDecl *ND : ULE->decls()) {
        if (const auto *FTD = dyn_cast<FunctionTemplateDecl>(ND))
          ND = FTD->getTemplatedDecl();
        if (const auto *FD = dyn_cast<FunctionDecl>(ND);
            FD &&
            (FD->isInStdNamespace() ||
             FD->getDeclContext()->getRedeclContext()->isTranslationUnit())) {
          ResolvedFD = FD;
          break;
        }
      }
    } else {
      return true;
    }

    if (CalleeEnd.isInvalid() || !ResolvedFD || !ResolvedFD->getIdentifier())
      return true;

    const bool InStd = ResolvedFD->isInStdNamespace();
    const bool InGlobal =
        ResolvedFD->getDeclContext()->getRedeclContext()->isTranslationUnit();
    if (!InStd && !InGlobal)
      return true;

    const StringRef FnName = ResolvedFD->getName();

    const auto ReplaceCallee = [&](StringRef NewCallee,
                                   StringRef DiagMsg) -> bool {
      if (CalleeQLoc)
        markAllNNSHandled(CalleeQLoc);
      if (!EmittedLocs.insert(CalleeBegin).second)
        return false;
      Check.diag(CalleeBegin, DiagMsg)
          << FnName
          << FixItHint::CreateReplacement(
                 CharSourceRange::getTokenRange(CalleeBegin, CalleeEnd),
                 NewCallee);
      return true;
    };

    if (FnName == "__libcpp_verbose_abort" && InStd) {
      if (CalleeQLoc)
        markAllNNSHandled(CalleeQLoc);
      const SourceLocation RParen =
          getEditableSpellingLoc(CE->getRParenLoc(), SM);
      if (RParen.isValid() && EmittedLocs.insert(CalleeBegin).second) {
        Check.diag(CalleeBegin, "use '__builtin_trap()' instead of 'std::%0'")
            << FnName
            << FixItHint::CreateReplacement(
                   CharSourceRange::getTokenRange(CalleeBegin, RParen),
                   "__builtin_trap()");
      }
      return true;
    }

    if (FnName == "memcpy" && CE->getNumArgs() == 3) {
      ReplaceCallee("inline_memcpy", "use 'inline_memcpy' instead of '%0'");
      Check.markUsage(FID, CppStdlibCheck::TrackedUsage::Memcpy);
      Check.requireHeader(FID, "src/string/memory_utils/inline_memcpy.h");
      return true;
    }

    if (FnName == "memset" && CE->getNumArgs() == 3) {
      if (CalleeQLoc)
        markAllNNSHandled(CalleeQLoc);
      if (EmittedLocs.insert(CalleeBegin).second) {
        const auto Builder =
            Check.diag(CalleeBegin, "use 'inline_memset' instead of '%0'")
            << FnName
            << FixItHint::CreateReplacement(
                   CharSourceRange::getTokenRange(CalleeBegin, CalleeEnd),
                   "inline_memset");
        const Expr *ValArg = CE->getArg(1)->IgnoreImpCasts();
        const bool IsZeroLit = isa<IntegerLiteral>(ValArg);
        const bool IsAlreadyByte =
            !ValArg->isTypeDependent() &&
            ValArg->getType()->isSpecificBuiltinType(BuiltinType::UChar);
        if (!IsZeroLit && !IsAlreadyByte) {
          const SourceLocation ArgBegin =
              getEditableSpellingLoc(ValArg->getBeginLoc(), SM);
          const SourceLocation ArgEndTok =
              getEditableSpellingLoc(ValArg->getEndLoc(), SM);
          if (ArgBegin.isValid() && ArgEndTok.isValid()) {
            const SourceLocation ArgEnd =
                Lexer::getLocForEndOfToken(ArgEndTok, 0, SM, LangOpts);
            if (ArgEnd.isValid()) {
              Builder << FixItHint::CreateInsertion(ArgBegin,
                                                    "static_cast<uint8_t>(")
                      << FixItHint::CreateInsertion(ArgEnd, ")");
            }
          }
        }
      }
      Check.markUsage(FID, CppStdlibCheck::TrackedUsage::Memset);
      Check.requireHeader(FID, "src/string/memory_utils/inline_memset.h");
      return true;
    }

    if (FnName == "memcmp" && CE->getNumArgs() == 3) {
      ReplaceCallee("inline_memcmp", "use 'inline_memcmp' instead of '%0'");
      Check.markUsage(FID, CppStdlibCheck::TrackedUsage::Memcmp);
      Check.requireHeader(FID, "src/string/memory_utils/inline_memcmp.h");
      return true;
    }

    if (FnName == "strlen" && CE->getNumArgs() == 1) {
      ReplaceCallee("internal::string_length",
                    "use 'internal::string_length' instead of '%0'");
      Check.markUsage(FID, CppStdlibCheck::TrackedUsage::Strlen);
      Check.requireHeader(FID, "src/string/string_length.h");
      return true;
    }

    if (FnName == "abort" && CE->getNumArgs() == 0) {
      ReplaceCallee("__builtin_trap", "use '__builtin_trap' instead of '%0'");
      return true;
    }

    if (FnName == "free" && CE->getNumArgs() == 1) {
      Check.markUsage(FID, CppStdlibCheck::TrackedUsage::Free);
      Check.requireHeader(FID, "hdr/func/free.h");
      const bool AlreadyGlobalQualified =
          CalleeQLoc && CalleeQLoc.getNestedNameSpecifier().getKind() ==
                            NestedNameSpecifier::Kind::Global;
      if (!AlreadyGlobalQualified)
        ReplaceCallee("::free", "use '::free' instead of '%0'");
      return true;
    }

    if ((FnName == "putc" || FnName == "_IO_putc") && CE->getNumArgs() == 2) {
      Check.markUsage(FID, CppStdlibCheck::TrackedUsage::StdioFileType);
      Check.markUsage(FID, CppStdlibCheck::TrackedUsage::Putc);
      Check.requireHeader(FID, "hdr/types/FILE.h");
      Check.requireHeader(FID, "hdr/func/putc.h");
      if (FnName == "putc") {
        const bool AlreadyGlobalQualified =
            CalleeQLoc && CalleeQLoc.getNestedNameSpecifier().getKind() ==
                              NestedNameSpecifier::Kind::Global;
        if (!AlreadyGlobalQualified) {
          ReplaceCallee("::putc", (CalleeQLoc && InStd)
                                      ? "use '::putc' instead of 'std::%0'"
                                      : "use '::putc' instead of '%0'");
        }
      }
      return true;
    }

    if (FnName == "fprintf") {
      if (CalleeQLoc && InStd)
        ReplaceCallee("fprintf", "use internal 'fprintf' instead of 'std::%0'");
      Check.markUsage(FID, CppStdlibCheck::TrackedUsage::StdioFileType);
      Check.markUsage(FID, CppStdlibCheck::TrackedUsage::Fprintf);
      Check.requireHeader(FID, "hdr/types/FILE.h");
      Check.requireHeader(FID, "src/stdio/fprintf.h");
      return true;
    }

    if (!MigratePosixApis)
      return true;

    if (FnName == "strerror" && CE->getNumArgs() == 1) {
      ReplaceCallee("posix_compat::strerror",
                    "use 'posix_compat::strerror' instead of '%0'");
      Check.markUsage(FID, CppStdlibCheck::TrackedUsage::Strerror);
      Check.requireHeader(FID, "src/__support/OSUtil/posix_syscalls.h");
      return true;
    }

    if (FnName == "vasprintf" && CE->getNumArgs() == 3) {
      ReplaceCallee("printf_core::vasprintf_compat",
                    "use 'printf_core::vasprintf_compat' instead of '%0'");
      Check.markUsage(FID, CppStdlibCheck::TrackedUsage::Vasprintf);
      Check.requireHeader(FID,
                          "src/__support/printf_core/vasprintf_internal.h");
      return true;
    }

    if (FnName == "sysconf" && CE->getNumArgs() == 1 && InGlobal) {
      const SourceLocation RParen =
          getEditableSpellingLoc(CE->getRParenLoc(), SM);
      const std::optional<Token> LParenTok =
          utils::lexer::findNextTokenSkippingComments(CalleeEnd, SM, LangOpts);
      if (RParen.isValid() && LParenTok && LParenTok->is(tok::l_paren)) {
        const SourceLocation AfterLParen = Lexer::getLocForEndOfToken(
            LParenTok->getLocation(), 0, SM, LangOpts);
        if (AfterLParen.isValid() && AfterLParen < RParen) {
          const StringRef ArgText = Lexer::getSourceText(
              CharSourceRange::getCharRange(AfterLParen, RParen), SM, LangOpts);
          if (isExactPageSizeSysconfArg(ArgText, LangOpts)) {
            if (CalleeQLoc)
              markAllNNSHandled(CalleeQLoc);
            if (EmittedLocs.insert(CalleeBegin).second) {
              Check.diag(CalleeBegin,
                         "use 'posix_compat::get_page_size()' instead of "
                         "'sysconf'")
                  << FixItHint::CreateReplacement(
                         CharSourceRange::getTokenRange(CalleeBegin, RParen),
                         "posix_compat::get_page_size()");
              Check.requireHeader(FID, "src/__support/OSUtil/posix_syscalls.h");
            }
            return true;
          }
        }
      }
    }

    if (InGlobal && isPosixSyscallName(FnName)) {
      const std::string Replacement = ("posix_compat::" + FnName).str();
      ReplaceCallee(Replacement,
                    "use 'posix_compat::%0' instead of global POSIX '%0'");
      Check.requireHeader(FID, "src/__support/OSUtil/posix_syscalls.h");
      return true;
    }

    return true;
  }

  bool TraverseNestedNameSpecifierLoc(NestedNameSpecifierLoc NNS) {
    if (!NNS)
      return true;

    if (NNS.getNestedNameSpecifier().getKind() ==
        NestedNameSpecifier::Kind::Namespace) {
      auto [NSBase, Prefix] = NNS.castAsNamespaceAndPrefix();
      if (isRedirectedStdLikeNamespace(NSBase) &&
          (!Prefix || Prefix.getNestedNameSpecifier().getKind() ==
                          NestedNameSpecifier::Kind::Global)) {
        handleStdLikeNNS(NNS, NSBase);
      }
    }

    return RecursiveASTVisitor::TraverseNestedNameSpecifierLoc(NNS);
  }

private:
  void checkTrackedCType(const NamedDecl *ND, SourceLocation Loc) {
    if (!ND || !ND->getIdentifier())
      return;
    const StringRef Name = ND->getName();
    if (Name != "FILE" && Name != "va_list")
      return;
    const SourceLocation EditLoc = getEditableSpellingLoc(Loc, SM);
    if (EditLoc.isInvalid())
      return;
    const FileID FID = SM.getFileID(EditLoc);
    if (Name == "FILE") {
      Check.markUsage(FID, CppStdlibCheck::TrackedUsage::StdioFileType);
      Check.requireHeader(FID, "hdr/types/FILE.h");
    } else {
      Check.requireHeader(FID, "<stdarg.h>");
    }
  }

  NestedNameSpecifierLoc
  findRedirectedRootNNS(NestedNameSpecifierLoc NNS) const {
    for (NestedNameSpecifierLoc Cur = NNS; Cur;) {
      const auto Kind = Cur.getNestedNameSpecifier().getKind();
      if (Kind == NestedNameSpecifier::Kind::Namespace) {
        auto [NSBase, Prefix] = Cur.castAsNamespaceAndPrefix();
        if (isRedirectedStdLikeNamespace(NSBase) &&
            (!Prefix || Prefix.getNestedNameSpecifier().getKind() ==
                            NestedNameSpecifier::Kind::Global))
          return Cur;
        Cur = Prefix;
      } else if (Kind == NestedNameSpecifier::Kind::Type) {
        Cur = Cur.castAsTypeLoc().getPrefix();
      } else {
        break;
      }
    }
    return {};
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

  static StringRef getNamespacePrintedName(NestedNameSpecifierLoc NNS) {
    auto [NSBase, _] = NNS.castAsNamespaceAndPrefix();
    return NSBase ? NSBase->getName() : StringRef("std");
  }

  void handleStdLikeNNS(NestedNameSpecifierLoc NNS,
                        const NamespaceBaseDecl *NSBase) {
    const SourceLocation LocalBegin =
        getEditableSpellingLoc(NNS.getLocalBeginLoc(), SM);
    const SourceLocation FullBegin =
        getEditableSpellingLoc(NNS.getBeginLoc(), SM);
    const SourceLocation ColonColonEnd =
        getEditableSpellingLoc(NNS.getLocalEndLoc(), SM);
    if (LocalBegin.isInvalid() || FullBegin.isInvalid() ||
        ColonColonEnd.isInvalid())
      return;
    if (SkippedNNSLocs.contains(LocalBegin) ||
        HandledNNSLocs.contains(LocalBegin) ||
        isOffsetInIntervals(LocalBegin, SM, SkippedRanges))
      return;

    const StringRef NSName = NSBase->getName();
    // Guard against synthetic/unwritten `NestedNameSpecifierLoc`s (such as the
    // constructor `TypeLoc` synthesized for inheriting constructors like
    // `using std::string_view::string_view;`).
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

    const StringRef QualIdent = (NextTok && NextTok->isAnyIdentifier())
                                    ? NextTok->getRawIdentifier()
                                    : StringRef();

    if (NSName == "std" && isPreservedStdIdentifier(QualIdent)) {
      HandledNNSLocs.insert(LocalBegin);
      return;
    }

    if (NSName == "std" && isStrippedGlobalCType(QualIdent)) {
      HandledNNSLocs.insert(LocalBegin);
      if (QualIdent == "va_list")
        Check.requireHeader(FID, "<stdarg.h>");
      if (EmittedLocs.insert(FullBegin).second) {
        Check.diag(FullBegin, "use global C type '%0' instead of 'std::%0'")
            << QualIdent
            << FixItHint::CreateReplacement(
                   CharSourceRange::getTokenRange(FullBegin, ColonColonEnd),
                   "");
      }
      return;
    }

    if (NSName == "std" &&
        (QualIdent == "atomic" || QualIdent == "atomic_ref")) {
      const StringRef Target =
          (QualIdent == "atomic") ? "cpp::Atomic" : "cpp::AtomicRef";
      HandledNNSLocs.insert(LocalBegin);
      if (EmittedLocs.insert(FullBegin).second) {
        Check.diag(FullBegin, "use '%0' instead of 'std::%1'")
            << Target << QualIdent
            << FixItHint::CreateReplacement(
                   CharSourceRange::getTokenRange(FullBegin,
                                                  NextTok->getLocation()),
                   Target);
        Check.requireHeader(FID, "src/__support/CPP/atomic.h");
      }
      return;
    }

    if (NSName == "std" && QualIdent == "memory_order") {
      HandledNNSLocs.insert(LocalBegin);
      SourceLocation ReplaceEnd = NextTok->getLocation();
      std::string Replacement = "cpp::MemoryOrder";

      if (const std::optional<Token> AfterMO =
              utils::lexer::findNextTokenSkippingComments(
                  NextTok->getLocation(), SM, LangOpts);
          AfterMO && AfterMO->is(tok::coloncolon)) {
        if (const std::optional<Token> EnumTok =
                utils::lexer::findNextTokenSkippingComments(
                    AfterMO->getLocation(), SM, LangOpts);
            EnumTok && EnumTok->isAnyIdentifier()) {
          if (const std::optional<StringRef> MappedEnum =
                  mapScopedMemoryOrderEnumerator(EnumTok->getRawIdentifier())) {
            ReplaceEnd = EnumTok->getLocation();
            Replacement = ("cpp::MemoryOrder::" + *MappedEnum).str();
          }
        }
      }

      if (EmittedLocs.insert(FullBegin).second) {
        Check.diag(FullBegin, "use '%0' instead of 'std::memory_order'")
            << Replacement
            << FixItHint::CreateReplacement(
                   CharSourceRange::getTokenRange(FullBegin, ReplaceEnd),
                   Replacement);
        Check.requireHeader(FID, "src/__support/CPP/atomic.h");
      }
      return;
    }

    if (NSName == "std") {
      if (const std::optional<StringRef> MappedOrder =
              mapMemoryOrderConstant(QualIdent)) {
        HandledNNSLocs.insert(LocalBegin);
        if (EmittedLocs.insert(FullBegin).second) {
          Check.diag(FullBegin, "use '%0' instead of 'std::%1'")
              << *MappedOrder << QualIdent
              << FixItHint::CreateReplacement(
                     CharSourceRange::getTokenRange(FullBegin,
                                                    NextTok->getLocation()),
                     *MappedOrder);
          Check.requireHeader(FID, "src/__support/CPP/atomic.h");
        }
        return;
      }
    }

    if (NSName == "std" && QualIdent == "mutex") {
      HandledNNSLocs.insert(LocalBegin);
      if (EmittedLocs.insert(FullBegin).second) {
        Check.diag(FullBegin, "use 'Mutex' instead of 'std::mutex'")
            << FixItHint::CreateReplacement(
                   CharSourceRange::getTokenRange(FullBegin,
                                                  NextTok->getLocation()),
                   "Mutex");
        Check.requireHeader(FID, "src/__support/threads/mutex.h");
      }
      return;
    }

    if (const std::optional<StringRef> MappedHdr =
            mapStdSymbolToHeader(QualIdent))
      Check.requireHeader(FID, *MappedHdr);

    HandledNNSLocs.insert(LocalBegin);
    if (EmittedLocs.insert(FullBegin).second) {
      Check.diag(FullBegin, "use 'cpp' namespace instead of '%0'")
          << NSName
          << FixItHint::CreateReplacement(
                 CharSourceRange::getTokenRange(FullBegin, LocalBegin), "cpp");
    }
  }

  CppStdlibCheck &Check;
  const SourceManager &SM;
  const LangOptions &LangOpts;
  bool MigratePosixApis;
  llvm::DenseSet<SourceLocation> &SkippedNNSLocs;
  llvm::SmallVectorImpl<OffsetInterval> &SkippedRanges;
  llvm::DenseSet<SourceLocation> HandledNNSLocs;
  llvm::DenseSet<SourceLocation> EmittedLocs;
};

} // namespace

static void rewriteUnvisitedAssertArgTokens(
    CppStdlibCheck &Check, FileID FID,
    const CppStdlibCheck::RecordedMacroUse &M, const SourceManager &SM,
    const LangOptions &LangOpts, const CppStdlibASTVisitor &Visitor,
    llvm::ArrayRef<OffsetInterval> SkippedRanges,
    llvm::DenseSet<SourceLocation> &ExtraEmittedLocs) {
  if (M.MacroName != "assert" || M.ExpansionLoc.isInvalid() ||
      M.ExpansionEndLoc.isInvalid())
    return;

  const SourceLocation AfterEnd =
      Lexer::getLocForEndOfToken(M.ExpansionEndLoc, 0, SM, LangOpts);
  if (AfterEnd.isInvalid())
    return;
  const auto [FID0, Off0] = SM.getDecomposedLoc(M.ExpansionLoc);
  const auto [FID1, Off1] = SM.getDecomposedLoc(AfterEnd);
  if (FID0 != FID || FID1 != FID || Off0 >= Off1)
    return;

  bool Invalid = false;
  const StringRef Buf = SM.getBufferData(FID, &Invalid);
  if (Invalid || Off1 > Buf.size())
    return;

  const StringRef MacroSlice = Buf.slice(Off0, Off1);
  const size_t LParenRel = MacroSlice.find('(');
  const size_t RParenRel = MacroSlice.rfind(')');
  if (LParenRel == StringRef::npos || RParenRel == StringRef::npos ||
      LParenRel + 1 >= RParenRel)
    return;

  const unsigned InnerBaseOff = Off0 + static_cast<unsigned>(LParenRel + 1);
  const unsigned InnerEndOff = Off0 + static_cast<unsigned>(RParenRel);
  const StringRef InnerText = Buf.slice(InnerBaseOff, InnerEndOff);

  struct RawTok {
    tok::TokenKind Kind;
    unsigned Begin;
    StringRef Spelling;
  };

  llvm::SmallVector<RawTok, 24> Toks;
  const std::string NullTerm(InnerText);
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
    Toks.push_back({T.getKind(), B, InnerText.slice(B, B + T.getLength())});
  }

  const SourceLocation FileStart = SM.getLocForStartOfFile(FID);
  for (size_t I = 0; I < Toks.size(); ++I) {
    // Avoid rewriting after '.' or '->'.
    if (I > 0 &&
        (Toks[I - 1].Kind == tok::period || Toks[I - 1].Kind == tok::arrow))
      continue;

    const bool HasLeadingGlobal = Toks[I].Kind == tok::coloncolon &&
                                  I + 2 < Toks.size() &&
                                  Toks[I + 1].Kind == tok::raw_identifier &&
                                  Toks[I + 2].Kind == tok::coloncolon;
    const size_t NSIdx = HasLeadingGlobal ? (I + 1) : I;
    if (Toks[NSIdx].Kind != tok::raw_identifier || NSIdx + 2 >= Toks.size() ||
        Toks[NSIdx + 1].Kind != tok::coloncolon)
      continue;

    const StringRef NSName = Toks[NSIdx].Spelling;
    if (NSName != "std" && NSName != "cpp20" && NSName != "cpp23" &&
        NSName != "cpp26")
      continue;

    size_t IdentIdx = NSIdx + 2;
    if (Toks[IdentIdx].Kind == tok::raw_identifier &&
        Toks[IdentIdx].Spelling == "template" && IdentIdx + 1 < Toks.size())
      ++IdentIdx;
    if (Toks[IdentIdx].Kind != tok::raw_identifier)
      continue;

    const StringRef QualIdent = Toks[IdentIdx].Spelling;
    const SourceLocation FullBegin =
        FileStart.getLocWithOffset(InnerBaseOff + Toks[I].Begin);
    const SourceLocation LocalBegin =
        FileStart.getLocWithOffset(InnerBaseOff + Toks[NSIdx].Begin);
    const SourceLocation ColonColonEnd =
        FileStart.getLocWithOffset(InnerBaseOff + Toks[NSIdx + 1].Begin);
    const SourceLocation SymLoc =
        FileStart.getLocWithOffset(InnerBaseOff + Toks[IdentIdx].Begin);

    if (Visitor.isNNSHandled(LocalBegin) || Visitor.isLocEmitted(FullBegin) ||
        isOffsetInIntervals(LocalBegin, SM, SkippedRanges) ||
        !ExtraEmittedLocs.insert(FullBegin).second) {
      I = IdentIdx;
      continue;
    }

    if (NSName == "std" && isPreservedStdIdentifier(QualIdent)) {
      I = IdentIdx;
      continue;
    }

    if (NSName == "std" && isStrippedGlobalCType(QualIdent)) {
      if (QualIdent == "va_list")
        Check.requireHeader(FID, "<stdarg.h>");
      Check.diag(FullBegin, "use global C type '%0' instead of 'std::%0'")
          << QualIdent
          << FixItHint::CreateReplacement(
                 CharSourceRange::getTokenRange(FullBegin, ColonColonEnd), "");
      I = NSIdx + 1;
      continue;
    }

    if (NSName == "std" &&
        (QualIdent == "atomic" || QualIdent == "atomic_ref")) {
      const StringRef Target =
          (QualIdent == "atomic") ? "cpp::Atomic" : "cpp::AtomicRef";
      Check.diag(FullBegin, "use '%0' instead of 'std::%1'")
          << Target << QualIdent
          << FixItHint::CreateReplacement(
                 CharSourceRange::getTokenRange(FullBegin, SymLoc), Target);
      Check.requireHeader(FID, "src/__support/CPP/atomic.h");
      I = IdentIdx;
      continue;
    }

    if (NSName == "std" && QualIdent == "memory_order") {
      SourceLocation ReplaceEnd = SymLoc;
      std::string Replacement = "cpp::MemoryOrder";
      size_t NextIdx = IdentIdx;
      if (IdentIdx + 2 < Toks.size() &&
          Toks[IdentIdx + 1].Kind == tok::coloncolon &&
          Toks[IdentIdx + 2].Kind == tok::raw_identifier) {
        if (const std::optional<StringRef> MappedEnum =
                mapScopedMemoryOrderEnumerator(Toks[IdentIdx + 2].Spelling)) {
          ReplaceEnd = FileStart.getLocWithOffset(InnerBaseOff +
                                                  Toks[IdentIdx + 2].Begin);
          Replacement = ("cpp::MemoryOrder::" + *MappedEnum).str();
          NextIdx = IdentIdx + 2;
        }
      }
      Check.diag(FullBegin, "use '%0' instead of 'std::memory_order'")
          << Replacement
          << FixItHint::CreateReplacement(
                 CharSourceRange::getTokenRange(FullBegin, ReplaceEnd),
                 Replacement);
      Check.requireHeader(FID, "src/__support/CPP/atomic.h");
      I = NextIdx;
      continue;
    }

    if (NSName == "std") {
      if (const std::optional<StringRef> MappedOrder =
              mapMemoryOrderConstant(QualIdent)) {
        Check.diag(FullBegin, "use '%0' instead of 'std::%1'")
            << *MappedOrder << QualIdent
            << FixItHint::CreateReplacement(
                   CharSourceRange::getTokenRange(FullBegin, SymLoc),
                   *MappedOrder);
        Check.requireHeader(FID, "src/__support/CPP/atomic.h");
        I = IdentIdx;
        continue;
      }
    }

    if (NSName == "std" && QualIdent == "mutex") {
      Check.diag(FullBegin, "use 'Mutex' instead of 'std::mutex'")
          << FixItHint::CreateReplacement(
                 CharSourceRange::getTokenRange(FullBegin, SymLoc), "Mutex");
      Check.requireHeader(FID, "src/__support/threads/mutex.h");
      I = IdentIdx;
      continue;
    }

    if (const std::optional<StringRef> MappedHdr =
            mapStdSymbolToHeader(QualIdent))
      Check.requireHeader(FID, *MappedHdr);

    Check.diag(FullBegin, "use 'cpp' namespace instead of '%0'")
        << NSName
        << FixItHint::CreateReplacement(
               CharSourceRange::getTokenRange(FullBegin, LocalBegin), "cpp");
    I = NSIdx + 1;
  }
}

CppStdlibCheck::CppStdlibCheck(StringRef Name, ClangTidyContext *Context)
    : ClangTidyCheck(Name, Context),
      IncludeReplaceMapRaw(Options.get("IncludeReplaceMap", "")),
      MigratePosixApis(Options.get("MigratePosixApis", true)),
      TidyContext(Context) {
  for (const auto &[FromRaw, ToRaw] :
       parseMappingOption(IncludeReplaceMapRaw)) {
    bool DummyAngled = false;
    const StringRef CleanFrom = stripIncludeDelimiters(FromRaw, DummyAngled);
    if (CleanFrom.empty())
      continue;
    llvm::SmallVector<std::string, 2> Targets;
    for (const std::string &Item : parseListOption(ToRaw))
      Targets.push_back(Item);
    CustomIncludeReplaceMap[CleanFrom] = std::move(Targets);
  }
}

void CppStdlibCheck::storeOptions(ClangTidyOptions::OptionMap &Opts) {
  Options.store(Opts, "IncludeReplaceMap", IncludeReplaceMapRaw);
  Options.store(Opts, "MigratePosixApis", MigratePosixApis);
}

void CppStdlibCheck::recordInclude(FileID FID, RecordedInclude Inc) {
  FileStates[FID].Includes.push_back(std::move(Inc));
}

void CppStdlibCheck::recordMacroUse(FileID FID, RecordedMacroUse Use) {
  FileStates[FID].MacroUses.push_back(std::move(Use));
}

void CppStdlibCheck::requireHeader(FileID FID, StringRef Header) {
  if (FID.isInvalid())
    return;
  FileMigrationState &State = FileStates[FID];
  if (State.RequiredHeaderSet.insert(Header).second)
    State.RequiredHeaders.push_back(Header.str());
}

void CppStdlibCheck::markUsage(FileID FID, TrackedUsage Usage) {
  if (FID.isInvalid())
    return;
  FileMigrationState &S = FileStates[FID];
  switch (Usage) {
  case TrackedUsage::StdioFileType:
    S.UsesStdioFileType = true;
    break;
  case TrackedUsage::Putc:
    S.UsesPutc = true;
    break;
  case TrackedUsage::Fprintf:
    S.UsesFprintf = true;
    break;
  case TrackedUsage::Vasprintf:
    S.UsesVasprintf = true;
    break;
  case TrackedUsage::Memcpy:
    S.UsesMemcpy = true;
    break;
  case TrackedUsage::Memset:
    S.UsesMemset = true;
    break;
  case TrackedUsage::Memcmp:
    S.UsesMemcmp = true;
    break;
  case TrackedUsage::Strlen:
    S.UsesStrlen = true;
    break;
  case TrackedUsage::Strerror:
    S.UsesStrerror = true;
    break;
  case TrackedUsage::Free:
    S.UsesFree = true;
    break;
  }
}

void CppStdlibCheck::registerPPCallbacks(const SourceManager &SM,
                                         Preprocessor *PP,
                                         Preprocessor * /*ModuleExpanderPP*/) {
  this->SM = &SM;
  InlineDeclAttrFiles.clear();
  FileStates.clear();
  PP->addPPCallbacks(
      std::make_unique<CppStdlibPPCallbacks>(*this, SM, getLangOpts()));
}

void CppStdlibCheck::registerMatchers(MatchFinder *Finder) {
  Finder->addMatcher(translationUnitDecl().bind("tu"), this);
}

void CppStdlibCheck::check(const MatchFinder::MatchResult &Result) {
  if (!Result.Nodes.getNodeAs<TranslationUnitDecl>("tu"))
    return;
  this->SM = Result.SourceManager;
  TranslationUnitDecl *TU = Result.Context->getTranslationUnitDecl();

  InlineDeclAttrFiles =
      collectInlineDeclAttributesFiles(TU, *Result.SourceManager, getLangOpts(),
                                       TidyContext, getHeaderFileExtensions());

  const bool FuchsiaCheckEnabled =
      TidyContext && TidyContext->isCheckEnabled("llvmlibcmigrate-fuchsia-api");
  SkippedRangeCollector Collector(*this, *Result.SourceManager, getLangOpts(),
                                  FuchsiaCheckEnabled);
  Collector.TraverseDecl(TU);

  CppStdlibASTVisitor Visitor(*this, *Result.SourceManager, getLangOpts(),
                              MigratePosixApis, Collector.SkippedNNSLocs,
                              Collector.SkippedRanges);
  Visitor.TraverseDecl(TU);

  // When `-DNDEBUG` is active, `assert(expr)` discards its macro arguments
  // before AST construction; scan any unvisited `assert(...)` arguments in
  // deterministic FileID order so `std::*` qualifiers and required headers are
  // still migrated cleanly.
  llvm::SmallVector<FileID, 16> MacroFIDs;
  MacroFIDs.reserve(FileStates.size());
  for (const auto &[FID, _] : FileStates)
    MacroFIDs.push_back(FID);
  llvm::sort(MacroFIDs);

  llvm::DenseSet<SourceLocation> ExtraEmittedLocs;
  for (const FileID FID : MacroFIDs) {
    if (FID.isInvalid())
      continue;
    const llvm::SmallVector<RecordedMacroUse, 8> MacroSnapshot =
        FileStates[FID].MacroUses;
    for (const RecordedMacroUse &M : MacroSnapshot) {
      rewriteUnvisitedAssertArgTokens(
          *this, FID, M, *Result.SourceManager, getLangOpts(), Visitor,
          Collector.SkippedRanges, ExtraEmittedLocs);
    }
  }
}

void CppStdlibCheck::onEndOfTranslationUnit() {
  if (!SM)
    return;

  llvm::StringSet<> DeferredToFuchsiaKeys;
  if (TidyContext &&
      TidyContext->isCheckEnabled("llvmlibcmigrate-fuchsia-api")) {
    const auto &Opts = TidyContext->getOptions().CheckOptions;
    if (const auto It =
            Opts.find("llvmlibcmigrate-fuchsia-api.IncludeReplaceMap");
        It != Opts.end() && !It->second.Value.empty()) {
      for (const auto &[FromRaw, _] : parseMappingOption(It->second.Value)) {
        bool DummyAngled = false;
        const StringRef CleanFrom =
            stripIncludeDelimiters(FromRaw, DummyAngled);
        if (!CleanFrom.empty())
          DeferredToFuchsiaKeys.insert(CleanFrom);
      }
    }
  }

  const auto ClassifyInclude =
      [this, &DeferredToFuchsiaKeys](
          const RecordedInclude &Inc, const FileMigrationState &State,
          llvm::SmallVectorImpl<std::string> &OutTargets) -> bool {
    if (!DeferredToFuchsiaKeys.contains(Inc.FileName)) {
      if (const auto It = CustomIncludeReplaceMap.find(Inc.FileName);
          It != CustomIncludeReplaceMap.end()) {
        OutTargets.append(It->second.begin(), It->second.end());
        return true;
      }
    }

    const StringRef H = Inc.FileName;
    if (Inc.IsAngled) {
      // Standard C++ / C / stdcompat headers.
      if (H == "algorithm") {
        OutTargets.push_back("src/__support/CPP/algorithm.h");
        return true;
      }
      if (H == "array") {
        OutTargets.push_back("src/__support/CPP/array.h");
        return true;
      }
      if (H == "atomic") {
        OutTargets.push_back("src/__support/CPP/atomic.h");
        return true;
      }
      if (H == "bit" || H == "lib/stdcompat/bit.h") {
        OutTargets.push_back("src/__support/CPP/bit.h");
        return true;
      }
      if (H == "compare") {
        OutTargets.push_back("src/__support/CPP/compare.h");
        return true;
      }
      if (H == "concepts") {
        OutTargets.push_back("src/__support/CPP/concepts.h");
        return true;
      }
      if (H == "cassert" || H == "assert.h") {
        OutTargets.push_back("src/__support/libc_assert.h");
        return true;
      }
      if (H == "cerrno" || H == "errno.h") {
        OutTargets.push_back("src/__support/libc_errno.h");
        return true;
      }
      if (H == "climits" || H == "limits.h") {
        OutTargets.push_back("hdr/limits_macros.h");
        return true;
      }
      if (H == "cstdarg") {
        OutTargets.push_back("<stdarg.h>");
        return true;
      }
      if (H == "cstddef") {
        OutTargets.push_back("src/__support/CPP/cstddef.h");
        return true;
      }
      if (H == "cstdint" || H == "stdint.h") {
        OutTargets.push_back("hdr/stdint_proxy.h");
        return true;
      }
      if (H == "cstdio" || H == "stdio.h") {
        if (State.UsesStdioFileType)
          OutTargets.push_back("hdr/types/FILE.h");
        if (State.UsesPutc)
          OutTargets.push_back("hdr/func/putc.h");
        if (State.UsesFprintf)
          OutTargets.push_back("src/stdio/fprintf.h");
        if (State.UsesVasprintf)
          OutTargets.push_back(
              "src/__support/printf_core/vasprintf_internal.h");
        return true;
      }
      if (H == "cstdlib" || H == "stdlib.h") {
        if (State.UsesFree)
          OutTargets.push_back("hdr/func/free.h");
        OutTargets.push_back("src/__support/CPP/new.h");
        return true;
      }
      if (H == "cstring" || H == "string.h") {
        if (State.UsesMemcpy)
          OutTargets.push_back("src/string/memory_utils/inline_memcpy.h");
        if (State.UsesMemset)
          OutTargets.push_back("src/string/memory_utils/inline_memset.h");
        if (State.UsesMemcmp)
          OutTargets.push_back("src/string/memory_utils/inline_memcmp.h");
        if (State.UsesStrlen)
          OutTargets.push_back("src/string/string_length.h");
        if (State.UsesStrerror && MigratePosixApis)
          OutTargets.push_back("src/__support/OSUtil/posix_syscalls.h");
        if (OutTargets.empty()) {
          // Preserve freestanding string/memory utilities when included
          // directly in headers or standalone tests without calls in the same
          // FileID.
          OutTargets.push_back("src/string/memory_utils/inline_memcpy.h");
          OutTargets.push_back("src/string/memory_utils/inline_memset.h");
          OutTargets.push_back("src/string/string_length.h");
        }
        return true;
      }
      if (H == "functional" || H == "lib/stdcompat/functional.h") {
        OutTargets.push_back("src/__support/CPP/functional.h");
        return true;
      }
      if (H == "initializer_list") {
        OutTargets.push_back("src/__support/CPP/initializer_list.h");
        return true;
      }
      if (H == "inplace_vector" || H == "lib/stdcompat/inplace_vector.h") {
        OutTargets.push_back("src/__support/CPP/inplace_vector.h");
        return true;
      }
      if (H == "iterator") {
        OutTargets.push_back("src/__support/CPP/iterator.h");
        return true;
      }
      if (H == "limits") {
        OutTargets.push_back("src/__support/CPP/limits.h");
        return true;
      }
      if (H == "memory") {
        OutTargets.push_back("src/__support/CPP/memory.h");
        return true;
      }
      if (H == "mutex") {
        OutTargets.push_back("src/__support/CPP/mutex.h");
        OutTargets.push_back("src/__support/threads/mutex.h");
        return true;
      }
      if (H == "new") {
        OutTargets.push_back("src/__support/CPP/new.h");
        return true;
      }
      if (H == "optional") {
        OutTargets.push_back("src/__support/CPP/optional.h");
        return true;
      }
      if (H == "ranges" || H == "lib/stdcompat/ranges.h") {
        OutTargets.push_back("src/__support/CPP/ranges.h");
        return true;
      }
      if (H == "span" || H == "lib/stdcompat/span.h") {
        OutTargets.push_back("src/__support/CPP/span.h");
        return true;
      }
      if (H == "string") {
        OutTargets.push_back("src/__support/CPP/string.h");
        return true;
      }
      if (H == "string_view" || H == "lib/stdcompat/string_view.h") {
        OutTargets.push_back("src/__support/CPP/string_view.h");
        return true;
      }
      if (H == "tuple") {
        OutTargets.push_back("src/__support/CPP/tuple.h");
        return true;
      }
      if (H == "type_traits" || H == "lib/stdcompat/type_traits.h") {
        OutTargets.push_back("src/__support/CPP/type_traits.h");
        return true;
      }
      if (H == "utility" || H == "lib/stdcompat/utility.h") {
        OutTargets.push_back("src/__support/CPP/utility.h");
        return true;
      }
      if (H == "variant") {
        OutTargets.push_back("src/__support/CPP/variant.h");
        return true;
      }
      if (H == "sstream") {
        OutTargets.push_back("src/__support/CPP/stringstream.h");
        return true;
      }
      if (H == "version" || H == "lib/stdcompat/version.h" ||
          H == "__verbose_abort") {
        return true; // Empty OutTargets -> delete line.
      }
    }

    if (MigratePosixApis) {
      if (Inc.IsAngled) {
        if (H == "dlfcn.h") {
          OutTargets.push_back("hdr/dlfcn_macros.h");
          OutTargets.push_back("hdr/types/dl_info.h");
          return true;
        }
        if (H == "link.h") {
          OutTargets.push_back("hdr/link_macros.h");
          OutTargets.push_back("hdr/types/struct_dl_phdr_info.h");
          OutTargets.push_back("hdr/types/struct_link_map.h");
          return true;
        }
        if (H == "elf.h") {
          OutTargets.push_back("hdr/elf_macros.h");
          return true;
        }
        if (H == "inttypes.h" || H == "cinttypes") {
          OutTargets.push_back("hdr/inttypes_macros.h");
          return true;
        }
        if (H == "fcntl.h") {
          OutTargets.push_back("hdr/fcntl_macros.h");
          OutTargets.push_back("src/__support/OSUtil/posix_syscalls.h");
          return true;
        }
        if (H == "sys/mman.h") {
          OutTargets.push_back("hdr/sys_mman_macros.h");
          OutTargets.push_back("src/__support/OSUtil/posix_syscalls.h");
          return true;
        }
        if (H == "sys/uio.h") {
          OutTargets.push_back("hdr/types/struct_iovec.h");
          OutTargets.push_back("src/__support/OSUtil/posix_syscalls.h");
          return true;
        }
        if (H == "sys/stat.h") {
          OutTargets.push_back("hdr/sys_stat_macros.h");
          OutTargets.push_back("hdr/types/struct_stat.h");
          OutTargets.push_back("src/__support/OSUtil/posix_syscalls.h");
          return true;
        }
        if (H == "sys/types.h") {
          OutTargets.push_back("hdr/types/off_t.h");
          OutTargets.push_back("hdr/types/ssize_t.h");
          return true;
        }
        if (H == "sys/auxv.h") {
          OutTargets.push_back("hdr/elf_macros.h");
          return true;
        }
        if (H == "unistd.h") {
          OutTargets.push_back("hdr/unistd_macros.h");
          OutTargets.push_back("hdr/types/off_t.h");
          OutTargets.push_back("hdr/types/ssize_t.h");
          OutTargets.push_back("src/__support/OSUtil/posix_syscalls.h");
          return true;
        }
        if (H == "linux-syscall-support/linux_syscall_support.h") {
          OutTargets.push_back("src/__support/OSUtil/syscall.h");
          OutTargets.push_back("src/__support/OSUtil/posix_syscalls.h");
          return true;
        }
      } else if (H == "linux_syscall_support.h") {
        OutTargets.push_back("src/__support/OSUtil/syscall.h");
        OutTargets.push_back("src/__support/OSUtil/posix_syscalls.h");
        return true;
      }
    }

    return false;
  };

  // Sort FileIDs deterministically for reproducible diagnostic order.
  llvm::SmallVector<FileID, 16> SortedFIDs;
  SortedFIDs.reserve(FileStates.size());
  for (const auto &[FID, _] : FileStates)
    SortedFIDs.push_back(FID);
  llvm::sort(SortedFIDs);

  const bool FuchsiaCheckEnabled =
      TidyContext && TidyContext->isCheckEnabled("llvmlibcmigrate-fuchsia-api");

  for (const FileID FID : SortedFIDs) {
    if (FID.isInvalid())
      continue;

    llvm::DenseSet<SourceLocation> SeenMacros;
    const llvm::SmallVector<RecordedMacroUse, 8> MacroUses =
        FileStates[FID].MacroUses;
    for (const RecordedMacroUse &M : MacroUses) {
      if (!SeenMacros.insert(M.ExpansionLoc).second)
        continue;
      if (M.MacroName == "assert") {
        diag(M.ExpansionLoc, "use 'LIBC_ASSERT' instead of 'assert'")
            << FixItHint::CreateReplacement(CharSourceRange::getTokenRange(
                                                M.ExpansionLoc, M.ExpansionLoc),
                                            "LIBC_ASSERT");
        requireHeader(FID, "src/__support/libc_assert.h");
      } else if (M.MacroName == "errno") {
        diag(M.ExpansionLoc, "use 'libc_errno' instead of 'errno'")
            << FixItHint::CreateReplacement(CharSourceRange::getTokenRange(
                                                M.ExpansionLoc, M.ExpansionLoc),
                                            "libc_errno");
        requireHeader(FID, "src/__support/libc_errno.h");
      } else if (M.MacroName == "putc") {
        const auto [MFID, MOff] = SM->getDecomposedLoc(M.ExpansionLoc);
        bool Invalid = false;
        const StringRef Buf = SM->getBufferData(MFID, &Invalid);
        if (!Invalid && MOff <= Buf.size()) {
          const StringRef Prefix = Buf.substr(0, MOff).rtrim();
          if (!Prefix.ends_with("::") && !Prefix.ends_with(".") &&
              !Prefix.ends_with("->")) {
            diag(M.ExpansionLoc, "use '::putc' instead of 'putc'")
                << FixItHint::CreateReplacement(
                       CharSourceRange::getTokenRange(M.ExpansionLoc,
                                                      M.ExpansionLoc),
                       "::putc");
          }
        }
      }
    }

    const FileMigrationState &State = FileStates[FID];
    const bool HasZirconCompilerInclude =
        FuchsiaCheckEnabled &&
        llvm::any_of(State.Includes, [](const RecordedInclude &Inc) {
          return Inc.FileName == "zircon/compiler.h";
        });
    const bool AttrProvidedExternally =
        InlineDeclAttrFiles.contains(FID) || HasZirconCompilerInclude;

    applyPlannedIncludeEdits(
        *this, FID, *SM, State.Includes, State.RequiredHeaders,
        [&](const RecordedInclude &Inc,
            llvm::SmallVectorImpl<std::string> &OutTargets) {
          return ClassifyInclude(Inc, State, OutTargets);
        },
        "remove unneeded or duplicate standard library include '%0'",
        "replace non-freestanding include '%0' with llvm-libc internal header",
        "include llvm-libc internal support header '%0'",
        AttrProvidedExternally);
  }
}

} // namespace clang::tidy::llvmlibcmigrate
