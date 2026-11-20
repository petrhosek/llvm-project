//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_LIBC_SRC___SUPPORT_ELFLDLTL_STATIC_PIE_H
#define LLVM_LIBC_SRC___SUPPORT_ELFLDLTL_STATIC_PIE_H

// This file implements self-relocation for a static PIE.  The instantiation of
// the templates here must be statically linked into the startup code of the
// PIE.  It must be called before anything that uses any relocated data,
// including implicit GOT or PLT references--i.e. anything not explicitly
// declared with [[gnu::visibility("hidden")]]--or initialized data containing
// pointer values.
//
// This supports only simple fixup, so the PIE cannot have any symbolic
// relocation records.  It need not even have a dynamic symbol table at all,
// only a .dynamic section.

#include "src/__support/macros/attributes.h"
#include "src/__support/macros/config.h"
#include "src/__support/CPP/atomic.h"
#include "src/__support/CPP/utility.h"

#include "src/__support/elfldltl/diagnostics.h"
#include "src/__support/elfldltl/dynamic.h"
#include "src/__support/elfldltl/link.h"
#include "src/__support/elfldltl/memory.h"
#include "src/__support/elfldltl/relocation.h"
#include "src/__support/elfldltl/self.h"

namespace LIBC_NAMESPACE_DECL {
namespace elfldltl {

// The templated form uses the elfldltl::Self implementation for the known
// ElfClass of the metadata, selected by the type of the first (self) argument.
// There are two optional std::byte* arguments for the bounds of the program
// image, as for elfldltl::Self::Memory(), which see.  Those arguments can be
// omitted for a normal PIE layout ELF runtime image where the `__ehdr_start`
// and `_end` link-time symbols define the bounds of the image.
template <class Self, class DiagnosticsType, typename... Args>
LIBC_INLINE void link_static_pie(const Self& self, DiagnosticsType& diagnostics, Args&&... args) {
  using Elf = typename Self::Elf;
  using size_type = typename Elf::size_type;

  auto memory = Self::memory(cpp::forward<Args>(args)...);
  auto bias = static_cast<size_type>(Self::load_bias());

  RelocationInfo<Elf> reloc_info;
  decode_dynamic(diagnostics, memory, Self::dynamic(), DynamicRelocationInfoObserver(reloc_info));

  if (relocate_relative(diagnostics, memory, reloc_info, bias)) {
    cpp::atomic_signal_fence(cpp::MemoryOrder::SEQ_CST);
  } else [[unlikely]] {
    __builtin_trap();
  }
}

}  // namespace elfldltl
} // namespace LIBC_NAMESPACE_DECL

#endif // LLVM_LIBC_SRC___SUPPORT_ELFLDLTL_STATIC_PIE_H
