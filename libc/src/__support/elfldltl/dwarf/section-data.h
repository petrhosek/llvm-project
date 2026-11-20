//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_LIBC_SRC___SUPPORT_ELFLDLTL_DWARF_SECTION_DATA_H
#define LLVM_LIBC_SRC___SUPPORT_ELFLDLTL_DWARF_SECTION_DATA_H

#include "src/__support/macros/attributes.h"
#include "src/__support/macros/config.h"
#include "hdr/stdint_proxy.h"
#include "src/__support/CPP/optional.h"
#include "src/__support/CPP/span.h"
#include "src/__support/CPP/utility.h"
#include "src/string/memory_utils/inline_memcpy.h"

#include "src/__support/elfldltl/layout.h"

namespace LIBC_NAMESPACE_DECL {
namespace elfldltl::dwarf {

// DWARF is generally independent of ELF.  However, decoding it requires
// knowing its byte order; and in a few places, knowing the environment's idea
// of address size (although in most cases DWARF self-identifies its own idea
// of the address size).  These are exactly the two things represented by the
// elfldltl::Elf<...> template types, so some template APIs here use an Elf
// class template parameter to indicate those aspects.  When DWARF is encoded
// in ELF files, the Elf parameter matches what DWARF decoding needs to know.

// Many kinds of DWARF data come in partly self-identifying units.  An object
// file section holding a certain kind of DWARF data often has an arbitrary
// sequence of data units of a particular kind (each kind in its own section),
// collected by the linker.  Across all the kinds of section data, the formats
// for data units have one thing in common: the initial length field.  This
// small header (usually 4 bytes, theoretically sometimes 12) indicates both
// the total length of the data unit and the size of offsets used in the DWARF
// format within that unit: 32-bit DWARF offsets, or 64-bit DWARF offsets.
// Note that this 32-bit / 64-bit distinction is unrelated to machine register
// size, address size, pointer ABI, etc.  The "32-bit DWARF" and "64-bit DWARF"
// formats refer purely to what size is used for DWARF "offset" values, which
// are usually offsets from the beginning of a whole section (so a single DWARF
// section has to exceed 4GiB to warrant using the 64-bit format in units that
// hold offsets into that section).

// This value for the initial length of a data unit indicates that it uses
// the 64-bit DWARF format, and the 64-bit length follows.
LIBC_INLINE_VAR static constexpr uint32_t DWARF64_LENGTH = 0xffffffff;

// Other values starting here are reserved, meanings not yet specified.  If
// these values are encountered, we don't know how to determine the length of
// the data unit.
LIBC_INLINE_VAR static constexpr uint32_t DWARF32_LIMIT = 0xfffffff0;

// elfldltl::dwarf::SectionData represents a DWARF data unit in memory.  It
// identifies the DWARF format (offset size) used inside the unit, and
// holds a std::span<const std::byte> of the unit's contents.  SectionData
// objects are small and trivially copyable like std::span.
class SectionData {
 public:
  // This indicates the DWARF format used in a single data unit.  This
  // implies the offset size used in its data, as well as the form and size
  // of its initial length header.
  enum class Format : uint8_t {
    kDwarf32,  // 32-bit DWARF offsets.
    kDwarf64,  // 64-bit DWARF offsets.
  };

  LIBC_INLINE constexpr SectionData() = default;

  LIBC_INLINE constexpr SectionData(const SectionData&) = default;

  LIBC_INLINE constexpr SectionData(cpp::span<const cpp::byte> contents, Format format)
      : _contents{contents}, _format{format} {}

  LIBC_INLINE constexpr SectionData& operator=(const SectionData&) = default;

  // The total size of this data unit, including its initial length header.
  // This is the amount of the data that is consumed by Read (see below).
  LIBC_INLINE constexpr size_t size_bytes() const { return initial_length_size() + _contents.size_bytes(); }

  // The contents of this data unit, not including its initial length header.
  LIBC_INLINE constexpr cpp::span<const cpp::byte> contents() const { return _contents; }

  // The format of this data unit.
  LIBC_INLINE constexpr Format format() const { return _format; }

  // The size of this data unit's initial length header.
  LIBC_INLINE constexpr uint8_t initial_length_size() const { return initial_length_size(_format); }

  // The size of any data unit's initial length header given the format.
  LIBC_INLINE static constexpr uint8_t initial_length_size(Format format) {
    return sizeof(uint32_t) + (format == Format::kDwarf64 ? sizeof(uint64_t) : 0);
  }

  // The size in bytes of DWARF offsets (4 or 8) used in this data unit.
  LIBC_INLINE constexpr uint8_t offset_size() const { return offset_size(_format); }

  // The size of DWARF offsets used in any data unit given the format.
  LIBC_INLINE static constexpr uint8_t offset_size(Format format) {
    return format == Format::kDwarf64 ? sizeof(uint64_t) : sizeof(uint32_t);
  }

  // Read an offset in this data unit's format from the byte buffer.
  // Returns std::nullopt if the buffer is too small.  The Elf template
  // parameter indicates the byte order used in the data unit.
  template <ElfApi Elf = Elf<>>
  LIBC_INLINE constexpr cpp::optional<uint64_t> read_offset(size_t pos = 0) const {
    return read_offset<Elf>(_format, _contents.subspan(pos));
  }

  // Read an offset in the indicated DWARF format from the byte buffer.
  // A 32-bit offset is zero-extended to uint64_t.
  template <ElfApi Elf = Elf<>>
  LIBC_INLINE static constexpr cpp::optional<uint64_t> read_offset(  //
      Format format, cpp::span<const cpp::byte> bytes) {
    switch (format) {
      case Format::kDwarf32:
        return read_from_bytes<typename Elf::Word>(bytes);
      case Format::kDwarf64:
        return read_from_bytes<typename Elf::Xword>(bytes);
    }
    __builtin_trap();  // Should be unreachable.
  }

  // This identifies the size and format of a data unit in the byte stream.
  // If there is a fundamental format error, it's reported via the
  // Diagnostics object with the error_args appended after the generic
  // message and std::nullopt is returned.  Otherwise, size_bytes()
  // indicates how much of the byte stream was consumed by this unit, and
  // contents() holds the data unit bytes after the initial length: where
  // the header for the particular kind of data starts.
  template <ElfApi Elf = Elf<>, class Diagnostics, typename... ErrorArgs>
  LIBC_INLINE static constexpr cpp::optional<SectionData> read(  //
      Diagnostics& diag, cpp::span<const cpp::byte> bytes, ErrorArgs&&... error_args);

  // This combines Read with peeling off the size_bytes() consumed from the
  // byte stream, returning the new tail:
  // ```
  // auto [data, bytes] = SectionData::Consume(diag, bytes);
  // if (data) {
  //   Decode(data->contents);
  // }
  // ```
  // On failure (when `data == std::nullopt`), `bytes` is returned unchanged.
  template <ElfApi Elf = Elf<>, class Diagnostics, typename... ErrorArgs>
  LIBC_INLINE static constexpr cpp::pair<cpp::optional<SectionData>, cpp::span<const cpp::byte>> consume(
      Diagnostics& diag, cpp::span<const cpp::byte> bytes, ErrorArgs&&... error_args) {
    auto read_fn = read<Elf>(diag, bytes, cpp::forward<ErrorArgs>(error_args)...);
    return {read_fn, read_fn ? bytes.subspan(read_fn->size_bytes()) : bytes};
  }

 private:
  template <typename T>
  LIBC_INLINE static constexpr cpp::optional<T> read_from_bytes(cpp::span<const cpp::byte> bytes) {
    if (bytes.size_bytes() < sizeof(T)) [[unlikely]] {
      return cpp::nullopt;
    }
    T value;
    inline_memcpy(&value, bytes.data(), sizeof(value));
    return value;
  }

  cpp::span<const cpp::byte> _contents;
  Format _format = Format::kDwarf32;
};

template <ElfApi Elf, class Diagnostics, typename... ErrorArgs>
LIBC_INLINE constexpr cpp::optional<SectionData> SectionData::read(  //
    Diagnostics& diag, cpp::span<const cpp::byte> bytes, ErrorArgs&&... error_args) {
  using Word = Elf::Word;
  using Xword = Elf::Xword;

  const size_t input_size = bytes.size_bytes();
  auto consume_fn = [&](auto& value) -> bool {
    if (bytes.size_bytes() < sizeof(value)) [[unlikely]] {
      diag.format_error("data size ", input_size, " too small for DWARF header",
                       cpp::forward<ErrorArgs>(error_args)...);
      return false;
    }
    inline_memcpy(&value, bytes.data(), sizeof(value));
    bytes = bytes.subspan(sizeof(value));
    return true;
  };

  Word initial_length;
  if (!consume_fn(initial_length)) [[unlikely]] {
    return cpp::nullopt;
  }

  Format format = Format::kDwarf32;
  size_t data_size = initial_length;
  if (initial_length >= DWARF32_LIMIT) {
    if (initial_length != DWARF64_LENGTH) [[unlikely]] {
      diag.format_error("Reserved initial-length value ", initial_length, " used in DWARF header",
                       cpp::forward<ErrorArgs>(error_args)...);
      return cpp::nullopt;
    }
    Xword size64;
    if (!consume_fn(size64)) [[unlikely]] {
      return cpp::nullopt;
    }
    format = Format::kDwarf64;
    data_size = static_cast<size_t>(size64);
    if (data_size != size64) [[unlikely]] {
      diag.format_error("64-bit initial length ", size64, " in DWARF header too big",
                       cpp::forward<ErrorArgs>(error_args)...);
      return cpp::nullopt;
    }
  }

  if (bytes.size_bytes() < data_size) [[unlikely]] {
    diag.format_error("data size ", input_size, " < ", initial_length_size(format) + data_size,
                     " required by DWARF header", cpp::forward<ErrorArgs>(error_args)...);
    return cpp::nullopt;
  }

  return SectionData{bytes.first(data_size), format};
}

}  // namespace elfldltl::dwarf
} // namespace LIBC_NAMESPACE_DECL

#endif // LLVM_LIBC_SRC___SUPPORT_ELFLDLTL_DWARF_SECTION_DATA_H
