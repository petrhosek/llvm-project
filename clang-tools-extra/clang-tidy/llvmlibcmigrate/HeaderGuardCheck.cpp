//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "HeaderGuardCheck.h"

#include "LLVMLibcMigrateUtils.h"
#include "llvm/ADT/SmallString.h"
#include "llvm/ADT/StringExtras.h"
#include "llvm/Support/Path.h"

namespace clang::tidy::llvmlibcmigrate {

HeaderGuardCheck::HeaderGuardCheck(StringRef Name, ClangTidyContext *Context)
    : utils::HeaderGuardCheck(Name, Context),
      HeaderPrefixMap(Options.get("HeaderPrefixMap", "")),
      ParsedPrefixMap(parseMappingOption(HeaderPrefixMap)) {}

void HeaderGuardCheck::storeOptions(ClangTidyOptions::OptionMap &Opts) {
  utils::HeaderGuardCheck::storeOptions(Opts);
  Options.store(Opts, "HeaderPrefixMap", HeaderPrefixMap);
}

// Computes the canonical `LLVM_LIBC_*` guard macro; `utils::HeaderGuardCheck`
// emits the corresponding FixItHint replacements for `#ifndef`, `#define`, and
// `#endif`.
std::string HeaderGuardCheck::getHeaderGuard(StringRef Filename,
                                             StringRef /*OldGuard*/) {
  const std::string SlashPath = llvm::sys::path::convert_to_slash(Filename);
  SmallString<256> Clean(SlashPath);
  llvm::sys::path::remove_dots(Clean, /*remove_dot_dot=*/true);
  const StringRef PathRef = Clean.str();

  std::string RelPath;
  for (const auto &[FromRaw, To] : ParsedPrefixMap) {
    const std::string From = llvm::sys::path::convert_to_slash(FromRaw);
    if (From.empty())
      continue;
    const bool IsDirPrefix = From.back() == '/';
    if (PathRef.starts_with(From) &&
        (IsDirPrefix || PathRef.size() == From.size() ||
         PathRef[From.size()] == '/')) {
      RelPath = To + PathRef.substr(From.size()).str();
      break;
    }
    const std::string SlashFrom = "/" + From;
    const size_t Pos = PathRef.rfind(SlashFrom);
    if (Pos != StringRef::npos) {
      const size_t EndPos = Pos + SlashFrom.size();
      if (IsDirPrefix || EndPos == PathRef.size() || PathRef[EndPos] == '/') {
        RelPath = To + PathRef.substr(EndPos).str();
        break;
      }
    }
  }

  if (RelPath.empty()) {
    const size_t LibcPos = PathRef.rfind("/libc/");
    if (LibcPos != StringRef::npos)
      RelPath = PathRef.substr(LibcPos + StringRef("/libc/").size()).str();
    else if (PathRef.starts_with("libc/"))
      RelPath = PathRef.substr(StringRef("libc/").size()).str();
    else if (llvm::sys::path::is_relative(PathRef))
      RelPath = PathRef.str();
    else
      RelPath = llvm::sys::path::filename(PathRef).str();
  }

  for (char &C : RelPath)
    C = llvm::isAlnum(C) ? llvm::toUpper(C) : '_';

  StringRef Sanitized = StringRef(RelPath).ltrim('_');
  if (Sanitized.starts_with("LLVM_LIBC_"))
    return Sanitized.str();
  return ("LLVM_LIBC_" + Sanitized).str();
}

} // namespace clang::tidy::llvmlibcmigrate
