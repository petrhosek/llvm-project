//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_LIBC_SRC___SUPPORT_ELFLDLTL_INTERNAL_PHDR_ERROR_H
#define LLVM_LIBC_SRC___SUPPORT_ELFLDLTL_INTERNAL_PHDR_ERROR_H

#include "src/__support/CPP/string.h"
#include "src/__support/macros/attributes.h"
#include "src/__support/macros/config.h"
#include "src/__support/elfldltl/constants.h"
#include "src/__support/elfldltl/internal/const-string.h"

namespace LIBC_NAMESPACE_DECL {
namespace elfldltl::internal {

LIBC_INLINE consteval cpp::string phdr_type_name(ElfPhdrType type) {
  switch (type) {
    case ElfPhdrType::kNull:
      return "PT_NULL";
    case ElfPhdrType::kLoad:
      return "PT_LOAD";
    case ElfPhdrType::kDynamic:
      return "PT_DYNAMIC";
    case ElfPhdrType::kInterp:
      return "PT_INTERP";
    case ElfPhdrType::kNote:
      return "PT_NOTE";
    case ElfPhdrType::kTls:
      return "PT_TLS";
    case ElfPhdrType::kPhdr:
      return "PT_PHDR";
    case ElfPhdrType::kEhFrameHdr:
      return "PT_GNU_EH_FRAME";
    case ElfPhdrType::kStack:
      return "PT_GNU_STACK";
    case ElfPhdrType::kRelro:
      return "PT_GNU_RELRO";
  }
}

template <ElfPhdrType Type>
struct PhdrError {
  static LIBC_INLINE_VAR constexpr ConstString DUPLICATE_HEADER{
      [] { return "too many "s + phdr_type_name(Type) + " headers; expected at most one"; }};

  static LIBC_INLINE_VAR constexpr ConstString UNKNOWN_FLAGS{[] {
    return phdr_type_name(Type) + " header has unrecognized flags (other than PF_R, PF_W, PF_X)";
  }};

  static LIBC_INLINE_VAR constexpr ConstString BAD_ALIGNMENT{[] {
    return phdr_type_name(Type) + " header has `p_align` that is not zero or a power of two";
  }};

  static LIBC_INLINE_VAR constexpr ConstString UNALIGNED_VADDR{
      [] { return phdr_type_name(Type) + " header has `p_vaddr % p_align != 0`"; }};

  static LIBC_INLINE_VAR constexpr ConstString OFFSET_NOT_EQUIV_VADDR{[] {
    return phdr_type_name(Type) + " header has incongruent `p_offset` and `p_vaddr` modulo `p_align`";
  }};

  static LIBC_INLINE_VAR constexpr ConstString FILESZ_NOT_EQ_MEMSZ{
      [] { return phdr_type_name(Type) + " header has `p_filesz != p_memsz`"; }};

  static LIBC_INLINE_VAR constexpr ConstString INCOMPATIBLE_ENTRY_SIZE{
      [] { return phdr_type_name(Type) + " segment size is not a multiple of entry size"; }};

  static LIBC_INLINE_VAR constexpr ConstString INCOMPATIBLE_ENTRY_ALIGNMENT{[] {
    return phdr_type_name(Type) + " segment alignment is not a multiple of entry alignment";
  }};
};

}  // namespace elfldltl::internal
} // namespace LIBC_NAMESPACE_DECL

#endif // LLVM_LIBC_SRC___SUPPORT_ELFLDLTL_INTERNAL_PHDR_ERROR_H
