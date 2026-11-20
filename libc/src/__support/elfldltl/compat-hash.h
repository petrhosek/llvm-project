//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_LIBC_SRC___SUPPORT_ELFLDLTL_COMPAT_HASH_H
#define LLVM_LIBC_SRC___SUPPORT_ELFLDLTL_COMPAT_HASH_H

#include "src/__support/macros/attributes.h"
#include "src/__support/macros/config.h"
#include "src/__support/CPP/bit.h"
#include "src/__support/libc_assert.h"
#include "hdr/stdint_proxy.h"
#include "src/__support/CPP/functional.h"
#include "src/__support/CPP/iterator.h"
#include "src/__support/CPP/ranges.h"
#include "src/__support/CPP/span.h"
#include "src/__support/CPP/string_view.h"

#include "src/__support/elfldltl/layout.h"

namespace LIBC_NAMESPACE_DECL {
namespace elfldltl {

// This handles the DT_HASH format, which is mostly obsolete but is the
// official ELF standard format.  This interface matches GnuHash (gnu-hash.h).
// See SymbolInfo (symbol.h) for details.

LIBC_INLINE constexpr uint32_t compat_hash_string(cpp::string_view name) {
  uint_fast32_t hash = 0;
  for (char c : name) {
    hash = (hash << 4) + cpp::bit_cast<unsigned char>(c);
    hash ^= (hash >> 24) & 0xf0;
  }
  return hash & 0x0fffffff;
}

LIBC_INLINE_VAR constexpr uint32_t COMPAT_NO_HASH = ~uint32_t{};

// In DT_HASH format, there is a table mapping hash buckets to indices of the
// first symbol table entry in the bucket.  A second "chain" table maps the
// symbol table index of each symbol to the next symbol in the same bucket.
// Empty buckets and the end of a chain are identified by index 0 (STN_UNDEF),
// which is always a null entry.  The first two words of the DT_HASH data are
// the number of buckets and the number of chain entries (i.e. the number of
// symbol table entries).  Then the bucket words follow, then the chain words.

template <ElfApi Elf>
class CompatHash {
 public:
  using Word = Elf::Word;

  LIBC_INLINE constexpr explicit CompatHash(cpp::span<const Word> table)
      : buckets(table.subspan(2, table[0])), chain(table.subspan(2 + table[0], table[1])) {}

  LIBC_INLINE static constexpr bool valid(cpp::span<const Word> table) {
    if (table.size() < 2) {
      return false;
    }
    const uint32_t nbucket = table[0], nchain = table[1];
    return table.size() - 2 > nbucket && table.size() - 2 - nbucket >= nchain;
  }

  LIBC_INLINE constexpr uint32_t symtab_size() const { return static_cast<uint32_t>(chain.size()); }

  LIBC_INLINE constexpr size_t size() const { return buckets.size(); }

  LIBC_INLINE constexpr cpp::ranges::forward_range auto all_buckets() const {
    return cpp::views::transform(
        // Each element of buckets_ is the symbol table index of the first
        // symbol in that bucket.  An empty hash bucket holds index zero.
        // Since table index zero is never a real symbol, it's used as the
        // end() BucketIterator.  So an empty bucket has begin() == end().
        buckets, cpp::bind_front(&BucketIterator::make_range, chain));
  }

  LIBC_INLINE constexpr cpp::ranges::forward_range auto bucket(uint32_t hash) const {
    uint32_t symndx = 0;
    if (!buckets.empty()) [[likely]] {
      symndx = buckets[hash % buckets.size()];
    }
    return BucketIterator::make_range(chain, symndx);
  }

 private:
  using ChainTable = cpp::span<const typename Elf::Word>;

  class BucketIterator {
   public:
    using difference_type = ptrdiff_t;  // Required by std::weakly_incrementable.
    using value_type = uint32_t;        // Required by std::indirectly_readable.

    LIBC_INLINE constexpr BucketIterator() = default;
    LIBC_INLINE constexpr BucketIterator(const BucketIterator&) = default;
    LIBC_INLINE constexpr BucketIterator& operator=(const BucketIterator&) = default;

    LIBC_INLINE constexpr bool operator==(const BucketIterator& other) const {
      LIBC_ASSERT(_chain.data() == other._chain.data());
      return i == other.i;
    }

    LIBC_INLINE constexpr BucketIterator& operator++() {  // prefix
      // The chain table might encode an infinite loop here.  So cut short
      // iteration when the total number of entries has been enumerated.  In
      // corrupt data, this may not have covered all the entries because it hit a
      // loop.  In valid data, the natural end will always be reached first.
      if (++count > _chain.size()) [[unlikely]] {
        i = 0;
      } else {
        i = chain_index(_chain[i]);
      }
      return *this;
    }

    LIBC_INLINE constexpr BucketIterator operator++(int) {  // postfix
      auto old = *this;
      ++*this;
      return old;
    }

    LIBC_INLINE constexpr uint32_t operator*() const { return i; }

   private:
    friend CompatHash;

    // Index zero is never a real symbol, so it's used as the end() iterator
    // state.  If a bogus index came out of the table, reset to end() state.
    LIBC_INLINE constexpr uint32_t chain_index(uint32_t symndx) const {
      if (symndx < _chain.size()) [[likely]] {
        return symndx;
      }
      return 0;
    }

    LIBC_INLINE static constexpr auto make_range(ChainTable chain, uint32_t symndx) {
      static_assert(cpp::forward_iterator<BucketIterator>);
      using Range = cpp::ranges::subrange<BucketIterator>;
      static_assert(cpp::ranges::forward_range<Range>);

      BucketIterator begin, end;
      begin._chain = end._chain = chain;
      begin.i = begin.chain_index(symndx);
      return Range{begin, end};
    }

    ChainTable _chain;
    uint32_t i = 0;
    uint32_t count = 0;
  };

  cpp::span<const Word> buckets, chain;
};

}  // namespace elfldltl
} // namespace LIBC_NAMESPACE_DECL

#endif // LLVM_LIBC_SRC___SUPPORT_ELFLDLTL_COMPAT_HASH_H
