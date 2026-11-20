//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_LIBC_SRC___SUPPORT_LD_LOAD_H
#define LLVM_LIBC_SRC___SUPPORT_LD_LOAD_H

#include "src/__support/macros/attributes.h"
#include "src/__support/macros/config.h"
#include "src/__support/elfldltl/dynamic.h"
#include "src/__support/elfldltl/layout.h"
#include "src/__support/elfldltl/memory.h"
#include "src/__support/elfldltl/note.h"
#include "src/__support/elfldltl/phdr.h"
#include "src/__support/CPP/expected.h"

#include "src/__support/CPP/tuple.h"
#include "src/__support/CPP/span.h"
#include "src/__support/CPP/optional.h"
#include "src/__support/CPP/utility.h"
#include "src/__support/libc_assert.h"

#include "src/__support/ld/memory.h"
#include "src/__support/ld/module.h"

namespace LIBC_NAMESPACE_DECL {
namespace ld {

// Several functions here fill in the passive ABI Module data structure,
// either after or while setting up LoadInfo and Memory objects.

// Shorthand.
template <elfldltl::ElfApi Elf = elfldltl::Elf<>>
using AbiModule = abi::Abi<Elf>::Module;

// Set the module Phdrs, which is read directly from the load image, as opposed
// to from a buffer read from the file.
template <elfldltl::ElfApi Elf = elfldltl::Elf<>, class LoadInfo,
          elfldltl::MemoryReader<typename Elf::size_type, typename Elf::Phdr> Memory>
LIBC_INLINE constexpr void set_module_phdrs(AbiModule<Elf>& module, const typename Elf::Ehdr& ehdr,
                              const LoadInfo& load_info, Memory& memory) {
  // Find the segment that covers the range of the file occupied by the phdrs:
  // [phoff, phoff + phnum * sizeof(Phdr)), if there is one.  Note this is
  // doing a linear search, but in canonical ELF layouts the first segment in
  // the list is always the correct one so usually this will in fact be
  // optimal.  In general, however, there is no requirement that it be first,
  // or that any segment qualify: the segments are ordered by vaddr; while
  // usually offset increases as vaddr increases, that is not mandated by the
  // ELF format rules, so there's no way to avoid checking all the segments
  // until a qualifying one is found.
  load_info.visit_segments([&](const auto& segment) {
    using Phdr = Elf::Phdr;
    if (segment.offset() <= ehdr.phoff && ehdr.phoff - segment.offset() < segment.filesz() &&
        (segment.filesz() - (ehdr.phoff - segment.offset())) / sizeof(Phdr) >= ehdr.phnum) {
      if (auto read_phdrs = memory.template read_array<Phdr>(
              ehdr.phoff - segment.offset() + segment.vaddr(), ehdr.phnum)) {
        module.phdrs = *read_phdrs;
      }
      return false;  // Found the segment of interest; stop looking.
    }
    return true;  // Keep looking at the next segment.
  });
}

// Set the module vaddr bounds, calculated from the runtime load bias.
template <elfldltl::ElfApi Elf = elfldltl::Elf<>, class LoadInfo>
LIBC_INLINE constexpr void set_module_vaddr_bounds(AbiModule<Elf>& module, const LoadInfo& load_info,
                                    typename Elf::size_type load_bias) {
  module.link_map.addr = load_bias;
  module.vaddr_start = load_info.vaddr_start() + load_bias;
  module.vaddr_end = module.vaddr_start + load_info.vaddr_size();
}

template <elfldltl::ElfApi Elf = elfldltl::Elf<>>
struct ModulePhdrInfo {
  cpp::optional<typename Elf::Phdr> dyn_phdr;
  cpp::optional<typename Elf::Phdr> tls_phdr;
  cpp::optional<typename Elf::Phdr> relro_phdr;
  cpp::optional<typename Elf::size_type> stack_size;
};

// This uses elfldltl::DecodePhdrs for the things needed by all dynamic linking
// cases, but that aren't stored directly in abi::Abi<>::Module, so they are
// just returned in ModulePhdrInfo.  Additional phdr observers can be passed to
// combine these into a single phdr scan.  This might be used in a single pass
// with the elfldltl::LoadInfo<...>::GetPhdrObserver() observer, when the
// entire ELF file image is already accessible in memory and things like notes
// can be examined in the same one pass using elfldltl::PhdrFileNoteObserver or
// similar things that find data via p_offset.  Or it might be used in a second
// pass after the LoadInfo has been filled in a first pass and the segments
// have been mapped; then elfldltl::PhdrMemoryNoteObserver can be used, or
// similar things that find data via p_vaddr.
template <elfldltl::ElfApi Elf = elfldltl::Elf<>, class Diagnostics, typename... PhdrObservers>
LIBC_INLINE constexpr cpp::optional<ModulePhdrInfo<Elf>> decode_module_phdrs(
    Diagnostics& diag, cpp::span<const typename Elf::Phdr> phdrs,
    PhdrObservers&&... phdr_observers) {
  ModulePhdrInfo<Elf> result;
  if (!elfldltl::decode_phdrs(diag, phdrs, elfldltl::PhdrDynamicObserver<Elf>(result.dyn_phdr),
                             elfldltl::PhdrRelroObserver<Elf>(result.relro_phdr),
                             elfldltl::PhdrTlsObserver<Elf>(result.tls_phdr),
                             elfldltl::PhdrStackObserver<Elf>(result.stack_size),
                             cpp::forward<PhdrObservers>(phdr_observers)...)) [[unlikely]] {
    return cpp::nullopt;
  }
  return result;
}

// This uses elfldltl::DecodeDynamic to fill the Module fields.  Additional
// dynamic section observers can be passed to include in the same scan.
template <elfldltl::ElfApi Elf = elfldltl::Elf<>, class Diagnostics,
          elfldltl::MemoryReader<typename Elf::size_type, typename Elf::Dyn> Memory,
          typename... DynamicObservers>
LIBC_INLINE constexpr cpp::expected<cpp::span<const typename Elf::Dyn>, bool> decode_module_dynamic(
    AbiModule<Elf>& module, Diagnostics& diag, Memory& memory,
    const cpp::optional<typename Elf::Phdr>& dyn_phdr, DynamicObservers&&... dynamic_observers) {
  using Dyn = const Elf::Dyn;

  if (!dyn_phdr) [[unlikely]] {
    return cpp::unexpected{diag.format_error("no PT_DYNAMIC program header found")};
  }

  const size_t count = dyn_phdr->filesz / sizeof(Dyn);
  if (count <= 1) [[unlikely]] {
    return cpp::unexpected{diag.format_error("PT_DYNAMIC p_filesz ", dyn_phdr->filesz(),
                                       " too small for any ", sizeof(Dyn),
                                       "-byte entries before DT_NULL entry")};
  }

  auto read_dyn = memory.template read_array<Dyn>(dyn_phdr->vaddr, count);
  if (!read_dyn) [[unlikely]] {
    return cpp::unexpected{
        diag.format_error("cannot read", count, " entries from PT_DYNAMIC",
                         elfldltl::FileAddress{dyn_phdr->vaddr}),
    };
  }
  cpp::span<const Dyn> dyn = *read_dyn;

  module.link_map.ld = dyn.data();

  if (!elfldltl::decode_dynamic(
          diag, memory, dyn, elfldltl::DynamicSymbolInfoObserver(module.symbols),
          elfldltl::DynamicInitObserver(module.init), elfldltl::DynamicFiniObserver(module.fini),
          cpp::forward<DynamicObservers>(dynamic_observers)...)) [[unlikely]] {
    return cpp::unexpected{false};
  }

  module.soname = module.symbols.soname();

  return cpp::ok(dyn);
}

// This returns a callback that fills in the ABI module's build ID.  Use it
// with elfldltl::PhdrFileNoteObserver or elfldltl::PhdrMemoryNoteObserver.
// The module.build_id member must be default-initialized before this.
//
// The callback always return success so that the NoteObserver will never
// short-circuit the phdrs scan it's part of, only short-circuit unnecessary
// note scanning.
template <elfldltl::ElfApi Elf = elfldltl::Elf<>>
LIBC_INLINE constexpr auto observe_build_id_note(AbiModule<Elf>& module) {
  LIBC_ASSERT(module.build_id.empty());
  return [&module](const auto& note) -> cpp::expected<bool, cpp::failed> {
    if (!note.is_build_id()) {
      // This is a different note, so keep looking.
      return cpp::ok(true);
    }

    // This is the build ID note.  After the first time through this path,
    // more callbacks should have been short-circuited by the return below.
    LIBC_ASSERT(module.build_id.empty());

    module.build_id = note.desc;

    // Tell the caller not to call again for another note.
    return cpp::ok(false);
  };
}

// These are convenience wrappers around ObserveBuildIdNote when no other notes
// are of interest in a phdrs scan.  They return phdr note observers reading
// from the file or memory, respectively.

template <elfldltl::ElfApi Elf = elfldltl::Elf<>, class File, typename Allocator>
LIBC_INLINE constexpr auto phdr_file_build_id_observer(File&& file, Allocator&& allocator, AbiModule<Elf>& module) {
  return elfldltl::PhdrFileNoteObserver(Elf{}, cpp::forward<File>(file),
                                        cpp::forward<Allocator>(allocator),
                                        observe_build_id_note<Elf>(module));
}

template <elfldltl::ElfApi Elf = elfldltl::Elf<>, class Memory>
LIBC_INLINE constexpr auto phdr_memory_build_id_observer(Memory&& memory, AbiModule<Elf>& module) {
  return elfldltl::PhdrMemoryNoteObserver(Elf{}, cpp::forward<Memory>(memory),
                                          observe_build_id_note<Elf>(module));
}

}  // namespace ld
} // namespace LIBC_NAMESPACE_DECL

#endif // LLVM_LIBC_SRC___SUPPORT_LD_LOAD_H
