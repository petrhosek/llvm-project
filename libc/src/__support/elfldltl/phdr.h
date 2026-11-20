//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_LIBC_SRC___SUPPORT_ELFLDLTL_PHDR_H
#define LLVM_LIBC_SRC___SUPPORT_ELFLDLTL_PHDR_H

#include "src/__support/macros/attributes.h"
#include "src/__support/macros/config.h"
#include "src/__support/CPP/algorithm.h"
#include "src/__support/CPP/bit.h"
#include "src/__support/libc_assert.h"
#include "src/__support/CPP/concepts.h"
#include "src/__support/CPP/limits.h"
#include "src/__support/CPP/optional.h"
#include "src/__support/CPP/span.h"
#include "src/__support/CPP/string_view.h"
#include "src/__support/CPP/type_traits.h"
#include "src/__support/CPP/utility.h"
#include "src/__support/CPP/functional.h"

#include "src/__support/elfldltl/constants.h"
#include "src/__support/elfldltl/diagnostics.h"
#include "src/__support/elfldltl/internal/no_unique_address.h"
#include "src/__support/elfldltl/internal/phdr-error.h"
#include "src/__support/elfldltl/layout.h"
#include "src/__support/elfldltl/memory.h"

namespace LIBC_NAMESPACE_DECL {
namespace elfldltl {

// This is used as a template template parameter in load.h (which see).
template <ElfApi Elf>
using PhdrFromElf = Elf::Phdr;

// Read program headers from an ELF file using the File API (see memory.h),
// given its file header (Ehdr) already read and validated.
//
// This takes a Diagnostics object (see diagnostics.h) and a File object (see
// memory.h) by reference.  It ultimately calls `file.ReadArrayFromFile<Phdr>`
// and returns that value if all goes well.  The Allocator argument is just
// forwarded to File::ReadArrayFromFile; see memory.h for API details.
//
// All the template parameters are normally deduced, including the Elf layout
// to use based on the Ehdr type used for the last argument.  This is a
// captureless lambda rather than a template function so that it can be used as
// a non-type template parameter to WithLoadHeadersFromFile (see load.h).
LIBC_INLINE_VAR constexpr auto READ_PHDRS_FROM_FILE =
    []<class Diagnostics, class Ehdr,
       ReadArrayFromFileAllocator<typename Ehdr::ElfLayout::Phdr, uint32_t> Allocator>(
        Diagnostics& diagnostics,
        CanReadArrayFromFile<typename Ehdr::ElfLayout::Phdr, Allocator,
                             typename Ehdr::ElfLayout::size_type> auto& file,
        Allocator&& allocator, const Ehdr& ehdr) {
      using namespace cpp::literals::string_view_literals;

      using Elf = Ehdr::ElfLayout;
      using size_type = Elf::size_type;
      using Phdr = Elf::Phdr;
      using Shdr = Elf::Shdr;

      const size_type phoff = ehdr.phoff;
      auto read_phdrs = [&](size_t phnum) {
        auto result = file.template read_array_from_file<Phdr>(  //
            phoff, cpp::forward<Allocator>(allocator), phnum);
        if (!result) {
          diagnostics.format_error("cannot read program headers from ELF file"sv, FileOffset{phoff});
        }
        return result;
      };
      using Result = cpp::decay_t<decltype(read_phdrs(0).value())>;
      using OptionalResult = cpp::optional<Result>;
      static_assert(cpp::same_as<OptionalResult, decltype(read_phdrs(0))>);

      // An empty phdr table is not an error, just an empty result.
      if (ehdr.phnum == 0) [[unlikely]] {
        return OptionalResult(Result());
      }

      // Validate the Ehdr fields related to the phdr.

      if (ehdr.phentsize != sizeof(Phdr)) [[unlikely]] {
        diagnostics.format_error("e_phentsize has unexpected value"sv, ehdr.phentsize());
        return OptionalResult();
      }

      if (phoff < sizeof(Ehdr)) [[unlikely]] {
        diagnostics.format_error("e_phoff overlaps with ELF file header"sv, FileOffset{phoff});
        return OptionalResult();
      }

      if (phoff % alignof(Phdr) != 0) [[unlikely]] {
        diagnostics.format_error("e_phoff has insufficient alignment"sv, FileOffset{phoff});
        return OptionalResult();
      }

      // Things look valid, so find the count.  Usually it's directly in the field.
      if (ehdr.phnum != Elf::Ehdr::K_PN_XNUM) [[likely]] {
        return read_phdrs(ehdr.phnum);
      }

      // This is the marker that the count might exceed 16 bits.  In that case,
      // it's instead stored in the special stub section header at index 0.
      // This is the only time the section header table is used at runtime,
      // and there are still no actual sections (index 0 is always a stub).

      if (ehdr.shnum == 0) [[unlikely]] {
        diagnostics.format_error("PN_XNUM with no section headers"sv);
        return OptionalResult();
      }

      if (ehdr.shentsize != sizeof(Shdr)) [[unlikely]] {
        diagnostics.format_error("e_shentsize has unexpected value"sv, ehdr.shentsize());
        return OptionalResult();
      }

      const size_type shoff = ehdr.shoff;
      if (shoff < sizeof(Ehdr)) [[unlikely]] {
        diagnostics.format_error("e_shoff overlaps with ELF file header"sv, FileOffset{shoff});
        return OptionalResult();
      }

      if (auto read_shdr = file.template read_from_file<Shdr>(shoff)) [[likely]] {
        const Shdr& shdr = *read_shdr;
        return read_phdrs(shdr.info);
      }

      diagnostics.format_error("cannot read section header 0 from ELF file"sv, FileOffset{shoff});
      return OptionalResult();
    };

// elfldltl::DecodePhdrs does a single-pass decoding of a program
// header table by statically combining multiple "observer" objects.  Various
// observers are defined to collect different subsets of the segment metadata
// needed for different purposes.

// This represents a program header entry that's been matched to a specific
// segment type. These types are used in the arguments to Observe callbacks;
// see below.
template <ElfPhdrType Type>
struct PhdrTypeMatch {};

// This is the base class for Phdr*Observer classes.
// Each Observer subclass should define these two methods:
//  * template <class Diagnostics, typename Phdr>
//    bool Observe(Diagnostics& diagnostics, PhdrTypeMatch<Type> type, const Phdr& val);
//  * template <class Diagnostics>
//    bool Finish(Diagnostics& diagnostics);
// Observe will be called with each entry matching any Type of the Types...
// list. Then Finish will be called at the end of all entries unless processing
// was terminated early for some reason, in which case the observer object is
// usually going to be destroyed without checking its results.  Both return
// false if processing the phdr table should be terminated early.
//
// In practice, a given observer will correspond to a single ElfPhdrType;
// however, the parameter is kept variadic for consistency with other APIs in
// the library.
template <class Observer, ElfPhdrType... Types>
struct PhdrObserver {};

// This decodes a program header table by matching each entry against a list of
// observers.  Each observer should be of a subclass of PhdrObserver that
// indicates the segment type it matches.  If any matching observer returns
// false then this stops processing early and returns false.  Otherwise, each
// observer's Finish method is called, stopping early if one returns false.
template <class Diagnostics, class Phdr, size_t N, class... Observers>
LIBC_INLINE constexpr bool decode_phdrs(Diagnostics&& diagnostics, cpp::span<const Phdr, N> phdrs,
                           Observers&&... observers) {
  for (const Phdr& phdr : phdrs) {
    if ((!decode_phdr(diagnostics, phdr, observers) || ...)) {
      return false;
    }
  }
  return (observers.finish(diagnostics) && ...);
}

// Match a single program header against a single observer.  If the
// observer matches, its Observe overload for the matching tag is called.
// Returns the value of that call, or true if this observer didn't match.
template <class Diagnostics, class Phdr, class Observer, ElfPhdrType... Type>
LIBC_INLINE constexpr bool decode_phdr(Diagnostics&& diagnostics, const Phdr& phdr,
                          PhdrObserver<Observer, Type...>& observer) {
  constexpr auto KNOWN_FLAGS = Phdr::kRead | Phdr::kWrite | Phdr::kExecute;

  bool ok = true;
  auto check_header = [&](auto error) {
    using Error = decltype(error);

    if ((phdr.flags() & ~KNOWN_FLAGS) != 0) {
      if (ok = diagnostics.format_warning(Error::UNKNOWN_FLAGS); !ok) {
        return false;
      }
    }

    // An `align` of 0 signifies no alignment constraints, which in practice
    // means an alignment of 1.
    auto align = phdr.align() > 0 ? phdr.align() : 1;
    if (!cpp::has_single_bit(align)) {
      if (ok = diagnostics.format_error(Error::BAD_ALIGNMENT); !ok) {
        return false;
      }
    }

    // While not a general spec'd constraint, this is the case in practice:
    // either this a explicit requirement or the stronger constraint of
    // `p_offset` and `p_vaddr` being `p_align`-aligned (e.g., zero) is
    // expected to hold.
    if (phdr.offset() % align != phdr.vaddr() % align) {
      if (ok = diagnostics.format_error(Error::OFFSET_NOT_EQUIV_VADDR); !ok) {
        return false;
      }
    }

    return true;
  };
  auto call_observer = [&](auto type) {
    ok = static_cast<Observer&>(observer).observe(diagnostics, type, phdr);
    return ok;
  };

  ((phdr.type == Type && check_header(internal::PhdrError<Type>{}) &&
    call_observer(PhdrTypeMatch<Type>{})) ||
   ...);
  return ok;
}

template <ElfApi Elf>
class PhdrNullObserver : public PhdrObserver<PhdrNullObserver<Elf>, ElfPhdrType::kNull> {
 public:
  using Phdr = Elf::Phdr;

  template <class Diagnostics>
  LIBC_INLINE constexpr bool observe(Diagnostics& diagnostics, PhdrTypeMatch<ElfPhdrType::kNull> type,
                         const Phdr& phdr) {
    return diagnostics.format_warning("PT_NULL header encountered");
  }

  template <class Diagnostics>
  LIBC_INLINE constexpr bool finish(Diagnostics& diagnostics) {
    return true;
  }
};

// A class of observer corresponding to the simpler segment metadata types:
// it merely stores any program header that it sees at the provided reference,
// complaining if it observes more than one segment of the same type.
template <ElfApi Elf, ElfPhdrType Type>
class PhdrSingletonObserver : public PhdrObserver<PhdrSingletonObserver<Elf, Type>, Type> {
 public:
  using Phdr = Elf::Phdr;

  LIBC_INLINE explicit PhdrSingletonObserver(cpp::optional<Phdr>& phdr) : _phdr(phdr) {}

  template <class Diagnostics>
  LIBC_INLINE constexpr bool observe(Diagnostics& diagnostics, PhdrTypeMatch<Type> type, const Phdr& phdr) {
    // Warning, since a wrong PHDRS clause in a linker script could cause
    // this and be harmless in practice rather than indicating a linker bug
    // or corrupted data.
    if (_phdr && !diagnostics.format_warning(internal::PhdrError<Type>::DUPLICATE_HEADER)) {
      return false;
    }
    _phdr = phdr;
    return true;
  }

  template <class Diagnostics>
  LIBC_INLINE constexpr bool finish(Diagnostics& diagnostics) {
    return true;
  }

 protected:
  LIBC_INLINE cpp::optional<Phdr>& phdr() { return _phdr; }

 private:
  cpp::optional<Phdr>& _phdr;
};

// Observes PT_GNU_STACK metadata. If CanBeExecutable is true, then the absence
// of any PT_GNU_STACK header is conventionally taken to mean that the stack is
// executable; if CanBeExecutable is false, then Finish() gives an error if no
// header is found or if it reports that the stack is executable (i.e., if
// PF_X is set).
template <ElfApi Elf, bool CanBeExecutable = false>
class PhdrStackObserver : public PhdrSingletonObserver<Elf, ElfPhdrType::kStack> {
 private:
  using Base = PhdrSingletonObserver<Elf, ElfPhdrType::kStack>;
  using size_type = Elf::size_type;
  using Phdr = Elf::Phdr;

 public:
  // There is only one constructor, but its signature is dependent on
  // `CanBeExecutable`.

  template <bool E = CanBeExecutable, typename = cpp::enable_if_t<!E>>
  LIBC_INLINE explicit PhdrStackObserver(cpp::optional<size_type>& size) : Base(_phdr), _size(size) {}

  template <bool E = CanBeExecutable, typename = cpp::enable_if_t<E>>
  LIBC_INLINE PhdrStackObserver(cpp::optional<size_type>& size, bool& executable)
      : Base(_phdr), _size(size), _executable(executable) {}

  template <class Diagnostics>
  LIBC_INLINE constexpr bool finish(Diagnostics& diagnostics) {
    using namespace cpp::literals::string_view_literals;

    if (!_phdr) {
      if constexpr (CanBeExecutable) {
        _executable = true;
        return true;
      } else {
        return diagnostics.format_error(
            "executable stack not supported: PT_GNU_STACK header required"sv);
      }
    }

    const auto flags = _phdr->flags();
    if ((flags & Phdr::kRead) == 0 &&
        !diagnostics.format_error("stack is not readable: PF_R is not set"sv)) {
      return false;
    }
    if ((flags & Phdr::kWrite) == 0 &&
        !diagnostics.format_error("stack is not writable: PF_W is not set"sv)) {
      return false;
    }

    if constexpr (CanBeExecutable) {
      _executable = (flags & Phdr::kExecute) != 0;
    } else {
      if ((flags & Phdr::kExecute) != 0 &&
          !diagnostics.format_error("executable stack not supported: PF_X is set"sv)) {
        return false;
      }
    }

    if (_phdr->memsz != size_type{0}) {
      _size = _phdr->memsz;
    }

    return true;
  }

 private:
  struct Empty {};

  cpp::optional<Phdr> _phdr;
  cpp::optional<size_type>& _size;
  ELFLDLTL_NO_UNIQUE_ADDRESS cpp::conditional_t<CanBeExecutable, bool&, Empty> _executable;
};

// A generic metadata, singleton observer that validates constraints around
// sizes, offset, address, and segment entry type.
template <ElfApi Elf, ElfPhdrType Type, typename EntryType = cpp::byte>
class PhdrMetadataObserver : public PhdrSingletonObserver<Elf, Type> {
 private:
  using Base = PhdrSingletonObserver<Elf, Type>;
  using Phdr = Elf::Phdr;

 public:
  using Base::Base;

  template <class Diagnostics>
  LIBC_INLINE constexpr bool finish(Diagnostics& diagnostics) {
    using PhdrError = internal::PhdrError<Type>;

    const cpp::optional<Phdr>& phdr = this->phdr();
    if (!phdr) {
      return true;
    }

    if (alignof(EntryType) > phdr->align() &&  //
        !diagnostics.format_error(PhdrError::INCOMPATIBLE_ENTRY_ALIGNMENT)) {
      return false;
    }

    // Note that `p_vaddr % p_align == 0` implies that
    // `p_offset % p_align == 0` by virtue of the general equivalence check
    // made in DecodePhdrs().
    if (phdr->vaddr() % phdr->align() != 0 &&  //
        !diagnostics.format_error(PhdrError::UNALIGNED_VADDR)) {
      return false;
    }

    if (phdr->memsz != phdr->filesz &&  //
        !diagnostics.format_error(PhdrError::FILESZ_NOT_EQ_MEMSZ)) {
      return false;
    }

    if (phdr->filesz() % sizeof(EntryType) != 0 &&  //
        !diagnostics.format_error(PhdrError::INCOMPATIBLE_ENTRY_SIZE)) {
      return false;
    }

    return true;
  }
};

template <ElfApi Elf>
using PhdrDynamicObserver = PhdrMetadataObserver<Elf, ElfPhdrType::kDynamic, typename Elf::Dyn>;

template <ElfApi Elf>
using PhdrInterpObserver = PhdrMetadataObserver<Elf, ElfPhdrType::kInterp>;

template <ElfApi Elf>
using PhdrEhFrameHdrObserver = PhdrMetadataObserver<Elf, ElfPhdrType::kEhFrameHdr>;

template <ElfApi Elf>
using PhdrRelroObserver = PhdrSingletonObserver<Elf, ElfPhdrType::kRelro>;

template <ElfApi Elf>
using PhdrTlsObserver = PhdrSingletonObserver<Elf, ElfPhdrType::kTls>;

// PT_LOAD validation policy. Subsequent values extend previous ones.
enum class PhdrLoadPolicy {
  // Universal checks for all phdrs are made here (beyond universal checks
  // already made in `DecodePhdr()`):
  // * `p_align` is runtime page-aligned.
  // * `p_memsz >= p_filesz`;
  // * `p_align`-aligned memory ranges (`[p_vaddr, p_vaddr + p_memsz)`) do
  //   not overlap and increase monotonically.
  //
  // Underspecified, pathological cases like where `p_vaddr + p_memsz` or
  // `p_offset + p_filesz` overflow are checked as well.
  kBasic,

  // kFileRangeMonotonic further asserts that
  // * `p_align`-aligned file offset ranges (`[p_offset, p_offset + p_filesz)`)
  //   do not overlap and increase monotonically.
  //
  // This condition is meaningful for an ELF loader because if a writable
  // segment overlaps with any other segment, then one needs to map the former
  // to a COW copy of that part of the file rather than reusing the file data
  // directly (assuming one cares to not mutate the latter segment).
  kFileRangeMonotonic,

  // kContiguous further asserts that there is maximal 'contiguity' in the file
  // and memory layouts:
  // * `p_align`-aligned memory ranges are contiguous
  // * `p_align`-aligned file offset ranges are contiguous
  // * The first `p_offset` lies in the first page.
  // The first two conditions ensure that the unused space between ranges is
  // minimal, and permit the ELF file to be loaded as whole. Moreover, when
  // loading as a whole, the last condition ensures minimality in the unused
  // space in between the ELF header and the first `p_offset`.
  kContiguous,
};

struct PhdrLoadNoCallback {
  template <class Diagnostics, class Phdr>
  LIBC_INLINE cpp::true_type operator()(Diagnostics& diagnostics, const Phdr& phdr) const {
    return {};
  }
};

// A PT_LOAD observer for a given metadata policy.
template <ElfApi Elf, PhdrLoadPolicy Policy = PhdrLoadPolicy::kBasic,
          typename Callback = PhdrLoadNoCallback>
class PhdrLoadObserver
    : public PhdrObserver<PhdrLoadObserver<Elf, Policy, Callback>, ElfPhdrType::kLoad> {
 private:
  using Phdr = Elf::Phdr;
  using size_type = Elf::size_type;

 public:
  // `vaddr_start` and `vaddr_size` are updated to track the size of the
  // page-aligned memory image throughout observation.
  LIBC_INLINE PhdrLoadObserver(size_type page_size, size_type& vaddr_start, size_type& vaddr_size,
                   Callback callback)
      : _vaddr_start(vaddr_start),
        _vaddr_size(vaddr_size),
        _page_size(page_size),
        _callback(cpp::move(callback)) {
    LIBC_ASSERT(cpp::has_single_bit(page_size));
    _vaddr_start = 0;
    _vaddr_size = 0;
    LIBC_ASSERT(no_headers_seen());
  }

  template <typename C = Callback, typename = cpp::enable_if_t<cpp::is_default_constructible_v<C>>>
  LIBC_INLINE PhdrLoadObserver(size_type page_size, size_type& vaddr_start, size_type& vaddr_size)
      : PhdrLoadObserver(page_size, vaddr_start, vaddr_size, Callback{}) {}

  template <class Diag>
  LIBC_INLINE constexpr bool observe(Diag& diag, PhdrTypeMatch<ElfPhdrType::kLoad> type, const Phdr& phdr) {
    using namespace cpp::literals::string_view_literals;

    static_assert(cpp::is_invocable_r_v<bool, Callback, Diag&, const Phdr&>);
    auto success = [&]() {
      update_high_watermarks(phdr);
      return cpp::invoke(_callback, diag, phdr);
    };

    // If `p_align` is not page-aligned, then this file cannot be loaded through
    // normal memory mapping.
    if (0 < phdr.align() && phdr.align() < _page_size &&
        !diag.format_error("PT_LOAD's `p_align` is not page-aligned"sv, phdr.align())) {
      return false;
    }

    if (phdr.memsz() == 0 && !diag.format_warning("PT_LOAD has `p_memsz == 0`"sv)) {
      return false;
    }

    if (phdr.memsz() < phdr.filesz() && !diag.format_error("PT_LOAD has `p_memsz < p_filesz`"sv)) {
      return false;
    }

    // A `p_align` of 0 signifies no alignment constraints. So that we can
    // uniformally perform the usual alignment arithmetic below, we convert
    // such a value to 1, which has the same intended effect.
    auto align = cpp::max<size_type>(phdr.align(), 1);

    // Technically, having `p_vaddr + p_memsz` or `p_offset + p_filesz` be
    // exactly 2^64 is kosher per the ELF spec; however, such an ELF is not
    // usable, so we conventionally error out here along with at the usual
    // overflow scenarios.
    constexpr auto MAX = cpp::numeric_limits<size_type>::max();
    if (phdr.memsz() > MAX - phdr.vaddr()) [[unlikely]] {
      return diag.format_error("PT_LOAD has overflowing `p_vaddr + p_memsz`"sv);
    }
    if (phdr.vaddr() + phdr.memsz() > MAX - align + 1) [[unlikely]] {
      return diag.format_error("PT_LOAD has overflowing `p_align`-aligned `p_vaddr + p_memsz`"sv);
    }
    if (phdr.filesz() > MAX - phdr.offset()) [[unlikely]] {
      return diag.format_error("PT_LOAD has overflowing `p_offset + p_filesz`"sv);
    }
    if (phdr.offset() + phdr.filesz() > MAX - align + 1) [[unlikely]] {
      return diag.format_error("PT_LOAD has overflowing `p_align`-aligned `p_offset + p_filesz`"sv);
    }

    if (no_headers_seen()) {
      if constexpr (Policy == PhdrLoadPolicy::kContiguous) {
        if (phdr.offset() >= _page_size &&
            !diag.format_error("first PT_LOAD's `p_offset` does not lie within the first page"sv,
                              FileOffset{phdr.offset()})) [[unlikely]] {
          return false;
        }
      }

      _vaddr_start = align_down(phdr.vaddr(), _page_size);
      _vaddr_size = align_up(phdr.vaddr() + phdr.memsz(), _page_size) - _vaddr_start;

      return success();
    }

    if (align_down(phdr.vaddr(), align) < high_memory_watermark) [[unlikely]] {
      return diag.format_error(
          "PT_LOAD has `p_align`-aligned memory ranges that overlap or do not increase monotonically"sv);
    }

    if constexpr (TRACK_FILE_OFFSETS) {
      if (align_down(phdr.offset(), align) < high_file_watermark) [[unlikely]] {
        return diag.format_error(
            "PT_LOAD has `p_align`-aligned file offset ranges that overlap or do not increase monotonically"sv);
      }
    }

    if constexpr (Policy == PhdrLoadPolicy::kContiguous) {
      if (align_down(phdr.vaddr(), align) != high_memory_watermark) [[unlikely]] {
        return diag.format_error(
            "PT_LOAD has `p_align`-aligned memory ranges that are not contiguous"sv);
      }

      if (align_down(phdr.offset(), align) != high_file_watermark) [[unlikely]] {
        return diag.format_error(
            "PT_LOAD has `p_align`-aligned file offset ranges that are not contiguous"sv);
      }
    }

    _vaddr_size = align_up(phdr.vaddr() + phdr.memsz(), _page_size) - _vaddr_start;

    return success();
  }

  template <class Diag>
  LIBC_INLINE constexpr bool finish(Diag& diag) {
    return true;
  }

 private:
  struct Empty {};

  // Whether the given policy requires tracking file offsets.
  static LIBC_INLINE_VAR constexpr bool TRACK_FILE_OFFSETS = Policy != PhdrLoadPolicy::kBasic;

  LIBC_INLINE static constexpr size_type align_up(size_type value, size_type alignment) {
    return (value + (alignment - 1)) & -alignment;
  }

  LIBC_INLINE static constexpr size_type align_down(size_type value, size_type alignment) {
    return value & -alignment;
  }

  // Whether any PT_LOAD header have yet been observed.
  LIBC_INLINE bool no_headers_seen() const { return _vaddr_start == 0 && _vaddr_size == 0; }

  LIBC_INLINE void update_high_watermarks(const Phdr& phdr) {
    auto align = cpp::max<size_type>(phdr.align(), 1);  // As above.
    high_memory_watermark = align_up(phdr.vaddr() + phdr.memsz(), align);

    if constexpr (TRACK_FILE_OFFSETS) {
      high_file_watermark = align_up(phdr.offset() + phdr.filesz(), align);
    }
  }

  // The total, observed page-aligned load segment range in memory.
  size_type& _vaddr_start;
  size_type& _vaddr_size;

  // System page size.
  const size_type _page_size;

  // The highest `p_align`-aligned address and offset seen thus far.
  size_type high_memory_watermark;
  ELFLDLTL_NO_UNIQUE_ADDRESS cpp::conditional_t<TRACK_FILE_OFFSETS, size_type, Empty>
      high_file_watermark;

  // Additional tail of observer function.
  ELFLDLTL_NO_UNIQUE_ADDRESS Callback _callback;
};

// This acts as a deduction guide with partial explicit specialization.
template <ElfApi Elf, PhdrLoadPolicy Policy = PhdrLoadPolicy::kBasic, typename T>
LIBC_INLINE constexpr auto make_phdr_load_observer(typename Elf::size_type page_size,
                                    typename Elf::size_type& vaddr_start,
                                    typename Elf::size_type& vaddr_size, T&& callback) {
  using Obs = PhdrLoadObserver<Elf, Policy, cpp::decay_t<T>>;
  return Obs(page_size, vaddr_start, vaddr_size, cpp::forward<T>(callback));
}

// Given a set of phdrs, call the callback as `bool(size_t vaddr, size_t
// memsz)` to cover all the writable segment data described by PT_LOAD
// segments, excluding the RELRO region.  Returns false as soon as the first
// callback returns false, or else returns true.
template <class Phdr, typename T>
LIBC_INLINE constexpr bool on_phdr_writable_segments(cpp::span<const Phdr> phdrs, T&& callback) {
  using size_type = decltype(phdrs.front().memsz());
  static_assert(cpp::is_invocable_r_v<bool, T, size_type, size_type>);

  // First find the RELRO region, if any.  It will be excluded.
  const Phdr* relro = nullptr;
  for (const Phdr& phdr : phdrs) {
    if (phdr.type == elfldltl::ElfPhdrType::kRelro) {
      relro = &phdr;
      break;
    }
  }

  for (const Phdr& phdr : phdrs) {
    if (phdr.type == elfldltl::ElfPhdrType::kLoad && (phdr.flags & Phdr::kWrite)) {
      // This is a writable segment.
      size_type start = phdr.vaddr;
      size_type end = start + phdr.memsz;

      if (relro && relro->vaddr >= start && relro->vaddr <= end) {
        // If this segment contains the RELRO region, exclude that leading
        // range of the segment.  With LLD behavior, that's the entire segment
        // because RELRO gets a separate aligned segment.  With GNU behavior,
        // it's just a leading portion of the main writable segment.  LLD uses
        // a page-rounded p_memsz for PT_GNU_RELRO (with the actual size in
        // p_filesz) unlike GNU linkers (where p_memsz == p_filesz), so p_vaddr
        // + p_memsz might actually be past end.
        start = cpp::min(end, relro->vaddr + relro->memsz);
      }

      if (end > start && !callback(start, end - start)) {
        return false;
      }
    }
  }

  return true;
}

}  // namespace elfldltl
} // namespace LIBC_NAMESPACE_DECL

#endif // LLVM_LIBC_SRC___SUPPORT_ELFLDLTL_PHDR_H
