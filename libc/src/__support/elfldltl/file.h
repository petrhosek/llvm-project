//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_LIBC_SRC___SUPPORT_ELFLDLTL_FILE_H
#define LLVM_LIBC_SRC___SUPPORT_ELFLDLTL_FILE_H

#include "src/__support/macros/attributes.h"
#include "src/__support/macros/config.h"
#include "src/__support/CPP/expected.h"

#include "src/__support/CPP/concepts.h"
#include "src/__support/CPP/optional.h"
#include "src/__support/CPP/span.h"
#include "src/__support/CPP/string_view.h"
#include "src/__support/CPP/type_traits.h"
#include "src/__support/CPP/utility.h"
#include "src/__support/CPP/memory.h"

#include "src/__support/elfldltl/diagnostics.h"
#include "src/__support/elfldltl/memory.h"

namespace LIBC_NAMESPACE_DECL {
namespace elfldltl {

template <typename Handle>
LIBC_INLINE auto default_make_invalid_handle() {
  return Handle();
}

// Classes derived from elfldltl::File instantiations should meet the
// elfldltl::FileWithDiagnosticsApi concept.  The constructor should take two
// arguments with deducible types.  Each of the two template parameters to the
// concept can either be a class template parameter to the implementation or
// just a function template parameter to its two-argument constructor.
template <class T, class Diagnostics, class Handle,
          auto MakeInvalidHandle = &default_make_invalid_handle<Handle>>
concept FileWithDiagnosticsApi =
    // Move-constructible, but not default-constructible or move-assignable.
    // The Diagnostics& is stored as a reference, but the Handle may move.
    cpp::move_constructible<T> && cpp::move_constructible<Handle> &&
    // The one-argument constructor requires Handle to be default-constructed.
    cpp::default_initializable<Handle> &&  //
    requires(Handle&& handle, Diagnostics& diag) {
      { MakeInvalidHandle() } -> cpp::convertible_to<Handle>;

      // Two-argument constructor: handle moved, diag always by reference.
      { T{cpp::forward<Handle>(handle), diag} };

      // One-argument constructor: MakeInvalidHandle() construction.
      { T{diag} };
    };

// elfldltl::File<Handle, Offset, Read, MakeInvalidHandle> implements the File
// API (see memory.h) by holding a Handle object and calling Read as a function
// fit::result<...>(Handle&, Offset, std::span<byte>) that returns some error
// value that Diagnostics::SystemError can handle.  MakeInvalidHandle can be
// supplied if default-construction isn't the way.
template <class Diagnostics, cpp::move_constructible Handle, cpp::integral Offset,
          cpp::invocable<Handle&, Offset, cpp::span<cpp::byte>> auto Read,
          cpp::invocable<> auto MakeInvalidHandle = &default_make_invalid_handle<Handle>>
  requires cpp::convertible_to<decltype(MakeInvalidHandle()), Handle>
class File {
 public:
  using offset_type = Offset;

  LIBC_INLINE File(const File&) noexcept(cpp::is_nothrow_copy_constructible_v<Handle>) = default;

  LIBC_INLINE File(File&&) noexcept(cpp::is_nothrow_move_constructible_v<Handle>) = default;
  LIBC_INLINE explicit File(Diagnostics& diag) : _diag(diag) {
    static_assert(FileWithDiagnosticsApi<File, Diagnostics, Handle, MakeInvalidHandle>);
  }

  LIBC_INLINE File(Handle handle, Diagnostics& diag) noexcept(cpp::is_nothrow_move_constructible_v<Handle>)
      : _handle(cpp::move(handle)), _diag(diag) {
    static_assert(FileWithDiagnosticsApi<File, Diagnostics, Handle, MakeInvalidHandle>);
  }

  LIBC_INLINE File& operator=(const File&) noexcept(cpp::is_nothrow_copy_assignable_v<Handle>) = default;

  LIBC_INLINE File& operator=(File&&) noexcept(cpp::is_nothrow_move_assignable_v<Handle>) = default;

  LIBC_INLINE const Handle& get() const { return _handle; }

  LIBC_INLINE Handle release() { return cpp::exchange(_handle, MakeInvalidHandle()); }

  template <typename T>
  LIBC_INLINE cpp::optional<T> read_from_file(Offset offset) {
    cpp::optional<T> result{cpp::in_place};
    cpp::span<T> data{cpp::addressof(result.value()), 1};
    finish_read_from_file(offset, data, result);
    return result;
  }

  template <typename T, ReadArrayFromFileAllocator<T> Allocator>
  LIBC_INLINE auto read_array_from_file(off_t offset, Allocator&& allocator, size_t count) {
    auto result = cpp::forward<Allocator>(allocator)(count);
    if (result) {
      cpp::span<T> data = *result;
      finish_read_from_file(offset, data, result);
    }
    return result;
  }

 protected:
  using UnsignedOffset = cpp::make_unsigned_t<Offset>;

  LIBC_INLINE Handle& handle() { return _handle; }
  LIBC_INLINE const Handle& handle() const { return _handle; }

 private:
  template <typename T, typename Result>
  LIBC_INLINE void finish_read_from_file(Offset offset, cpp::span<T> data, Result& result) {
    using namespace cpp::literals::string_view_literals;
    auto read = Read(_handle, offset, cpp::as_writable_bytes(data));
    if (!read.has_value()) {
      // FileOffset takes an unsigned type, but off_t is signed.
      // No value passed to Read should be negative.
      auto diagnose = [offset = static_cast<UnsignedOffset>(offset), bytes = data.size_bytes(),
                       this]<typename Error>(Error&& error) {
        _diag.system_error("cannot read "sv, bytes, " bytes"sv, FileOffset{offset}, ": "sv,
                          cpp::forward<Error>(error));
      };
      auto error = cpp::move(read).error();
      if (error == decltype(error){}) {
        // The default-initialized error type is used to mean EOF.
        diagnose("reached end of file"sv);
      } else {
        diagnose(cpp::move(error));
      }
      result = Result();
    }
  }

  Handle _handle = MakeInvalidHandle();
  Diagnostics& _diag;
};

}  // namespace elfldltl
} // namespace LIBC_NAMESPACE_DECL

#endif // LLVM_LIBC_SRC___SUPPORT_ELFLDLTL_FILE_H
