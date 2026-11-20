//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_LIBC_SRC___SUPPORT_ELFLDLTL_INIT_FINI_H
#define LLVM_LIBC_SRC___SUPPORT_ELFLDLTL_INIT_FINI_H

#include "src/__support/macros/attributes.h"
#include "src/__support/macros/config.h"
#include "src/__support/libc_assert.h"
#include "src/__support/CPP/concepts.h"
#include "src/__support/CPP/iterator.h"
#include "src/__support/CPP/optional.h"
#include "src/__support/CPP/ranges.h"
#include "src/__support/CPP/span.h"
#include "src/__support/CPP/type_traits.h"
#include "src/__support/CPP/utility.h"

#include "src/__support/elfldltl/abi-ptr.h"
#include "src/__support/elfldltl/abi-span.h"
#include "src/__support/elfldltl/internal/init-fini.h"
#include "src/__support/elfldltl/layout.h"

// elfldltl::InitFiniInfo represents the information about either initializers
// or finalizers for one ELF module.  Two separate InitFiniInfo objects are
// used for a module's initializers and finalizers.  (An initializers list
// might not be needed after loading, while finalizer info must be stored.)
//
// This is normally populated by a call to elfldltl::DecodeDynamic using an
// elfldltl::DynamicInitObserver or elfldltl::DynamicFiniObserver observer.
//
// The various `*init()` and `*fini()` methods provide provide general ordered
// access to the function addresses in each list via random_access_range
// objects.  The correct method should be used for each kind of list to get the
// appropriate ordering of elements.
//
// When dealing with the lists, the caller must indicate whether the ELF
// segment data (i.e. where DT_INIT_ARRAY / DT_FINI_ARRAY would point) has
// already had relocations applied or not.  Because of the need to support the
// legacy DT_INIT / DT_FINI encoding, the runtime load bias must always be
// supplied to the complete runtime address list even when relocations have
// already applied.

namespace LIBC_NAMESPACE_DECL {
namespace elfldltl {

// A module initializer or finalizer function usually has type void().  The
// function pointers emitted into the special section by the compiler don't
// usually get wrapped by -fsanitize=cfi, so their signatures can't be checked.
//
// If a different protocol of arguments passed to each function is needed, the
// template alias produces function type with the CFI-disabling attribute.  If
// CFI checking on the pointers is appropriate, just use `void(Args...)` as is.
//
// Non-void return types can be used with the range-based interfaces, though
// the convenience methods for calling a list in order all just ignore any
// return values.
template <typename... Args>
using InitFiniFunctionWithArgs = void(Args...) [[clang::cfi_unchecked_callee]];
using InitFiniFunction = InitFiniFunctionWithArgs<>;

// The common view of an init or fini range is just a flat range of addresses /
// function pointers.  It's a random_access_range but not a contiguous_range.
template <class Range, typename FnPtr = uintptr_t>
concept InitFiniRangeApi = cpp::ranges::random_access_range<Range> &&
                           cpp::convertible_to<cpp::ranges::range_value_t<Range>, FnPtr>;

// A helper concept: `InvocableAs<T, F>` is `std::invocable<T, Args...>` for
// the argument signature of F.
template <typename T, typename F>
concept InvocableAs =
    internal::SignatureOf<F>::template Arguments<internal::InvocableOn<T>::template type>::value;

// Another helper concept: `InvocableAsR<T, F>` is like `InvocableAs<T, F>`,
// but also requires that the return value be convertible to the return type
// of F, as for `std::is_invocable_r`.  Unlike `std::is_invocable_r`, if F
// returns void then T must return void too, rather than having its return
// value silently ignored.
template <typename T, typename F>
concept InvocableAsR =
    internal::SignatureOf<F>::template Invoke<internal::InvocableROn<T>::template type>::value;

// A "callable" view of an init or fini range for a given function type F is
// both a view of the range as F* and also itself callable with the same
// arguments as a function of type F to iterate over the range calling each
// with the same arguments.  While it's valid for F to have a non-void return
// type, calling the range object itself as a function always ignores all the
// return values and returns void.
template <class Range, typename F = InitFiniFunction>
concept InitFiniCallableApi =
    // std::ranges::transform_view doesn't preserve the random-access category,
    // only the bidirectional category.
    cpp::ranges::bidirectional_range<Range> &&
    cpp::convertible_to<cpp::ranges::range_value_t<Range>, F*> && InvocableAs<Range, F>;

// The InitFiniInfo object's basic functionality is to produce a range that
// meets the InitFiniRawRangeApi<Elf::size_type> contract.  Each element of the
// range is a pair of address and "relocated" flag.  The flag indicates whether
// that address is a plain "file relative" (a la elfldltl::FileAddress) address
// (unrelocated) that needs a load bias added, or has already been adjusted to
// an absolute runtime address.
template <class Range, typename Address = uintptr_t>
concept InitFiniRawRangeApi = InitFiniRangeApi<Range, cpp::pair<Address, bool>>;

// This turns a "raw" init or fini range (of {address, bool} pairs) into a
// range of plain addresses with the bias applied where appropriate.  If the
// bias is zero, then this is effectively the same as std::views::keys(range).
template <cpp::unsigned_integral Address, InitFiniRawRangeApi<Address> Range>
LIBC_INLINE constexpr InitFiniRangeApi<Address> auto relocated_init_fini_range(  //
    Range&& range, Address bias) {
  auto relocate = [bias](cpp::pair<Address, bool> elt) -> Address {
    auto [addr, relocated] = elt;
    return relocated ? addr : addr + bias;
  };
  return cpp::views::transform(cpp::forward<Range>(range), relocate);
}

// Convert a range of any other InvocableAs<F> into that same range, but also
// itself callable like F.
template <typename F, cpp::ranges::input_range R>
  requires InvocableAs<cpp::ranges::range_value_t<R>, F>
[[nodiscard]] LIBC_INLINE static constexpr cpp::ranges::input_range auto callable_as(R&& range) {
  return internal::CallableRange<F, R>{cpp::forward<R>(range)};
}

// Convert the range of absolute address values as from init() / fini() into
// a range of F* that's also itself callable like F.
template <typename F, InitFiniRangeApi<uintptr_t> R>
  requires cpp::is_function_v<F>
[[nodiscard]] LIBC_INLINE static constexpr InitFiniCallableApi<F> auto callable_as(R&& range) {
  constexpr auto CAST = [](uintptr_t fnptr) { return reinterpret_cast<F*>(fnptr); };
  return callable_as<F>(cpp::views::transform(cpp::forward<R>(range), CAST));
}

// The object itself is a very small and cheaply-copied container (a span plus
// another word) with stable ABI (see <lib/elfldltl/abi-ptr.h> for details).
template <ElfApi Elf = Elf<>,
          AbiPtrTraitsApi<const typename Elf::Addr, Elf> AbiTraits = LocalAbiTraits>
struct InitFiniInfo {
 public:
  using Addr = Elf::Addr;
  using size_type = Elf::size_type;

  // The DT_INIT_ARRAY / DT_FINI_ARRAY looks like this in memory.
  using Array = cpp::span<const Addr>;

  // When true, it's actually usable directly in memory.  Otherwise, this is
  // just a container giving the bounds of the array residing elsewhere.
  static LIBC_INLINE_VAR constexpr bool LOCAL = AbiPtrLocalTraitsApi<AbiTraits, const Addr, Elf>;

  LIBC_INLINE constexpr InitFiniInfo() = default;
  LIBC_INLINE constexpr InitFiniInfo(const InitFiniInfo&) = default;

  // InitFiniInfo can be default-constructed and then set_* called, or it can
  // be explicitly constructed from an array with no legacy singleton.
  LIBC_INLINE constexpr explicit InitFiniInfo(Array array) : _array{array} {
    static_assert(InitFiniRangeApi<Array, Addr>);
    static_assert(cpp::default_initializable<InitFiniInfo>);
    static_assert(cpp::copyable<InitFiniInfo>);
  }

  LIBC_INLINE constexpr InitFiniInfo& operator=(const InitFiniInfo&) = default;

  // An array of function pointers, in the .init_array or .fini_array section,
  // which is normally part of the RELRO segment.  So the pointers here are
  // unrelocated in the file, but dynamic relocation records apply simple
  // fixup.  As this points directly into the load image in the Memory object,
  // if that image is being relocated in place, then these values will be
  // absolute function pointers after relocation.  If the original file data
  // (or the load image before relocation) is being read, the these addresses
  // need the load bias added.
  LIBC_INLINE constexpr Array array() const { return _array; }

  // A single function pointer, from the legacy DT_INIT or DT_FINI entry.  This
  // is not contiguous with the array and is stored separately in the ELF
  // headers where no relocation records apply.  So this address always needs
  // the load bias added to yield a runtime function pointer.
  LIBC_INLINE constexpr cpp::optional<Addr> legacy() const {
    if (_legacy != 0) {
      return _legacy;
    }
    return cpp::nullopt;
  }

  LIBC_INLINE constexpr InitFiniInfo& set_array(Array array) {
    _array = array;
    return *this;
  }

  LIBC_INLINE constexpr InitFiniInfo& set_legacy(Addr legacy) {
    _legacy = legacy;
    return *this;
  }

  // Return the number of function pointers present.
  LIBC_INLINE constexpr Array::size_type size() const { return _array.size() + (_legacy != 0 ? 1 : 0); }

  LIBC_INLINE constexpr bool empty() const { return size() == 0; }

  // When using local pointers, the methods returning InitFiniRangeApi objects
  // are available.  The raw ranges are just the data as it sits in memory,
  // plus the flag distinguishing the unrelocated single legacy entry from the
  // (usually) relocated array entries.  The other adapters turn these into a
  // simple uniform range of relocated addresses, and can also treat those as
  // local function pointers.  Returned range objects and their iterators are
  // self-contained and not tied to the lifetime of this InitFiniInfo object.
  // All are fairly small, copyable objects like InitFiniInfo self, that all
  // copy the same unowned array().data() pointer.

  // Return a range of {address, bool} pairs for initializer functions to call;
  // the bool in each pair says whether the load bias has already been applied.
  LIBC_INLINE constexpr InitFiniRawRangeApi<Addr> auto raw_init(bool relocated = true) const
    requires LOCAL
  {
    Iterator begin, end;
    begin.array = end.array = _array;
    begin.legacy = end.legacy = _legacy;
    begin.relocated = end.relocated = relocated;
    begin.idx = 0;
    end.idx = end.size();
    return cpp::ranges::subrange{begin, end};
  }

  // The same, but reversed for finalizer calls.
  LIBC_INLINE constexpr InitFiniRawRangeApi<Addr> auto raw_fini(bool relocated = true) const
    requires LOCAL
  {
    return cpp::views::reverse(raw_init(relocated));
  }

  // Return a range of addresses, all with the bias applied.  If the relocated
  // flag is true, then DT_INIT_ARRAY / DT_FINI_ARRAY elements already have the
  // bias applied (but a legacy DT_INIT / DT_FINI may still need it).
  LIBC_INLINE constexpr InitFiniRangeApi<size_type> auto init(size_type bias, bool relocated = true) const
    requires LOCAL
  {
    return relocated_init_fini_range(raw_init(relocated), bias);
  }

  // The same, but reversed for finalizer calls.
  LIBC_INLINE constexpr InitFiniRangeApi<size_type> auto fini(size_type bias, bool relocated = true) const
    requires LOCAL
  {
    return cpp::views::reverse(init(bias, relocated));
  }

  // Like init(), but each address taken as the F* function pointer type.  The
  // return object is both a range of pointer values (InitFiniRangeApi<F*>) and
  // can itself be called with the same arguments as F to call each in turn.
  template <typename F = InitFiniFunction>
    requires LOCAL && cpp::is_function_v<F>
  [[nodiscard]] LIBC_INLINE constexpr InitFiniCallableApi<F> auto callable_init(  //
      size_type bias, bool relocated = true) const {
    return callable_as<F>(init(bias, relocated));
  }

  // The same, but reversed for finalizer calls.
  template <typename F = InitFiniFunction>
    requires LOCAL && cpp::is_function_v<F>
  [[nodiscard]] LIBC_INLINE constexpr InitFiniCallableApi<F> auto callable_fini(  //
      size_type bias, bool relocated = true) const {
    return callable_as<F>(fini(bias, relocated));
  }

  // The load bias is moot when relocated and no legacy DT_INIT / DT_FINI can
  // be set.  These no-argument versions must only be used when it's a known
  // invariant that legacy() would definitely return std::nullopt.  They are
  // provided in case environments with such invariants find it convenient not
  // to plumb through the load bias at all.

  LIBC_INLINE constexpr InitFiniRangeApi<size_type> auto init_no_legacy() const
    requires LOCAL
  {
    LIBC_ASSERT(_legacy == 0);
    return init(0);
  }

  LIBC_INLINE constexpr InitFiniRangeApi<size_type> auto fini_no_legacy() const
    requires LOCAL
  {
    LIBC_ASSERT(_legacy == 0);
    return fini(0);
  }

  template <typename F = InitFiniFunction>
    requires LOCAL && cpp::is_function_v<F>
  [[nodiscard]] LIBC_INLINE constexpr InitFiniCallableApi<F> auto callable_init_no_legacy() const {
    return callable_as<F>(init_no_legacy());
  }

  template <typename F = InitFiniFunction>
    requires LOCAL && cpp::is_function_v<F>
  [[nodiscard]] LIBC_INLINE constexpr InitFiniCallableApi<F> auto callable_fini_no_legacy() const {
    return callable_as<F>(fini_no_legacy());
  }

 private:
  // This iterates in init order: legacy first, then array in memory order.
  // The std::ranges::reverse_view adapter produces fini order.
  class Iterator {
   public:
    using difference_type = Array::iterator::difference_type;
    using value_type = cpp::pair<Addr, bool>;
    using iterator_concept = cpp::random_access_iterator_tag;

    LIBC_INLINE constexpr value_type operator*() const {
      auto i = idx;
      if (legacy != 0) {
        if (i == 0) {
          return {legacy, false};
        }
        --i;
      }
      return {array[i], relocated};
    }

    LIBC_INLINE constexpr value_type operator[](difference_type n) const { return *(*this + n); }

    LIBC_INLINE constexpr auto operator<=>(const Iterator& other) const {
      assert_other_is_brother(other);
      return idx <=> other.idx;
    }

    LIBC_INLINE constexpr bool operator==(const Iterator& other) const {
      assert_other_is_brother(other);
      return idx == other.idx;
    }

    LIBC_INLINE constexpr Iterator& operator+=(difference_type n) {
      LIBC_ASSERT(n < 0 ? (static_cast<difference_type>(idx) >= -n)
                   : (static_cast<difference_type>(size() - idx) >= n));
      idx += n;
      return *this;
    }

    LIBC_INLINE constexpr Iterator& operator-=(difference_type n) {
      *this += -n;
      return *this;
    }

    LIBC_INLINE constexpr Iterator& operator++() {  // prefix
      *this += 1;
      return *this;
    }

    LIBC_INLINE constexpr Iterator operator++(int) {  // postfix
      auto it = *this;
      ++*this;
      return it;
    }

    LIBC_INLINE constexpr Iterator& operator--() {  // prefix
      *this -= 1;
      return *this;
    }

    LIBC_INLINE constexpr Iterator operator--(int) {  // postfix
      auto it = *this;
      --*this;
      return it;
    }

    LIBC_INLINE constexpr Iterator operator+(difference_type n) const { return Iterator{*this} += n; }

    friend LIBC_INLINE constexpr Iterator operator+(difference_type n, Iterator it) { return it += n; }

    LIBC_INLINE constexpr Iterator operator-(difference_type n) const { return Iterator{*this} -= n; }

    LIBC_INLINE constexpr difference_type operator-(const Iterator& it) const {
      assert_other_is_brother(it);
      return static_cast<difference_type>(idx - it.idx);
    }

   private:
    friend InitFiniInfo;

    LIBC_INLINE constexpr Array::size_type size() const { return array.size() + (legacy != 0 ? 1 : 0); }

    LIBC_INLINE constexpr void assert_other_is_brother(const Iterator& other) const {
      LIBC_ASSERT(array.data() == other.array.data());
      LIBC_ASSERT(array.size() == other.array.size());
      LIBC_ASSERT(legacy == other.legacy);
      LIBC_ASSERT(relocated == other.relocated);
    }

    Array array;
    Array::size_type idx = 0;
    Addr legacy = 0;
    bool relocated = false;
  };
  AbiSpan<const Addr, cpp::dynamic_extent, Elf, AbiTraits> _array;
  Addr _legacy = 0;

 public:
  // <lib/ld/remote-abi-transcriber.h> introspection API.  These aliases must
  // be public, but can't be defined lexically before the private: section that
  // declares the members; so this special public: section is at the end.

  using AbiLocal = InitFiniInfo<Elf, LocalAbiTraits>;

  template <template <class...> class Template>
  using AbiBases = Template<>;

  template <template <auto...> class Template>
  using AbiMembers = Template<&InitFiniInfo::_array, &InitFiniInfo::_legacy>;
};

}  // namespace elfldltl
} // namespace LIBC_NAMESPACE_DECL

#endif // LLVM_LIBC_SRC___SUPPORT_ELFLDLTL_INIT_FINI_H
