//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_LIBC_SRC___SUPPORT_ELFLDLTL_INTERNAL_LOAD_SEGMENT_TYPES_H
#define LLVM_LIBC_SRC___SUPPORT_ELFLDLTL_INTERNAL_LOAD_SEGMENT_TYPES_H

#include "src/__support/macros/attributes.h"
#include "src/__support/macros/config.h"
#include "src/__support/CPP/expected.h"

#include "src/__support/libc_assert.h"
#include "src/__support/CPP/string_view.h"
#include "src/__support/CPP/type_traits.h"
#include "src/__support/CPP/variant.h"
#include "src/__support/CPP/utility.h"

#include "src/__support/elfldltl/layout.h"
#include "src/__support/elfldltl/phdr.h"

namespace LIBC_NAMESPACE_DECL {
namespace elfldltl::internal {

LIBC_INLINE_VAR constexpr cpp::string_view TOO_MANY_LOADS = "too many PT_LOAD segments";

// The std::visit implementation is quite complicated and works in a way that
// relies on constexpr arrays of function pointers.  This is not reliably
// compiled to pure PIC as is required in some contexts.
//
// This Visit provides a limited implementation that is much simpler.  It's
// less general than std::visit in that it doesn't handle arbitrary return
// value types, nor multiple arguments.
template <typename F, typename V>
LIBC_INLINE constexpr bool visit(F&& f, V&& v) {
  constexpr auto N = cpp::variant_size_v<cpp::decay_t<V>>;
  constexpr auto SEQ = cpp::make_index_sequence<N>();
  return visit_each(cpp::forward<F>(f), cpp::forward<V>(v), SEQ);
}

// Helper template for Visit, needed so it can use a fold expression across
// the variant indices.
template <typename F, typename V, size_t... I>
LIBC_INLINE constexpr bool visit_each(F&& f, V&& v, cpp::index_sequence<I...>) {
  static_assert(sizeof...(I) == cpp::variant_size_v<cpp::decay_t<V>>);
  bool result = false;
  auto visit_one = [&f, &result](auto&& v) {
    result = cpp::forward<F>(f)(v);
    return true;
  };
  // Exactly one of these visit_one calls will be evaluated.
  ((v.index() == I && visit_one(cpp::get<I>(cpp::forward<V>(v)))) || ...);
  return result;
}

// This is used to implement the LoadInfo::ConstantSegment type below.
template <typename SegmentType>
class LoadConstantSegmentType : public SegmentType {
 public:
  using typename SegmentType::size_type;

  LIBC_INLINE constexpr explicit LoadConstantSegmentType(size_type offset, size_type vaddr, size_type memsz,
                                             uint32_t flags)
      : SegmentType(offset, vaddr, memsz), _flags(flags) {}

  template <class Diagnostics, class Other>
  LIBC_INLINE static constexpr cpp::expected<LoadConstantSegmentType, bool> copy(  //
      Diagnostics& diag, const Other& other) {
    return cpp::ok(LoadConstantSegmentType{
        other.offset(),
        other.vaddr(),
        other.memsz(),
        other.flags(),
    });
  }

  // The whole segment is loaded from the file.
  LIBC_INLINE constexpr size_type filesz() const { return this->memsz(); }

  LIBC_INLINE constexpr uint32_t flags() const { return _flags; }

  LIBC_INLINE constexpr bool readable() const { return _flags & Flags::kRead; }

  LIBC_INLINE constexpr cpp::false_type writable() const { return {}; }

  LIBC_INLINE constexpr bool executable() const { return _flags & Flags::kExecute; }

  LIBC_INLINE constexpr bool relro() const { return _flags & Flags::kWrite; }

 private:
  using Flags = PhdrBase::Flags;
  uint32_t _flags = 0;
};

// This provides the several distinct LoadInfo::*Segment used below.
template <typename SizeType>
struct LoadSegmentTypes {
  using size_type = SizeType;

  // This is used for RELRO bounds.
  struct Region {
    LIBC_INLINE size_type size() const { return end - start; }

    LIBC_INLINE size_type empty() const { return start == end; }

    size_type start = 0, end = 0;
  };

  // Every kind of segment needs an offset and a size.
  // Only a ConstantSegment is ever executable, or not readable and writable.
  class SegmentBase {
   public:
    using size_type = LoadSegmentTypes::size_type;

    // This is a hook for a SegmentWrapper subclass to add some constraint on
    // merging (e.g. incompatible extra subclass state).  It's checked first,
    // before the segments are examined for adjacency and compatible features.
    template <class OtherSegment>
    LIBC_INLINE constexpr cpp::true_type can_merge_with(const OtherSegment& other) const {
      return {};
    }

    // Similar to `CanMergeWith`, this hook adds a constraint to replacing one
    // segment with another segment.
    LIBC_INLINE constexpr cpp::true_type can_replace() const { return {}; }

    LIBC_INLINE constexpr cpp::true_type readable() const { return {}; }

    LIBC_INLINE constexpr cpp::true_type writable() const { return {}; }

    LIBC_INLINE constexpr cpp::false_type executable() const { return {}; }

    LIBC_INLINE constexpr cpp::false_type relro() const { return {}; }

    LIBC_INLINE constexpr size_type offset() const { return _offset; }

    LIBC_INLINE constexpr size_type memsz() const { return _memsz; }

    LIBC_INLINE constexpr explicit SegmentBase(size_type offset, size_type memsz)
        : _offset(offset), _memsz(memsz) {}

   protected:
    LIBC_INLINE constexpr void set_offset(size_type offset) { _offset = offset; }

    LIBC_INLINE constexpr void set_memsz(size_type memsz) { _memsz = memsz; }

   private:
    size_type _offset = 0;
    size_type _memsz = 0;
  };

  // Most generic segments need to record the vaddr separately from the offset.
  template <PhdrLoadPolicy Policy>
  class Segment : public SegmentBase {
   public:
    using typename SegmentBase::size_type;

    LIBC_INLINE constexpr size_type vaddr() const { return _vaddr; }

    LIBC_INLINE constexpr explicit Segment(size_type offset, size_type vaddr, size_type memsz)
        : SegmentBase(offset, memsz), _vaddr(vaddr) {}

   private:
    size_type _vaddr = 0;
  };

  // TODO(mcgrathr): This is an optimization. GCC doesn't like the
  // specialization being here and won't allow it to be defined later either.
#ifdef __clang__
  // With constrained layout policy, the offset and vaddr don't both need to be
  // tracked.  They aren't always identical, but they always have a fixed
  // difference for the whole file.
  template <>
  class Segment<PhdrLoadPolicy::kContiguous> : public SegmentBase {
   public:
    using typename SegmentBase::size_type;

    LIBC_INLINE constexpr size_type vaddr() const { return this->offset(); }

   protected:
    LIBC_INLINE constexpr explicit Segment(size_type offset, size_type vaddr, size_type memsz)
        : SegmentBase(offset, memsz) {}
  };
#endif

  // A writable data segment (with no attached .bss) just identifies the pages
  // from the file to load.
  template <PhdrLoadPolicy Policy>
  struct DataSegment : public Segment<Policy> {
    using Base = Segment<Policy>;
    using Base::Base;

    LIBC_INLINE constexpr explicit DataSegment(size_type offset, size_type vaddr, size_type memsz,
                                   size_type filesz)
        : Segment<Policy>(offset, vaddr, memsz) {
      LIBC_ASSERT(filesz == memsz);
    }

    template <class Diagnostics, class Other>
    LIBC_INLINE static constexpr cpp::expected<DataSegment, bool> copy(Diagnostics& diag, const Other& other) {
      return cpp::ok(DataSegment{
          other.offset(),
          other.vaddr(),
          other.memsz(),
          other.filesz(),
      });
    }

    // The whole segment is loaded from the file.
    LIBC_INLINE constexpr size_type filesz() const { return this->memsz(); }
  };

  // A writable data segment with an attached zero-fill segment is both an
  // optimization and a way to share the partial page between the two without
  // extra page-alignment waste between the file portion and the zero portion.
  template <PhdrLoadPolicy Policy>
  class DataWithZeroFillSegment : public Segment<Policy> {
   public:
    LIBC_INLINE constexpr explicit DataWithZeroFillSegment(size_type offset, size_type vaddr, size_type memsz,
                                               size_type filesz)
        : Segment<Policy>(offset, vaddr, memsz), _filesz(filesz) {}

    template <class Diagnostics, class Other>
    LIBC_INLINE static constexpr cpp::expected<DataWithZeroFillSegment, bool> copy(  //
        Diagnostics& diag, const Other& other) {
      return cpp::ok(DataWithZeroFillSegment{
          other.offset(),
          other.vaddr(),
          other.memsz(),
          other.filesz(),
      });
    }

    // Only a leading subset of the in-memory segment is loaded from the file.
    LIBC_INLINE constexpr size_type filesz() const { return _filesz; }

    // Modify the segment in place so that filesz() is page-aligned.
    // Return the size of the partial page left at the end of the new size,
    // which needs to be zeroed in place before the segment is mapped.
    LIBC_INLINE constexpr size_type make_aligned(size_type page_size) {
      const size_type exact_filesz = _filesz;
      _filesz = (_filesz + page_size - 1) & -page_size;
      return _filesz - exact_filesz;
    }

   private:
    size_type _filesz = 0;
  };

  // A constant segment tracks the readable() and executable() flags.
  template <PhdrLoadPolicy Policy>
  using ConstantSegment = LoadConstantSegmentType<Segment<Policy>>;

  // A plain zero-fill segment has nothing but anonymous pages to allocate.
  // The file offset is unused, so SegmentBase::offset() is actually the vaddr.
  class ZeroFillSegment : public SegmentBase {
   public:
    using SegmentBase::SegmentBase;

    template <class Diagnostics, class Other>
    LIBC_INLINE static constexpr cpp::expected<ZeroFillSegment, bool> copy(Diagnostics& diag,
                                                             const Other& other) {
      return cpp::ok(ZeroFillSegment{other.vaddr(), other.memsz()});
    }

    LIBC_INLINE constexpr size_type vaddr() const { return this->offset(); }

    LIBC_INLINE constexpr cpp::integral_constant<size_type, 0> filesz() const { return {}; }
  };
};

template <class LoadInfo>
struct SegmentMerger {
  using size_type = typename LoadInfo::size_type;
  using ConstantSegment = typename LoadInfo::ConstantSegment;
  using DataSegment = typename LoadInfo::DataSegment;
  using DataWithZeroFillSegment = typename LoadInfo::DataWithZeroFillSegment;
  using ZeroFillSegment = typename LoadInfo::ZeroFillSegment;
  using Segment = typename LoadInfo::Segment;

  template <class First, class Second>
  LIBC_INLINE static constexpr bool adjacent(const First& first, const Second& second) {
    // In classes where vaddr() and offset() are the same, this might be doing
    // the same check twice but that will just get CSE.
    return first.vaddr() + first.memsz() == second.vaddr() &&
           first.offset() + first.memsz() == second.offset();
  }

  // ZeroFillSegment uses vaddr() for offset() so it might not match the
  // vaddr() of the preceding real data segment the generic version checks.
  template <class First>
  LIBC_INLINE static constexpr bool adjacent(const First& first, const ZeroFillSegment& second) {
    return first.vaddr() + first.memsz() == second.vaddr();
  }

  // For each pair of segment types S1 and S2, there is a call:
  //   bool Merge(V& storage, const S1& first, const S2& second);
  // where V is std::variant<S1,S2,...> (not necessarily in that order).  The
  // first and second arguments might or might not be references (aliases) into
  // storage.  If the first and second segments are adjacent and compatible,
  // this merges them by storing a new merged range into storage and then
  // returns true.
  template <class Merged, class First, class Second, typename... Args>
  LIBC_INLINE static constexpr void emplace(Segment& storage, const First& first, const Second& second,
                                Args&&... args) {
    size_type memsz = first.memsz() + second.memsz();
    storage.template emplace<Merged>(first.offset(), first.vaddr(), memsz,
                                     cpp::forward<Args>(args)...);
  }

  // Helper used when details other than vaddr, offset, and memsz match.
  template <class First, typename... Args>
  LIBC_INLINE static constexpr bool merge_same(Segment& storage, const First& first, const First& second,
                                  Args&&... args) {
    if (adjacent(first, second)) {
      emplace<First>(storage, first, second, cpp::forward<Args>(args)...);
      return true;
    }
    return false;
  }

  // This is the fallback overload for mismatched segment types.
  template <class... T, class First, class Second>
  LIBC_INLINE static constexpr bool merge(cpp::variant<T...>& storage, const First& first,
                              const Second& second) {
    return false;
  }

  // Identical adjacent segments merge.
  LIBC_INLINE static constexpr bool merge(Segment& storage, const ConstantSegment& first,
                              const ConstantSegment& second) {
    return first.flags() == second.flags() && merge_same(storage, first, second, first.flags());
  }

  // Identical adjacent segments merge.
  LIBC_INLINE static constexpr bool merge(Segment& storage, const DataSegment& first,
                              const DataSegment& second) {
    size_type filesz = first.filesz() + second.filesz();
    return merge_same(storage, first, second, filesz);
  }

  // A data segment can be merged into an adjacent data + bss segment.
  LIBC_INLINE static constexpr bool merge(Segment& storage, const DataSegment& first,
                              const DataWithZeroFillSegment& second) {
    if (adjacent(first, second)) {
      size_type filesz = first.filesz() + second.filesz();
      emplace<DataWithZeroFillSegment>(storage, first, second, filesz);
      return true;
    }
    return false;
  }

  // A data segment can be merged with an adjacent plain zero-fill segment.
  LIBC_INLINE static constexpr bool merge(Segment& storage, const DataSegment& first,
                              const ZeroFillSegment& second) {
    if (adjacent(first, second)) {
      emplace<DataWithZeroFillSegment>(storage, first, second, first.filesz());
      return true;
    }
    return false;
  }

  // All those add up to maybe merging any two adjacent segments.

  template <class... T, class First>
  LIBC_INLINE static constexpr bool merge(cpp::variant<T...>& storage, const First& first,
                              const cpp::variant<T...>& second) {
    return visit([&storage, &first](const auto& second) { return merge(storage, first, second); },
                 second);
  }

  template <class... T, class Second>
  LIBC_INLINE static constexpr bool merge(cpp::variant<T...>& storage, const cpp::variant<T...>& first,
                              const Second& second) {
    return visit([&storage, &second](const auto& first) { return merge(storage, first, second); },
                 first);
  }

  template <class... T>
  LIBC_INLINE static constexpr bool merge(cpp::variant<T...>& first, cpp::variant<T...>& second) {
    auto unwrap_first = [&storage = first, &second](const auto& first) {
      auto unwrap_second = [&storage, &first](const auto& second) {
        return first.can_merge_with(second) && second.can_merge_with(first) &&
               merge(storage, first, second);
      };
      return visit(unwrap_second, second);
    };
    return visit(unwrap_first, first);
  }

  template <class... T, class Second>
  LIBC_INLINE static constexpr bool merge(cpp::variant<T...>& first, const Second& second) {
    return visit(
        [&storage = first, &second](const auto& first) { return merge(storage, first, second); },
        first);
  }
};

}  // namespace elfldltl::internal
} // namespace LIBC_NAMESPACE_DECL

#endif // LLVM_LIBC_SRC___SUPPORT_ELFLDLTL_INTERNAL_LOAD_SEGMENT_TYPES_H
