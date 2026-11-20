//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "../ClangTidy.h"
#include "../ClangTidyModule.h"
#include "CppStdlibCheck.h"
#include "FuchsiaApiCheck.h"
#include "HeaderGuardCheck.h"
#include "IdentifierNamingCheck.h"
#include "InlineDeclCheck.h"
#include "LicenseHeaderCheck.h"
#include "NamespaceCheck.h"

namespace clang::tidy {
namespace llvmlibcmigrate {
namespace {

class LLVMLibcMigrateModule : public ClangTidyModule {
public:
  void addCheckFactories(ClangTidyCheckFactories &CheckFactories) override {
    CheckFactories.registerCheck<CppStdlibCheck>("llvmlibcmigrate-cpp-stdlib");
    CheckFactories.registerCheck<FuchsiaApiCheck>(
        "llvmlibcmigrate-fuchsia-api");
    CheckFactories.registerCheck<HeaderGuardCheck>(
        "llvmlibcmigrate-header-guard");
    CheckFactories.registerCheck<IdentifierNamingCheck>(
        "llvmlibcmigrate-identifier-naming");
    CheckFactories.registerCheck<InlineDeclCheck>(
        "llvmlibcmigrate-inline-decl");
    CheckFactories.registerCheck<LicenseHeaderCheck>(
        "llvmlibcmigrate-license-header");
    CheckFactories.registerCheck<NamespaceCheck>("llvmlibcmigrate-namespace");
  }
};

} // namespace

// Register the LLVMLibcMigrateModule using this statically initialized
// variable.
static ClangTidyModuleRegistry::Add<LLVMLibcMigrateModule>
    X("llvmlibcmigrate-module",
      "Adds checks for migrating C++ code into freestanding LLVM libc.");

} // namespace llvmlibcmigrate

// This anchor is used to force the linker to link in the generated object file
// and thus register the LLVMLibcMigrateModule.
// NOLINTNEXTLINE(misc-use-internal-linkage)
volatile int LLVMLibcMigrateModuleAnchorSource = 0;

} // namespace clang::tidy
