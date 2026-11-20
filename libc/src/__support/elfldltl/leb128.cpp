//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "src/__support/macros/config.h"
#include "src/__support/elfldltl/dwarf/encoding.h"

#include "src/__support/CPP/bit.h"
#include "src/__support/CPP/optional.h"
#include "src/__support/CPP/span.h"

namespace LIBC_NAMESPACE_DECL {
namespace elfldltl::dwarf {

cpp::optional<Uleb128> Uleb128::read(cpp::span<const cpp::byte> bytes) {
  Uleb128 result;
  unsigned int shift = 0;
  while (!bytes.empty() && shift < 64) [[likely]] {
    ++result.size_bytes;
    const uint8_t byte = static_cast<uint8_t>(bytes.front());
    result.value |= static_cast<uint64_t>(byte & 0x7f) << shift;
    if ((byte & 0x80) == 0) {
      return result;
    }
    bytes = bytes.subspan(1);
    shift += 7;
  }
  return cpp::nullopt;
}

cpp::optional<Sleb128> Sleb128::read(cpp::span<const cpp::byte> bytes) {
  Sleb128 result;
  unsigned int shift = 0;
  while (!bytes.empty() && shift < 64) [[likely]] {
    ++result.size_bytes;
    const uint8_t byte = static_cast<uint8_t>(bytes.front());
    result.value |= cpp::bit_cast<int64_t>(static_cast<uint64_t>(byte & 0x7f) << shift);
    if ((byte & 0x80) == 0) {
      // Shift up and then back down to sign-extend.
      shift = 64 - (shift + 7);
      result.value = (result.value << shift) >> shift;
      return result;
    }
    bytes = bytes.subspan(1);
    shift += 7;
  }
  return cpp::nullopt;
}

}  // namespace elfldltl::dwarf
} // namespace LIBC_NAMESPACE_DECL
