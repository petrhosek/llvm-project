//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "LLVMLibcMigrateUtils.h"

#include "clang/AST/Attr.h"
#include "clang/AST/Decl.h"
#include "clang/AST/DeclTemplate.h"
#include "clang/Basic/SourceManager.h"
#include "llvm/ADT/ArrayRef.h"

namespace clang::tidy::llvmlibcmigrate {

namespace {

struct LineSpan {
  size_t Begin = 0;
  size_t EndWithEOL = 0;
  StringRef Text; // Without trailing CR/LF.
};

} // namespace

static llvm::SmallVector<LineSpan, 64> splitBufferLines(StringRef Buffer) {
  llvm::SmallVector<LineSpan, 64> Lines;
  size_t Pos = 0;
  while (Pos < Buffer.size()) {
    const size_t NL = Buffer.find('\n', Pos);
    if (NL == StringRef::npos) {
      StringRef Line = Buffer.substr(Pos);
      Line.consume_back("\r");
      Lines.push_back({Pos, Buffer.size(), Line});
      break;
    }
    StringRef Line = Buffer.slice(Pos, NL);
    Line.consume_back("\r");
    Lines.push_back({Pos, NL + 1, Line});
    Pos = NL + 1;
  }
  return Lines;
}

static bool parseDirective(StringRef Line, StringRef &Directive,
                           StringRef &Rest) {
  StringRef Trimmed = Line.ltrim(" \t");
  if (!Trimmed.consume_front("#"))
    return false;
  Trimmed = Trimmed.ltrim(" \t");
  const size_t End = Trimmed.find_first_not_of(
      "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ_");
  Directive = Trimmed.substr(0, End);
  Rest =
      (End == StringRef::npos) ? StringRef() : Trimmed.substr(End).ltrim(" \t");
  return !Directive.empty();
}

static StringRef stripTrailingComment(StringRef S) {
  const size_t LineComment = S.find("//");
  if (LineComment != StringRef::npos)
    S = S.substr(0, LineComment);
  const size_t BlockComment = S.find("/*");
  if (BlockComment != StringRef::npos)
    S = S.substr(0, BlockComment);
  return S.trim();
}

static bool isAssemblerPositiveCond(StringRef Directive, StringRef Rest) {
  Rest = stripTrailingComment(Rest);
  if (Directive == "ifdef")
    return Rest == "__ASSEMBLER__";
  if (Directive == "if" || Directive == "elif") {
    return Rest == "defined(__ASSEMBLER__)" ||
           Rest == "defined (__ASSEMBLER__)" || Rest == "defined __ASSEMBLER__";
  }
  return false;
}

static bool isAssemblerNegativeCond(StringRef Directive, StringRef Rest) {
  Rest = stripTrailingComment(Rest);
  if (Directive == "ifndef")
    return Rest == "__ASSEMBLER__";
  if (Directive == "if" || Directive == "elif") {
    return Rest == "!defined(__ASSEMBLER__)" ||
           Rest == "!defined (__ASSEMBLER__)" ||
           Rest == "! defined(__ASSEMBLER__)" ||
           Rest == "!defined __ASSEMBLER__";
  }
  return false;
}

static bool matchesIncludeTarget(StringRef Rest, StringRef Header) {
  Rest = Rest.ltrim(" \t");
  if (Rest.consume_front("\"")) {
    const size_t EndQuote = Rest.find('"');
    return EndQuote != StringRef::npos && Rest.substr(0, EndQuote) == Header;
  }
  if (Rest.consume_front("<")) {
    const size_t EndAngle = Rest.find('>');
    return EndAngle != StringRef::npos && Rest.substr(0, EndAngle) == Header;
  }
  return false;
}

static size_t computeLeadingCommentBlockEnd(llvm::ArrayRef<LineSpan> Lines) {
  size_t EndOffset = 0;
  bool SawComment = false;
  bool InBlockComment = false;
  for (const LineSpan &L : Lines) {
    const StringRef Trimmed = L.Text.trim();
    if (InBlockComment) {
      EndOffset = L.EndWithEOL;
      SawComment = true;
      if (Trimmed.contains("*/"))
        InBlockComment = false;
      continue;
    }
    if (Trimmed.empty()) {
      if (SawComment)
        break;
      EndOffset = L.EndWithEOL;
      continue;
    }
    if (Trimmed.starts_with("//")) {
      EndOffset = L.EndWithEOL;
      SawComment = true;
      continue;
    }
    if (Trimmed.starts_with("/*")) {
      EndOffset = L.EndWithEOL;
      SawComment = true;
      if (!Trimmed.contains("*/"))
        InBlockComment = true;
      continue;
    }
    break;
  }
  return EndOffset;
}

llvm::SmallVector<std::pair<std::string, std::string>, 8>
parseMappingOption(StringRef OptionValue) {
  llvm::SmallVector<std::pair<std::string, std::string>, 8> Result;
  llvm::SmallVector<StringRef, 8> Entries;
  OptionValue.split(Entries, ';', /*MaxSplit=*/-1, /*KeepEmpty=*/false);
  for (StringRef Entry : Entries) {
    Entry = Entry.trim();
    if (Entry.empty())
      continue;
    auto [From, To] = Entry.split('=');
    From = From.trim();
    To = To.trim();
    if (!From.empty())
      Result.emplace_back(From.str(), To.str());
  }
  return Result;
}

llvm::SmallVector<std::string, 8> parseListOption(StringRef OptionValue) {
  llvm::SmallVector<std::string, 8> Result;
  size_t Pos = 0;
  while (Pos < OptionValue.size()) {
    const size_t Next = OptionValue.find_first_of(";,", Pos);
    StringRef Item = (Next == StringRef::npos) ? OptionValue.substr(Pos)
                                               : OptionValue.slice(Pos, Next);
    Item = Item.trim();
    if (!Item.empty())
      Result.push_back(Item.str());
    if (Next == StringRef::npos)
      break;
    Pos = Next + 1;
  }
  return Result;
}

bool isEditableLocation(SourceLocation Loc, const SourceManager &SM) {
  if (Loc.isInvalid())
    return false;
  const SourceLocation FileLoc = SM.getFileLoc(Loc);
  if (FileLoc.isInvalid())
    return false;
  return !SM.isInSystemHeader(FileLoc) && !SM.isWrittenInBuiltinFile(FileLoc) &&
         !SM.isWrittenInCommandLineFile(FileLoc);
}

bool isGlobalAllocationFunction(const Decl *D) {
  if (!D)
    return false;
  if (const auto *FTD = dyn_cast<FunctionTemplateDecl>(D))
    D = FTD->getTemplatedDecl();
  const auto *FD = dyn_cast<FunctionDecl>(D);
  if (!FD)
    return false;
  if (!FD->getDeclContext()->getRedeclContext()->isTranslationUnit())
    return false;
  switch (FD->getOverloadedOperator()) {
  case OO_New:
  case OO_Array_New:
  case OO_Delete:
  case OO_Array_Delete:
    return true;
  default:
    return false;
  }
}

std::optional<FixItHint> createCppIncludeInsertion(FileID FID, StringRef Header,
                                                   const SourceManager &SM,
                                                   bool IsAngled) {
  if (FID.isInvalid())
    return std::nullopt;
  if (Header.consume_front("<") && Header.consume_back(">"))
    IsAngled = true;
  else if (Header.consume_front("\"") && Header.consume_back("\""))
    IsAngled = false;

  bool Invalid = false;
  const StringRef Buffer = SM.getBufferData(FID, &Invalid);
  if (Invalid)
    return std::nullopt;
  const StringRef EOL = Buffer.detectEOL();
  const auto Lines = splitBufferLines(Buffer);

  enum class CondKind { Other, IfdefAssembler, IfndefAssembler };
  struct CondFrame {
    CondKind Kind = CondKind::Other;
    bool InCppBranch = false;
  };

  llvm::SmallVector<CondFrame, 8> CondStack;
  bool SawFirstCodeOrDirective = false;
  StringRef PendingIfndefGuard;
  std::optional<size_t> AfterHeaderGuardOffset;
  std::optional<size_t> FirstTopIncludeOffset;
  bool SawDirectiveAfterGuardBeforeInclude = false;

  bool HasAssemblerCond = false;
  std::optional<size_t> AssemblerCppBranchStart;
  std::optional<size_t> FirstAssemblerCppInclude;

  const auto IsCurrentlyInAssemblerCppBranch = [&]() -> bool {
    for (size_t I = 0; I < CondStack.size(); ++I) {
      if (CondStack[I].Kind != CondKind::Other && CondStack[I].InCppBranch) {
        // Check that we are directly at the top-level of that C++ branch, not
        // nested inside an inner #ifdef/#ifndef within it.
        return I + 1 == CondStack.size();
      }
    }
    return false;
  };

  bool InBlockComment = false;
  for (const LineSpan &L : Lines) {
    const StringRef Trimmed = L.Text.trim();
    if (InBlockComment) {
      if (Trimmed.contains("*/"))
        InBlockComment = false;
      continue;
    }
    if (Trimmed.empty() || Trimmed.starts_with("//"))
      continue;
    if (Trimmed.starts_with("/*")) {
      if (!Trimmed.contains("*/"))
        InBlockComment = true;
      continue;
    }

    StringRef Directive;
    StringRef Rest;
    if (!parseDirective(L.Text, Directive, Rest)) {
      SawFirstCodeOrDirective = true;
      PendingIfndefGuard = StringRef();
      continue;
    }

    if (Directive == "include") {
      if (matchesIncludeTarget(Rest, Header))
        return std::nullopt;

      if (IsCurrentlyInAssemblerCppBranch()) {
        if (!FirstAssemblerCppInclude)
          FirstAssemblerCppInclude = L.Begin;
      } else if (!FirstTopIncludeOffset &&
                 CondStack.size() <= (AfterHeaderGuardOffset ? 1U : 0U)) {
        FirstTopIncludeOffset = L.Begin;
      }
      SawFirstCodeOrDirective = true;
      PendingIfndefGuard = StringRef();
      continue;
    }

    if (!SawFirstCodeOrDirective && Directive == "pragma" &&
        stripTrailingComment(Rest) == "once") {
      AfterHeaderGuardOffset = L.EndWithEOL;
      SawFirstCodeOrDirective = true;
      continue;
    }

    if (!SawFirstCodeOrDirective && Directive == "ifndef") {
      const StringRef GuardCand = stripTrailingComment(Rest);
      if (!GuardCand.empty() && GuardCand != "__ASSEMBLER__") {
        PendingIfndefGuard = GuardCand;
        CondStack.push_back({CondKind::Other, false});
        SawFirstCodeOrDirective = true;
        continue;
      }
    }

    if (!PendingIfndefGuard.empty() && Directive == "define") {
      StringRef DefinedName = stripTrailingComment(Rest);
      const size_t SpacePos = DefinedName.find_first_of(" \t(");
      if (SpacePos != StringRef::npos)
        DefinedName = DefinedName.substr(0, SpacePos);
      if (DefinedName == PendingIfndefGuard)
        AfterHeaderGuardOffset = L.EndWithEOL;
      PendingIfndefGuard = StringRef();
      continue;
    }
    PendingIfndefGuard = StringRef();
    SawFirstCodeOrDirective = true;

    if (Directive == "if" || Directive == "ifdef" || Directive == "ifndef") {
      if (isAssemblerPositiveCond(Directive, Rest)) {
        HasAssemblerCond = true;
        CondStack.push_back({CondKind::IfdefAssembler, false});
      } else if (isAssemblerNegativeCond(Directive, Rest)) {
        HasAssemblerCond = true;
        CondStack.push_back({CondKind::IfndefAssembler, true});
        if (!AssemblerCppBranchStart)
          AssemblerCppBranchStart = L.EndWithEOL;
      } else {
        CondStack.push_back({CondKind::Other, false});
      }
      if (AfterHeaderGuardOffset && !FirstTopIncludeOffset)
        SawDirectiveAfterGuardBeforeInclude = true;
      continue;
    }

    if (Directive == "else") {
      if (!CondStack.empty()) {
        CondFrame &Top = CondStack.back();
        if (Top.Kind == CondKind::IfdefAssembler) {
          Top.InCppBranch = true;
          if (!AssemblerCppBranchStart)
            AssemblerCppBranchStart = L.EndWithEOL;
        } else if (Top.Kind == CondKind::IfndefAssembler) {
          Top.InCppBranch = false;
        }
      }
      continue;
    }

    if (Directive == "elif") {
      if (!CondStack.empty()) {
        CondFrame &Top = CondStack.back();
        if (Top.Kind != CondKind::Other) {
          Top.InCppBranch = isAssemblerNegativeCond(Directive, Rest);
          if (Top.InCppBranch && !AssemblerCppBranchStart)
            AssemblerCppBranchStart = L.EndWithEOL;
        }
      }
      continue;
    }

    if (Directive == "endif") {
      if (!CondStack.empty())
        CondStack.pop_back();
      continue;
    }

    if (AfterHeaderGuardOffset && !FirstTopIncludeOffset)
      SawDirectiveAfterGuardBeforeInclude = true;
  }

  const std::string FormattedInclude =
      IsAngled ? ("#include <" + Header + ">" + EOL).str()
               : ("#include \"" + Header + "\"" + EOL).str();

  const SourceLocation FileStart = SM.getLocForStartOfFile(FID);

  if (HasAssemblerCond &&
      (FirstAssemblerCppInclude || AssemblerCppBranchStart)) {
    const size_t Offset = FirstAssemblerCppInclude ? *FirstAssemblerCppInclude
                                                   : *AssemblerCppBranchStart;
    std::string Text = FormattedInclude;
    if (!FirstAssemblerCppInclude)
      Text = (EOL + FormattedInclude).str();
    return FixItHint::CreateInsertion(FileStart.getLocWithOffset(Offset), Text);
  }

  if (FirstTopIncludeOffset &&
      !(AfterHeaderGuardOffset && SawDirectiveAfterGuardBeforeInclude)) {
    return FixItHint::CreateInsertion(
        FileStart.getLocWithOffset(*FirstTopIncludeOffset), FormattedInclude);
  }

  if (AfterHeaderGuardOffset) {
    return FixItHint::CreateInsertion(
        FileStart.getLocWithOffset(*AfterHeaderGuardOffset),
        (EOL + FormattedInclude).str());
  }

  const size_t AfterCommentsOffset = computeLeadingCommentBlockEnd(Lines);
  return FixItHint::CreateInsertion(
      FileStart.getLocWithOffset(AfterCommentsOffset),
      (FormattedInclude + EOL).str());
}

std::optional<FixItHint> CppIncludeInserter::createIncludeInsertion(
    FileID FID, StringRef Header, const SourceManager &SM, bool IsAngled) {
  StringRef CleanHeader = Header;
  if (CleanHeader.consume_front("<") && CleanHeader.consume_back(">"))
    IsAngled = true;
  else if (CleanHeader.consume_front("\"") && CleanHeader.consume_back("\""))
    IsAngled = false;

  if (!InsertedHeaders[FID].insert(CleanHeader).second)
    return std::nullopt;
  return createCppIncludeInsertion(FID, CleanHeader, SM, IsAngled);
}

SourceLocation getEarliestDeclFileLoc(const Decl *D, const SourceManager &SM) {
  SourceLocation Earliest = SM.getExpansionLoc(D->getBeginLoc());
  const auto ConsiderLoc = [&](SourceLocation L) {
    if (L.isInvalid())
      return;
    const SourceLocation Exp = SM.getExpansionLoc(L);
    if (Exp.isValid() && (Earliest.isInvalid() ||
                          (SM.getFileID(Exp) == SM.getFileID(Earliest) &&
                           SM.isBeforeInTranslationUnit(Exp, Earliest)))) {
      Earliest = Exp;
    }
  };

  if (const auto *TD = dyn_cast<TemplateDecl>(D)) {
    if (const TemplateParameterList *TPL = TD->getTemplateParameters())
      ConsiderLoc(TPL->getTemplateLoc());
  }
  if (const auto *DD = dyn_cast<DeclaratorDecl>(D))
    for (const TemplateParameterList *TPL : DD->getTemplateParameterLists())
      ConsiderLoc(TPL->getTemplateLoc());
  if (const auto *TD = dyn_cast<TagDecl>(D))
    for (const TemplateParameterList *TPL : TD->getTemplateParameterLists())
      ConsiderLoc(TPL->getTemplateLoc());
  if (D->hasAttrs()) {
    for (const Attr *A : D->attrs()) {
      if (A->isInherited() || A->isImplicit())
        continue;
      ConsiderLoc(A->getRange().getBegin());
      // For C++11 `[[attr]]`, `A->getRange().getBegin()` points at the
      // attribute identifier inside `[[`; scan back on the same line if `[[`
      // precedes it.
      const SourceLocation AttrLoc =
          SM.getExpansionLoc(A->getRange().getBegin());
      if (AttrLoc.isValid() &&
          SM.getFileID(AttrLoc) == SM.getFileID(Earliest)) {
        const auto [FID, Offset] = SM.getDecomposedLoc(AttrLoc);
        bool Invalid = false;
        const StringRef Buf = SM.getBufferData(FID, &Invalid);
        if (Invalid)
          continue;
        size_t Pos = Offset;
        while (Pos > 0 && (Buf[Pos - 1] == ' ' || Buf[Pos - 1] == '\t' ||
                           Buf[Pos - 1] == '[')) {
          --Pos;
        }
        ConsiderLoc(SM.getLocForStartOfFile(FID).getLocWithOffset(Pos));
      }
    }
  }
  return Earliest;
}

} // namespace clang::tidy::llvmlibcmigrate
