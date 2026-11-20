//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "IdentifierNamingCheck.h"

#include "../ClangTidyDiagnosticConsumer.h"
#include "LLVMLibcMigrateUtils.h"
#include "clang/AST/ASTContext.h"
#include "clang/AST/Attr.h"
#include "clang/AST/CXXInheritance.h"
#include "clang/AST/Decl.h"
#include "clang/AST/DeclCXX.h"
#include "clang/AST/DeclTemplate.h"
#include "clang/AST/Expr.h"
#include "clang/AST/ExprCXX.h"
#include "clang/AST/ExprConcepts.h"
#include "clang/AST/NestedNameSpecifier.h"
#include "clang/AST/RecursiveASTVisitor.h"
#include "clang/AST/Stmt.h"
#include "clang/AST/Type.h"
#include "clang/Basic/CharInfo.h"
#include "clang/Lex/Lexer.h"
#include "clang/Lex/Preprocessor.h"
#include "llvm/ADT/ScopeExit.h"
#include "llvm/ADT/SmallPtrSet.h"
#include "llvm/ADT/SmallString.h"
#include "llvm/ADT/SmallVector.h"
#include "llvm/ADT/StringSwitch.h"
#include <optional>
#include <string>

namespace clang::tidy::llvmlibcmigrate {

static bool isValidLowerCase(StringRef Name) {
  if (Name.empty() || !isLowercase(Name.front()) || Name.ends_with('_'))
    return false;
  return llvm::all_of(
      Name, [](char C) { return isLowercase(C) || isDigit(C) || C == '_'; });
}

static bool isValidUpperCase(StringRef Name) {
  if (Name.empty() || !isUppercase(Name.front()) || Name.ends_with('_'))
    return false;
  return llvm::all_of(
      Name, [](char C) { return isUppercase(C) || isDigit(C) || C == '_'; });
}

static bool isValidCamelCase(StringRef Name) {
  if (Name.empty() || !isUppercase(Name.front()))
    return false;
  return llvm::all_of(Name, [](char C) { return isAlphanumeric(C); });
}

/// Matches `libc/.clang-tidy`'s `MemberIgnoredRegexp`, `VariableIgnoredRegexp`,
/// and `FunctionIgnoredRegexp`: `^_?(_[A-Za-z0-9]+)*$`.
static bool matchesLeadingUnderscoreIgnoredRegexp(StringRef Name) {
  if (Name.empty() || Name == "_")
    return true;
  if (!Name.starts_with('_') || Name.starts_with("___") || Name.ends_with('_'))
    return false;
  Name = Name.drop_front(Name.starts_with("__") ? 2 : 1);
  return !Name.empty() && !Name.contains("__") &&
         llvm::all_of(Name,
                      [](char C) { return isAlphanumeric(C) || C == '_'; });
}

/// Matches `libc/.clang-tidy`'s `LocalConstantIgnoredRegexp`:
/// `^[A-Z]+[A-Z0-9]*(_[A-Z0-9]+)*$`.
static bool matchesLocalConstantIgnoredRegexp(StringRef Name) {
  return isValidUpperCase(Name) && !Name.contains("__");
}

static bool isCppKeyword(StringRef Name) {
  return llvm::StringSwitch<bool>(Name)
      .Case("alignas", true)
      .Case("alignof", true)
      .Case("and", true)
      .Case("and_eq", true)
      .Case("asm", true)
      .Case("auto", true)
      .Case("bitand", true)
      .Case("bitor", true)
      .Case("bool", true)
      .Case("break", true)
      .Case("case", true)
      .Case("catch", true)
      .Case("char", true)
      .Case("char8_t", true)
      .Case("char16_t", true)
      .Case("char32_t", true)
      .Case("class", true)
      .Case("compl", true)
      .Case("concept", true)
      .Case("const", true)
      .Case("consteval", true)
      .Case("constexpr", true)
      .Case("constinit", true)
      .Case("const_cast", true)
      .Case("continue", true)
      .Case("co_await", true)
      .Case("co_return", true)
      .Case("co_yield", true)
      .Case("decltype", true)
      .Case("default", true)
      .Case("delete", true)
      .Case("do", true)
      .Case("double", true)
      .Case("dynamic_cast", true)
      .Case("else", true)
      .Case("enum", true)
      .Case("explicit", true)
      .Case("export", true)
      .Case("extern", true)
      .Case("false", true)
      .Case("float", true)
      .Case("for", true)
      .Case("friend", true)
      .Case("goto", true)
      .Case("if", true)
      .Case("inline", true)
      .Case("int", true)
      .Case("long", true)
      .Case("mutable", true)
      .Case("namespace", true)
      .Case("new", true)
      .Case("noexcept", true)
      .Case("not", true)
      .Case("not_eq", true)
      .Case("nullptr", true)
      .Case("operator", true)
      .Case("or", true)
      .Case("or_eq", true)
      .Case("private", true)
      .Case("protected", true)
      .Case("public", true)
      .Case("register", true)
      .Case("reinterpret_cast", true)
      .Case("requires", true)
      .Case("return", true)
      .Case("short", true)
      .Case("signed", true)
      .Case("sizeof", true)
      .Case("static", true)
      .Case("static_assert", true)
      .Case("static_cast", true)
      .Case("struct", true)
      .Case("switch", true)
      .Case("template", true)
      .Case("this", true)
      .Case("thread_local", true)
      .Case("throw", true)
      .Case("true", true)
      .Case("try", true)
      .Case("typedef", true)
      .Case("typeid", true)
      .Case("typename", true)
      .Case("union", true)
      .Case("unsigned", true)
      .Case("using", true)
      .Case("virtual", true)
      .Case("void", true)
      .Case("volatile", true)
      .Case("wchar_t", true)
      .Case("while", true)
      .Case("xor", true)
      .Case("xor_eq", true)
      .Default(false);
}

static SmallVector<StringRef, 8> splitWords(StringRef Name) {
  SmallVector<StringRef, 8> Substrs;
  Name.split(Substrs, "_", -1, false);

  SmallVector<StringRef, 8> Words;
  for (StringRef Substr : Substrs) {
    while (!Substr.empty()) {
      const size_t N = Substr.size();
      const char C0 = Substr.front();
      if (isLowercase(C0) || isDigit(C0)) {
        size_t J = 1;
        while (J < N && (isLowercase(Substr[J]) || isDigit(Substr[J])))
          ++J;
        Words.push_back(Substr.slice(0, J));
        Substr = Substr.drop_front(J);
      } else if (isUppercase(C0)) {
        size_t U = 1;
        while (U < N && isUppercase(Substr[U]))
          ++U;
        if (U == N) {
          Words.push_back(Substr);
          break;
        }
        if (U == 1) {
          size_t J = 1;
          while (J < N && (isLowercase(Substr[J]) || isDigit(Substr[J])))
            ++J;
          Words.push_back(Substr.slice(0, J));
          Substr = Substr.drop_front(J);
        } else {
          Words.push_back(Substr.slice(0, U - 1));
          Substr = Substr.drop_front(U - 1);
        }
      } else {
        Substr = Substr.drop_front(1);
      }
    }
  }
  return Words;
}

static std::string toLowerSnakeCase(StringRef Name) {
  const SmallVector<StringRef, 8> Words = splitWords(Name);
  if (Words.empty())
    return Name.lower();
  SmallString<64> Out;
  for (size_t I = 0; I < Words.size(); ++I) {
    if (I > 0)
      Out += '_';
    Out += Words[I].lower();
  }
  return std::string(Out.str());
}

static std::string toUpperSnakeCase(StringRef Name) {
  const SmallVector<StringRef, 8> Words = splitWords(Name);
  if (Words.empty())
    return Name.upper();
  SmallString<64> Out;
  for (size_t I = 0; I < Words.size(); ++I) {
    if (I > 0)
      Out += '_';
    Out += Words[I].upper();
  }
  return std::string(Out.str());
}

static std::string toCamelCase(StringRef Name) {
  const SmallVector<StringRef, 8> Words = splitWords(Name);
  if (Words.empty())
    return Name.str();
  SmallString<64> Out;
  for (const StringRef W : Words) {
    if (W.empty())
      continue;
    Out += toUppercase(W.front());
    Out += W.drop_front(1).lower();
  }
  return std::string(Out.str());
}

static std::optional<std::string>
mapFunctionKeywordCollision(StringRef LowerName) {
  if (!isCppKeyword(LowerName))
    return std::nullopt;
  if (LowerName == "new")
    return "create";
  if (LowerName == "delete")
    return "destroy";
  if (LowerName == "default")
    return "make_default";
  if (LowerName == "signed")
    return "is_signed";
  if (LowerName == "unsigned")
    return "is_unsigned";
  if (LowerName == "register")
    return "register_value";
  return (LowerName + "_fn").str();
}

static const NamedDecl *unwrapTemplateOrShadowDecl(const NamedDecl *ND) {
  if (!ND)
    return nullptr;
  if (const auto *USD = dyn_cast<UsingShadowDecl>(ND))
    ND = USD->getTargetDecl();
  if (const auto *FTD = dyn_cast<FunctionTemplateDecl>(ND))
    return FTD->getTemplatedDecl();
  if (const auto *VTD = dyn_cast<VarTemplateDecl>(ND))
    return VTD->getTemplatedDecl();
  if (const auto *CTD = dyn_cast<ClassTemplateDecl>(ND))
    return CTD->getTemplatedDecl();
  if (const auto *TATD = dyn_cast<TypeAliasTemplateDecl>(ND))
    return TATD->getTemplatedDecl();
  return ND;
}

static bool lineHasNolint(SourceLocation Loc, const SourceManager &SM,
                          SourceLocation *OutEndOfLine = nullptr) {
  const SourceLocation SpellingLoc = SM.getSpellingLoc(Loc);
  if (SpellingLoc.isInvalid())
    return true;
  auto [FID, Offset] = SM.getDecomposedLoc(SpellingLoc);
  bool Invalid = false;
  const StringRef Buffer = SM.getBufferData(FID, &Invalid);
  if (Invalid || Offset >= Buffer.size())
    return true;

  size_t LineStart = Buffer.rfind('\n', Offset);
  size_t PrevLineStart = StringRef::npos;
  if (LineStart == StringRef::npos) {
    LineStart = 0;
  } else {
    if (LineStart > 0)
      PrevLineStart = Buffer.rfind('\n', LineStart - 1);
    ++LineStart;
  }
  size_t LineEnd = Buffer.find('\n', Offset);
  if (LineEnd == StringRef::npos)
    LineEnd = Buffer.size();

  size_t TrimEnd = LineEnd;
  if (TrimEnd > LineStart && Buffer[TrimEnd - 1] == '\r')
    --TrimEnd;

  const StringRef CurrLine = Buffer.slice(LineStart, TrimEnd);
  if (CurrLine.contains("NOLINT"))
    return true;

  if (PrevLineStart != StringRef::npos || LineStart > 0) {
    const size_t PStart =
        (PrevLineStart == StringRef::npos) ? 0 : PrevLineStart + 1;
    size_t PEnd = LineStart - 1;
    if (PEnd > PStart && Buffer[PEnd - 1] == '\r')
      --PEnd;
    const StringRef PrevLine = Buffer.slice(PStart, PEnd);
    if (PrevLine.contains("NOLINTNEXTLINE"))
      return true;
  }

  // Also check for an active multi-line suppression range preceding this line.
  const StringRef Prefix = Buffer.substr(0, LineStart);
  const size_t LastBegin = Prefix.rfind("NOLINTBEGIN");
  if (LastBegin != StringRef::npos) {
    const size_t LastEnd = Prefix.rfind("NOLINTEND");
    if (LastEnd == StringRef::npos || LastEnd < LastBegin)
      return true;
  }

  if (OutEndOfLine)
    *OutEndOfLine = SM.getLocForStartOfFile(FID).getLocWithOffset(TrimEnd);
  return false;
}

// Forward declarations for mutual recursion in dependent scope resolution.
static const DeclContext *resolveScopeDeclContext(NestedNameSpecifier NNS,
                                                  unsigned Depth = 0);
static const CXXRecordDecl *resolveRecordType(QualType QT, unsigned Depth = 0);
static const NamedDecl *
findMemberInRecordOrBases(const CXXRecordDecl *RD, StringRef Name,
                          llvm::SmallPtrSetImpl<const CXXRecordDecl *> &Visited,
                          unsigned Depth = 0);

static const NamedDecl *findDirectMemberInContext(const DeclContext *DC,
                                                  StringRef Name) {
  if (!DC)
    return nullptr;
  for (const Decl *D : DC->decls()) {
    const auto *ND = dyn_cast<NamedDecl>(D);
    if (!ND)
      continue;
    if (const auto *ED = dyn_cast<EnumDecl>(ND)) {
      if (ED->getIdentifier() && ED->getName() == Name)
        return ED;
      if (!ED->isScoped()) {
        for (const EnumConstantDecl *ECD : ED->enumerators())
          if (ECD->getName() == Name)
            return ECD;
      }
      continue;
    }
    if (ND->getIdentifier() && ND->getName() == Name)
      return unwrapTemplateOrShadowDecl(ND);
  }
  return nullptr;
}

static const NamedDecl *
findMemberInRecordOrBases(const CXXRecordDecl *RD, StringRef Name,
                          llvm::SmallPtrSetImpl<const CXXRecordDecl *> &Visited,
                          unsigned Depth) {
  if (!RD || Depth > 16)
    return nullptr;

  if (!RD->hasDefinition()) {
    if (const ClassTemplateDecl *CTD = RD->getDescribedClassTemplate()) {
      SmallVector<ClassTemplatePartialSpecializationDecl *, 4> PartialSpecs;
      CTD->getPartialSpecializations(PartialSpecs);
      for (const ClassTemplatePartialSpecializationDecl *PS : PartialSpecs)
        if (const NamedDecl *Found =
                findMemberInRecordOrBases(PS, Name, Visited, Depth + 1))
          return Found;
    }
    return nullptr;
  }

  const CXXRecordDecl *Def = RD->getDefinition();
  if (!Visited.insert(Def).second)
    return nullptr;

  if (const NamedDecl *Direct = findDirectMemberInContext(Def, Name)) {
    if (const auto *UUVD = dyn_cast<UnresolvedUsingValueDecl>(Direct)) {
      if (const DeclContext *QualDC =
              resolveScopeDeclContext(UUVD->getQualifier(), Depth + 1)) {
        if (const auto *QualRD = dyn_cast<CXXRecordDecl>(QualDC)) {
          if (const NamedDecl *Target = findMemberInRecordOrBases(
                  QualRD, UUVD->getName(), Visited, Depth + 1))
            return Target;
        }
      }
    }
    return Direct;
  }

  for (const CXXBaseSpecifier &Base : Def->bases()) {
    if (const CXXRecordDecl *BaseRD =
            resolveRecordType(Base.getType(), Depth + 1)) {
      if (const NamedDecl *Found =
              findMemberInRecordOrBases(BaseRD, Name, Visited, Depth + 1))
        return Found;
    }
  }
  return nullptr;
}

static const CXXRecordDecl *resolveTemplateDeclToRecord(const TemplateDecl *TD,
                                                        unsigned Depth) {
  if (!TD || Depth > 16)
    return nullptr;
  if (const auto *CTD = dyn_cast<ClassTemplateDecl>(TD)) {
    const CXXRecordDecl *RD = CTD->getTemplatedDecl();
    return RD->getDefinition() ? RD->getDefinition() : RD;
  }
  if (const auto *TATD = dyn_cast<TypeAliasTemplateDecl>(TD))
    return resolveRecordType(TATD->getTemplatedDecl()->getUnderlyingType(),
                             Depth + 1);
  return nullptr;
}

static const DeclContext *resolveMemberToDeclContext(const NamedDecl *Member,
                                                     unsigned Depth) {
  if (!Member || Depth > 16)
    return nullptr;
  Member = unwrapTemplateOrShadowDecl(Member);
  if (const auto *RD = dyn_cast<CXXRecordDecl>(Member))
    return RD->getDefinition() ? RD->getDefinition() : RD;
  if (const auto *ED = dyn_cast<EnumDecl>(Member))
    return ED->getDefinition() ? ED->getDefinition() : ED;
  if (const auto *TND = dyn_cast<TypedefNameDecl>(Member)) {
    const QualType UT = TND->getUnderlyingType();
    if (!UT.isNull()) {
      if (const auto *ET = UT->getAs<EnumType>())
        return ET->getDecl();
      if (const auto *DNT = UT->getAs<DependentNameType>()) {
        if (const DeclContext *ParentDC =
                resolveScopeDeclContext(DNT->getQualifier(), Depth + 1)) {
          if (const auto *ParentRD = dyn_cast<CXXRecordDecl>(ParentDC)) {
            llvm::SmallPtrSet<const CXXRecordDecl *, 8> Visited;
            if (const NamedDecl *Inner = findMemberInRecordOrBases(
                    ParentRD, DNT->getIdentifier()->getName(), Visited,
                    Depth + 1))
              return resolveMemberToDeclContext(Inner, Depth + 1);
          }
        }
      }
      if (const CXXRecordDecl *ResolvedRD = resolveRecordType(UT, Depth + 1))
        return ResolvedRD;
    }
  }
  if (const auto *UUTD = dyn_cast<UnresolvedUsingTypenameDecl>(Member)) {
    if (const DeclContext *QualDC =
            resolveScopeDeclContext(UUTD->getQualifier(), Depth + 1)) {
      if (const auto *QualRD = dyn_cast<CXXRecordDecl>(QualDC)) {
        llvm::SmallPtrSet<const CXXRecordDecl *, 8> Visited;
        if (const NamedDecl *Target = findMemberInRecordOrBases(
                QualRD, UUTD->getName(), Visited, Depth + 1))
          return resolveMemberToDeclContext(Target, Depth + 1);
      }
    }
  }
  return nullptr;
}

static const CXXRecordDecl *resolveRecordType(QualType QT, unsigned Depth) {
  if (QT.isNull() || Depth > 16)
    return nullptr;
  QT = QT.getNonReferenceType();
  while (QT->isPointerType())
    QT = QT->getPointeeType();
  const Type *T = QT.getTypePtrOrNull();
  if (!T)
    return nullptr;

  if (const CXXRecordDecl *RD = T->getAsCXXRecordDecl())
    return RD->getDefinition() ? RD->getDefinition() : RD;

  if (const auto *ICNT = T->getAs<InjectedClassNameType>()) {
    const CXXRecordDecl *RD = ICNT->getDecl();
    return RD->getDefinition() ? RD->getDefinition() : RD;
  }

  if (const auto *TDT = T->getAs<TypedefType>())
    return resolveRecordType(TDT->getDecl()->getUnderlyingType(), Depth + 1);

  if (const auto *TST = T->getAs<TemplateSpecializationType>()) {
    if (TST->isTypeAlias())
      return resolveRecordType(TST->getAliasedType(), Depth + 1);
    const TemplateName TN = TST->getTemplateName();
    if (const TemplateDecl *TD = TN.getAsTemplateDecl(/*IgnoreDeduced=*/true))
      return resolveTemplateDeclToRecord(TD, Depth + 1);
    if (const DependentTemplateName *DTN = TN.getAsDependentTemplateName()) {
      const IdentifierInfo *II = DTN->getName().getIdentifier();
      const DeclContext *ParentDC =
          resolveScopeDeclContext(DTN->getQualifier(), Depth + 1);
      if (II) {
        if (const auto *ParentRD = dyn_cast_or_null<CXXRecordDecl>(ParentDC)) {
          llvm::SmallPtrSet<const CXXRecordDecl *, 8> Visited;
          if (const NamedDecl *Found = findMemberInRecordOrBases(
                  ParentRD, II->getName(), Visited, Depth + 1)) {
            if (const auto *InnerDC =
                    resolveMemberToDeclContext(Found, Depth + 1))
              return dyn_cast<CXXRecordDecl>(InnerDC);
          }
        }
      }
    }
    return nullptr;
  }

  if (const auto *DNT = T->getAs<DependentNameType>()) {
    const DeclContext *ParentDC =
        resolveScopeDeclContext(DNT->getQualifier(), Depth + 1);
    if (const auto *ParentRD = dyn_cast_or_null<CXXRecordDecl>(ParentDC)) {
      llvm::SmallPtrSet<const CXXRecordDecl *, 8> Visited;
      if (const NamedDecl *Found = findMemberInRecordOrBases(
              ParentRD, DNT->getIdentifier()->getName(), Visited, Depth + 1)) {
        if (const auto *InnerDC = resolveMemberToDeclContext(Found, Depth + 1))
          return dyn_cast<CXXRecordDecl>(InnerDC);
      }
    }
    return nullptr;
  }

  if (const auto *DT = T->getAs<DecltypeType>()) {
    const QualType UT = DT->getUnderlyingType();
    if (!UT.isNull() && UT.getTypePtr() != T)
      return resolveRecordType(UT, Depth + 1);
  }

  return nullptr;
}

static const DeclContext *resolveScopeDeclContext(NestedNameSpecifier NNS,
                                                  unsigned Depth) {
  if (!NNS || Depth > 16)
    return nullptr;

  switch (NNS.getKind()) {
  case NestedNameSpecifier::Kind::Null:
  case NestedNameSpecifier::Kind::Global:
    return nullptr;
  case NestedNameSpecifier::Kind::Namespace: {
    const NamespaceBaseDecl *NBD = NNS.getAsNamespaceAndPrefix().Namespace;
    return NBD ? NBD->getNamespace() : nullptr;
  }
  case NestedNameSpecifier::Kind::MicrosoftSuper:
    return NNS.getAsMicrosoftSuper();
  case NestedNameSpecifier::Kind::Type: {
    const Type *T = NNS.getAsType();
    if (!T)
      return nullptr;
    if (const auto *ET = T->getAs<EnumType>())
      return ET->getDecl();
    if (const auto *TDT = T->getAs<TypedefType>())
      return resolveMemberToDeclContext(TDT->getDecl(), Depth + 1);
    if (const auto *DNT = T->getAs<DependentNameType>()) {
      if (const DeclContext *ParentDC =
              resolveScopeDeclContext(DNT->getQualifier(), Depth + 1)) {
        if (const auto *ParentRD = dyn_cast<CXXRecordDecl>(ParentDC)) {
          llvm::SmallPtrSet<const CXXRecordDecl *, 8> Visited;
          if (const NamedDecl *Found = findMemberInRecordOrBases(
                  ParentRD, DNT->getIdentifier()->getName(), Visited,
                  Depth + 1))
            return resolveMemberToDeclContext(Found, Depth + 1);
        }
      }
      return nullptr;
    }
    return resolveRecordType(QualType(T, 0), Depth + 1);
  }
  }
  llvm_unreachable("Unhandled NestedNameSpecifier::Kind");
}

static StringRef extractUnresolvedQualifierHintName(NestedNameSpecifier NNS) {
  if (!NNS || NNS.getKind() != NestedNameSpecifier::Kind::Type)
    return {};
  const Type *T = NNS.getAsType();
  if (!T)
    return {};
  if (const auto *TDT = T->getAs<TypedefType>())
    return TDT->getDecl()->getName();
  if (const auto *TTPT = T->getAs<TemplateTypeParmType>())
    if (const TemplateTypeParmDecl *D = TTPT->getDecl())
      return D->getName();
  if (const auto *DNT = T->getAs<DependentNameType>())
    return DNT->getIdentifier()->getName();
  return {};
}

static bool isExemptedAbiVar(const VarDecl *VD) {
  if (!VD || isa<ParmVarDecl>(VD))
    return false;
  if (const auto *ALA = VD->getAttr<AsmLabelAttr>())
    return VD->getIdentifier() && ALA->getLabel() == VD->getName();
  return VD->isExternC();
}

namespace {

/// Visitor invoked via checkAdditionalDeclsAndUsages() to resolve C++20/23
/// dependent expressions, concept requirements, unresolved lookups, and
/// dependent designated initializers, and also annotate exempted `extern "C"`
/// ABI declarations that would otherwise trip Pass-3 naming checks.
class DependentNamingVisitor
    : public RecursiveASTVisitor<DependentNamingVisitor> {
public:
  DependentNamingVisitor(IdentifierNamingCheck *Check, const SourceManager &SM,
                         ASTContext &Context)
      : Check(Check), SM(SM), Context(Context) {}

  bool shouldVisitTemplateInstantiations() const { return false; }
  bool shouldVisitImplicitCode() const { return false; }

  void buildMemberIndex(TranslationUnitDecl *TU) {
    class MemberIndexer : public RecursiveASTVisitor<MemberIndexer> {
    public:
      MemberIndexer(
          IdentifierNamingCheck *Check, const SourceManager &SM,
          llvm::StringMap<SmallVector<const NamedDecl *, 2>> &MemberIndex,
          SmallVectorImpl<const NamedDecl *> &ExemptedDecls)
          : Check(Check), SM(SM), MemberIndex(MemberIndex),
            ExemptedDecls(ExemptedDecls) {}

      bool shouldVisitTemplateInstantiations() const { return false; }
      bool shouldVisitImplicitCode() const { return false; }

      bool VisitNamedDecl(NamedDecl *ND) {
        if (!ND || ND->isImplicit() || !ND->getIdentifier() ||
            ND->getName().empty())
          return true;
        if (!Check->isLocationInTargetScope(ND->getLocation(), SM))
          return true;

        if (const auto *FD = dyn_cast<FunctionDecl>(ND)) {
          if ((FD->isExternC() || FD->hasAttr<AsmLabelAttr>()) &&
              !isValidLowerCase(FD->getName()) &&
              !matchesLeadingUnderscoreIgnoredRegexp(FD->getName()))
            ExemptedDecls.push_back(FD);
        } else if (const auto *VD = dyn_cast<VarDecl>(ND);
                   isExemptedAbiVar(VD)) {
          const QualType QT = VD->getType();
          const bool NeedsUpper =
              VD->isConstexpr() ||
              (!QT.isNull() && QT.isConstQualified() && VD->isFileVarDecl());
          if ((NeedsUpper && !isValidUpperCase(VD->getName())) ||
              (!NeedsUpper && !isValidLowerCase(VD->getName()) &&
               !matchesLeadingUnderscoreIgnoredRegexp(VD->getName())))
            ExemptedDecls.push_back(VD);
        }

        const DeclContext *DC = ND->getDeclContext();
        if (isa_and_nonnull<RecordDecl, EnumDecl>(DC) &&
            isa<CXXMethodDecl, FieldDecl, VarDecl, EnumConstantDecl>(ND)) {
          MemberIndex[ND->getName()].push_back(ND);
        }
        return true;
      }

    private:
      IdentifierNamingCheck *Check;
      const SourceManager &SM;
      llvm::StringMap<SmallVector<const NamedDecl *, 2>> &MemberIndex;
      SmallVectorImpl<const NamedDecl *> &ExemptedDecls;
    };

    MemberIndexer Indexer(Check, SM, MemberDeclsByName, ExemptedAbiDecls);
    Indexer.TraverseDecl(TU);
  }

  void emitExemptedAbiNolints() {
    llvm::DenseSet<SourceLocation> AnnotatedLines;
    for (const NamedDecl *ND : ExemptedAbiDecls) {
      SourceLocation EndOfLine;
      if (lineHasNolint(ND->getLocation(), SM, &EndOfLine))
        continue;
      if (EndOfLine.isInvalid() || !AnnotatedLines.insert(EndOfLine).second)
        continue;
      Check->diag(ND->getLocation(),
                  "preserving ABI symbol '%0'; adding NOLINT comment")
          << ND->getName()
          << FixItHint::CreateInsertion(
                 EndOfLine, " // NOLINT(readability-identifier-naming)");
    }
  }

  bool TraverseDecl(Decl *D) {
    CXXRecordDecl *PrevRecord = CurrentRecord;
    FunctionDecl *PrevFunc = CurrentFunction;
    if (auto *CRD = dyn_cast_or_null<CXXRecordDecl>(D))
      CurrentRecord = CRD;
    if (auto *FD = dyn_cast_or_null<FunctionDecl>(D))
      CurrentFunction = FD;
    const auto Restore = llvm::scope_exit([this, PrevRecord, PrevFunc] {
      CurrentRecord = PrevRecord;
      CurrentFunction = PrevFunc;
    });
    return Base::TraverseDecl(D);
  }

  bool TraverseCallExpr(CallExpr *CE) {
    if (const Expr *Callee = CE->getCallee()) {
      Callee = Callee->IgnoreParenImpCasts();
      if (const auto *DSDRE = dyn_cast<DependentScopeDeclRefExpr>(Callee))
        DirectScopeCallCallees.insert(DSDRE);
      else if (const auto *CDSME =
                   dyn_cast<CXXDependentScopeMemberExpr>(Callee))
        DirectMemberCallCallees.insert(CDSME);
    }
    return Base::TraverseCallExpr(CE);
  }

  bool VisitUnresolvedLookupExpr(UnresolvedLookupExpr *ULE) {
    const SourceRange Range = ULE->getNameInfo().getSourceRange();
    for (const NamedDecl *ND : ULE->decls())
      if (const NamedDecl *Target = unwrapTemplateOrShadowDecl(ND))
        Check->addUsage(Target, Range, SM);
    return true;
  }

  bool VisitUnresolvedMemberExpr(UnresolvedMemberExpr *UME) {
    const SourceRange Range = UME->getMemberNameInfo().getSourceRange();
    bool Recorded = false;
    for (const NamedDecl *ND : UME->decls()) {
      if (const NamedDecl *Target = unwrapTemplateOrShadowDecl(ND)) {
        Check->addUsage(Target, Range, SM);
        Recorded = true;
      }
    }
    if (!Recorded && UME->getMemberNameInfo().getName().isIdentifier()) {
      const QualType BaseType =
          UME->isImplicitAccess()
              ? QualType()
              : (UME->isArrow() ? UME->getBaseType()->getPointeeType()
                                : UME->getBaseType());
      resolveDependentMember(
          UME->isImplicitAccess() ? nullptr : UME->getBase(), BaseType,
          UME->getMemberNameInfo().getName().getAsIdentifierInfo()->getName(),
          Range, /*IsCallCallee=*/true);
    }
    return true;
  }

  bool VisitDependentScopeDeclRefExpr(DependentScopeDeclRefExpr *E) {
    const DeclarationName DN = E->getDeclName();
    if (!DN.isIdentifier())
      return true;
    const StringRef Name = DN.getAsIdentifierInfo()->getName();
    const SourceRange Range = E->getNameInfo().getSourceRange();

    // Amendment 6: ALWAYS attempt primary-template / scope lookup first before
    // any CallExpr heuristic so callable static constexpr variables such as
    // `Weak<Lock>::Call()` resolve to `VarDecl Call` (`CALL`), not `call`.
    if (const DeclContext *ScopeDC =
            resolveScopeDeclContext(E->getQualifier())) {
      const NamedDecl *Found = nullptr;
      if (const auto *ScopeRD = dyn_cast<CXXRecordDecl>(ScopeDC)) {
        llvm::SmallPtrSet<const CXXRecordDecl *, 8> Visited;
        Found = findMemberInRecordOrBases(ScopeRD, Name, Visited);
      } else {
        Found = findDirectMemberInContext(ScopeDC, Name);
      }
      if (Found) {
        Check->addUsage(Found, Range, SM);
        return true;
      }
    }

    // Fallback for unconstrained TemplateTypeParmType / DecltypeType /
    // AutoType.
    if (Check->hasRecordedUsage(Range.getBegin(), SM) ||
        !Check->isLocationInTargetScope(Range.getBegin(), SM))
      return true;

    const bool IsCall = DirectScopeCallCallees.contains(E);
    if (Name.size() >= 2 && Name[0] == 'k' &&
        (isUppercase(Name[1]) || isDigit(Name[1])) && !IsCall) {
      handleUnconstrainedConstantLookup(
          Name, extractUnresolvedQualifierHintName(E->getQualifier()), Range);
      return true;
    }

    if (IsCall && isUppercase(Name.front()))
      handleUnconstrainedMethodCallLookup(Name, Range, /*StaticOnly=*/true);

    return true;
  }

  bool VisitCXXDependentScopeMemberExpr(CXXDependentScopeMemberExpr *E) {
    const DeclarationName DN = E->getMemberNameInfo().getName();
    if (!DN.isIdentifier())
      return true;
    const StringRef Name = DN.getAsIdentifierInfo()->getName();
    const SourceRange Range = E->getMemberNameInfo().getSourceRange();
    QualType BaseType;
    if (!E->isImplicitAccess() && !E->getBaseType().isNull()) {
      BaseType =
          E->isArrow() ? E->getBaseType()->getPointeeType() : E->getBaseType();
    }
    resolveDependentMember(E->isImplicitAccess() ? nullptr : E->getBase(),
                           BaseType, Name, Range,
                           DirectMemberCallCallees.contains(E));
    return true;
  }

  bool VisitCXXUnresolvedConstructExpr(CXXUnresolvedConstructExpr *E) {
    if (E->getNumArgs() != 1)
      return true;
    const auto *ILE = dyn_cast<InitListExpr>(E->getArg(0));
    if (!ILE)
      return true;
    if (const CXXRecordDecl *RD = resolveRecordType(E->getTypeAsWritten()))
      recordDependentDesignatedInits(RD, ILE);
    return true;
  }

  bool VisitReturnStmt(ReturnStmt *RS) {
    if (!CurrentFunction)
      return true;
    const auto *ILE = dyn_cast_or_null<InitListExpr>(RS->getRetValue());
    if (!ILE)
      return true;
    if (const CXXRecordDecl *RD =
            resolveRecordType(CurrentFunction->getReturnType()))
      recordDependentDesignatedInits(RD, ILE);
    return true;
  }

private:
  using Base = RecursiveASTVisitor<DependentNamingVisitor>;

  void recordDependentDesignatedInits(const CXXRecordDecl *RD,
                                      const InitListExpr *ILE) {
    for (const Expr *Init : ILE->inits()) {
      const auto *DIE = dyn_cast<DesignatedInitExpr>(Init);
      if (!DIE)
        continue;
      for (const DesignatedInitExpr::Designator &D : DIE->designators()) {
        if (!D.isFieldDesignator() || D.getFieldDecl())
          continue;
        const IdentifierInfo *II = D.getFieldName();
        if (!II)
          continue;
        llvm::SmallPtrSet<const CXXRecordDecl *, 8> Visited;
        if (const NamedDecl *Found =
                findMemberInRecordOrBases(RD, II->getName(), Visited);
            isa_and_nonnull<FieldDecl>(Found)) {
          const SourceLocation Loc = D.getFieldLoc();
          Check->addUsage(Found, SourceRange(Loc, Loc), SM);
        }
      }
    }
  }

  const CXXRecordDecl *resolveExplicitObjectBase(const Expr *BaseExpr) const {
    if (!BaseExpr)
      return nullptr;
    BaseExpr = BaseExpr->IgnoreParenImpCasts();
    if (const auto *UO = dyn_cast<UnaryOperator>(BaseExpr);
        UO && UO->getOpcode() == UO_Deref)
      BaseExpr = UO->getSubExpr()->IgnoreParenImpCasts();
    const auto *DRE = dyn_cast<DeclRefExpr>(BaseExpr);
    if (!DRE)
      return nullptr;
    const auto *PVD = dyn_cast<ParmVarDecl>(DRE->getDecl());
    if (!PVD || !PVD->isExplicitObjectParameter())
      return nullptr;
    if (const auto *MD = dyn_cast_or_null<CXXMethodDecl>(PVD->getDeclContext()))
      return MD->getParent();
    return nullptr;
  }

  void resolveDependentMember(const Expr *BaseExpr, QualType BaseType,
                              StringRef Name, SourceRange Range,
                              bool IsCallCallee) {
    // Tier 1: Always resolve known template / injected / explicit-object
    // classes against the primary template declaration first (Amendment 6).
    const CXXRecordDecl *PrimaryRD = nullptr;
    if (!BaseExpr) {
      PrimaryRD = CurrentRecord;
    } else {
      PrimaryRD = resolveExplicitObjectBase(BaseExpr);
      if (!PrimaryRD)
        PrimaryRD = resolveRecordType(BaseType);
    }

    if (PrimaryRD) {
      llvm::SmallPtrSet<const CXXRecordDecl *, 8> Visited;
      if (const NamedDecl *Found =
              findMemberInRecordOrBases(PrimaryRD, Name, Visited)) {
        Check->addUsage(Found, Range, SM);
        return;
      }
    }

    // Tier 2: Unconstrained TemplateTypeParmType / DecltypeType / AutoType.
    if (Check->hasRecordedUsage(Range.getBegin(), SM) ||
        !Check->isLocationInTargetScope(Range.getBegin(), SM))
      return;

    if (Name.size() >= 2 && Name[0] == 'k' &&
        (isUppercase(Name[1]) || isDigit(Name[1])) && !IsCallCallee) {
      handleUnconstrainedConstantLookup(Name, {}, Range);
      return;
    }

    if (IsCallCallee && isUppercase(Name.front())) {
      handleUnconstrainedMethodCallLookup(Name, Range, /*StaticOnly=*/false);
      return;
    }

    if (Name.ends_with('_') && !IsCallCallee)
      handleUnconstrainedFieldLookup(Name, Range);
  }

  void handleUnconstrainedConstantLookup(StringRef Name,
                                         StringRef QualifierHint,
                                         SourceRange Range) {
    const auto It = MemberDeclsByName.find(Name);
    if (It != MemberDeclsByName.end()) {
      bool SawEnumConst = false;
      bool SawMatchingHintEnumConst = false;
      const NamedDecl *AgreedVarDecl = nullptr;
      std::optional<std::string> AgreedFixup;
      bool Conflict = false;

      for (const NamedDecl *Cand : It->second) {
        if (const auto *ECD = dyn_cast<EnumConstantDecl>(Cand)) {
          SawEnumConst = true;
          if (!QualifierHint.empty()) {
            const auto *ED = dyn_cast<EnumDecl>(ECD->getDeclContext());
            const auto *RD =
                ED ? dyn_cast_or_null<RecordDecl>(ED->getParent()) : nullptr;
            if ((ED && ED->getName().starts_with(QualifierHint)) ||
                (RD && RD->getName().starts_with(QualifierHint)))
              SawMatchingHintEnumConst = true;
          }
          continue;
        }
        if (auto Info = Check->computeConstantFailureInfo(Name, Cand)) {
          if (!AgreedFixup) {
            AgreedFixup = Info->Fixup;
            AgreedVarDecl = Cand;
          } else if (*AgreedFixup != Info->Fixup) {
            Conflict = true;
          }
        }
      }

      if (SawMatchingHintEnumConst || (SawEnumConst && !AgreedVarDecl))
        return;
      if (!Conflict && AgreedVarDecl) {
        Check->addUsage(AgreedVarDecl, Range, SM);
        return;
      }
    }

    if (auto Info = Check->computeConstantFailureInfo(Name, nullptr)) {
      const SourceLocation FixLoc = SM.getSpellingLoc(Range.getBegin());
      Check->addCustomUsage({FixLoc, Name}, std::move(*Info), Range, SM,
                            Context);
    }
  }

  void handleUnconstrainedMethodCallLookup(StringRef Name, SourceRange Range,
                                           bool StaticOnly) {
    const auto It = MemberDeclsByName.find(Name);
    if (It != MemberDeclsByName.end()) {
      const NamedDecl *AgreedDecl = nullptr;
      std::optional<std::string> AgreedFixup;
      bool SawMethod = false;
      bool Conflict = false;

      for (const NamedDecl *Cand : It->second) {
        if (const auto *MD = dyn_cast<CXXMethodDecl>(Cand)) {
          if (StaticOnly && !MD->isStatic())
            continue;
          SawMethod = true;
          if (auto Info = Check->computeFunctionFailureInfo(Name, MD)) {
            if (!AgreedFixup) {
              AgreedFixup = Info->Fixup;
              AgreedDecl = MD;
            } else if (*AgreedFixup != Info->Fixup) {
              Conflict = true;
            }
          }
        }
      }

      if (SawMethod && !Conflict && AgreedDecl) {
        Check->addUsage(AgreedDecl, Range, SM);
        return;
      }

      // If no method matched and all matches in the TU are callable constexpr
      // variables (e.g. `CallableHolder::Call()`), use the variable's rename.
      if (!SawMethod) {
        const NamedDecl *AgreedVar = nullptr;
        std::optional<std::string> VarFixup;
        bool VarConflict = false;
        for (const NamedDecl *Cand : It->second) {
          if (const auto *VD = dyn_cast<VarDecl>(Cand);
              VD && VD->isConstexpr()) {
            if (auto Info = Check->computeConstantFailureInfo(Name, VD)) {
              if (!VarFixup) {
                VarFixup = Info->Fixup;
                AgreedVar = VD;
              } else if (*VarFixup != Info->Fixup) {
                VarConflict = true;
              }
            }
          }
        }
        if (!VarConflict && AgreedVar) {
          Check->addUsage(AgreedVar, Range, SM);
          return;
        }
      }
    }

    if (auto Info = Check->computeFunctionFailureInfo(Name, nullptr)) {
      const SourceLocation FixLoc = SM.getSpellingLoc(Range.getBegin());
      Check->addCustomUsage({FixLoc, Name}, std::move(*Info), Range, SM,
                            Context);
    }
  }

  void handleUnconstrainedFieldLookup(StringRef Name, SourceRange Range) {
    const auto It = MemberDeclsByName.find(Name);
    if (It != MemberDeclsByName.end()) {
      const FieldDecl *AgreedField = nullptr;
      bool Multi = false;
      for (const NamedDecl *Cand : It->second) {
        if (const auto *FD = dyn_cast<FieldDecl>(Cand)) {
          if (!AgreedField)
            AgreedField = FD;
          else
            Multi = true;
        }
      }
      if (AgreedField && !Multi) {
        Check->addUsage(AgreedField, Range, SM);
        return;
      }
    }

    std::string Fixup = toLowerSnakeCase(Name.rtrim('_'));
    if (isCppKeyword(Fixup))
      Fixup = "_" + Fixup;
    if (Fixup != Name) {
      const SourceLocation FixLoc = SM.getSpellingLoc(Range.getBegin());
      Check->addCustomUsage({FixLoc, Name},
                            RenamerClangTidyCheck::FailureInfo{"member", Fixup},
                            Range, SM, Context);
    }
  }

  IdentifierNamingCheck *Check;
  const SourceManager &SM;
  ASTContext &Context;
  CXXRecordDecl *CurrentRecord = nullptr;
  FunctionDecl *CurrentFunction = nullptr;
  llvm::SmallPtrSet<const DependentScopeDeclRefExpr *, 16>
      DirectScopeCallCallees;
  llvm::SmallPtrSet<const CXXDependentScopeMemberExpr *, 32>
      DirectMemberCallCallees;
  llvm::StringMap<SmallVector<const NamedDecl *, 2>> MemberDeclsByName;
  SmallVector<const NamedDecl *, 8> ExemptedAbiDecls;
};

} // namespace

IdentifierNamingCheck::IdentifierNamingCheck(StringRef Name,
                                             ClangTidyContext *Context)
    : RenamerClangTidyCheck(Name, Context),
      StripConstantKPrefix(Options.get("StripConstantKPrefix", true)),
      LeadingUnderscoreOnMemberCollision(
          Options.get("LeadingUnderscoreOnMemberCollision", true)),
      RenameDependentTemplateUsages(
          Options.get("RenameDependentTemplateUsages", true)),
      ExtraFunctionMappingsRaw(Options.get("ExtraFunctionMappings", "")) {
  for (const auto &[From, To] : parseMappingOption(ExtraFunctionMappingsRaw))
    ExtraFunctionMappings[From] = To;

  const ClangTidyOptions &TidyOpts = Context->getOptions();
  if (TidyOpts.HeaderFilterRegex && !TidyOpts.HeaderFilterRegex->empty())
    HeaderFilter.emplace(*TidyOpts.HeaderFilterRegex);
  if (TidyOpts.ExcludeHeaderFilterRegex &&
      !TidyOpts.ExcludeHeaderFilterRegex->empty())
    ExcludeHeaderFilter.emplace(*TidyOpts.ExcludeHeaderFilterRegex);
}

void IdentifierNamingCheck::storeOptions(ClangTidyOptions::OptionMap &Opts) {
  RenamerClangTidyCheck::storeOptions(Opts);
  Options.store(Opts, "StripConstantKPrefix", StripConstantKPrefix);
  Options.store(Opts, "LeadingUnderscoreOnMemberCollision",
                LeadingUnderscoreOnMemberCollision);
  Options.store(Opts, "RenameDependentTemplateUsages",
                RenameDependentTemplateUsages);
  Options.store(Opts, "ExtraFunctionMappings", ExtraFunctionMappingsRaw);
}

bool IdentifierNamingCheck::isLocationInTargetScope(
    SourceLocation Loc, const SourceManager &SM) const {
  if (Loc.isInvalid())
    return false;
  const SourceLocation ExpLoc = SM.getExpansionLoc(Loc);
  if (SM.isInSystemHeader(ExpLoc) || SM.isInSystemMacro(ExpLoc))
    return false;
  if (SM.isInMainFile(ExpLoc))
    return true;
  const FileID FID = SM.getDecomposedExpansionLoc(ExpLoc).first;
  const OptionalFileEntryRef File = SM.getFileEntryRefForID(FID);
  if (!File)
    return false;
  const StringRef FileName = File->getName();
  if (!HeaderFilter || !HeaderFilter->match(FileName))
    return false;
  if (ExcludeHeaderFilter && ExcludeHeaderFilter->match(FileName))
    return false;
  return true;
}

bool IdentifierNamingCheck::hasEnclosingTemplateParamNamed(
    const DeclContext *DC, StringRef Candidate) const {
  const auto CheckTemplateParams = [&](const TemplateParameterList *TPL) {
    if (!TPL)
      return false;
    return llvm::any_of(*TPL, [&](const NamedDecl *Param) {
      return Param->getIdentifier() && Param->getName() == Candidate;
    });
  };

  for (const DeclContext *Curr = DC; Curr; Curr = Curr->getParent()) {
    if (const auto *FD = dyn_cast<FunctionDecl>(Curr)) {
      if (const FunctionTemplateDecl *FTD = FD->getDescribedFunctionTemplate();
          FTD && CheckTemplateParams(FTD->getTemplateParameters()))
        return true;
      if (llvm::any_of(FD->getTemplateParameterLists(), CheckTemplateParams))
        return true;
    } else if (const auto *CRD = dyn_cast<CXXRecordDecl>(Curr)) {
      if (const ClassTemplateDecl *CTD = CRD->getDescribedClassTemplate();
          CTD && CheckTemplateParams(CTD->getTemplateParameters()))
        return true;
      if (const auto *CTPSD =
              dyn_cast<ClassTemplatePartialSpecializationDecl>(CRD);
          CTPSD && CheckTemplateParams(CTPSD->getTemplateParameters()))
        return true;
      if (llvm::any_of(CRD->getTemplateParameterLists(), CheckTemplateParams))
        return true;
    }
  }
  return false;
}

static bool isStandardReservedMacroName(StringRef Candidate) {
  if (Candidate == "EOF" || Candidate == "MAP_FAILED" || Candidate == "NULL")
    return true;
  const size_t Underscore = Candidate.find('_');
  if (Underscore == StringRef::npos)
    return false;
  return llvm::StringSwitch<bool>(Candidate.slice(0, Underscore + 1))
      .Case("AT_", true)
      .Case("DF_", true)
      .Case("DT_", true)
      .Case("EI_", true)
      .Case("EM_", true)
      .Case("ET_", true)
      .Case("EV_", true)
      .Case("MAP_", true)
      .Case("NT_", true)
      .Case("PF_", true)
      .Case("PN_", true)
      .Case("PROT_", true)
      .Case("PT_", true)
      .Case("RTLD_", true)
      .Case("SHF_", true)
      .Case("SHN_", true)
      .Case("SHT_", true)
      .Case("STB_", true)
      .Case("STT_", true)
      .Case("STV_", true)
      .Default(false);
}

static const RecordDecl *unwrapInstantiatedRecord(const RecordDecl *RD) {
  if (const auto *CRD = dyn_cast_or_null<CXXRecordDecl>(RD))
    if (const CXXRecordDecl *Pattern = CRD->getTemplateInstantiationPattern())
      return Pattern;
  return RD;
}

bool IdentifierNamingCheck::isMacroOrScopeCollision(
    StringRef Candidate, const NamedDecl *ContextDecl) const {
  if (Candidate.empty() || isDigit(Candidate.front()) ||
      isCppKeyword(Candidate) || isStandardReservedMacroName(Candidate))
    return true;

  if (Preprocessor *PP = getPreprocessor(); PP && PP->isMacroDefined(Candidate))
    return true;

  if (!ContextDecl)
    return false;

  const ASTContext &Ctx = ContextDecl->getASTContext();
  const auto IdentIt = Ctx.Idents.find(Candidate);
  if (IdentIt != Ctx.Idents.end() && IdentIt->second->hasMacroDefinition())
    return true;

  const DeclContext *DC = ContextDecl->getDeclContext();
  if (const auto *CRD = dyn_cast_or_null<CXXRecordDecl>(DC))
    if (const CXXRecordDecl *Pattern = CRD->getTemplateInstantiationPattern())
      DC = Pattern;
  if (hasEnclosingTemplateParamNamed(DC, Candidate))
    return true;

  const CanonicalDeclPtr<const Decl> SelfCanon(ContextDecl);
  const SourceLocation SelfLoc = ContextDecl->getLocation();
  if (DC) {
    for (const Decl *D : DC->decls()) {
      const auto *ND = dyn_cast<NamedDecl>(D);
      if (!ND || CanonicalDeclPtr<const Decl>(ND) == SelfCanon ||
          ND->getLocation() == SelfLoc)
        continue;
      ND = unwrapTemplateOrShadowDecl(ND);
      if (!ND || CanonicalDeclPtr<const Decl>(ND) == SelfCanon ||
          ND->getLocation() == SelfLoc)
        continue;
      if (ND->getIdentifier() && ND->getName() == Candidate)
        return true;
    }
  }
  return false;
}

std::optional<RenamerClangTidyCheck::FailureInfo>
IdentifierNamingCheck::computeConstantFailureInfo(StringRef Name,
                                                  const NamedDecl *ContextDecl,
                                                  StringRef KindName) const {
  if (isValidUpperCase(Name))
    return std::nullopt;

  std::string Candidate;
  if (StripConstantKPrefix && Name.size() >= 2 && Name[0] == 'k' &&
      isUppercase(Name[1])) {
    std::string Stripped = toUpperSnakeCase(Name.drop_front(1));
    if (!isMacroOrScopeCollision(Stripped, ContextDecl))
      Candidate = std::move(Stripped);
    else
      Candidate = toUpperSnakeCase(Name);
  } else {
    Candidate = toUpperSnakeCase(Name.trim('_'));
  }

  if (isMacroOrScopeCollision(Candidate, ContextDecl))
    Candidate += "_VAL";

  if (Candidate.empty() || Candidate == Name)
    return std::nullopt;
  return FailureInfo{std::string(KindName), std::move(Candidate)};
}

bool IdentifierNamingCheck::hasOverlappingArityMethod(
    const CXXRecordDecl *RD, const CXXMethodDecl *SelfMD,
    StringRef Candidate) const {
  RD = cast_or_null<CXXRecordDecl>(unwrapInstantiatedRecord(RD));
  if (!RD || !RD->hasDefinition())
    return false;
  const unsigned SelfMin = SelfMD->getMinRequiredArguments();
  const unsigned SelfMax = SelfMD->isVariadic() ? ~0U : SelfMD->getNumParams();
  const CanonicalDeclPtr<const Decl> SelfCanon(SelfMD);
  const SourceLocation SelfLoc = SelfMD->getLocation();

  return llvm::any_of(RD->getDefinition()->decls(), [&](const Decl *D) {
    const auto *ND = dyn_cast<NamedDecl>(D);
    if (!ND)
      return false;
    const auto *OtherMD =
        dyn_cast_or_null<CXXMethodDecl>(unwrapTemplateOrShadowDecl(ND));
    if (!OtherMD || CanonicalDeclPtr<const Decl>(OtherMD) == SelfCanon ||
        OtherMD->getLocation() == SelfLoc)
      return false;
    if (!OtherMD->getIdentifier() || OtherMD->getName() != Candidate)
      return false;
    const unsigned OtherMin = OtherMD->getMinRequiredArguments();
    const unsigned OtherMax =
        OtherMD->isVariadic() ? ~0U : OtherMD->getNumParams();
    return SelfMin <= OtherMax && OtherMin <= SelfMax;
  });
}

bool IdentifierNamingCheck::hasExistingLowerCaseMemberOrType(
    const CXXRecordDecl *RD, StringRef Candidate) const {
  RD = cast_or_null<CXXRecordDecl>(unwrapInstantiatedRecord(RD));
  if (!RD || !RD->hasDefinition())
    return false;
  return llvm::any_of(RD->getDefinition()->decls(), [&](const Decl *D) {
    const auto *ND = dyn_cast<NamedDecl>(D);
    if (!ND)
      return false;
    ND = unwrapTemplateOrShadowDecl(ND);
    if (!ND || isa<FunctionDecl>(ND) || !ND->getIdentifier())
      return false;
    return ND->getName() == Candidate;
  });
}

std::optional<RenamerClangTidyCheck::FailureInfo>
IdentifierNamingCheck::computeFunctionFailureInfo(StringRef Name,
                                                  const FunctionDecl *FD,
                                                  StringRef KindName) const {
  if (isValidLowerCase(Name) || matchesLeadingUnderscoreIgnoredRegexp(Name))
    return std::nullopt;

  std::string Fixup;
  const auto CustomIt = ExtraFunctionMappings.find(Name);
  if (CustomIt != ExtraFunctionMappings.end()) {
    Fixup = CustomIt->second;
  } else {
    Fixup = toLowerSnakeCase(Name.trim('_'));
    if (auto KwMapped = mapFunctionKeywordCollision(Fixup))
      Fixup = std::move(*KwMapped);
  }

  if (const auto *MD = dyn_cast_or_null<CXXMethodDecl>(FD)) {
    const CXXRecordDecl *Parent = MD->getParent();
    if (MD->isStatic() && hasOverlappingArityMethod(Parent, MD, Fixup))
      Fixup = "make_" + Fixup;
    else if (hasExistingLowerCaseMemberOrType(Parent, Fixup))
      Fixup = (MD->isStatic() ? "make_" : "get_") + Fixup;
  }

  if (Fixup.empty() || Fixup == Name)
    return std::nullopt;
  return FailureInfo{std::string(KindName), std::move(Fixup)};
}

static bool methodHasCollidingParamOrLocal(const CXXMethodDecl *MD,
                                           FileID RecordFID,
                                           const SourceManager &SM,
                                           StringRef Candidate) {
  if (llvm::any_of(MD->parameters(), [&](const ParmVarDecl *PVD) {
        return PVD->getIdentifier() && PVD->getName() == Candidate;
      }))
    return true;

  const FunctionDecl *DefFD = MD;
  if (!DefFD->hasBody()) {
    const FunctionDecl *OutOfLine = MD->getDefinition();
    if (!OutOfLine || !OutOfLine->hasBody())
      return false;
    const SourceLocation DefLoc = SM.getSpellingLoc(OutOfLine->getLocation());
    if (DefLoc.isInvalid() || SM.getFileID(DefLoc) != RecordFID)
      return false;
    DefFD = OutOfLine;
  }

  if (llvm::any_of(DefFD->parameters(), [&](const ParmVarDecl *PVD) {
        return PVD->getIdentifier() && PVD->getName() == Candidate;
      }))
    return true;

  class BodyShadowScanner : public RecursiveASTVisitor<BodyShadowScanner> {
  public:
    explicit BodyShadowScanner(StringRef Candidate) : Candidate(Candidate) {}

    bool shouldVisitTemplateInstantiations() const { return false; }
    bool shouldVisitImplicitCode() const { return false; }

    bool VisitParmVarDecl(ParmVarDecl *PVD) {
      if (PVD->getIdentifier() && PVD->getName() == Candidate) {
        Found = true;
        return false;
      }
      return true;
    }

    bool VisitVarDecl(VarDecl *VD) {
      if (isa<ParmVarDecl>(VD) || !VD->isLocalVarDecl() || !VD->getIdentifier())
        return true;
      StringRef VarName = VD->getName();
      if (VarName == Candidate ||
          (!VD->isConstexpr() &&
           toLowerSnakeCase(VarName.trim('_')) == Candidate)) {
        Found = true;
        return false;
      }
      return true;
    }

    bool VisitBindingDecl(BindingDecl *BD) {
      if (!BD->getIdentifier())
        return true;
      StringRef BindName = BD->getName();
      if (BindName == Candidate ||
          toLowerSnakeCase(BindName.trim('_')) == Candidate) {
        Found = true;
        return false;
      }
      return true;
    }

    StringRef Candidate;
    bool Found = false;
  };

  BodyShadowScanner Scanner(Candidate);
  Scanner.TraverseStmt(DefFD->getBody());
  return Scanner.Found;
}

bool IdentifierNamingCheck::hasMemberCollisionInRecord(
    const RecordDecl *RD, const FieldDecl *SelfField,
    StringRef Candidate) const {
  if (!RD || !SelfField)
    return false;
  RD = unwrapInstantiatedRecord(RD);
  const RecordDecl *Def = RD->getDefinition();
  if (!Def)
    return false;

  const SourceManager &SM = SelfField->getASTContext().getSourceManager();
  const SourceLocation SelfLoc = SelfField->getLocation();
  llvm::SmallPtrSet<const CXXRecordDecl *, 8> Visited;
  const auto CheckSingleRecord = [&](const RecordDecl *Curr,
                                     const auto &SelfRef) -> bool {
    Curr = unwrapInstantiatedRecord(Curr);
    const RecordDecl *CurrDef = Curr ? Curr->getDefinition() : nullptr;
    if (!CurrDef)
      return false;
    if (const auto *CRD = dyn_cast<CXXRecordDecl>(CurrDef);
        CRD && !Visited.insert(CRD).second)
      return false;
    if (CurrDef->getIdentifier() && CurrDef->getName() == Candidate)
      return true;

    const FileID RecordFID =
        SM.getFileID(SM.getSpellingLoc(CurrDef->getLocation()));
    const CanonicalDeclPtr<const Decl> SelfCanon(SelfField);
    for (const Decl *D : CurrDef->decls()) {
      const auto *ND = dyn_cast<NamedDecl>(D);
      if (!ND)
        continue;
      if (const auto *ED = dyn_cast<EnumDecl>(ND)) {
        if (ED->getIdentifier() && ED->getName() == Candidate)
          return true;
        if (!ED->isScoped())
          for (const EnumConstantDecl *ECD : ED->enumerators())
            if (ECD->getName() == Candidate)
              return true;
        continue;
      }
      ND = unwrapTemplateOrShadowDecl(ND);
      if (!ND || CanonicalDeclPtr<const Decl>(ND) == SelfCanon ||
          ND->getLocation() == SelfLoc)
        continue;

      // Check constructors, operators, and methods for parameter/local variable
      // names that would shadow an unqualified member renamed to `Candidate`.
      if (const auto *MD = dyn_cast<CXXMethodDecl>(ND);
          MD && methodHasCollidingParamOrLocal(MD, RecordFID, SM, Candidate))
        return true;

      if (!ND->getIdentifier())
        continue;
      const StringRef OtherName = ND->getName();
      if (OtherName == Candidate)
        return true;

      if (const auto *MD = dyn_cast<CXXMethodDecl>(ND)) {
        if (auto Info = computeFunctionFailureInfo(OtherName, MD);
            Info && Info->Fixup == Candidate)
          return true;
      } else if (isa<FieldDecl>(ND) && !OtherName.ends_with('_') &&
                 toLowerSnakeCase(OtherName) == Candidate) {
        return true;
      }
    }

    if (const auto *CRD = dyn_cast<CXXRecordDecl>(CurrDef)) {
      for (const CXXBaseSpecifier &Base : CRD->bases())
        if (const CXXRecordDecl *BaseRD = resolveRecordType(Base.getType());
            BaseRD && SelfRef(BaseRD, SelfRef))
          return true;
    }
    return false;
  };

  return CheckSingleRecord(Def, CheckSingleRecord);
}

std::optional<std::string>
IdentifierNamingCheck::findRenamedMethodShadowCollision(
    const VarDecl *VD, StringRef Candidate) const {
  if (!VD->isLocalVarDecl())
    return std::nullopt;
  const auto *EnclosingMD =
      dyn_cast_or_null<CXXMethodDecl>(VD->getParentFunctionOrMethod());
  if (!EnclosingMD)
    return std::nullopt;
  const auto *RD = cast_or_null<CXXRecordDecl>(
      unwrapInstantiatedRecord(EnclosingMD->getParent()));
  if (!RD || !RD->hasDefinition())
    return std::nullopt;

  for (const Decl *D : RD->getDefinition()->decls()) {
    const auto *ND = dyn_cast<NamedDecl>(D);
    if (!ND)
      continue;
    const auto *MD =
        dyn_cast_or_null<CXXMethodDecl>(unwrapTemplateOrShadowDecl(ND));
    if (!MD || !MD->getIdentifier())
      continue;
    StringRef OrigName = MD->getName();
    if (OrigName == Candidate)
      continue;
    if (auto Info = computeFunctionFailureInfo(OrigName, MD);
        Info && Info->Fixup == Candidate)
      return (Candidate + "_fn").str();
  }
  return std::nullopt;
}

std::optional<RenamerClangTidyCheck::FailureInfo>
IdentifierNamingCheck::getDeclFailureInfo(const NamedDecl *Decl,
                                          const SourceManager &SM) const {
  if (!Decl || Decl->isImplicit() || !Decl->getIdentifier() ||
      Decl->getName().empty())
    return std::nullopt;

  const auto *Canon = cast<NamedDecl>(Decl->getCanonicalDecl());
  const auto CacheIt = DeclFailureCache.find(Canon);
  if (CacheIt != DeclFailureCache.end())
    return CacheIt->second;

  if (!ComputingDecls.insert(Canon).second)
    return std::nullopt;
  const auto EraseGuard =
      llvm::scope_exit([this, Canon] { ComputingDecls.erase(Canon); });

  const std::optional<FailureInfo> Result =
      computeDeclFailureInfoImpl(Canon, SM);
  DeclFailureCache.try_emplace(Canon, Result);
  return Result;
}

std::optional<RenamerClangTidyCheck::FailureInfo>
IdentifierNamingCheck::computeDeclFailureInfoImpl(
    const NamedDecl *Decl, const SourceManager &SM) const {
  if (!isLocationInTargetScope(Decl->getLocation(), SM))
    return std::nullopt;

  StringRef Name = Decl->getName();

  // Link variable template specializations & partial specializations to their
  // primary VarTemplateDecl's templated VarDecl (`Elf<...>::kIsLayout<...>`).
  if (const auto *VTSD = dyn_cast<VarTemplateSpecializationDecl>(Decl)) {
    if (const VarTemplateDecl *Primary = VTSD->getSpecializedTemplate())
      return getDeclFailureInfo(Primary->getTemplatedDecl(), SM);
    return std::nullopt;
  }

  // Link dependent `using Base<T>::kSwap;` declarations and all DeclRefExprs
  // referencing them to the underlying member in the primary template.
  if (const auto *UUVD = dyn_cast<UnresolvedUsingValueDecl>(Decl)) {
    if (const DeclContext *ScopeDC =
            resolveScopeDeclContext(UUVD->getQualifier())) {
      if (const auto *ScopeRD = dyn_cast<CXXRecordDecl>(ScopeDC)) {
        llvm::SmallPtrSet<const CXXRecordDecl *, 8> Visited;
        if (const NamedDecl *Target =
                findMemberInRecordOrBases(ScopeRD, Name, Visited))
          return getDeclFailureInfo(Target, SM);
      }
    }
    if (Name.size() >= 2 && Name[0] == 'k' &&
        (isUppercase(Name[1]) || isDigit(Name[1])))
      return computeConstantFailureInfo(Name, UUVD);
    return std::nullopt;
  }

  // Skip template wrappers and unconstrained declaration kinds in
  // `libc/.clang-tidy` (typedefs, type aliases, enums, enumerators, concepts,
  // namespaces, template parameters, parameters).
  if (isa<FunctionTemplateDecl, ClassTemplateDecl, VarTemplateDecl,
          TypeAliasTemplateDecl, TypedefNameDecl, EnumDecl, EnumConstantDecl,
          NamespaceDecl, NamespaceAliasDecl, TemplateTypeParmDecl,
          NonTypeTemplateParmDecl, TemplateTemplateParmDecl, ConceptDecl,
          UnresolvedUsingTypenameDecl, UsingDecl, UsingShadowDecl, ParmVarDecl,
          CXXDeductionGuideDecl>(Decl))
    return std::nullopt;

  // Classes (`ClassCase: CamelCase`), while `struct` (`StructCase: aNy_CasE`)
  // and `union` are unconstrained.
  if (const auto *RD = dyn_cast<RecordDecl>(Decl)) {
    if (RD->isAnonymousStructOrUnion())
      return std::nullopt;
    const RecordDecl *Def = RD->getDefinition();
    if (!Def || !Def->isClass())
      return std::nullopt;
    if (isValidCamelCase(Name))
      return std::nullopt;
    std::string Fixup = toCamelCase(Name);
    if (Fixup.empty() || Fixup == Name)
      return std::nullopt;
    return FailureInfo{"class", std::move(Fixup)};
  }

  // Non-static data members (`MemberCase: lower_case`, `MemberIgnoredRegexp`).
  if (const auto *FD = dyn_cast<FieldDecl>(Decl)) {
    if (isValidLowerCase(Name) || matchesLeadingUnderscoreIgnoredRegexp(Name))
      return std::nullopt;

    std::string BaseSnake = toLowerSnakeCase(Name.trim('_'));
    if (BaseSnake.empty())
      return std::nullopt;

    std::string Fixup;
    if (LeadingUnderscoreOnMemberCollision &&
        (isCppKeyword(BaseSnake) ||
         hasMemberCollisionInRecord(FD->getParent(), FD, BaseSnake))) {
      Fixup = "_" + BaseSnake;
      if (hasMemberCollisionInRecord(FD->getParent(), FD, Fixup))
        Fixup += "_field";
    } else if (isCppKeyword(BaseSnake)) {
      Fixup = BaseSnake + "_val";
    } else {
      Fixup = std::move(BaseSnake);
    }

    if (Fixup == Name)
      return std::nullopt;
    return FailureInfo{"member", std::move(Fixup)};
  }

  // Structured bindings inherit their parent DecompositionDecl's storage/const.
  if (const auto *BD = dyn_cast<BindingDecl>(Decl)) {
    const DecompositionDecl *Decomp = BD->getDecomposedDecl();
    if (!Decomp)
      return std::nullopt;
    const QualType QT = BD->getType();
    if (Decomp->isConstexpr())
      return computeConstantFailureInfo(Name, BD, "constexpr variable");
    if (!QT.isNull() && QT.isConstQualified()) {
      if (Name.starts_with('_') || Name.ends_with('_'))
        return FailureInfo{"local constant", toLowerSnakeCase(Name.trim('_'))};
      return std::nullopt;
    }
    if (isValidLowerCase(Name) || matchesLeadingUnderscoreIgnoredRegexp(Name))
      return std::nullopt;
    std::string Fixup = toLowerSnakeCase(Name.trim('_'));
    if (isCppKeyword(Fixup))
      Fixup += "_val";
    return FailureInfo{"variable", std::move(Fixup)};
  }

  // Variables & constants (`ConstexprVariableCase` / `GlobalConstantCase` /
  // `ClassConstantCase`: `UPPER_CASE`; `VariableCase`: `lower_case`).
  if (const auto *VD = dyn_cast<VarDecl>(Decl)) {
    if (isExemptedAbiVar(VD))
      return std::nullopt;
    if (SM.isMacroBodyExpansion(VD->getLocation()))
      return std::nullopt;

    const QualType QT = VD->getType();
    if (VD->isConstexpr())
      return computeConstantFailureInfo(Name, VD, "constexpr variable");

    if (!QT.isNull() && QT.isConstQualified()) {
      if (VD->isStaticDataMember())
        return computeConstantFailureInfo(Name, VD, "class constant");
      if (VD->isFileVarDecl())
        return computeConstantFailureInfo(Name, VD, "global constant");
      if (VD->isLocalVarDecl() || VD->isFunctionOrMethodVarDecl()) {
        if (matchesLocalConstantIgnoredRegexp(Name))
          return std::nullopt;
        if (StripConstantKPrefix && Name.size() >= 2 && Name[0] == 'k' &&
            (isUppercase(Name[1]) || isDigit(Name[1])))
          return computeConstantFailureInfo(Name, VD, "local constant");
        if (!Name.starts_with('_') && !Name.ends_with('_')) {
          if (auto ShadowFix = findRenamedMethodShadowCollision(VD, Name))
            return FailureInfo{"local constant", std::move(*ShadowFix)};
          return std::nullopt;
        }
        std::string Fixup = toLowerSnakeCase(Name.trim('_'));
        if (isCppKeyword(Fixup))
          Fixup += "_val";
        return FailureInfo{"local constant", std::move(Fixup)};
      }
    }

    // Non-const variable (local, static local, global, non-const static
    // member).
    std::string Candidate;
    if (StripConstantKPrefix && Name.size() >= 2 && Name[0] == 'k' &&
        isUppercase(Name[1])) {
      Candidate = toLowerSnakeCase(Name.drop_front(1));
    } else if (isValidLowerCase(Name) ||
               matchesLeadingUnderscoreIgnoredRegexp(Name)) {
      if (auto ShadowFix = findRenamedMethodShadowCollision(VD, Name))
        return FailureInfo{"variable", std::move(*ShadowFix)};
      return std::nullopt;
    } else {
      Candidate = toLowerSnakeCase(Name.trim('_'));
    }

    if (auto ShadowFix = findRenamedMethodShadowCollision(VD, Candidate))
      Candidate = std::move(*ShadowFix);
    else if (isMacroOrScopeCollision(Candidate, VD))
      Candidate += "_val";

    if (Candidate.empty() || Candidate == Name)
      return std::nullopt;
    return FailureInfo{"variable", std::move(Candidate)};
  }

  // Functions & methods (`FunctionCase` / `ConstexprFunctionCase`:
  // `lower_case`).
  if (const auto *FD = dyn_cast<FunctionDecl>(Decl)) {
    if (!FD->getDeclName().isIdentifier() || FD->isMain() || FD->isExternC() ||
        FD->hasAttr<AsmLabelAttr>())
      return std::nullopt;
    if (SM.isMacroBodyExpansion(FD->getLocation()) ||
        SM.isMacroBodyExpansion(FD->getBeginLoc()))
      return std::nullopt;

    if (const auto *MD = dyn_cast<CXXMethodDecl>(FD)) {
      if (!MD->isUserProvided())
        return std::nullopt;

      // Exempt overrides of external (non-migrated) base classes, while still
      // renaming virtual overrides and CRTP methods within migrated sources!
      if (MD->size_overridden_methods() > 0) {
        for (const CXXMethodDecl *Overridden : MD->overridden_methods())
          if (!isLocationInTargetScope(Overridden->getLocation(), SM))
            return std::nullopt;
      }

      if (const CXXRecordDecl *Parent = MD->getParent();
          Parent && Parent->hasDefinition()) {
        for (const CXXBaseSpecifier &Base : Parent->bases())
          if (const auto *BaseRD = Base.getType()->getAsCXXRecordDecl();
              BaseRD && BaseRD->hasDefinition() &&
              !isLocationInTargetScope(BaseRD->getLocation(), SM) &&
              BaseRD->hasMemberName(MD->getDeclName()))
            return std::nullopt;
      }
    }

    return computeFunctionFailureInfo(
        Name, FD, FD->isConstexpr() ? "constexpr function" : "function");
  }

  return std::nullopt;
}

std::optional<RenamerClangTidyCheck::FailureInfo>
IdentifierNamingCheck::getMacroFailureInfo(const Token &,
                                           const SourceManager &) const {
  return std::nullopt;
}

RenamerClangTidyCheck::DiagInfo
IdentifierNamingCheck::getDiagInfo(const NamingCheckId &ID,
                                   const NamingCheckFailure &Failure) const {
  return DiagInfo{"invalid case style for %0 '%1'",
                  [&](DiagnosticBuilder &Diag) {
                    Diag << Failure.Info.KindName << ID.second;
                  }};
}

void IdentifierNamingCheck::checkAdditionalDeclsAndUsages(
    TranslationUnitDecl *TU, const SourceManager &SM, ASTContext &Context) {
  DependentNamingVisitor Visitor(this, SM, Context);
  Visitor.buildMemberIndex(TU);
  Visitor.emitExemptedAbiNolints();
  if (RenameDependentTemplateUsages)
    Visitor.TraverseDecl(TU);
}

} // namespace clang::tidy::llvmlibcmigrate
