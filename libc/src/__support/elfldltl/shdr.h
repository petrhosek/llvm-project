//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_LIBC_SRC___SUPPORT_ELFLDLTL_SHDR_H
#define LLVM_LIBC_SRC___SUPPORT_ELFLDLTL_SHDR_H

#include "src/__support/macros/attributes.h"
#include "src/__support/macros/config.h"
#include "src/__support/CPP/concepts.h"
#include "src/__support/CPP/cstddef.h"
#include "hdr/stdint_proxy.h"
#include "src/__support/CPP/limits.h"
#include "src/__support/CPP/optional.h"
#include "src/__support/CPP/ranges.h"
#include "src/__support/CPP/span.h"
#include "src/__support/CPP/string_view.h"
#include "src/__support/CPP/utility.h"

#include "src/__support/elfldltl/diagnostics.h"
#include "src/__support/elfldltl/load.h"

namespace LIBC_NAMESPACE_DECL {
namespace elfldltl {

// These functions for reading section headers from the file are modelled on
// the <lib/elfldltl/load.h> functions for reading program headers.  Reading
// section headers is usually only done by offline tools, whereas the
// <lib/elfldltl/load.h> API is meant to support the critical runtime cases.

// This is used as a template template parameter in load.h (which see).
template <ElfApi Elf>
using ShdrFromElf = Elf::Shdr;

// Read section headers from an ELF file using the File API (see memory.h),
// given its file header (Ehdr) already read and validated.
//
// This takes a Diagnostics object (see diagnostics.h) and a File object (see
// memory.h) by reference.  It ultimately calls `file.ReadArrayFromFile<Shdr>`
// and returns that value if all goes well.  The Allocator argument is just
// forwarded to File::ReadArrayFromFile; see memory.h for API details.
//
// Per the ELF gABI, an empty section header table is represented by both
// e_shnum and e_shoff being zero, while e_shnum == 0 with a nonzero e_shoff
// indicates an extended section count (>= SHN_LORESERVE) stored in
// shdr[0].size.
//
// All the template parameters are normally deduced, including the Elf layout
// to use based on the Ehdr type used for the last argument.  This is a
// captureless lambda rather than a template function so that it can be used as
// a non-type template parameter to WithLoadHeadersFromFile (see below).
LIBC_INLINE_VAR constexpr auto READ_SHDRS_FROM_FILE =
    []<class Diagnostics, class Ehdr,
       ReadArrayFromFileAllocator<typename Ehdr::ElfLayout::Shdr, uint32_t> Allocator>(
        Diagnostics& diagnostics,
        CanReadArrayFromFile<typename Ehdr::ElfLayout::Shdr, Allocator,
                             typename Ehdr::ElfLayout::size_type> auto& file,
        Allocator&& allocator, const Ehdr& ehdr) {
      using namespace cpp::literals::string_view_literals;

      using Elf = Ehdr::ElfLayout;
      using size_type = Elf::size_type;
      using Shdr = Elf::Shdr;

      const size_type shoff = ehdr.shoff;
      auto read_shdrs = [&](size_t shnum) {
        auto result = file.template read_array_from_file<Shdr>(  //
            shoff, cpp::forward<Allocator>(allocator), shnum);
        if (!result) {
          diagnostics.format_error("cannot read section headers from ELF file"sv, FileOffset{shoff});
        }
        return result;
      };
      using Result = cpp::decay_t<decltype(read_shdrs(0).value())>;
      using OptionalResult = cpp::optional<Result>;
      static_assert(cpp::same_as<OptionalResult, decltype(read_shdrs(0))>);

      // An empty shdr table (both e_shnum and e_shoff zero) is not an error,
      // just an empty result.
      if (ehdr.shnum == 0 && shoff == 0) {
        return OptionalResult(Result());
      }

      // Validate the Ehdr fields related to the shdrs.

      if (ehdr.shentsize != sizeof(Shdr)) [[unlikely]] {
        diagnostics.format_error("e_shentsize has unexpected value"sv, ehdr.shentsize());
        return OptionalResult();
      }

      if (shoff < sizeof(Ehdr)) [[unlikely]] {
        diagnostics.format_error("e_shoff overlaps with ELF file header"sv, FileOffset{shoff});
        return OptionalResult();
      }

      if (shoff % alignof(Shdr) != 0) [[unlikely]] {
        diagnostics.format_error("e_shoff has insufficient alignment"sv, FileOffset{shoff});
        return OptionalResult();
      }

      // Things look valid, so find the count.  Usually it's directly in the field.
      if (ehdr.shnum != 0) [[likely]] {
        return read_shdrs(ehdr.shnum);
      }

      // When e_shnum is 0 with a nonzero e_shoff, the count >= SHN_LORESERVE
      // (0xff00) is stored in the special stub section header at index 0.
      if (auto read_shdr = file.template read_from_file<Shdr>(shoff)) [[likely]] {
        const Shdr& shdr = *read_shdr;
        if (shdr.size == 0) [[unlikely]] {
          return OptionalResult(Result());
        }
        if (shdr.size() > cpp::numeric_limits<size_t>::max()) [[unlikely]] {
          diagnostics.format_error("cannot read section headers from ELF file"sv, FileOffset{shoff});
          return OptionalResult();
        }
        return read_shdrs(static_cast<size_t>(shdr.size()));
      }

      diagnostics.format_error("cannot read section header 0 from ELF file"sv, FileOffset{shoff});
      return OptionalResult();
    };

// Read the ELF file header (Ehdr) and section headers (Shdr) from an ELF file
// using the File API (see memory.h), and validate for this Elf layout and
// optionally for a specific machine.  Unlike LoadHeadersFromFile (see load.h),
// this checks Ehdr::Valid rather than Ehdr::Loadable (so ET_REL, ET_CORE, and
// ET_EXEC files are accepted as well as ET_DYN) and defaults `machine` to
// std::nullopt to accept any architecture.
//
// This just combines LoadEhdrFromFile (see load.h) and ReadShdrsFromFile.
// It returns std::optional<std::pair<E, S>> where LoadEhdrFromFile returns
// std::optional<E> and ReadShdrsFromFile returns std::optional<S>.  e.g.,
// ```
//   auto headers = elfldltl::LoadShdrsFromFile<elfldltl::Elf<>>(...);
//   if (headers) {
//     auto [ehdr_owner, shdrs_owner] = *headers;
//     const Ehdr& ehdr = ehdr_owner;
//     const std::span<const Shdr> shdrs = shdrs_owner;
//     ...
//   }
// ```
template <ElfApi Elf, class Diagnostics, class File,
          ReadArrayFromFileAllocator<typename Elf::Shdr, uint32_t> ShdrAllocator>
LIBC_INLINE constexpr auto load_shdrs_from_file(Diagnostics& diagnostics, File& file,
                                 ShdrAllocator&& shdr_allocator,
                                 cpp::optional<ElfMachine> machine = cpp::nullopt)
    -> decltype(cpp::make_optional(cpp::make_pair(
        *file.template read_from_file<typename Elf::Ehdr>(0),
        *file.template read_array_from_file<typename Elf::Shdr>(0, shdr_allocator, 0)))) {
  if (auto read_ehdr = load_ehdr_from_file<Elf>(diagnostics, file, machine, false)) [[likely]] {
    const typename Elf::Ehdr& ehdr = *read_ehdr;
    if (auto read_shdrs = READ_SHDRS_FROM_FILE(diagnostics, file,
                                            cpp::forward<ShdrAllocator>(shdr_allocator), ehdr)) {
      return cpp::make_pair(*cpp::move(read_ehdr), *cpp::move(read_shdrs));
    }
  }
  return cpp::nullopt;
}

// This does the same work as LoadShdrsFromFile, but handles different ELFCLASS
// (and optionally, ELFDATA) formats in the ELF file.  Like LoadShdrsFromFile,
// it checks Ehdr::Valid rather than Ehdr::Loadable.  It returns false if the
// file is invalid, or else returns the result of invoking the callback as
// `bool(const Ehdr&, std::span<const Shdr>)` for the particular Elf64<...> or
// Elf32<...> instantiation chosen.
//
// The MetaAllocator is a lambda <typename T>(size_t) that is called with the
// specific elfldltl::Elf<...>::Shdr type as an explicit template parameter and
// should otherwise act like the Allocator API object for ReadArrayFromFile<T>.
//
// The optional expected_data argument is omitted (or std::nullopt) to permit
// callbacks with either data format (byte order) as well as either class.  The
// final optional argument can give the machine architecture to match, and
// likewise can be omitted or std::nullopt to accept any machine.  With both
// omitted, this handles any valid ELF file of whatever format and machine.
template <class Diagnostics, class File, class MetaAllocator, typename Callback>
LIBC_INLINE constexpr bool with_shdrs_from_file(Diagnostics& diagnostics, File& file,
                                 MetaAllocator&& meta_allocator, Callback&& callback,
                                 cpp::optional<ElfData> expected_data = cpp::nullopt,
                                 cpp::optional<ElfMachine> machine = cpp::nullopt) {
  return with_load_headers_from_file<ShdrFromElf, READ_SHDRS_FROM_FILE,
                                 [](const auto& ehdr, auto& diag, auto machine) -> bool {
                                   return ehdr.valid(diag, machine);
                                 }>(diagnostics, file, cpp::forward<MetaAllocator>(meta_allocator),
                                    cpp::forward<Callback>(callback), expected_data, machine);
}

// Read the contents of a section described by `shdr` as an array of `T`.
//
// `read_array` is invoked as `read_array(shdr.offset, shdr.size / sizeof(T))`,
// e.g. a lambda wrapping `file.ReadArrayFromFile<T>(offset, allocator, count)`
// (see memory.h).  Its return value is returned directly: typically a
// `std::optional` whose `value()` owns or views the storage and is implicitly
// convertible to `std::span<const T>` (or `std::span<T>`) for the lifetime of
// that returned object.
//
// Note that this does not inspect `shdr.type` (callers must check for
// `ElfShdrType::kNobits`, whose `shdr.offset` does not correspond to file
// data) or check that `shdr.size` is an exact multiple of `sizeof(T)` (any
// trailing partial-element bytes are ignored).
template <typename T = cpp::byte, class Shdr, typename ReadArray>
LIBC_INLINE constexpr auto read_section(const Shdr& shdr, ReadArray&& read_array) {
  return cpp::forward<ReadArray>(read_array)(shdr.offset, shdr.size / sizeof(T));
}

// Read and validate the `.shstrtab` section contents given the Ehdr and shdrs.
//
// This resolves `ehdr.shstrndx` (including `Ehdr::kShnXindex` via
// `shdrs[0].link`), checks that it names a valid non-zero entry in `shdrs`,
// reads that section as `char` elements via `ReadSection<char>(..., read_array)`
// (so `read_array(offset, count)` must return a `std::optional` whose value
// converts to `std::span<const char>`), and verifies that the table is
// non-empty and NUL-terminated so it is safe to pass to `ShdrWithName`.
// Format or read failures are reported to `diagnostics` and yield
// `std::nullopt`.
template <class Diagnostics, class Ehdr, typename ReadArray>
LIBC_INLINE constexpr auto read_shstrtab(Diagnostics& diagnostics, const Ehdr& ehdr,
                            cpp::span<const typename Ehdr::ElfLayout::Shdr> shdrs,
                            ReadArray&& read_array)
    -> decltype(cpp::forward<ReadArray>(read_array)(shdrs.back().offset, shdrs.back().size())) {
  using namespace cpp::literals::string_view_literals;

  uint32_t shstrndx;
  // This is the marker that the index might exceed 16 bits.  In that case,
  // it's instead stored in the special stub section header at index 0.
  if (ehdr.shstrndx == Ehdr::K_SHN_XINDEX) {
    if (shdrs.empty()) [[unlikely]] {
      diagnostics.format_error("ELF header has SHN_XINDEX in e_shstrndx with no sections"sv);
      return cpp::nullopt;
    }
    shstrndx = shdrs.front().link;
  } else {
    shstrndx = ehdr.shstrndx;
  }

  if (shstrndx == 0) [[unlikely]] {
    diagnostics.format_error("ELF header has no e_shstrndx"sv);
    return cpp::nullopt;
  }

  if (shstrndx >= shdrs.size()) [[unlikely]] {
    diagnostics.format_error("ELF header has invalid e_shstrndx "sv, shstrndx, " with only "sv,
                            shdrs.size(), " sections"sv);
    return cpp::nullopt;
  }

  auto result = read_section<char>(shdrs[shstrndx], cpp::forward<ReadArray>(read_array));
  if (!result) [[unlikely]] {
    diagnostics.format_error("cannot read .shstrtab section from ELF file"sv);
    return cpp::nullopt;
  }

  cpp::span<const char> chars = *result;
  if (chars.empty()) [[unlikely]] {
    diagnostics.format_error("e_shstrndx section is empty"sv);
    return cpp::nullopt;
  }
  if (chars.back() != '\0') [[unlikely]] {
    diagnostics.format_error("e_shstrndx section is not NUL-terminated"sv);
    return cpp::nullopt;
  }

  return result;
}

// Return a C++20 range adaptor closure that pairs each section header with its
// name from `.shstrtab`, transforming an input range of `const Shdr&` into a
// range of `std::pair<std::string_view, const Shdr&>`:
// ```
//   for (const auto& [name, shdr] : shdrs | elfldltl::ShdrWithName(shstrtab)) {
//     ...
//   }
// ```
// `shstrtab` should be a NUL-terminated string table (as validated by
// `ReadShstrtab`); the `std::string_view` is captured by value, so the backing
// `.shstrtab` storage must outlive iteration and any use of the yielded name
// views.  If `shdr.name` is 0 (assuming a standard leading NUL byte) or out of
// bounds (`>= shstrtab.size()`), the yielded name is an empty `std::string_view`.
LIBC_INLINE constexpr auto shdr_with_name(cpp::string_view shstrtab) {
  return cpp::views::transform([shstrtab]<class Shdr>(const Shdr& shdr) {
    cpp::string_view name;
    if (shdr.name < shstrtab.size()) [[likely]] {
      name = shstrtab.substr(shdr.name);
      name = name.substr(0, name.find_first_of('\0'));
    }
    return cpp::pair<cpp::string_view, const Shdr&>(name, shdr);
  });
}

LIBC_INLINE constexpr auto shdr_with_name(cpp::span<const char> shstrtab) {
  return shdr_with_name(cpp::string_view{shstrtab.data(), shstrtab.size()});
}

}  // namespace elfldltl
} // namespace LIBC_NAMESPACE_DECL

#endif // LLVM_LIBC_SRC___SUPPORT_ELFLDLTL_SHDR_H
