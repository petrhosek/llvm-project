//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_LIBC_SRC___SUPPORT_ELFLDLTL_MEMORY_H
#define LLVM_LIBC_SRC___SUPPORT_ELFLDLTL_MEMORY_H

#include "src/__support/macros/attributes.h"
#include "src/__support/macros/config.h"
#include "src/__support/CPP/inplace_vector.h"

#include "src/__support/libc_assert.h"
#include "src/__support/CPP/concepts.h"
#include "src/__support/CPP/cstddef.h"
#include "hdr/stdint_proxy.h"
#include "src/__support/CPP/functional.h"
#include "src/__support/CPP/memory.h"
#include "src/__support/CPP/optional.h"
#include "src/__support/CPP/span.h"
#include "src/__support/CPP/string_view.h"
#include "src/__support/CPP/tuple.h"
#include "src/__support/CPP/type_traits.h"
#include "src/__support/CPP/utility.h"

namespace LIBC_NAMESPACE_DECL {
namespace elfldltl {

// Various interfaces require a File or Memory type to access data structures.
//
// This header specifies the API contracts those template interfaces require,
// and provides an implementation for the simplest case.
//
// Both File and Memory types are not copied or moved, only used by reference.
// Each interface uses either the File API or the Memory API, but both APIs
// can be implemented by a single object when appropriate.
//
// The primary distinction between File and Memory is that methods for reading
// from File handle ownership since copying data into a local buffer may be
// required: the lifetime of the data read is tied to an owned object returned
// by the call (though it should be presumed that those objects are also only
// valid for the lifetime of the File object itself).  The Methods for reading
// from Memory instead simply return pointers (really references or spans) into
// mapped memory whose lifetime is that of the Memory object itself.
//
// The Memory API also has a write aspect, whereas File does only reading.  The
// Memory API is really the union of MemoryReader and MemoryWriter APIs.
//
// The methods on these objects all require an explicit template parameter for
// the datum type to be accessed in the File or Memory object.  This means
// there can't be a single C++20 concept for File or for Memory generically.
// Instead, each concept is parameterized for a particular list of types that
// its methods must work with.

template <class Memory, typename Size, typename T>
concept MemoryReaderForType =
    cpp::integral<Size> && requires(Memory& memory, Size address, Size count, T value) {
      // MemoryReader classes must provide these methods, which take a memory
      // address as used in the ELF metadata in this file, guaranteed to be
      // correctly aligned with respect to T.  They just return false for any
      // kind of failure (whether an invalid address range in the call, or an
      // underlying error in the backing memory), and the Memory object should
      // do its own error reporting by other means as a side effect.
      {
        // This returns a view of T[count] if that's accessible at the address.
        // The data must be permanently accessible for the lifetime of the
        // Memory object.
        memory.template read_array<T>(address, count)
      } -> cpp::same_as<cpp::optional<cpp::span<const T>>>;
      {
        // This is the same but for when the caller doesn't know the size of
        // the array.  So this returns a view of T[n] for some n > 0 that is
        // accessible, as much as is possibly accessible for valid RODATA in
        // the ELF file's memory image.  The caller will be doing random-access
        // that will only access the "actually valid" indices of the returned
        // span if the rest of the input data (e.g. relocation records) is also
        // valid.  Access past the true size of the array may return garbage
        // (unrelated parts of the ELF file's load image in memory), but
        // reading from pointers into anywhere in the span returned will at
        // least be safe to perform (for the lifetime of the Memory object).
        memory.template read_array<T>(address)
      } -> cpp::same_as<cpp::optional<cpp::span<const T>>>;
    };

// A general-purpose MemoryReader should work for all T, but templates taking a
// Memory object will constrain it to the types they actually use.
template <class Memory, typename Size, typename... Ts>
concept MemoryReader = (MemoryReaderForType<Memory, Size, Ts> && ...);

template <class Memory, typename Size, typename T>
concept MemoryWriterForType =
    cpp::integral<Size> && requires(Memory& memory, Size address, T value) {
      // MemoryWriter classes must provide these methods, which take a memory
      // address as used in the ELF metadata in this file, guaranteed to be
      // correctly aligned with respect to T.  They just return std::nullopt
      // for any kind of failure (whether an invalid address range in the call,
      // or an underlying error in the backing memory), and the Memory object
      // should do its own error reporting by other means as a side effect.
      {
        // This stores a T at the given address, which is in some writable
        // segment of the file previously arranged with this Memory object.  It
        // returns false if processing should fail early.  Note the explicit
        // template argument is always used to indicate the type whose
        // operator= will be called on the actual memory, so it is of the
        // explicitly intended width and can be a byte-swapping type.  The
        // value argument might be of the same type or of any type convertible
        // to it.
        memory.template store<T>(address, value)
      } -> cpp::convertible_to<bool>;

      {
        // This is like Store but it adds the argument to the word already in
        // place, i.e. the in-place addend.  Note T::operator= is always
        // called, not T::operator+=.
        memory.template store_add<T>(address, value)
      } -> cpp::convertible_to<bool>;
    };

// A general-purpose MemoryWriter should work for all T, but templates taking a
// Memory object will constrain it to the types they actually use.
template <class Memory, typename Size, typename... Ts>
concept MemoryWriter = (MemoryWriterForType<Memory, Size, Ts> && ...);

// A fully-general Memory object does all of them.
template <class Memory, typename Size, typename... Ts>
concept MemoryApi = MemoryReader<Memory, Size, Ts...> && MemoryWriter<Memory, Size, Ts...>;

// The File API methods return std::optional types, where they each can return
// std::nullopt for any kind of failure (whether an invalid address range in
// the call, or an underlying error in the backing memory); the File object
// does its own error reporting by other means as a side effect (rather than
// the caller doing anything but safely handling the failure to get that value
// and deciding whether to continue processing).
//
// Each exact value_type inside these std::optional return values is an
// implementation detail of the particular File object.  Thosed returned values
// must obey the concepts defined below, as instantiated for each datum type.

// This just unwraps some std::optional<T> type into its T, giving a constraint
// error if the parameter isn't actually some std::optional<T>.
template <class Optional>
  requires cpp::same_as<Optional, cpp::optional<typename Optional::value_type>>
using OptionalOf = Optional::value_type;

// Successfully reading a single datum of type T yields a value of an
// OwnedResult<T>.  Basically, this means it can be used as if it's a T: either
// it's a T or it's equivalent to a const T& that's valid for the lifetime of
// the File object.
template <class Result, typename T>
concept OwnedResult = cpp::same_as<Result, T> || cpp::convertible_to<const T&, Result>;

// OptionalOwnedResult<T> is std::optional of some OwnedResult<T> type.
template <class OptionalResult, typename T>
concept OptionalOwnedResult = OwnedResult<OptionalOf<OptionalResult>, T>;

// The ReadFromFile<T> reads a single datum of fixed size.  If this aspect of
// the File API is used alone then on allocation is required.  However, the
// return value is nonetheless an owning object that (presumably) must be kept
// alive as long it's used as const T&.  It also must be presumed valid only
// during the lifetime of the File object itself.  Or it might just be T--but
// if not then it may need to be copied to an explicitly typed T to be used
// longer than the File object itself.
template <class File, typename T, typename Size = size_t>
concept CanReadFromFile = requires(File& file, Size offset, Size count) {
  { file.template read_from_file<T>(offset) } -> OptionalOwnedResult<T>;
};

// Reading a variable-sized result from a File object may require a buffer to
// copy into.  So the method takes an Allocator object that _may or may not_ be
// called by the File object to create a buffer to copy into.  In a given call
// to read data of type T from the File, the allocator object in that call is
// specialized to T and returns an "owned array" object (or std::nullopt or
// allocation failure).  Rather than a traditional container API per se, this
// is rather a possibly-owning object that can be converted to a span<const T>.

// OwnedResultArray<T> is an object that owns some memory resource but that can
// be converted to std::span<const T>.
template <typename Result, typename T>
concept OwnedResultArray = cpp::convertible_to<Result, cpp::span<const T>>;

// OptionalOwnedResultArray<T> is std::optional of an OwnedResultArray<T> type.
template <class OptionalResult, typename T>
concept OptionalOwnedResultArray = OwnedResultArray<OptionalOf<OptionalResult>, T>;

// The allocator passed to ReadArrayFromFile<T> methods must be a callable
// object that returns std::optional of an OwnedResultArray<T> type.
template <class Allocator, typename T, typename Size = size_t>
concept ReadArrayFromFileAllocator =
    cpp::integral<Size> && requires(Allocator&& allocator, Size count) {
      { allocator(count) } -> OptionalOwnedResultArray<T>;
    };

// The other method required in the File API uses an allocator object.
template <class File, typename T, typename Allocator, typename Size = size_t>
concept CanReadArrayFromFile =
    ReadArrayFromFileAllocator<Allocator, T, Size> &&
    requires(File& file, Size offset, Allocator&& allocator, Size count) {
      {
        file.template read_array_from_file<T>(offset, allocator, count)
      } -> OptionalOwnedResultArray<T>;
    };

// The full File API requires both methods.  A general-purpose File should work
// for all T, but templates taking a File object will constrain it to the types
// they actually use.  Multiple ReadArrayFromFile<T> for different datum types
// T calls can't use the same allocator, but users of the File API will often
// often use a single template class to supply the allocator objects for all
// their calls, so the File object can be validated for calls made with
// allocator objects instantiated using the given Allocator template.
template <class File, template <typename> class Allocator, typename... Ts>
concept FileApiFor =
    ((CanReadFromFile<File, Ts> && CanReadArrayFromFile<File, Ts, Allocator<Ts>>) && ...);

// elfldltl::DirectMemory::ReadArrayFromFile ignores its Allocator argument,
// but other implementations need one.  A few common convenience Allocator
// implementations are provided here.

// This is the stub implementation of the Allocator API that can be used with
// DirectMemory or other implementations that never call it.
template <typename T>
struct NoArrayFromFile {
  // Define a Result type that has the right API.  It will never be returned.
  struct Result {
    LIBC_INLINE constexpr explicit(false) operator cpp::span<const T>() const { return {}; }
    LIBC_INLINE constexpr explicit(false) operator cpp::span<T>() { return {}; }
  };

  LIBC_INLINE constexpr cpp::optional<Result> operator()(size_t size) const { return cpp::nullopt; }
};

// This returns an Allocator API object File::ReadArrayFromFile that uses a
// Container API instantiation (see <lib/elfldltl/container.h>).  The explicit
// template parameter should be a specific ...::Container<T> instantiation to
// be used with ReadArrayFromFile<T> (which should already meet the Allocator
// API's return value requirement of being coercible to std::span<T> as
// contiguous containers do).  Note that this uses Container::resize and then
// overwrites the default-constructed contents, so it's not best suited for
// optimized use cases that should avoid the redundant default construction.
template <class Container, class Diagnostics>
LIBC_INLINE constexpr ReadArrayFromFileAllocator<typename Container::value_type> auto container_array_from_file(
    Diagnostics& diag, cpp::string_view error) {
  return [&diag, error](size_t size) -> cpp::optional<Container> {
    cpp::optional<Container> result{cpp::in_place};
    if (!result->resize(diag, error, size)) [[unlikely]] {
      return cpp::nullopt;
    }
    return result;
  };
}

// This is an implementation of the Allocator API for File::ReadArrayFromFile
// that uses a fixed-capacity cpp26::inplace_vector inside the allocator object
// itself.  Each call takes the next unused elements of that storage, so no two
// results share memory.  Each result is a std::span pointing into the
// allocator object, so returning results by value is cheap no matter how large
// MaxCount is.  The results are valid only as long as the allocator object.
// So the allocator object must be used as an lvalue that outlives the results:
// it cannot be copied, and calling it as an rvalue (e.g. on a temporary) is a
// compile-time error.  It simply fails if more than MaxCount elements in total
// would be needed.
template <typename T, size_t MaxCount>
class BufferArrayFromFile {
 public:
  LIBC_INLINE BufferArrayFromFile() = default;

  // The results point into this object, so it can't be copied or moved.
  BufferArrayFromFile(const BufferArrayFromFile&) = delete;
  BufferArrayFromFile& operator=(const BufferArrayFromFile&) = delete;

  LIBC_INLINE cpp::optional<cpp::span<T>> operator()(size_t size) & [[clang::lifetimebound]] {
    const size_t used = storage.size();
    if (size > storage.capacity() - used) {
      return cpp::nullopt;
    }
    storage.resize(used + size);
    return cpp::span<T>{storage}.subspan(used, size);
  }

  // The results would point into an object about to be destroyed.
  cpp::optional<cpp::span<T>> operator()(size_t size) && = delete;

 private:
  cpp::inplace_vector<T, MaxCount> storage;
};

// This does direct memory access to an ELF load image already mapped in.
// Addresses in the ELF metadata are relative to a given base address that
// corresponds to the beginning of the image this object points to.
class DirectMemory {
 public:
  LIBC_INLINE DirectMemory() = default;

  // The Memory API is always used by lvalue reference, so Memory objects don't
  // need to be either copyable or movable.  But DirectMemory is really just a
  // pointer holder, so it can be easily copied.
  LIBC_INLINE DirectMemory(const DirectMemory&) = default;

  // This takes a memory image and the file-relative address it corresponds to.
  // The one-argument form can be used to use the File API before the base is
  // known.  Then set_base must be called before using the Memory API.
  LIBC_INLINE explicit DirectMemory(cpp::span<cpp::byte> image, uintptr_t base = ~uintptr_t{})
      : _image(image), _base(base) {}

  LIBC_INLINE DirectMemory& operator=(const DirectMemory&) = default;

  LIBC_INLINE cpp::span<cpp::byte> image() const { return _image; }
  LIBC_INLINE void set_image(cpp::span<cpp::byte> image) { _image = image; }

  LIBC_INLINE uintptr_t base() const { return _base; }
  LIBC_INLINE void set_base(uintptr_t base) { _base = base; }

  // This returns an address in memory for an address in the loaded ELF file.
  template <typename T>
  LIBC_INLINE T* get_pointer(uintptr_t ptr) const {
    if (ptr < _base || ptr - _base >= _image.size() ||
        _image.size() - (ptr - _base) < pointer_size<T>()) [[unlikely]] {
      return nullptr;
    }
    return reinterpret_cast<T*>(&_image[ptr - _base]);
  }

  // Given a an address range previously handed out by GetPointer,
  // ReadArrayFromFile, or ReadArray, yield the address value that
  // must have been passed to ReadArray et al.
  template <typename T>
  LIBC_INLINE cpp::optional<uintptr_t> get_vaddr(cpp::span<const T> data) const {
    cpp::span bytes = cpp::as_bytes(data);
    if (bytes.data() < _image.data() || bytes.data() > &_image.back()) [[unlikely]] {
      return cpp::nullopt;
    }
    const size_t data_offset = bytes.data() - _image.data();
    if (_image.size_bytes() - data_offset < bytes.size_bytes()) [[unlikely]] {
      return cpp::nullopt;
    }
    return _base + data_offset;
  }

  template <typename T>
  LIBC_INLINE cpp::optional<uintptr_t> get_vaddr(const T* ptr) const {
    return get_vaddr(cpp::span{ptr, 1});
  }

  // File API assumes this file's first segment has page-aligned p_offset of 0.

  template <typename T>
  LIBC_INLINE cpp::optional<cpp::reference_wrapper<const T>> read_from_file(size_t offset) {
    if (offset >= _image.size()) [[unlikely]] {
      return cpp::nullopt;
    }
    auto memory = _image.subspan(offset);
    if (memory.size() < sizeof(T)) [[unlikely]] {
      return cpp::nullopt;
    }
    return cpp::cref(*reinterpret_cast<const T*>(memory.data()));
  }

  template <typename T, typename Allocator>
  LIBC_INLINE cpp::optional<cpp::span<const T>> read_array_from_file(size_t offset, Allocator&& allocator,
                                                      size_t count) {
    auto data = read_all<T>(offset);
    if (data.empty() || count > data.size()) [[unlikely]] {
      return cpp::nullopt;
    }
    return data.subspan(0, count);
  }

  // Memory API assumes the image represents the PT_LOAD segment layout of the
  // file by p_vaddr relative to the base address (not the raw file image by
  // p_offset).

  template <typename T>
  LIBC_INLINE cpp::optional<cpp::span<const T>> read_array(uintptr_t ptr, size_t count) {
    if (ptr < _base) [[unlikely]] {
      return cpp::nullopt;
    }
    return read_array_from_file<T>(ptr - _base, NoArrayFromFile<T>(), count);
  }

  template <typename T>
  LIBC_INLINE cpp::optional<cpp::span<const T>> read_array(uintptr_t ptr) {
    if (ptr < _base) [[unlikely]] {
      return cpp::nullopt;
    }
    auto data = read_all<T>(ptr - _base);
    if (data.empty()) [[unlikely]] {
      return cpp::nullopt;
    }
    return data;
  }

  // Note the argument is not of type T so that T can never be deduced from the
  // argument: the caller must use Store<T> explicitly to avoid accidentally
  // using the wrong type since lots of integer types are silently coercible to
  // other ones.  (The caller doesn't need to supply the U template parameter.)
  template <typename T, cpp::convertible_to<T> U>
  LIBC_INLINE bool store(uintptr_t ptr, U value) {
    if (auto word = get_pointer<T>(ptr)) [[likely]] {
      *word = value;
      return true;
    }
    return false;
  }

  // Note the argument is not of type T so that T can never be deduced from the
  // argument: the caller must use Store<T> explicitly to avoid accidentally
  // using the wrong type since lots of integer types are silently coercible to
  // other ones.  (The caller doesn't need to supply the U template parameter.)
  template <typename T, cpp::convertible_to<T> U>
  LIBC_INLINE bool store_add(uintptr_t ptr, U value) {
    if (auto word = get_pointer<T>(ptr)) [[likely]] {
      *word = *word + value;  // Don't assume T::operator+= works.
      return true;
    }
    return false;
  }

 private:
  template <typename T>
  LIBC_INLINE cpp::span<const T> read_all(size_t offset) {
    if (offset >= _image.size()) [[unlikely]] {
      return {};
    }
    auto memory = _image.subspan(offset);
    return {
        reinterpret_cast<const T*>(memory.data()),
        memory.size() / sizeof(T),
    };
  }

  template <typename T>
  LIBC_INLINE static constexpr size_t pointer_size() {
    if constexpr (cpp::is_function_v<T>) {
      return 1;
    } else {
      return sizeof(T);
    }
  }

  cpp::span<cpp::byte> _image;
  uintptr_t _base = 0;
};
}  // namespace elfldltl
} // namespace LIBC_NAMESPACE_DECL

#endif // LLVM_LIBC_SRC___SUPPORT_ELFLDLTL_MEMORY_H
