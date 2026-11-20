//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_LIBC_SRC___SUPPORT_ELFLDLTL_MMAP_LOADER_H
#define LLVM_LIBC_SRC___SUPPORT_ELFLDLTL_MMAP_LOADER_H

#include "src/__support/macros/attributes.h"
#include "src/__support/macros/config.h"
#include "src/__support/CPP/expected.h"
#include "hdr/sys_mman_macros.h"
#include "src/__support/OSUtil/posix_syscalls.h"
#include "hdr/unistd_macros.h"
#include "hdr/types/off_t.h"
#include "hdr/types/ssize_t.h"

#include "src/__support/libc_assert.h"
#include "src/__support/libc_errno.h"
#include "src/__support/CPP/concepts.h"
#include "src/__support/CPP/cstddef.h"
#include "hdr/stdint_proxy.h"
#include "src/string/memory_utils/inline_memcpy.h"
#include "src/string/memory_utils/inline_memset.h"
#include "src/string/string_length.h"
#include "src/__support/CPP/utility.h"
#include "src/__support/CPP/span.h"

#include "src/__support/elfldltl/diagnostics.h"
#include "src/__support/elfldltl/memory.h"
#include "src/__support/elfldltl/posix.h"

namespace LIBC_NAMESPACE_DECL {
namespace elfldltl {

// elfldltl::MmapLoader uses something like the POSIX mmap / munmap / mprotect
// API to implement PT_LOAD processing based on elfldltl::LoadInfo.  It expects
// the POSIX semantics about mapping, overmapping, COW, and protections.
//
// It uses a dependency-injection object meeting the MmapperApi concept to do
// the actual calls.  This can be used for mocking in tests, or to implement
// some sort of proxy that maps ELF file offsets to different places in a
// larger archive (with internal page alignment as required), etc.
template <class T>
concept MmapperApi = requires {
  requires cpp::movable<T>;

  // Returns the page size to use for these mapping operations.
  { T::page_size() } -> cpp::convertible_to<size_t>;

  // This is the type passed to MMapLoader::Load and on to T::MapFromFile.
  typename T::File;
} && requires(T mmapper, size_t size, void* ptr, int prot, off_t offset, T::File fd) {
  // Methods return fit::result<int, ...> with errno codes as error_value().
  // It's fine if they also clobber errno; the MmapLoader class API makes no
  // guarantees about the errno state.

  // This creates an address space reservation (size is always a multiple of
  // what page_size() returned) within which mappings will go, or fails with an
  // errno code.  The returned pointer is the place in the local address space
  // that was reserved.  If this fails, then no other methods will be called.
  // On success, only this same object will be used for the following methods
  // and they will only be passed this whole-page address ranges inside
  { mmapper.reserve(size) } -> cpp::same_as<cpp::expected<void*, int>>;

  // This reclaims the address space returned by a previous Reserve() call on
  // the same object; mapping calls may have been made (success or failure).
  { mmapper.reclaim(ptr, size) };

  // This is called with a page-aligned range inside what Reserve() reserved.
  // It maps writable zero-fill pages there, or fails with an errno code.
  { mmapper.map_zero_fill(ptr, size, prot) } -> cpp::same_as<cpp::expected<void, int>>;

  // This is called with a page-aligned range inside what Reserve() reserved.
  // It maps pages from the file there with the given PROT_* flags.
  { mmapper.map_from_file(ptr, size, prot, fd, offset) } -> cpp::same_as<cpp::expected<void, int>>;

  // This is called with a misaligned range inside what Reserve() reserved.
  // It reads contents (less than a page) from the file at the given offset.
  { mmapper.read_from_file(ptr, size, fd, offset) } -> cpp::same_as<cpp::expected<void, int>>;

  // This is called with a range of aligned, whole pages previously mapped by
  // MapZeroFill and/or MapFromFile as writable.  Change them to PROT_READ.
  { mmapper.make_read_only(ptr, size) } -> cpp::same_as<cpp::expected<void, int>>;
};

// The default implementation just uses the POSIX <sys/mman.h> calls directly.
struct PosixMmapper {
  using File = int;

  [[gnu::const]] LIBC_INLINE static size_t page_size() { return posix_compat::get_page_size(); }

  LIBC_INLINE cpp::expected<void*, int> reserve(size_t vaddr_size) const {
    void* ptr = posix_compat::mmap(nullptr, vaddr_size, PROT_NONE, MAP_ANON | MAP_PRIVATE, -1, 0);
    if (ptr == MAP_FAILED) [[unlikely]] {
      return cpp::unexpected{libc_errno};
    }
    return cpp::ok(ptr);
  }

  LIBC_INLINE void reclaim(void* ptr, size_t size) const { posix_compat::munmap(ptr, size); }

  LIBC_INLINE cpp::expected<void, int> map_zero_fill(void* ptr, size_t size, int prot) const {
    if (posix_compat::mmap(ptr, size, prot, MAP_FIXED | MAP_PRIVATE | MAP_ANON, -1, 0) == MAP_FAILED)
        [[unlikely]] {
      return cpp::unexpected{libc_errno};
    }
    return cpp::ok();
  }

  LIBC_INLINE cpp::expected<void, int> map_from_file(void* ptr, size_t size, int prot, int fd, off_t offset) const {
    if (posix_compat::mmap(ptr, size, prot, MAP_FIXED | MAP_PRIVATE, fd, offset) == MAP_FAILED) [[unlikely]] {
      return cpp::unexpected{libc_errno};
    }
    return cpp::ok();
  }

  LIBC_INLINE cpp::expected<void, int> read_from_file(void* ptr, size_t size, int fd, off_t offset) const {
    ssize_t n = posix_compat::pread(fd, ptr, size, offset);
    if (n < 0) [[unlikely]] {
      return cpp::unexpected{libc_errno};
    }
    if (n != static_cast<ssize_t>(size)) [[unlikely]] {
      return cpp::unexpected{EIO};
    }
    return cpp::ok();
  }

  LIBC_INLINE cpp::expected<void, int> make_read_only(void* ptr, size_t size) const {
    if (posix_compat::mprotect(ptr, size, PROT_READ) != 0) [[unlikely]] {
      return cpp::unexpected{libc_errno};
    }
    return cpp::ok();
  }
};
static_assert(MmapperApi<PosixMmapper>);

template <MmapperApi Mmapper = PosixMmapper>
class MmapLoader {
 public:
  // This is returned by Commit(), which completes the use of an MmapLoader.
  // It represents the capability to apply RELRO protections to a loaded image.
  // Unlike the MmapLoader object itself, its lifetime is not tied to the image
  // mappings.  After Commit(), the image mapping won't be destroyed by the
  // MmapLoader's destructor.
  //
  // Note this object holds the Mmapper object moved from the creating
  // MmapLoader, and will that same object for its MakeReadOnly call.
  class Relro {
   public:
    LIBC_INLINE Relro() = default;

    // Movable, not copyable: the object represents capability ownership.
    Relro(const Relro&) = delete;
    LIBC_INLINE Relro(Relro&&) = default;

    Relro& operator=(const Relro&) = delete;
    LIBC_INLINE Relro& operator=(Relro&&) = default;

    // This is the only method that can be called, and it must be last.
    // It makes the RELRO region passed to MmapLoader::Commit read-only.
    [[nodiscard]] LIBC_INLINE bool commit(auto& diag) && {
      if (start) {
        auto result = _mapper.make_read_only(start, size);
        if (!result.has_value()) [[unlikely]] {
          diag.system_error("cannot protect PT_GNU_RELRO region: ",
                           PosixError{result.error()});
          return false;
        }
      }
      return true;
    }

   private:
    friend MmapLoader;

    LIBC_INLINE Relro(Mmapper&& mapper, const auto& region, uintptr_t load_bias) : _mapper{cpp::move(mapper)} {
      if (!region.empty()) {
        start = reinterpret_cast<void*>(region.start + load_bias);
        size = region.size();
      }
    }

    void* start = nullptr;
    size_t size = 0;
    [[no_unique_address]] Mmapper _mapper;
  };

  LIBC_INLINE MmapLoader()
    requires cpp::default_initializable<Mmapper>
      : MmapLoader(Mmapper{}) {}

  LIBC_INLINE explicit MmapLoader(size_t page_size)
    requires cpp::default_initializable<Mmapper>
      : MmapLoader(Mmapper{}, page_size) {}

  LIBC_INLINE explicit MmapLoader(Mmapper mapper)
      : _mapper(cpp::move(mapper)), _page_size(Mmapper::page_size()) {}

  LIBC_INLINE explicit MmapLoader(Mmapper mapper, size_t page_size)
      : _mapper(cpp::move(mapper)), _page_size(page_size) {}

  LIBC_INLINE MmapLoader(MmapLoader&& other) noexcept
      : _memory{cpp::exchange(other._memory, {})}, _page_size(other._page_size) {}

  LIBC_INLINE MmapLoader& operator=(MmapLoader&& other) noexcept {
    _memory = cpp::exchange(other._memory, {});
    _page_size = other._page_size;
    return *this;
  }

  LIBC_INLINE ~MmapLoader() {
    if (!image().empty()) {
      posix_compat::munmap(image().data(), image().size());
    }
  }

  [[gnu::const]] LIBC_INLINE size_t page_size() const { return _page_size; }

  // This takes a LoadInfo object describing segments to be mapped in and an
  // opened fd from which the file contents should be mapped. It returns true
  // on success and false otherwise, in which case a diagnostic will be emitted
  // to diag.
  //
  // When Load() is called, one should assume that the address space of the
  // caller has a new mapping whether the call succeeded or failed. The mapping
  // is tied to the lifetime of the MmapLoader until Commit() is
  // called. Without committing, the destructor of the MmapLoader will destroy
  // the mapping.
  //
  // Logically, Commit() isn't sensible after Load has failed.
  template <class Diagnostics, class LoadInfo>
  [[nodiscard]] LIBC_INLINE bool load(Diagnostics& diag, const LoadInfo& load_info, const Mmapper::File& fd) {
    // Make a mapping large enough to fit all segments. This mapping will be
    // placed wherever the OS wants, achieving ASLR. We will later map the
    // segments at their specified offsets into this mapping. PROT_NONE is
    // important so that any holes in the layout of the binary will trap if
    // touched.
    cpp::expected<void*, int> map = _mapper.reserve(load_info.vaddr_size());
    if (!map.has_value()) [[unlikely]] {
      return diag.system_error("couldn't mmap address range of size", load_info.vaddr_size(), ": ",
                              PosixError{map.error()});
    }
    _memory.set_image({static_cast<cpp::byte*>(*map), load_info.vaddr_size()});
    _memory.set_base(load_info.vaddr_start());

    constexpr auto PROT = [](const auto& s) constexpr {
      return (s.readable() ? PROT_READ : 0) | (s.writable() ? PROT_WRITE : 0) |
             (s.executable() ? PROT_EXEC : 0);
    };

    // Load segments are divided into 2 or 3 regions depending on segment.
    // [file pages]*[intersecting page]?[anon pages]*
    //
    // * "file pages" are present when filesz > 0
    // * "anon pages" are present when memsz > filesz.
    // * "intersecting page" exists when both file pages and anon pages exist,
    //   and file pages are not an exact multiple of pagesize. At most a **single**
    //   intersecting page exists.
    //
    // **Note:**: The MmapLoader performs only two mappings.
    //    * Mapping file pages up to the last full page of file data.
    //    * Mapping anonymous pages, including the intersecting page, to the end of the segment.
    //
    // After the second mapping, the MmapLoader then reads in the partial file data into the
    // intersecting page.
    //
    // The alternative would be to map filesz page rounded up into memory and then zero out the
    // zero fill portion of the intersecting page. This isn't preferable because we would
    // immediately cause a page fault and spend time zero'ing a page when the OS may already have
    // copied this page for us.
    auto mapper = [base = reinterpret_cast<cpp::byte*>(*map), vaddr_start = load_info.vaddr_start(),
                   PROT, &fd, &diag, this](const auto& segment) {
      cpp::byte* addr = base + (segment.vaddr() - vaddr_start);
      size_t map_size = segment.filesz();
      size_t zero_size = 0;
      size_t copy_size = 0;
      if (segment.memsz() > segment.filesz()) {
        copy_size = map_size & (page_size() - 1);
        map_size &= -page_size();
        zero_size = segment.memsz() - map_size;
      }

      if (map_size > 0) {
        auto result = _mapper.map_from_file(addr, map_size, PROT(segment), fd, segment.offset());
        if (!result.has_value()) [[unlikely]] {
          diag.system_error("couldn't mmap ", map_size, " bytes at offset ", segment.offset(), ": ",
                           PosixError{result.error()});
          return false;
        }
        addr += map_size;
      }
      if (zero_size > 0) {
        auto result = _mapper.map_zero_fill(addr, zero_size, PROT(segment));
        if (!result.has_value()) [[unlikely]] {
          diag.system_error("couldn't mmap ", zero_size,
                           " anonymous bytes: ", PosixError{result.error()});
          return false;
        }
      }
      if (copy_size > 0) {
        auto result = _mapper.read_from_file(addr, copy_size, fd, segment.offset() + map_size);
        if (!result.has_value()) [[unlikely]] {
          diag.system_error("couldn't pread ", copy_size, " bytes ",
                           FileOffset{segment.offset() + map_size},
                           PosixError{result.error()});
          return false;
        }
      }

      return true;
    };

    return load_info.visit_segments(mapper);
  }

  // After Load(), this is the bias added to the given LoadInfo::vaddr_start()
  // to find the runtime load address.
  LIBC_INLINE uintptr_t load_bias() const {
    return reinterpret_cast<uintptr_t>(image().data()) - _memory.base();
  }

  // This returns the DirectMemory of the mapping created by Load(). It should not be used after
  // destruction or after Commit(). If Commit() has been called before destruction then the
  // address range will continue to be usable, in which case one should save the object's
  // image() before Commit().
  LIBC_INLINE DirectMemory& memory() { return _memory; }

  // Commit is used to keep the mapping created by Load around even after the
  // MmapLoader object is destroyed.  It takes a RELRO region as returned by
  // LoadInfo::RelroBounds, and yields a Relro object (see above).  This method
  // is inherently the last thing called on the object if it is used.  Use like
  // `auto relro = std::move(loader).Commit(relro_bounds);`.  After any
  // relocation modifications to mapped segment memory, call
  // `std::move(relro).Commit();`.
  //
  // Note this moves the Mmapper object used at construction into the returned
  // Relro object.  That same object will be used for the MakeReadOnly call
  // made by Relro::Commit().
  template <class Region>
  [[nodiscard]] LIBC_INLINE Relro commit(const Region& relro_bounds) && {
    Relro relro{cpp::move(_mapper), relro_bounds, load_bias()};
    _memory.set_image({});
    return relro;
  }

 private:
  LIBC_INLINE cpp::span<cpp::byte> image() const { return _memory.image(); }
  LIBC_INLINE uintptr_t base() const { return _memory.base(); }

  DirectMemory _memory;
  [[no_unique_address]] Mmapper _mapper;
  size_t _page_size;
};

// Deduction guides.

template <class Mmapper>
MmapLoader(Mmapper, size_t) -> MmapLoader<Mmapper>;

template <cpp::convertible_to<size_t> Size>
MmapLoader(Size) -> MmapLoader<>;

template <class Mmapper>
MmapLoader(Mmapper) -> MmapLoader<Mmapper>;

}  // namespace elfldltl
} // namespace LIBC_NAMESPACE_DECL

#endif // LLVM_LIBC_SRC___SUPPORT_ELFLDLTL_MMAP_LOADER_H
