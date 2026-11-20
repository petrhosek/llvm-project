//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_LIBC_SRC___SUPPORT_ELFLDLTL_LOADINFO_MAPPED_MEMORY_H
#define LLVM_LIBC_SRC___SUPPORT_ELFLDLTL_LOADINFO_MAPPED_MEMORY_H

#include "src/__support/macros/attributes.h"
#include "src/__support/macros/config.h"
#include "src/__support/CPP/cstddef.h"
#include "hdr/stdint_proxy.h"
#include "src/__support/CPP/optional.h"
#include "src/__support/CPP/span.h"
#include "src/__support/CPP/variant.h"

#include "src/__support/elfldltl/memory.h"

namespace LIBC_NAMESPACE_DECL {
namespace elfldltl {

// elfldltl::LoadInfoMappedMemory<LoadInfo, ...> adapts a Memory object with
// "addresses" that are essentially file offsets (e.g. MappedVmoFile, MappedFdFile)
// into a Memory object with proper file-relative addresses, as expected by the
// Memory API.
//
// Provided a reference to a Memory object and the LoadInfo associated with it,
// LoadInfoMappedMemory translates a file-relative memory address `ptr` into
// the exact segment offset to read from in the underlying Memory object.
template <class LoadInfo, class Memory>
class LoadInfoMappedMemory : public DirectMemory {
 public:
  LIBC_INLINE LoadInfoMappedMemory(const LoadInfoMappedMemory&) = default;

  LIBC_INLINE LoadInfoMappedMemory(const LoadInfo& load_info, Memory& mem) : _load_info(load_info), _mem(mem) {}

  template <typename T>
  LIBC_INLINE cpp::optional<cpp::span<const T>> read_array(uintptr_t ptr, size_t count) {
    return read_array_impl<T>(ptr, count);
  }

  template <typename T>
  LIBC_INLINE cpp::optional<cpp::span<const T>> read_array(uintptr_t ptr) {
    return read_array_impl<T>(ptr, cpp::nullopt);
  }

 private:
  using size_type = typename LoadInfo::size_type;

  // Locate the segment that contains the `ptr` value in its `vaddr` range.
  // `read_underyling` calculates the target offset to begin to read from using
  // the segment's offset value, ensuring the `request_count` is within bounds.
  template <typename T>
  LIBC_INLINE cpp::optional<cpp::span<const T>> read_array_impl(uintptr_t ptr, cpp::optional<size_t> count) {
    auto target_vaddr = static_cast<size_type>(ptr);
    auto segment = _load_info.find_segment(static_cast<size_type>(target_vaddr));
    if (segment == _load_info.segments().end()) {
      return cpp::nullopt;
    }

    auto read_underlying = [this, target_vaddr,
                            count](const auto& segment) -> cpp::optional<cpp::span<const T>> {
      const size_type offset_in_segment = target_vaddr - segment.vaddr();
      if (segment.filesz() < offset_in_segment) [[unlikely]] {
        return cpp::nullopt;
      }
      const size_t avail = static_cast<size_t>(segment.filesz() - offset_in_segment) / sizeof(T);
      const size_t request_count = count.value_or(avail);
      if (request_count <= avail) {
        return _mem.template read_array<T>(segment.offset() + offset_in_segment, request_count);
      }
      return cpp::nullopt;
    };

    return cpp::visit(read_underlying, *segment);
  }

  const LoadInfo& _load_info;
  Memory& _mem;
};

// Deduction guide.
template <class LoadInfo, class Memory>
LoadInfoMappedMemory(const LoadInfo&, Memory&) -> LoadInfoMappedMemory<LoadInfo, Memory>;

}  // namespace elfldltl
} // namespace LIBC_NAMESPACE_DECL

#endif // LLVM_LIBC_SRC___SUPPORT_ELFLDLTL_LOADINFO_MAPPED_MEMORY_H
