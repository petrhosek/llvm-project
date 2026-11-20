set(LLVM_LINK_COMPONENTS
  FrontendOpenMP
  Support
  )

add_clang_library(clangTidyLLVMLibcMigrateModule STATIC
  CppStdlibCheck.cpp
  FuchsiaApiCheck.cpp
  HeaderGuardCheck.cpp
  HeaderMigrationUtils.cpp
  IdentifierNamingCheck.cpp
  InlineDeclCheck.cpp
  LicenseHeaderCheck.cpp
  LLVMLibcMigrateTidyModule.cpp
  LLVMLibcMigrateUtils.cpp
  NamespaceCheck.cpp

  LINK_LIBS
  clangTidy
  clangTidyUtils

  DEPENDS
  omp_gen
  ClangDriverOptions
  )

clang_target_link_libraries(clangTidyLLVMLibcMigrateModule
  PRIVATE
  clangAST
  clangASTMatchers
  clangBasic
  clangLex
  clangTooling
  )
