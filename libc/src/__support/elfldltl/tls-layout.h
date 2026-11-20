//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_LIBC_SRC___SUPPORT_ELFLDLTL_TLS_LAYOUT_H
#define LLVM_LIBC_SRC___SUPPORT_ELFLDLTL_TLS_LAYOUT_H

#include "src/__support/macros/attributes.h"
#include "src/__support/macros/config.h"
#include "src/__support/CPP/algorithm.h"
#include "src/__support/CPP/bit.h"
#include "src/__support/libc_assert.h"
#include "src/__support/CPP/compare.h"
#include "src/__support/CPP/concepts.h"
#include "src/__support/CPP/type_traits.h"

#include "src/__support/elfldltl/constants.h"
#include "src/__support/elfldltl/layout.h"
#include "src/__support/elfldltl/machine.h"

namespace LIBC_NAMESPACE_DECL {
namespace elfldltl {

// This performs static TLS layout according to the machine's ABI rules.
//
// Each call to Assign takes the PT_TLS phdr for a module and returns the
// thread pointer offset for that module's TLS block.  If there is a main
// executable that might use the Local Exec TLS model, then its TLS block must
// be assigned first.
//
// When all the static TLS modules have been assigned, then size_bytes() and
// alignment() return the size and alignment for the static TLS area.  The size
// is zero if there were no nonempty PT_TLS segments passed to Assign at all.
// When nonzero, the size includes the ABI reserved area, if any: it's the
// space that must be available immediately at (or before) the thread pointer.

template <class Elf = Elf<>>
class TlsLayout {
 public:
  using Addr = Elf::Addr;
  using size_type = Elf::size_type;
  using Phdr = Elf::Phdr;

  // A default-constructed TlsLayout is trivially zero-initialized and ready to
  // be updated using the Assign() method.
  LIBC_INLINE constexpr TlsLayout() = default;

  // Construct a pre-existing layout from another source.  Unless zero, this
  // size_bytes must already include any ABI-specified kTlsLocalExecOffset.
  LIBC_INLINE constexpr TlsLayout(Addr size_bytes, Addr alignment)
      : _size_bytes(size_bytes), _alignment(alignment) {
    LIBC_ASSERT(cpp::has_single_bit(_alignment()));
    static_assert(cpp::is_trivially_copyable_v<TlsLayout>);
    static_assert(cpp::is_trivially_copy_assignable_v<TlsLayout>);
    static_assert(cpp::is_trivially_destructible_v<TlsLayout>);
    static_assert(cpp::equality_comparable<TlsLayout>);
    static_assert(cpp::three_way_comparable<TlsLayout>);
  }

  // Sortable first on size, and secondarily on alignment.
  // The == and != operators are implicitly defaulted.
  LIBC_INLINE constexpr auto operator<=>(const TlsLayout&) const = default;

  template <ElfMachine Machine = ElfMachine::kNative, size_type RedZone = 0>
  LIBC_INLINE constexpr size_type assign(const Phdr& phdr) {
    return assign<Machine, RedZone>(phdr.memsz, phdr.align);
  }

  template <ElfMachine Machine = ElfMachine::kNative, size_type RedZone = 0>
  LIBC_INLINE constexpr size_type assign(size_type segment_size, size_type segment_alignment) {
    using Traits = TlsTraits<Elf, Machine>;

    segment_alignment = cpp::max<size_type>(segment_alignment, 1);
    LIBC_ASSERT(cpp::has_single_bit(segment_alignment));

    // The first module gets assigned at a fixed offset.  This isn't just made
    // the initializer value for size_bytes_ for two reasons: to keep this type
    // purely zero-initialized so it can live in .bss; so that the state when
    // no PT_TLS segments exist at all is always simply zero size.
    if (_size_bytes == 0) {
      _size_bytes = Traits::TLS_LOCAL_EXEC_OFFSET;
    }

    // The whole static TLS block must be at least as aligned as each segment.
    _alignment = cpp::max<size_type>(_alignment, segment_alignment);

    // Within the block, each segment must be aligned according to its p_align.
    auto segment_aligned = [segment_alignment](size_type size) {
      return align_up(size, segment_alignment);
    };

    // Assign an offset for this segment and update the total size.
    if constexpr (Traits::TLS_NEGATIVE) {
      // Below the last assignment, aligned down as needed.
      size_type offset = segment_aligned(_size_bytes + segment_size);
      _size_bytes = offset + RedZone;
      return -offset;
    } else {
      // Above the last assignment, aligned up as needed.
      size_type offset = segment_aligned(_size_bytes);
      _size_bytes = offset + segment_size + RedZone;
      return offset;
    }
  }

  LIBC_INLINE constexpr size_type size_bytes() const { return _size_bytes; }

  LIBC_INLINE constexpr size_type alignment() const { return _alignment; }

  // This rounds up a size to at least alignment(); and also to at least the
  // second argument if given.
  LIBC_INLINE constexpr size_type align(size_type size, size_type min_alignment = 1) const {
    LIBC_ASSERT(min_alignment > 0);
    return align_up(size, cpp::max<size_type>(min_alignment, _alignment));
  }

 private:
  LIBC_INLINE static constexpr size_type align_up(size_type size, size_type alignment) {
    return (size + alignment - 1) & -alignment;
  }

  // *Note:* The member order matters for operator<=> ordering.
  Addr _size_bytes = 0;
  Addr _alignment = 0;

 public:
  // <lib/ld/remote-abi-transcriber.h> introspection API.  These aliases must
  // be public, but can't be defined lexically before the private: section that
  // declares the members; so this special public: section is at the end.

  using AbiLocal = TlsLayout;

  template <template <class...> class Template>
  using AbiBases = Template<>;

  template <template <auto...> class Template>
  using AbiMembers = Template<&TlsLayout::_size_bytes, &TlsLayout::_alignment>;
};

}  // namespace elfldltl
} // namespace LIBC_NAMESPACE_DECL

#endif // LLVM_LIBC_SRC___SUPPORT_ELFLDLTL_TLS_LAYOUT_H
