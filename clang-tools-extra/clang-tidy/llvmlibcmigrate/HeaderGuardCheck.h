//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_CLANG_TOOLS_EXTRA_CLANG_TIDY_LLVMLIBCMIGRATE_HEADERGUARDCHECK_H
#define LLVM_CLANG_TOOLS_EXTRA_CLANG_TIDY_LLVMLIBCMIGRATE_HEADERGUARDCHECK_H

#include "../utils/HeaderGuard.h"
#include "llvm/ADT/SmallVector.h"
#include <string>
#include <utility>

namespace clang::tidy::llvmlibcmigrate {

/// Rewrites header guards to follow the `LLVM_LIBC_<PATH>_H` convention with
/// configurable path prefix mappings.
///
/// For the user-facing documentation see:
/// https://clang.llvm.org/extra/clang-tidy/checks/llvmlibcmigrate/header-guard.html
class HeaderGuardCheck : public utils::HeaderGuardCheck {
public:
  HeaderGuardCheck(StringRef Name, ClangTidyContext *Context);

  void storeOptions(ClangTidyOptions::OptionMap &Opts) override;
  std::string getHeaderGuard(StringRef Filename, StringRef OldGuard) override;

private:
  const std::string HeaderPrefixMap;
  llvm::SmallVector<std::pair<std::string, std::string>, 8> ParsedPrefixMap;
};

} // namespace clang::tidy::llvmlibcmigrate

#endif // LLVM_CLANG_TOOLS_EXTRA_CLANG_TIDY_LLVMLIBCMIGRATE_HEADERGUARDCHECK_H
