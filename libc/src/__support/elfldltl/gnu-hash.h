//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_LIBC_SRC___SUPPORT_ELFLDLTL_GNU_HASH_H
#define LLVM_LIBC_SRC___SUPPORT_ELFLDLTL_GNU_HASH_H

#include "src/__support/macros/attributes.h"
#include "src/__support/macros/config.h"
#include "src/__support/CPP/algorithm.h"
#include "src/__support/CPP/bit.h"
#include "src/__support/CPP/concepts.h"
#include "hdr/stdint_proxy.h"
#include "src/__support/CPP/iterator.h"
#include "src/__support/CPP/limits.h"
#include "src/__support/CPP/optional.h"
#include "src/__support/CPP/ranges.h"
#include "src/__support/CPP/span.h"
#include "src/__support/CPP/string_view.h"

#include "src/__support/elfldltl/layout.h"

namespace LIBC_NAMESPACE_DECL {
namespace elfldltl {

// This handles the DT_GNU_HASH format, which is the de facto standard format.
// This interface matches CompatHash (compat-hash.h).
// See SymbolInfo (symbol.h) for details.

LIBC_INLINE constexpr uint32_t gnu_hash_string(cpp::string_view name) {
  uint_fast32_t hash = 5381;
  for (char c : name) {
    hash *= 33;
    hash += cpp::bit_cast<unsigned char>(c);
  }
  return static_cast<uint32_t>(hash);
}

LIBC_INLINE_VAR constexpr uint32_t GNU_NO_HASH = uint32_t{};

// The DT_GNU_HASH format provides a Bloom filter and a hash table.  The data
// is always aligned to address size but starts with a header of four uint32_t
// words regardless of address size:
//
//  * nbucket: number of hash buckets
//  * bias: chain table index bias
//  * nfilter: power-of-two number of Bloom filter array elements
//  * shift: Bloom filter shift count
//
// After the header is an array of address-size words that forms the Bloom
// filter.  The string hash value divided by address-size in bits (i.e. 32 or
// 64), modulo the size of the array (which is required to be a power of two)
// is used as the index into this array, yielding an address-sized bitmask.
// Two bit indices are derived from the string hash value: the hash value
// modulo address-size in bits; and the hash value right-shifted by the shift
// count, modulo address-size in bits.  The bits at both indices are set in
// the bitmask to indicate that this hash value may be present in the table;
// if either bit is clear, no string with this hash value is present.
//
// Then comes the array of uint32_t hash buckets, indexed by the string hash
// value modulo the number of buckets.  Zero indicates an empty hash bucket,
// and other values are symbol table indices.  This points to the first symbol
// in that hash bucket.  Additional symbols in the same bucket are consecutive
// in the symbol table.
//
// The remainder of the data forms an uint32_t array called the "chain table",
// indexed by the index into the symbol table minus the chain table index bias.
// The chain table element corresponding to a symbol table element holds the
// high 31 bits of that symbol's name string's hash value.  The low bit is zero
// if the subsequent element resides in the same hash bucket and one if not.
//
// So the lookup procedure is as follows:
//
//  * Compute the string hash value.
//
//  * Compute the index to the Bloom filter element.
//
//  * Check the filter element.  If it says the hash value is definitely
//    not present in the table, the lookup has failed.
//
//  * Find the first candidate symbol table index in the hash bucket.
//    If this is zero, the lookup has failed.
//
//  * Find the corresponding chain table element (symtab index - bias).
//
//  * Compare the high 31 bits of the hash value to table element's high bits.
//    If those match, then compare the name strings.  (The element's index
//    into the chain table + bias gives the symtab index.)  If the name
//    strings match, the lookup has succeeded, yielding the symtab index.
//
//  * If the low bit of the table element is zero, advance to the next
//    table element and repeat the last step.  If this reaches the end
//    of the table, the table's format is invalid (there must be an entry
//    with the low bit set to terminate each hash bucket's run).
//
//  * Otherwise (i.e. the low bit is one), the lookup has failed.
//

template <ElfApi Elf>
class GnuHash {
 public:
  using Addr = Elf::Addr;
  using Word = Elf::Word;
  using size_type = Elf::size_type;

  LIBC_INLINE constexpr explicit GnuHash(cpp::span<const Addr> table) : GnuHash(table, *get_sizes(table)) {}

  LIBC_INLINE static constexpr bool valid(cpp::span<const Addr> table) { return get_sizes(table).has_value(); }

  LIBC_INLINE constexpr uint32_t symtab_size() const {
    // First run through the buckets to find the largest symbol table index.
    uint32_t max_symndx = 0;

    if constexpr (sizeof(Addr) == sizeof(uint32_t)) {
      cpp::span buckets = tables.subspan(filter_index_mask + 1, bucket_count);
      max_symndx = cpp::ranges::max(buckets);
    } else {
      size_t word_count = bucket_count / BUCKETS_PER_ADDR;
      auto words = tables.subspan(filter_index_mask + 1, word_count);
      for (uint64_t word : words) {
        uint32_t first = static_cast<uint32_t>(word >> shift(0));
        uint32_t second = static_cast<uint32_t>(word >> shift(1));
        max_symndx = cpp::max({first, second, max_symndx});
      }
      if (bucket_count & 1) {
        // The last bucket shares a word with the start of the chain table.
        uint64_t word = tables[filter_index_mask + 1 + word_count];
        uint32_t symndx = static_cast<uint32_t>(word >> shift(0));
        max_symndx = cpp::max(symndx, max_symndx);
      }
    }

    if (max_symndx == 0) [[unlikely]] {
      return chain_index_bias;
    }

    // Now start at that place in the chain table and count how many remain.
    const uint32_t max_chain_words_fn = max_chain_words();
    if (max_symndx < chain_index_bias ||  // Check for bogus index.
        max_symndx - chain_index_bias >= max_chain_words_fn) [[unlikely]] {
      return 0;
    }

    if constexpr (sizeof(Addr) == sizeof(uint32_t)) {
      auto chain = tables.subspan(filter_index_mask + 1 + bucket_count, max_chain_words_fn);
      for (uint32_t hash : chain.subspan(max_symndx - chain_index_bias)) {
        ++max_symndx;
        if (hash & 1u) {
          return max_symndx;
        }
      }
    } else {
      auto words = tables.subspan(filter_index_mask + 1);
      const uint32_t end_offset = bucket_count + max_chain_words_fn;
      uint32_t offset = bucket_chain_start(max_symndx);

      if (offset & 1u) {
        // The first element of interest shares a word with the previous one.
        ++max_symndx;
        if (words[offset >> 1u] & SECOND_END) {
          return max_symndx;
        }
        ++offset;
      }

      // Check the remaining complete word-pairs two at a time for the end marker.
      for (uint64_t word : words.first(end_offset >> 1u).subspan(offset >> 1u)) {
        ++max_symndx;
        if (word & FIRST_END) {
          return max_symndx;
        }
        ++max_symndx;
        if (word & SECOND_END) {
          return max_symndx;
        }
      }

      if ((end_offset & 1u) && offset < end_offset && (words[end_offset >> 1u] & FIRST_END)) {
        return max_symndx + 1;
      }
    }

    [[unlikely]] return 0;  // Table didn't end with an end marker.
  }

  // This is roughly the size of the hash table, though not exactly equivalent
  // to std::distance(begin(), end()) of the AllBuckets() range.
  LIBC_INLINE constexpr size_t size() const {
    uint32_t chain_start = absolute_bucket_chain_start(chain_index_bias);
    return (tables.size() * BUCKETS_PER_ADDR) - chain_start;
  }

  LIBC_INLINE constexpr cpp::ranges::forward_range auto all_buckets() const {
    static_assert(cpp::forward_iterator<TableIterator>);
    TableIterator begin, end;
    begin.table = end.table = this;
    begin.i = absolute_bucket_chain_start(chain_index_bias);
    const uint32_t symtab_limit = symtab_size();
    end.i = symtab_limit > chain_index_bias ? absolute_bucket_chain_start(symtab_limit) : begin.i;
    return cpp::ranges::subrange(begin, end);
  }

  LIBC_INLINE constexpr cpp::ranges::forward_range auto bucket(uint32_t hash) const {
    return BucketIterator::make_range(*this, bucket_start(hash), hash);
  }

 private:
  // The DT_GNU_HASH data is always a whole number of Addr-aligned units, and
  // so comes in as span<const Addr>.  The actual encoding uses Addr-sized
  // elements for the Bloom filter array but Word-sized (i.e. always 32-bit)
  // elements for the symtab index tables and the header fields.
  //
  // The data begins with this four-word header (all 32-bit fields):
  //  * nbucket
  //  * bias
  //  * nfilter
  //  * shift
  // Next follows the Bloom filter array: Addr filter[nfilter].
  // Then comes the array of hash buckets: Word[nbucket].
  // Finally the rest of the words are the "chain" array: Word[].

  struct Sizes {
    uint32_t nbucket;  // Number of buckets.
    uint32_t bias;     // Lowest symtab index representable in the table.
    uint32_t nfilter;  // Number of filter words.
    uint32_t shift;    // Bit-shift on hash values for the Bloom filter.
  };
  static LIBC_INLINE_VAR constexpr uint32_t ADDR_PER_SIZES = sizeof(Sizes) / sizeof(Addr);
  static LIBC_INLINE_VAR constexpr uint32_t WORD_PER_SIZES = sizeof(Sizes) / sizeof(Word);
  static LIBC_INLINE_VAR constexpr uint32_t BUCKETS_PER_ADDR = sizeof(Addr) / sizeof(Word);

  static LIBC_INLINE_VAR constexpr uint32_t ADDR_BITS = sizeof(Addr) * 8;

  static LIBC_INLINE_VAR constexpr bool LITTLE = cpp::same_as<Word, Elf32<ElfData::k2Lsb>::Word>;

  // End marker bit in the first or second uint32_t within the word.
  static LIBC_INLINE_VAR constexpr uint64_t FIRST_END = uint64_t{1} << (LITTLE ? 0 : 32);
  static LIBC_INLINE_VAR constexpr uint64_t SECOND_END = uint64_t{1} << (LITTLE ? 32 : 0);

  // Right-shift applied to a table Addr for the Word at the given index.
  LIBC_INLINE static constexpr uint32_t shift(uint32_t idx) {
    if constexpr (sizeof(Addr) == sizeof(uint32_t)) {
      return 0;
    }
    return 32 * (LITTLE ? (idx & 1) : (~idx & 1));
  }

  class BucketIterator {
   public:
    using difference_type = ptrdiff_t;  // Required by std::weakly_incrementable.
    using value_type = uint32_t;        // Required by std::indirectly_readable.

    LIBC_INLINE constexpr BucketIterator() = default;
    LIBC_INLINE constexpr BucketIterator(const BucketIterator&) = default;
    LIBC_INLINE constexpr BucketIterator& operator=(const BucketIterator&) = default;

    LIBC_INLINE constexpr bool operator==(const BucketIterator& other) const { return i == other.i; }

    LIBC_INLINE constexpr BucketIterator& operator++() {  // prefix
      // The current chain word was the previous match for hash_.
      size_type current = _table->tables[i / BUCKETS_PER_ADDR];

      // Check the current entry for the end marker.
      if ((current >> shift(i)) & 1) {
        go_to_end();
      } else {
        // Look at the rest of the bucket.
        ++i;
        advance_to_next_hash_match(current);
      }

      return *this;
    }

    LIBC_INLINE constexpr BucketIterator operator++(int) {  // postfix
      auto old = *this;
      ++*this;
      return old;
    }

    LIBC_INLINE constexpr uint32_t operator*() const { return i - _table->absolute_bucket_chain_start(0); }

   private:
    friend GnuHash;

    LIBC_INLINE static constexpr auto make_range(const GnuHash& table, uint32_t bucket_start, uint32_t hash) {
      static_assert(cpp::forward_iterator<BucketIterator>);
      using Range = cpp::ranges::subrange<BucketIterator>;
      static_assert(cpp::ranges::forward_range<Range>);

      BucketIterator begin, end;
      begin._table = end._table = &table;
      end.go_to_end();

      if (bucket_start == 0 || bucket_start < table.chain_index_bias ||
          bucket_start - table.chain_index_bias >= table.max_chain_words()) [[unlikely]] {
        // No such bucket or a bogus index from the bucket table: begin() == end().
        begin.i = end.i;
      } else {
        begin.i = table.absolute_bucket_chain_start(bucket_start);
        const uint32_t tables_index = begin.i / BUCKETS_PER_ADDR;

        // Store with the low bit set for quick comparisons to the chain table.
        begin._hash = hash | 1u;

        // We're now pointing to the start of the bucket.
        // Advance to the first symbol matching the hash value.
        begin.advance_to_next_hash_match(table.tables[tables_index]);
      }

      return Range{begin, end};
    }

    LIBC_INLINE constexpr void go_to_end() {
      i = static_cast<uint32_t>(_table->tables.size() * BUCKETS_PER_ADDR);
    }

    LIBC_INLINE constexpr void advance_to_next_hash_match(size_type current) {
      if constexpr (sizeof(Addr) == sizeof(uint32_t)) {
        for (uint32_t chain : _table->tables.subspan(i)) {
          if ((chain | 1) == _hash) {
            // Found a matching entry.
            return;
          }

          if (chain & 1) {
            // Hit the end marker with no matches.
            go_to_end();
            return;
          }

          // Advance to the next entry.
          ++i;
        }
      } else {
        if (i & 1) {
          // Check the second half of the current word.
          uint32_t chain = static_cast<uint32_t>(current >> shift(1));
          if ((chain | 1) == _hash) {
            // Found a matching entry.
            return;
          }

          if (chain & 1) {
            // Hit the end marker with no matches.
            go_to_end();
            return;
          }

          // Advance to the next (aligned) entry.
          ++i;
        }

        // Now check two words at a time.
        for (uint64_t word : _table->tables.subspan(i >> 1)) {
          uint32_t chain = static_cast<uint32_t>(word >> shift(0));
          if ((chain | 1) == _hash) {
            // Found a matching entry.
            return;
          }

          if (chain & 1) {
            // Hit the end marker with no matches.
            go_to_end();
            return;
          }

          // Advance to the second entry of the pair.
          ++i;
          chain = static_cast<uint32_t>(word >> shift(1));

          if ((chain | 1) == _hash) {
            // Found a matching entry.
            return;
          }

          if (chain & 1) {
            // Hit the end marker with no matches.
            go_to_end();
            return;
          }

          // Advance to the next pair of entries.
          ++i;
        }
      }
    }

    const GnuHash* _table = nullptr;
    uint32_t i = -1;
    uint32_t _hash = 0;
  };
  using BucketRange = cpp::ranges::subrange<BucketIterator>;

  // Iterate over the hash buckets to yield a BucketIterator for each bucket.
  // Together this allows for exhaustive iteration over the whole table.
  // Here each "bucket" is not actually a hash bucket in the DT_GNU_HASH
  // primary hash table used for lookup, but is instead a run within a bucket
  // of entries with the same full hash value (ignoring the low bit), since
  // that's what a BucketIterator covers.  So this is useful for exhaustive
  // iteration over the hash table, and for detecting actual hash collisions,
  // but is not useful for counting bucket depth and the like.
  class TableIterator {
   public:
    using difference_type = ptrdiff_t;  // Required by std::weakly_incrementable.
    using value_type = BucketRange;     // Required by std::indirectly_readable.

    static_assert(cpp::ranges::forward_range<value_type>);

    LIBC_INLINE constexpr TableIterator() = default;
    LIBC_INLINE constexpr TableIterator(const TableIterator&) = default;
    LIBC_INLINE constexpr TableIterator& operator=(const TableIterator&) = default;

    LIBC_INLINE constexpr bool operator==(const TableIterator& other) const { return i == other.i; }

    LIBC_INLINE constexpr TableIterator& operator++() {  // prefix
      const uint32_t hash = current_hash();
      if constexpr (sizeof(Addr) == sizeof(uint32_t)) {
        // Advance past each word in the bucket that matches the current hash value.
        do {
          if (table->tables[i++] & 1u) {
            break;
          }
        } while (i < table->tables.size() && (table->tables[i] | 1u) == hash);
      } else {
        // If the current entry is in the second half of its word-pair, skip
        // it first.  Then check two words at a time.  If the current entry
        // is in the first half, then it's harmless to check it again.
        if (i & 1u) {
          const uint32_t word_idx = i >> 1u;
          ++i;
          if (table->tables[word_idx] & SECOND_END) {
            return *this;
          }
        }

        const uint32_t chain_hash = hash & ~1u;
        const uint64_t hash_twice = (static_cast<uint64_t>(chain_hash) << 32u) | chain_hash;
        for (uint64_t word : table->tables.subspan(i >> 1u)) {
          if (word != hash_twice) {
            if ((static_cast<uint32_t>(word >> shift(0)) | 1u) == hash) {
              // The first word matched.  Skip it, and also skip the second
              // word if the bucket continues and the second word matches too.
              ++i;
              if (!(word & FIRST_END) && (static_cast<uint32_t>(word >> shift(1)) | 1u) == hash) {
                ++i;
              }
            }
            break;
          }

          // Both words matched and neither ended the bucket.
          // Advance to the next pair of entries.
          i += 2;
        }
      }
      return *this;
    }

    LIBC_INLINE constexpr TableIterator operator++(int) {  // postfix
      TableIterator old = *this;
      ++*this;
      return old;
    }

    LIBC_INLINE constexpr value_type operator*() const {
      return BucketIterator::make_range(*table, current_bucket(), current_hash());
    }

   private:
    friend GnuHash;

    LIBC_INLINE constexpr uint32_t current_bucket() const { return i - table->absolute_bucket_chain_start(0); }

    LIBC_INLINE constexpr uint32_t current_hash() const {
      return static_cast<uint32_t>(table->tables[i / BUCKETS_PER_ADDR] >> shift(i)) | 1u;
    }

    const GnuHash* table = nullptr;
    uint32_t i = -1;
  };

  static LIBC_INLINE_VAR constexpr size_t MAX_TABLE_ADDRS = cpp::numeric_limits<uint32_t>::max() / BUCKETS_PER_ADDR;

  // Return Word index for the start of the bucket's chain table, relative to
  // the start of the bucket table.
  LIBC_INLINE constexpr uint32_t bucket_chain_start(uint32_t symndx) const {
    return symndx - chain_index_bias + bucket_count;
  }

  // Return Word index into tables_ for the start of the bucket's chain table.
  LIBC_INLINE constexpr uint32_t absolute_bucket_chain_start(uint32_t symndx) const {
    return ((filter_index_mask + 1) * BUCKETS_PER_ADDR) + bucket_chain_start(symndx);
  }

  // Upper bound on the number of chain table entries that can fit in tables_
  // and in a 32-bit symbol table index.
  LIBC_INLINE constexpr uint32_t max_chain_words() const {
    const uint32_t total_words = static_cast<uint32_t>(tables.size() * BUCKETS_PER_ADDR);
    const uint32_t chain_start = absolute_bucket_chain_start(chain_index_bias);
    return cpp::min(total_words - chain_start,
                    cpp::numeric_limits<uint32_t>::max() - chain_index_bias);
  }

  LIBC_INLINE constexpr GnuHash(cpp::span<const Addr> table, const Sizes& sizes)
      : tables(
            table.subspan(ADDR_PER_SIZES, cpp::min(table.size() - ADDR_PER_SIZES, MAX_TABLE_ADDRS))),
        bucket_count(sizes.nbucket),
        chain_index_bias(sizes.bias),
        filter_index_mask(sizes.nfilter - 1),
        filter_hash_shift(sizes.shift) {}

  LIBC_INLINE static constexpr cpp::optional<Sizes> get_sizes(cpp::span<const Addr> table) {
    if (table.size() >= ADDR_PER_SIZES) [[likely]] {
      Sizes sizes;
      if constexpr (sizeof(Addr) == sizeof(Word)) {
        sizes = {
            .nbucket = table[0],
            .bias = table[1],
            .nfilter = table[2],
            .shift = table[3],
        };
      } else {
        uint64_t first = table[0];
        uint64_t second = table[1];
        sizes = {
            .nbucket = static_cast<uint32_t>(first >> shift(0)),
            .bias = static_cast<uint32_t>(first >> shift(1)),
            .nfilter = static_cast<uint32_t>(second >> shift(0)),
            .shift = static_cast<uint32_t>(second >> shift(1)),
        };
      }

      const size_t total_addrs = cpp::min(table.size() - ADDR_PER_SIZES, MAX_TABLE_ADDRS);

      // There must be one slot for each bucket.  This minimum number of slots
      // can be rounded up to the number of slots per Addr, since there is
      // always a whole number of Addr words in the overall table.  If all
      // buckets are empty (zero), the chain table can be empty too.
      const uint64_t bucket_slots =
          (static_cast<uint64_t>(sizes.nbucket) + BUCKETS_PER_ADDR - 1) / BUCKETS_PER_ADDR;

      if (sizes.nbucket > 0 &&                   // Cannot be empty.
          sizes.shift < 32 &&                    // Must be plausible.
          cpp::has_single_bit(sizes.nfilter) &&  // Must be power of two.
          sizes.nfilter <= total_addrs &&        // Space for the filters.
          // There must be space for the buckets, without overflowing 32-bit
          // word indices.  We can't tell how much space is needed for the
          // chain table without examining all the buckets, so those indices
          // can't be presumed valid later.
          total_addrs - sizes.nfilter >= bucket_slots &&
          sizes.nbucket <= cpp::numeric_limits<uint32_t>::max() - (sizes.nfilter * BUCKETS_PER_ADDR))
          [[likely]] {
        return sizes;
      }
    }
    return cpp::nullopt;
  }

  // Return the Word index in the symbol table of the first symbol with this
  // hash value.  This first entry is never a real symbol; a return value of
  // zero means that no symbols have this hash value.
  LIBC_INLINE constexpr uint32_t bucket_start(uint32_t hash) const {
    size_type filter = tables[(hash / ADDR_BITS) & filter_index_mask];
    uint32_t bit1 = hash % ADDR_BITS;
    uint32_t bit2 = (hash >> filter_hash_shift) % ADDR_BITS;
    if ((filter >> bit1) & (filter >> bit2) & 1) {
      uint32_t bucket_fn = hash % bucket_count;
      if constexpr (sizeof(Addr) == sizeof(uint32_t)) {
        return tables[filter_index_mask + 1 + bucket_fn];
      } else {
        uint64_t word = tables[filter_index_mask + 1 + (bucket_fn >> 1)];
        return static_cast<uint32_t>(word >> shift(bucket_fn));
      }
    }
    return 0;
  }

  cpp::span<const Addr> tables;
  uint32_t bucket_count = 0;
  uint32_t chain_index_bias = 0;
  uint32_t filter_index_mask = 0;
  uint32_t filter_hash_shift = 0;
};

}  // namespace elfldltl
} // namespace LIBC_NAMESPACE_DECL

#endif // LLVM_LIBC_SRC___SUPPORT_ELFLDLTL_GNU_HASH_H
