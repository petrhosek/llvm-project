//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "src/__support/macros/config.h"
#include "src/dlfcn/dl/tls-desc-resolver.h"

#include "src/__support/CPP/concepts.h"
#include "src/__support/CPP/limits.h"
#include "src/__support/CPP/memory.h"
#include "src/__support/macros/attributes.h"
#include "src/__support/CPP/utility.h"

#include "src/__support/alloc-checker.h"

#include "src/dlfcn/dl/diagnostics.h"
#include "src/__support/CPP/expected.h"

namespace LIBC_NAMESPACE_DECL {
namespace dl {
namespace {

using Elf = elfldltl::Elf<>;
using Addr = Elf::Addr;
using size_type = Elf::size_type;

template <cpp::unsigned_integral T, int IndexBits = cpp::numeric_limits<T>::digits / 2>
struct SplitValue {
  static constexpr int VALUE_BITS = cpp::numeric_limits<T>::digits;
  static constexpr int INDEX_BITS = IndexBits;
  static constexpr int OFFSET_BITS = VALUE_BITS - INDEX_BITS;
  static constexpr size_type INDEX_LIMIT = size_type{1} << INDEX_BITS;
  static constexpr size_type OFFSET_LIMIT = size_type{1} << OFFSET_BITS;

  static constexpr bool can_pack(size_type index, size_type offset) {
    return index < INDEX_LIMIT && offset < OFFSET_LIMIT;
  }

  static constexpr T pack(size_type index, size_type offset) {
    // The index goes in the high bits.
    return (index << OFFSET_BITS) | offset;
  }
};

// TlsDescGot::value is two equal bit fields.
struct Split : public SplitValue<Elf::GotEntry<>::value_type> {
  static inline const Addr FUNCTION =
      reinterpret_cast<uintptr_t>(_dl_tlsdesc_runtime_dynamic_split);
};

// TlsDescGot::value is const TlsdescIndirect*.
const Addr INDIRECT_FUNCTION = reinterpret_cast<uintptr_t>(_dl_tlsdesc_runtime_dynamic_indirect);

}  // namespace

// The assembly code reads from this.  It's defined here since this has the
// references that link in the assembly code that requires it.  Separate code
// must ensure that it's been set in each thread before any TLSDESC callbacks.
LIBC_CONSTINIT LIBC_THREAD_LOCAL RawDynamicTlsArray _dl_tlsdesc_runtime_dynamic_blocks;

// The operator() code has determined this is a dynamic TLS case and reduced
// the module ID to an index into _dl_tlsdesc_runtime_dynamic_blocks.  Choose
// how to fill the GOT.
cpp::expected<TlsDescResolver::TlsDescGot, bool> TlsDescResolver::dynamic(  //
    Diagnostics& diag, size_type index, size_type offset) const {
  if (Split::can_pack(index, offset)) [[likely]] {
    // Both values fit into their bit fields, so no extra storage is required.
    return cpp::ok(TlsDescGot{
        .function = Split::FUNCTION,
        .value = Split::pack(index, offset),
    });
  }

  // For larger values, allocate storage for two whole words.  If it came up
  // any less rarely, there could be additional split versions with more bits
  // for offset and fewer for index, for example, which would likely cover most
  // remaining cases.
  AllocChecker ac;
  cpp::unique_ptr<TlsdescIndirectStorage> indirect =
      make_unique_checked<TlsdescIndirectStorage>(
          &ac, TlsdescIndirect{.index = index, .offset = offset});
  if (!ac) [[unlikely]] {
    return cpp::unexpected{diag.out_of_memory("TLSDESC indirect GOT entry", sizeof(*indirect))};
  }

  // Materializing the GOT value is just a glorified cast of the pointer.  The
  // storage is address-stable, so this can be done before moving ownership.
  const auto value = indirect->got_value();

  // The list in the RuntimeModule being relocated will own the storage and
  // free it only when it's certain the module's GOT won't be used.
  _indirect_list.push_front(cpp::move(indirect));

  return cpp::ok(TlsDescGot{.function = INDIRECT_FUNCTION, .value = value});
}

}  // namespace dl
} // namespace LIBC_NAMESPACE_DECL
