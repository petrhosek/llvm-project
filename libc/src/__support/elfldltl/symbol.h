//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_LIBC_SRC___SUPPORT_ELFLDLTL_SYMBOL_H
#define LLVM_LIBC_SRC___SUPPORT_ELFLDLTL_SYMBOL_H

#include "src/__support/macros/attributes.h"
#include "src/__support/macros/config.h"
#include "src/__support/CPP/concepts.h"
#include "hdr/stdint_proxy.h"
#include "src/__support/CPP/optional.h"
#include "src/__support/CPP/ranges.h"
#include "src/__support/CPP/span.h"
#include "src/__support/CPP/string_view.h"
#include "src/__support/CPP/utility.h"
#include "src/__support/CPP/functional.h"
#include "src/__support/CPP/algorithm.h"

#include "src/__support/elfldltl/abi-span.h"
#include "src/__support/elfldltl/compat-hash.h"
#include "src/__support/elfldltl/gnu-hash.h"
#include "src/__support/elfldltl/layout.h"

namespace LIBC_NAMESPACE_DECL {
namespace elfldltl {

// SymbolName represents an identifier to be looked up in a symbol table.  It's
// really just a string_view with a cache of the string's hash value(s).  The
// type is constexpr friendly and when used in a constexpr context with a
// string literal, it can precompute at compile time to optimize.
//
// The Lookup calls are just front-ends that take a SymbolInfo object and call
// its Lookup method (see below).
//
// Note that though this is a cheaply-copyable type, it's always best to pass
// it by mutable reference so its cache can be updated as needed (outside
// constexpr context).  Lookup has both const and non-const overloads, but the
// const overload has to recompute every time if the hash isn't already cached.
//
// ELF symbol names cannot contain NUL characters, so it's an invariant that
// SymbolName cannot contain embedded NULs (unlike std::string_view, which can).
// Construction and assignment enforce this by turning a std::string_view argument
// that contains embedded NULs into the empty string.
//
class SymbolName : public cpp::string_view {
 public:
  using cpp::string_view::string_view;

  LIBC_INLINE constexpr SymbolName() = default;

  LIBC_INLINE constexpr SymbolName(const SymbolName&) = default;

  // When constructing from a constant, precompute the hashes since it can be
  // done entirely in constexpr context.
  template <size_t N>
  LIBC_INLINE constexpr explicit(false) SymbolName(const char (&name)[N])
      : cpp::string_view(name),
        _compat_hash(compat_hash_string(*this)),
        _gnu_hash(gnu_hash_string(*this)) {}

  // This will precompute the hashes in constexpr context, see below.
  LIBC_INLINE constexpr explicit(false) SymbolName(cpp::string_view name) { *this = name; }

  LIBC_INLINE constexpr explicit(false) SymbolName(const char* name) { *this = name; }

  // Convenient constructor using a symbol table entry (see below).
  template <class SymbolInfo, class Sym>
  LIBC_INLINE constexpr SymbolName(const SymbolInfo& si, const Sym& sym) : SymbolName(si.string(sym.name)) {}

  LIBC_INLINE constexpr SymbolName& operator=(const SymbolName&) = default;

  LIBC_INLINE constexpr SymbolName& operator=(cpp::string_view name) {
    // No valid symbol will have an embedded NUL character, in which case just yield an empty
    // symbol.
    if (!name.empty() && name.find_first_of('\0') != cpp::string_view::npos) [[unlikely]] {
      name = {};
    }
    return change_name(name);
  }

  LIBC_INLINE constexpr SymbolName& operator=(const char* name) {
    // Implicit const char* -> std::string_view conversion makes it impossible
    // for there to be an embedded NUL, so no need to check that invariant.
    return change_name(name);
  }

  LIBC_INLINE constexpr uint32_t compat_hash() {
    if (_compat_hash == COMPAT_NO_HASH) {
      _compat_hash = compat_hash_string(*this);
    }
    return _compat_hash;
  }

  LIBC_INLINE constexpr uint32_t compat_hash() const { return SymbolName(*this).compat_hash(); }

  LIBC_INLINE constexpr uint32_t gnu_hash() {
    if (_gnu_hash == GNU_NO_HASH) {
      _gnu_hash = gnu_hash_string(*this);
    }
    return _gnu_hash;
  }

  LIBC_INLINE constexpr uint32_t gnu_hash() const { return SymbolName(*this).gnu_hash(); }

  template <class SymbolInfoType, typename Filter>
  LIBC_INLINE constexpr const SymbolInfoType::Sym* lookup(const SymbolInfoType& si, Filter&& filter) {
    // DT_GNU_HASH format is superior when available.  Modern systems should
    // default to --hash-style=gnu or --hash-style=both so it's available.
    if (auto gnu = si.gnu_hash()) {
      return si.lookup(*gnu, *this, gnu_hash(), cpp::forward<Filter>(filter));
    }

    // But it's easy enough to support the old format (--hash-style=sysv) too.
    if (auto compat = si.compat_hash()) {
      return si.lookup(*compat, *this, compat_hash(), cpp::forward<Filter>(filter));
    }

    return nullptr;
  }

  // A const object can't update its cache, but constexpr will already have it.
  template <class SymbolInfoType, typename Filter>
  LIBC_INLINE constexpr const SymbolInfoType::Sym* lookup(const SymbolInfoType& si, Filter&& filter) const {
    // The copy is mutable in case we don't already have cached hash values.
    return SymbolName(*this).lookup(si, cpp::forward<Filter>(filter));
  }

  template <class SymbolInfoType>
  LIBC_INLINE constexpr auto lookup(const SymbolInfoType& si) {
    return lookup(si, SymbolInfoType::defined_symbol);
  }

  template <class SymbolInfoType>
  LIBC_INLINE constexpr auto lookup(const SymbolInfoType& si) const {
    return lookup(si, SymbolInfoType::DefinedSymbol);
  }

 private:
  using HashStringFn = uint32_t(cpp::string_view);

  // Precompute only in constexpr.
  template <HashStringFn& Hash, uint32_t NoHash>
  LIBC_INLINE static constexpr uint32_t initial_hash(cpp::string_view name) {
    if consteval {
      return Hash(name);
    } else {
      return NoHash;
    }
  }

  LIBC_INLINE constexpr SymbolName& change_name(cpp::string_view name) {
    cpp::string_view::operator=(name);
    _compat_hash = initial_hash<compat_hash_string, COMPAT_NO_HASH>(name);
    _gnu_hash = initial_hash<gnu_hash_string, GNU_NO_HASH>(name);
    return *this;
  }

  uint32_t _compat_hash = initial_hash<compat_hash_string, COMPAT_NO_HASH>(*this);
  uint32_t _gnu_hash = initial_hash<gnu_hash_string, GNU_NO_HASH>(*this);
};

// This type can be used as a constructor tag to zero-construct an object whose
// default constructor would otherwise not be zero initializable. This can
// allow an object to be placed in bss. See
// `SymbolInfo::SymbolInfo(LinkerZeroInitialized)` for more.
struct LinkerZeroInitialized {};
LIBC_INLINE_VAR constexpr LinkerZeroInitialized LINKER_ZERO_INITIALIZED{};

// The elfldltl::GnuHash (<lib/elfldltl/gnu-hash.h>) and elfldltl::CompatHash
// (<lib/elfldltl/compat-hash.h>) classes are used by elfldltl::SymbolInfo,
// below.  They both conform to the same template API.  A hash table yields a
// std::forward_range of hash buckets for enumeration: each bucket holds a set
// of symbols with equivalent hash values.  Each hash bucket is itself a
// std::forward_range of uint32_t indices into the symbol table.
template <typename T>
concept SymbolHashBucketApi =         //
    cpp::ranges::forward_range<T> &&  //
    cpp::same_as<uint32_t, cpp::ranges::range_value_t<T>>;

template <typename T>
concept SymbolHashAllBucketsApi =     //
    cpp::ranges::forward_range<T> &&  //
    SymbolHashBucketApi<cpp::ranges::range_value_t<T>>;

template <typename T, typename RawElement>
concept SymbolHashTableApi =
    // The hash table object is constructed from validated raw file data: a
    // span<Word> for DT_HASH; a span<Addr> for DT_GNU_HASH.
    cpp::constructible_from<T, cpp::span<const RawElement>> &&  //
    requires(const T& table) {
      // Valid() returns true if the raw table is usable: it's safe to pass it
      // to the constructor.
      { T::valid(cpp::span<const RawElement>{}) } -> cpp::same_as<bool>;

      // symtab_size() computes the maximum size of the symbol table.  This is
      // not normally needed for plain lookups; it may be costly.
      { table.symtab_size() } -> cpp::same_as<uint32_t>;

      // Bucket(hash) returns a hash bucket object (a range of symtab indices).
      // It returns an empty range if no buckets contain that hash value.  This
      // is used for looking up symbols by elfldltl::SymbolName (hashed name).
      { table.bucket(uint32_t{}) } -> SymbolHashBucketApi;

      // AllBuckets() returns a range of hash bucket objects.
      // This is used only for enumeration, not lookup.
      { table.all_buckets() } -> SymbolHashAllBucketsApi;
    };

// A few SymbolInfo methods take a bool(const Sym&) callable.
template <typename T, class Sym>
concept SymbolFilterApi = cpp::invocable<T, const Sym&> &&  //
                          cpp::same_as<bool, cpp::invoke_result_t<T, const Sym&>>;

// This represents all the dynamic symbol table information for one ELF file.
// It's primarily used for hash table lookup via SymbolName::Lookup, but can
// also be used to enumerate the symbol table or the hash tables.  It holds
// non-owning pointers into target data normally found in the RODATA segment.
template <ElfApi ElfLayout, class AbiTraits = LocalAbiTraits>
class SymbolInfo {
 public:
  using Elf = ElfLayout;
  using Word = Elf::Word;
  using Addr = Elf::Addr;
  using size_type = Elf::size_type;
  using Sym = Elf::Sym;

  using CompatHash = LIBC_NAMESPACE::elfldltl::CompatHash<Elf>;  // compat-hash.h
  using GnuHash = LIBC_NAMESPACE::elfldltl::GnuHash<Elf>;        // gnu-hash.h
  static_assert(SymbolHashTableApi<CompatHash, Word>);
  static_assert(SymbolHashTableApi<GnuHash, Addr>);

  template <typename T>
  static LIBC_INLINE_VAR constexpr bool IS_HASH_TABLE = cpp::same_as<T, CompatHash> || cpp::same_as<T, GnuHash>;

  static LIBC_INLINE_VAR constexpr bool LOCAL = AbiPtr<Addr, Elf, AbiTraits>::LOCAL;

  LIBC_INLINE constexpr SymbolInfo() = default;

  // This constructor can be used to zero-initialize a SymbolInfo object.
  // This can be useful for performance reasons. Note, a SymbolInfo object in
  // this state must never be used until `InitLinkerZeroInitialized` has been
  // called.
  LIBC_INLINE constexpr explicit SymbolInfo(LinkerZeroInitialized) : _strtab{} {}

  LIBC_INLINE constexpr void init_linker_zero_initialized() { _strtab = empty_strtab(); }

  // This is the degenerate (always true) filter predicate for Lookup.
  LIBC_INLINE static constexpr bool any_symbol(const Sym& sym) { return true; }

  // This is the default filter predicate for Lookup to match defined symbols.
  LIBC_INLINE static constexpr bool defined_symbol(const Sym& sym) {
    if (sym.shndx != 0) {
      switch (sym.type()) {
        case ElfSymType::kNoType:
        case ElfSymType::kObject:
        case ElfSymType::kFunc:
        case ElfSymType::kCommon:
        case ElfSymType::kTls:
        case ElfSymType::kIfunc:
          return true;
        default:
          break;
      }
    }
    return false;
  }

  // Look up a symbol in one of the hash tables.  The filter is a predicate to
  // accept or reject symbols before name matching.  This takes a SymbolName to
  // enforce the invariant that there are no embedded NUL characters.  Its hash
  // fields are not used.
  template <class HashTable>
    requires(IS_HASH_TABLE<HashTable>)
  LIBC_INLINE constexpr const Sym* lookup(const HashTable& table, const SymbolName& name, uint32_t hash,
                              SymbolFilterApi<Sym> auto&& filter = defined_symbol) const {
    if (name.empty() || name.size() >= strtab().size()) [[unlikely]] {
      return nullptr;
    }
    for (uint32_t symndx : table.bucket(hash)) {
      if (symndx >= _symtab.size()) [[unlikely]] {
        // TODO(mcgrathr): diag for bad hash table
        break;
      }
      if (const Sym& sym = _symtab[symndx]; cpp::invoke(filter, sym)) {
        if (sym.name >= _strtab.size()) [[unlikely]] {
          // TODO(mcgrathr): diag for bad st_name
          continue;
        }
        if (strtab().size() - name.size() > sym.name &&  //
            strtab()[sym.name + name.size()] == '\0' &&
            strtab().substr(sym.name, name.size()) == name) {
          return &sym;
        }
      }
    }
    return nullptr;
  }

  // Find the "best" public symbol to describe the given address in the module.
  // Returns nullptr if no suitable symbol was found, or else a pointer into
  // symtab() to an element whose value..size range contains vaddr.
  LIBC_INLINE constexpr const Sym* lookup_vaddr(size_type vaddr) const {
    // The symbols are not ordered by st_value, so this must do an exhaustive
    // search of every symbol to find the best one.
    const Sym* best = nullptr;
    on_symbols([vaddr, &best](const Sym& sym) {
      if (sym.has_vaddr() && sym.is_public() && vaddr >= sym.value &&
          // It's a public symbol and its vaddr is not below the target.
          ((sym.shndx == 0 || sym.size == 0)
               // PLT entries (SHN_UNDEF) and sizeless symbols (assembly
               // labels) must match the vaddr exactly.
               ? (vaddr == sym.value)
               // Other symbols match if the vaddr fits within the size.
               : (vaddr - sym.value < sym.size)) &&
          // It's a match, so it's the best so far either if it's the first
          // match or if it's better than the best so far.  It's a better match
          // than another symbol whose vaddr is lower.  So an exact match for a
          // sizeless label inside a larger function wins.
          (!best || best->value < sym.value)) {
        best = &sym;
      }
      return true;
    });
    return best;
  }

  // This returns a std::forward_range of const Sym& elements enumerating all
  // the symbols referenced by the hash table.
  template <class HashTable>
    requires(IS_HASH_TABLE<HashTable>)
  LIBC_INLINE constexpr auto hashed_symbols(const HashTable& table) const {
    return cpp::views::transform(
        cpp::views::join(table.all_buckets()),    // Flatten buckets together.
        [this](uint32_t symndx) -> const Sym& {  // Map index to const Sym&.
          if (symndx >= _symtab.size()) [[unlikely]] {
            // If the hash table yields an invalid index, just replace it
            // with 0, which is always a valid index in any valid symtab.
            symndx = 0;
          }
          return _symtab[symndx];
        });
  }

  // This enumerates all the symbols referenced by the hash table (if present).
  // It returns false as soon as the callback returns false, otherwise true.
  template <SymbolFilterApi<Sym> F>
    requires LOCAL
  LIBC_INLINE constexpr bool on_symbols(F&& f) const {
    if (auto hash = gnu_hash()) {
      return cpp::ranges::all_of(hashed_symbols(*hash), cpp::forward<F>(f));
    }
    if (auto hash = compat_hash()) {
      return cpp::ranges::all_of(hashed_symbols(*hash), cpp::forward<F>(f));
    }
    return true;
  }

  // Fetch the raw string table.
  LIBC_INLINE constexpr cpp::string_view strtab() const { return _strtab; }

  // Fetch a NUL-terminated string from the string table by offset,
  // e.g. as stored in st_name or DT_SONAME.
  LIBC_INLINE constexpr const char* string(size_t offset) const {
    if (strtab().size() > 0 && offset < strtab().size() - 1) [[likely]] {
      return strtab().data() + offset;
    }
    return "";
  }

  // Fetch the raw symbol table.  Note this size may be an upper bound.  It's
  // all valid memory to read, but there might be garbage data past the last
  // actual valid symbol table index.
  LIBC_INLINE constexpr cpp::span<const Sym> symtab() const { return _symtab; }

  // Fetch the symbol table and try to reduce its apparent size to its real
  // size or at least a better approximation.  This provides no guarantee that
  // the size will be smaller than the raw symtab() size, but does a bit more
  // work to try to ensure it.  If using only indices that are presumed to be
  // valid, such as those in relocation entries, just use symtab() instead.
  // This is better for blind enumeration.
  LIBC_INLINE cpp::span<const Sym> safe_symtab() const { return _symtab.subspan(0, safe_symtab_size()); }

  // Return the CompatHash object (see compat-hash.h) if DT_HASH is valid.
  LIBC_INLINE constexpr cpp::optional<CompatHash> compat_hash() const
    requires LOCAL
  {
    if (CompatHash::valid(_compat_hash)) {
      return CompatHash(_compat_hash);
    }
    return {};
  }

  // Return the GnuHash object (see gnu-hash.h) if DT_GNU_HASH is valid.
  LIBC_INLINE constexpr cpp::optional<GnuHash> gnu_hash() const
    requires LOCAL
  {
    if (GnuHash::valid(_gnu_hash)) {
      return GnuHash(_gnu_hash);
    }
    return {};
  }

  LIBC_INLINE constexpr cpp::string_view soname() const {
    if (_soname != 0) {
      return string(_soname);
    }
    return {};
  }

  // Return the DT_FLAGS bits.
  LIBC_INLINE constexpr size_type flags() const { return _flags; }

  // Return the DT_FLAGS_1 bits.
  LIBC_INLINE constexpr size_type flags1() const { return _flags1; }

  // Install data for the various tables.  These return *this so they can be
  // called in fluent style, e.g. in a constexpr initializer.

  LIBC_INLINE constexpr SymbolInfo& set_strtab(cpp::string_view strtab) {
    if (strtab.empty() || strtab.back() != '\0') {
      // Invalid string table has no NUL terminator; don't use it at all.
      strtab = empty_strtab();
    }
    _strtab = strtab;
    return *this;
  }

  LIBC_INLINE constexpr SymbolInfo& set_strtab_as_span(cpp::span<const char> strtab) {
    return set_strtab({strtab.data(), strtab.size()});
  }

  LIBC_INLINE constexpr SymbolInfo& set_symtab(cpp::span<const Sym> symtab) {
    _symtab = symtab;
    return *this;
  }

  LIBC_INLINE constexpr SymbolInfo& set_compat_hash(cpp::span<const Word> table) {
    _compat_hash = table;
    return *this;
  }

  LIBC_INLINE constexpr SymbolInfo& set_gnu_hash(cpp::span<const Addr> table) {
    _gnu_hash = table;
    return *this;
  }

  LIBC_INLINE constexpr SymbolInfo& set_soname(size_type soname) {
    _soname = soname;
    return *this;
  }

  LIBC_INLINE constexpr SymbolInfo& set_flags(size_type flags) {
    _flags = flags;
    return *this;
  }

  LIBC_INLINE constexpr SymbolInfo& set_flags1(size_type flags1) {
    _flags1 = flags1;
    return *this;
  }

 private:
  template <typename T>
  using Span = AbiSpan<const T, cpp::dynamic_extent, Elf, AbiTraits>;

  // In directly-usable instantiations, ensure that the empty state is
  // guaranteed NUL terminated.  In remoting instantiations, the values will
  // always be reset from known-valid local instantiations so the zero-length
  // view will never be used.
  LIBC_INLINE static constexpr AbiStringView<Elf, AbiTraits> empty_strtab() {
    AbiStringView<Elf, AbiTraits> empty;
    if constexpr (cpp::constructible_from<AbiStringView<Elf, AbiTraits>, cpp::string_view>) {
      using namespace cpp::literals;
      empty = "\0"sv;
    }
    return empty;
  }

  LIBC_INLINE size_type safe_symtab_size() const {
    if (_symtab.empty()) {
      return 0;
    }

    // The old format makes it very cheap to detect, so prefer that.
    if (CompatHash::valid(_compat_hash)) {
      size_type hash_max = CompatHash(_compat_hash).symtab_size();
      return cpp::min(_symtab.size(), hash_max);
    }

    // The DT_GNU_HASH format has to be fully scanned to determine the size.
    if (GnuHash::valid(_gnu_hash)) {
      size_type hash_max = GnuHash(_gnu_hash).symtab_size();
      return cpp::min(_symtab.size(), hash_max);
    }

    // With neither format available, there is no way to know the constraint
    // directly.  DT_STRTAB is usually right after, so that might be an upper
    // bound, but that's only a (likely) heuristic and not guaranteed.
    auto base = reinterpret_cast<const char*>(_symtab.data());
    auto limit = reinterpret_cast<const char*>(_symtab.data() + _symtab.size());
    if (base < _strtab.data() && limit > _strtab.data()) {
      return static_cast<size_type>(_strtab.data() - base) / sizeof(Sym);
    }

    // Worst case, there might still be some garbage entries at the end.  We
    // could scan through them all looking for invalid data (st_name out of
    // bounds, unsupported st_info bits, etc.), but that seems excessive.
    return _symtab.size();
  }

  AbiStringView<Elf, AbiTraits> _strtab = empty_strtab();
  Span<Sym> _symtab;
  Span<Word> _compat_hash;
  Span<Addr> _gnu_hash;
  Addr _soname = 0;
  Addr _flags = 0;   // DT_FLAGS
  Addr _flags1 = 0;  // DT_FLAGS_1

 public:
  // <lib/ld/remote-abi-transcriber.h> introspection API.  These aliases must
  // be public, but can't be defined lexically before the private: section that
  // declares the members; so this special public: section is at the end.

  using AbiLocal = SymbolInfo<Elf, LocalAbiTraits>;

  template <template <class...> class Template>
  using AbiBases = Template<>;

  template <template <auto...> class Template>
  using AbiMembers = Template<&SymbolInfo::_strtab, &SymbolInfo::_symtab, &SymbolInfo::_compat_hash,
                              &SymbolInfo::_gnu_hash, &SymbolInfo::_soname, &SymbolInfo::_flags,
                              &SymbolInfo::_flags1>;
};

// This constructs a SymbolInfo that just contains a single undefined symbol.
// It can be used with a resolver function (see link.h and resolve.h).
template <ElfApi Elf>
class SymbolInfoForSingleLookup : public SymbolInfo<Elf> {
 public:
  using typename SymbolInfo<Elf>::Sym;

  LIBC_INLINE constexpr SymbolInfoForSingleLookup() = default;

  LIBC_INLINE constexpr SymbolInfoForSingleLookup(const SymbolInfoForSingleLookup&) = default;

  LIBC_INLINE explicit constexpr SymbolInfoForSingleLookup(const char* name,
                                               ElfSymType type = ElfSymType::kNoType,
                                               ElfSymBind bind = ElfSymBind::kGlobal)
      : _symbol{.info = Sym::make_info(bind, type)} {
    this->set_strtab({name, cpp::string_view{name}.size() + 1});
    this->set_symtab(cpp::span{&_symbol, 1});
  }

  LIBC_INLINE const Sym& symbol() const { return _symbol; }

 private:
  Sym _symbol;
};

}  // namespace elfldltl
} // namespace LIBC_NAMESPACE_DECL

#endif // LLVM_LIBC_SRC___SUPPORT_ELFLDLTL_SYMBOL_H
