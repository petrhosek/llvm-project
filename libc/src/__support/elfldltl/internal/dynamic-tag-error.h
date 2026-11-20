//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_LIBC_SRC___SUPPORT_ELFLDLTL_INTERNAL_DYNAMIC_TAG_ERROR_H
#define LLVM_LIBC_SRC___SUPPORT_ELFLDLTL_INTERNAL_DYNAMIC_TAG_ERROR_H

#include "src/__support/CPP/string.h"
#include "src/__support/macros/attributes.h"
#include "src/__support/macros/config.h"
#include "src/__support/elfldltl/constants.h"
#include "src/__support/elfldltl/internal/const-string.h"

namespace LIBC_NAMESPACE_DECL {
namespace elfldltl::internal {

template <ElfDynTag Tag>
struct DynamicTagType {};

LIBC_INLINE consteval cpp::string dynamic_tag_name(ElfDynTag tag) {
  switch (tag) {
    case ElfDynTag::kNull:
      return "DT_NULL";
    case ElfDynTag::kRelr:
      return "DT_RELR";
    case ElfDynTag::kRelrSz:
      return "DT_RELRSZ";
    case ElfDynTag::kRel:
      return "DT_REL";
    case ElfDynTag::kRelSz:
      return "DT_RELSZ";
    case ElfDynTag::kRelCount:
      return "DT_RELCOUNT";
    case ElfDynTag::kRela:
      return "DT_RELA";
    case ElfDynTag::kRelaSz:
      return "DT_RELASZ";
    case ElfDynTag::kRelaCount:
      return "DT_RELACOUNT";
    case ElfDynTag::kJmpRel:
      return "DT_JMPREL";
    case ElfDynTag::kPltRelSz:
      return "DT_PLTRELSZ";
    case ElfDynTag::kPltRel:
      return "DT_PLTREL";
    case ElfDynTag::kStrTab:
      return "DT_STRTAB";
    case ElfDynTag::kStrSz:
      return "DT_STRSZ";
    case ElfDynTag::kInitArray:
      return "DT_INIT_ARRAY";
    case ElfDynTag::kInitArraySz:
      return "DT_INIT_ARRAYSZ";
    case ElfDynTag::kFiniArray:
      return "DT_FINI_ARRAY";
    case ElfDynTag::kFiniArraySz:
      return "DT_FINI_ARRAYSZ";
    case ElfDynTag::kPreinitArray:
      return "DT_PREINIT_ARRAY";
    case ElfDynTag::kPreinitArraySz:
      return "DT_PREINIT_ARRAYSZ";
    default:
      __builtin_abort();
  }
}

template <ElfDynTag AddressTag, ElfDynTag SizeBytesTag, ElfDynTag CountTag>
struct DynamicTagError {
  static LIBC_INLINE_VAR constexpr ConstString MISSING_ADDRESS{
      [] { return dynamic_tag_name(SizeBytesTag) + " without " + dynamic_tag_name(AddressTag); }};

  static LIBC_INLINE_VAR constexpr ConstString MISSING_SIZE{
      [] { return dynamic_tag_name(AddressTag) + " without " + dynamic_tag_name(SizeBytesTag); }};

  static LIBC_INLINE_VAR constexpr ConstString MISALIGNED_ADDRESS{
      [] { return dynamic_tag_name(AddressTag) + " has misaligned address"; }};

  static LIBC_INLINE_VAR constexpr ConstString MISALIGNED_SIZE{[] {
    return dynamic_tag_name(SizeBytesTag) + " not a multiple of " + dynamic_tag_name(AddressTag) +
           " entry size";
  }};

  static LIBC_INLINE_VAR constexpr ConstString READ{[] {
    return "invalid address in " + dynamic_tag_name(AddressTag) + " or invalid size in " +
           dynamic_tag_name(SizeBytesTag);
  }};

  static LIBC_INLINE_VAR constexpr ConstString INVALID_COUNT{
      [] { return dynamic_tag_name(CountTag) + " too large for " + dynamic_tag_name(SizeBytesTag); }};
};

}  // namespace elfldltl::internal
} // namespace LIBC_NAMESPACE_DECL

#endif // LLVM_LIBC_SRC___SUPPORT_ELFLDLTL_INTERNAL_DYNAMIC_TAG_ERROR_H
