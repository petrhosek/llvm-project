//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_LIBC_SRC___SUPPORT_ELFLDLTL_RELOCATION_H
#define LLVM_LIBC_SRC___SUPPORT_ELFLDLTL_RELOCATION_H

#include "src/__support/macros/attributes.h"
#include "src/__support/macros/config.h"
#include "src/__support/CPP/algorithm.h"
#include "src/__support/CPP/bit.h"
#include "src/__support/CPP/span.h"
#include "src/__support/CPP/type_traits.h"
#include "src/__support/CPP/variant.h"
#include "src/__support/CPP/utility.h"

#include "src/__support/elfldltl/layout.h"
#include "src/__support/elfldltl/machine.h"

namespace LIBC_NAMESPACE_DECL {
namespace elfldltl {

// This represents the ELF metadata in an ELF file that directs what dynamic
// relocation it requires.  It holds spans of the various raw relocation record
// types and provides a uniform visitor pattern for iterating over them.
//
// Both REL and RELA formats are tracked here.  Within each format, "relative"
// (simple fixup) relocation and "symbolic" (general) relocations are provided
// as separate subspans.  The RELR format is held as a raw span of words.  PLT
// (JMPREL) relocations use either REL or RELA format (but can't have both in
// parallel as general relocations do) and so are represented using a
// std::variant type across the REL and RELA container formats.
//
// The VisitRelative and VisitSymbolic methods can be used like std::visit to
// call a callback function (a generic lambda or other polymorphic callable)
// with each record, stopping early if the callback returns false.
// VisitSymbolic passes either an Elf::Rela or an Elf::Rel that uses an
// in-place addend.  VisitRelative passes either an Elf::Rela with separate
// address and addend, or an Elf::size_type address using an in-place addend.

template <ElfApi ElfLayout>
class RelocationInfo {
 public:
  using Elf = ElfLayout;
  using size_type = Elf::size_type;
  using Addr = Elf::Addr;
  using Addend = Elf::Addend;
  using Rel = Elf::Rel;
  using Rela = Elf::Rela;

  // These span types hold the various relocation tables in their raw forms.
  // The JMPREL table is in either REL or RELA format, so a variant is used.
  using RelTable = cpp::span<const Rel>;
  using RelaTable = cpp::span<const Rela>;
  using RelrTable = cpp::span<const Addr>;
  using JmprelTable = cpp::variant<RelTable, RelaTable>;

  // Fetch the various relocation tables.  The REL and RELA tables have
  // relative and symbolic subsets.  The RELR table needs further decoding.
  // Enumeration should use the VisitRelative and VisitSymbolic methods, below.

  LIBC_INLINE constexpr RelTable rel_relative() const { return rel.subspan(0, _relcount); }

  LIBC_INLINE constexpr RelTable rel_symbolic() const { return rel.subspan(_relcount); }

  LIBC_INLINE constexpr RelaTable rela_relative() const { return rela.subspan(0, _relacount); }

  LIBC_INLINE constexpr RelaTable rela_symbolic() const { return rela.subspan(_relacount); }

  LIBC_INLINE constexpr RelrTable relr() const { return _relr; }

  LIBC_INLINE constexpr JmprelTable jmprel() const { return _jmprel; }

  // Install data for the various relocation tables.  These return *this so
  // they can be called in fluent style, e.g. in a constexpr initializer.

  LIBC_INLINE constexpr RelocationInfo& set_rel(RelTable relocs, size_type relcount) {
    rel = relocs;
    _relcount = cpp::min(relcount, static_cast<size_type>(rel.size()));
    return *this;
  }

  LIBC_INLINE constexpr RelocationInfo& set_rela(RelaTable relocs, size_type relacount) {
    rela = relocs;
    _relacount = cpp::min(relacount, static_cast<size_type>(rela.size()));
    return *this;
  }

  LIBC_INLINE constexpr RelocationInfo& set_relr(RelrTable table) {
    _relr = table;
    return *this;
  }

  LIBC_INLINE constexpr RelocationInfo& set_jmprel(JmprelTable table) {
    _jmprel = table;
    return *this;
  }

  // Return the number of valid entries in the table, from rel_relative(),
  // rela_relative(), or relr().  Hence returns relocs.size() if all entries
  // are valid, or else the index of the first invalid entry.

  template <ElfMachine Machine, class Reloc>  // DT_REL or DT_RELA
  LIBC_INLINE static size_t validate_relative(cpp::span<const Reloc> relocs) {
    constexpr auto VALID = [](const auto& reloc) -> bool {
      constexpr uint32_t RELATIVE_TYPE =
          static_cast<uint32_t>(RelocationTraits<Machine>::Type::kRelative);
      return reloc.type() == RELATIVE_TYPE;
    };
    return cpp::count_if(relocs.begin(), relocs.end(), VALID);
  }

  LIBC_INLINE static size_t validate_relative(cpp::span<const Addr> relocs) {  // DT_RELR
    // The first entry must be a fresh address (low bit clear), and all
    // possible bit patterns are valid for all subsequent entries.
    return (relocs.empty() || (relocs.front() & 1) != 0) ? 0 : relocs.size();
  }

  // Call visit(Elf::Rela reloc) -> bool or visit(Elf::size_type addr) on every
  // location needing simple fixup.  The Elf::size_type signature indicates the
  // addend is to be read from the relocated address itself.  Returns false the
  // first time visit returns false, otherwise true.
  template <typename Visitor>
  LIBC_INLINE constexpr bool visit_relative(Visitor&& visit) const {
    static_assert(cpp::is_invocable_r_v<bool, Visitor, size_type>);

    auto visit_all_rel = VISIT_ALL([&visit](const Rel& reloc) -> bool {
      size_type location = reloc.offset;
      return visit(location);
    });

    auto visit_all_rela = VISIT_ALL(visit);

    auto visit_all_relr = [&visit](RelrTable relr) -> bool {
      size_type r_offset = 0;  // Implied r_offset value for the last entry.
      for (size_type entry : relr) {
        // If the low bit is clear, this is a new address.
        // This is like an Elf::Rel record with offset = entry.
        if ((entry & 1) == 0) {
          r_offset = entry;
          if (!visit(r_offset)) {
            return false;
          }
        } else {
          // This is a bitmap representing the next Elf::kAddressBits - 1
          // address-size words after r_offset.
          size_type bitmap = entry >> 1;

          // The low bit corresponds to the word after the r_offset value left
          // from the last entry, so advance r_offset a word for every bit.
          size_type bitmap_offset = r_offset;
          r_offset += (Elf::ADDRESS_BITS - 1) * sizeof(size_type);

          // Now visit the address corresponding to each one bit, as if there
          // were an Elf::Rel record with the r_offset implied by this bit
          // position incrementing the running address by address-size per bit.
          while (bitmap != 0) {
            int skip = cpp::countr_zero(bitmap) + 1;
            bitmap >>= skip;
            bitmap_offset += skip * sizeof(size_type);
            if (!visit(bitmap_offset)) {
              return false;
            }
          }
        }
      }
      return true;
    };

    return visit_all_rel(rel_relative()) && visit_all_rela(rela_relative()) &&
           visit_all_relr(relr());
  }

  // Call visit(Elf::Rel) -> bool or visit(Elf::Rela) -> bool on every symbolic
  // relocation record.  Returns false the first time visit returns false,
  // otherwise true.
  template <typename Visitor>
  LIBC_INLINE constexpr bool visit_symbolic(Visitor&& visit) const {
    static_assert(cpp::is_invocable_r_v<bool, Visitor, const Rel&>);
    static_assert(cpp::is_invocable_r_v<bool, Visitor, const Rela&>);

    auto visit_all = VISIT_ALL(cpp::forward<Visitor>(visit));

    return visit_all(rel_symbolic()) && visit_all(rela_symbolic()) &&
           cpp::visit(visit_all, _jmprel);
  }

 private:
  // Returns lambda visit_all(span<T>) -> bool that calls visit(T) -> bool.
  static LIBC_INLINE_VAR constexpr auto VISIT_ALL = [](auto&& visit) {
    return [visit = cpp::forward<decltype(visit)>(visit)](auto table) -> bool {
      return cpp::all_of(table.begin(), table.end(), visit);
    };
  };

  RelTable rel;
  size_type _relcount = 0;
  RelaTable rela;
  size_type _relacount = 0;
  RelrTable _relr;
  JmprelTable _jmprel;
};

}  // namespace elfldltl
} // namespace LIBC_NAMESPACE_DECL

#endif // LLVM_LIBC_SRC___SUPPORT_ELFLDLTL_RELOCATION_H
