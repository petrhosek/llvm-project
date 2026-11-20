//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "LicenseHeaderCheck.h"

#include "LLVMLibcMigrateUtils.h"
#include "clang/Lex/PPCallbacks.h"
#include "clang/Lex/Preprocessor.h"
#include "llvm/ADT/DenseSet.h"
#include <string>

namespace clang::tidy::llvmlibcmigrate {

static constexpr StringRef SpdxMarker =
    "SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception";

static std::string formatBanner(StringRef EOL) {
  static constexpr StringRef Separator =
      "//===------------------------------------------------------------------"
      "----===//";
  std::string Banner;
  Banner.reserve(360);
  Banner.append(Separator);
  Banner.append(EOL);
  Banner.append("//");
  Banner.append(EOL);
  Banner.append(
      "// Part of the LLVM Project, under the Apache License v2.0 with LLVM "
      "Exceptions.");
  Banner.append(EOL);
  Banner.append("// See https://llvm.org/LICENSE.txt for license information.");
  Banner.append(EOL);
  Banner.append("// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception");
  Banner.append(EOL);
  Banner.append("//");
  Banner.append(EOL);
  Banner.append(Separator);
  Banner.append(EOL);
  return Banner;
}

namespace {

class LicenseHeaderPPCallbacks : public PPCallbacks {
public:
  LicenseHeaderPPCallbacks(const SourceManager &SM, LicenseHeaderCheck &Check)
      : SM(SM), Check(Check) {}

  void FileChanged(SourceLocation Loc, FileChangeReason Reason,
                   SrcMgr::CharacteristicKind FileType,
                   FileID /*PrevFID*/) override {
    if (Reason != EnterFile || FileType != SrcMgr::C_User)
      return;
    if (!isEditableLocation(Loc, SM))
      return;

    const FileID FID = SM.getFileID(Loc);
    if (FID.isInvalid() || !VisitedFiles.insert(FID).second)
      return;

    if (!SM.getFileEntryRefForID(FID))
      return;

    bool Invalid = false;
    const StringRef Buffer = SM.getBufferData(FID, &Invalid);
    if (Invalid)
      return;

    size_t StartOffset = 0;
    if (Buffer.starts_with("\xEF\xBB\xBF"))
      StartOffset = 3;

    // Scan leading comments (before the first preprocessor directive or code
    // token) to check whether an LLVM SPDX license header already exists, and
    // measure the first contiguous comment block for replacement.
    size_t Pos = StartOffset;
    size_t FirstBlockEnd = StartOffset;
    bool InFirstBlock = true;
    bool InBlockComment = false;
    while (Pos < Buffer.size()) {
      const size_t NL = Buffer.find('\n', Pos);
      const size_t LineEnd = (NL == StringRef::npos) ? Buffer.size() : NL + 1;
      StringRef Line =
          Buffer.slice(Pos, (NL == StringRef::npos) ? Buffer.size() : NL);
      Line.consume_back("\r");
      const StringRef Trimmed = Line.trim();

      if (InBlockComment) {
        if (Trimmed.contains(SpdxMarker))
          return;
        if (InFirstBlock)
          FirstBlockEnd = LineEnd;
        if (Trimmed.contains("*/"))
          InBlockComment = false;
        Pos = LineEnd;
        continue;
      }

      if (Trimmed.empty()) {
        if (FirstBlockEnd > StartOffset)
          InFirstBlock = false;
        Pos = LineEnd;
        continue;
      }

      if (Trimmed.starts_with("//")) {
        if (Trimmed.contains(SpdxMarker))
          return;
        if (InFirstBlock)
          FirstBlockEnd = LineEnd;
        Pos = LineEnd;
        continue;
      }

      if (Trimmed.starts_with("/*")) {
        if (Trimmed.contains(SpdxMarker))
          return;
        if (InFirstBlock)
          FirstBlockEnd = LineEnd;
        if (!Trimmed.contains("*/"))
          InBlockComment = true;
        Pos = LineEnd;
        continue;
      }

      break;
    }

    const StringRef EOL = Buffer.detectEOL();
    const std::string Banner = formatBanner(EOL);
    const SourceLocation FileStart =
        SM.getLocForStartOfFile(FID).getLocWithOffset(StartOffset);

    if (FirstBlockEnd > StartOffset) {
      const SourceLocation BlockEnd =
          SM.getLocForStartOfFile(FID).getLocWithOffset(FirstBlockEnd);
      // Ensure a blank line follows the license banner when replacing an
      // existing copyright comment block that directly touched code/#ifndef.
      std::string Replacement = Banner;
      if (FirstBlockEnd < Buffer.size() && Buffer[FirstBlockEnd] != '\n' &&
          Buffer[FirstBlockEnd] != '\r')
        Replacement += EOL;
      Check.diag(FileStart,
                 "file does not start with the standard LLVM libc license "
                 "header")
          << FixItHint::CreateReplacement(
                 CharSourceRange::getCharRange(FileStart, BlockEnd),
                 Replacement);
    } else {
      std::string Insertion = Banner;
      if (StartOffset < Buffer.size() && Buffer[StartOffset] != '\n' &&
          Buffer[StartOffset] != '\r')
        Insertion += EOL;
      Check.diag(FileStart,
                 "file does not start with the standard LLVM libc license "
                 "header")
          << FixItHint::CreateInsertion(FileStart, Insertion);
    }
  }

private:
  const SourceManager &SM;
  LicenseHeaderCheck &Check;
  llvm::DenseSet<FileID> VisitedFiles;
};

} // namespace

LicenseHeaderCheck::LicenseHeaderCheck(StringRef Name,
                                       ClangTidyContext *Context)
    : ClangTidyCheck(Name, Context) {}

void LicenseHeaderCheck::registerPPCallbacks(const SourceManager &SM,
                                             Preprocessor *PP,
                                             Preprocessor *ModuleExpanderPP) {
  PP->addPPCallbacks(std::make_unique<LicenseHeaderPPCallbacks>(SM, *this));
}

} // namespace clang::tidy::llvmlibcmigrate
