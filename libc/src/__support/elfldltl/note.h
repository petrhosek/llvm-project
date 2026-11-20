//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_LIBC_SRC___SUPPORT_ELFLDLTL_NOTE_H
#define LLVM_LIBC_SRC___SUPPORT_ELFLDLTL_NOTE_H

#include "src/__support/macros/attributes.h"
#include "src/__support/macros/config.h"
#include "src/__support/CPP/expected.h"

#include "src/__support/libc_assert.h"
#include "hdr/stdint_proxy.h"
#include "hdr/types/FILE.h"
#include "hdr/func/putc.h"
#include "src/__support/CPP/optional.h"
#include "src/__support/CPP/span.h"
#include "src/__support/CPP/string_view.h"
#include "src/__support/CPP/tuple.h"
#include "src/__support/CPP/type_traits.h"
#include "src/string/memory_utils/inline_memcpy.h"
#include "src/__support/CPP/utility.h"

#include "src/__support/elfldltl/layout.h"
#include "src/__support/elfldltl/memory.h"
#include "src/__support/elfldltl/phdr.h"

namespace LIBC_NAMESPACE_DECL {
namespace elfldltl {

// The usual way to use the note parser is via elfldltl::Elf<...>::NoteSegment,
// which is an alias for the NoteSegment class defined below.

// This represents one decoded ELF note.  It's created ephemerally to yield
// views on the name and desc (payload), along with the type value.
struct ElfNote {
  using Bytes = cpp::span<const cpp::byte>;

  LIBC_INLINE constexpr ElfNote() = default;

  LIBC_INLINE constexpr ElfNote(const ElfNote&) = default;

  template <typename Header>
  LIBC_INLINE ElfNote(const Header& nhdr, Bytes note)
      : name(cpp::string_view{reinterpret_cast<const char*>(note.data()), note.size()}.substr(
            nhdr.name_offset(), nhdr.namesz)),
        desc(note.subspan(nhdr.desc_offset(), nhdr.descsz)),
        type(nhdr.type) {}

  LIBC_INLINE constexpr ElfNote& operator=(const ElfNote& other) = default;

  // Match against an expected name.
  template <size_t N>
  LIBC_INLINE constexpr bool is(const char (&that_name)[N]) const {
    return name == cpp::string_view{that_name, N};
  }

  // Match against an expected name and type.
  template <typename T, size_t N>
  LIBC_INLINE constexpr bool is(const char (&that_name)[N], const T& that_type) const {
    static_assert(sizeof(T) <= sizeof(uint32_t));
    return type == static_cast<uint32_t>(that_type) && is(that_name);
  }

  // Match a GNU build ID note.
  LIBC_INLINE constexpr bool is_build_id() const { return is("GNU", ElfNoteType::kGnuBuildId); }

  // Call `out(char)` to emit each desc byte in hex.
  template <typename Out>
  LIBC_INLINE constexpr void hex_dump(Out&& out) const {
    constexpr auto& DIGITS = "0123456789abcdef";
    for (auto byte : desc) {
      auto x = static_cast<uint8_t>(byte);
      out(DIGITS[x >> 4]);
      out(DIGITS[x & 0xf]);
    }
  }

  // Send the hex string of desc to the stdio stream.
  LIBC_INLINE void hex_dump(FILE* f) const {
    hex_dump([f](char c) { ::putc(c, f); });
  }

  // Return the number of characters HexDump() will write.
  LIBC_INLINE constexpr size_t hex_size() const { return desc.size() * 2; }

  // Fill a fixed-sized buffer with as many hex characters as will fit.
  template <size_t N>
  LIBC_INLINE constexpr cpp::string_view hex_string(char (&buffer)[N]) const {
    size_t i = 0;
    hex_dump([&](char c) {
      if (i < N) {
        buffer[i++] = c;
      }
    });
    return {buffer, i};
  }

  cpp::string_view name;
  Bytes desc;
  uint32_t type = 0;
};

// This is a forward-iterable container view of notes in a note segment,
// constructible from the raw bytes.
template <ElfData Data = ElfData::kNative>
class ElfNoteSegment {
 public:
  using Bytes = ElfNote::Bytes;

  using Nhdr = LayoutBase<Data>::Nhdr;

  class Iterator {
   public:
    LIBC_INLINE constexpr Iterator() = default;
    LIBC_INLINE constexpr Iterator(const Iterator&) = default;

    LIBC_INLINE constexpr bool operator==(const Iterator& other) const {
      return other._notes.data() == _notes.data() && other._notes.size() == _notes.size();
    }

    LIBC_INLINE constexpr bool operator!=(const Iterator& other) const { return !(*this == other); }

    LIBC_INLINE ElfNote operator*() const {
      LIBC_ASSERT(check(_notes));
      return {header(_notes), _notes};
    }

    LIBC_INLINE Iterator& operator++() {  // prefix
      LIBC_ASSERT(check(_notes));
      _notes = _notes.subspan(header(_notes).size_bytes());
      if (!check(_notes)) {
        // Ignore any odd bytes at the end of the segment and move to end()
        // state if there isn't space for another note.
        _notes = _notes.subspan(_notes.size());
      }
      LIBC_ASSERT(_notes.empty() || check(_notes));
      return *this;
    }

    LIBC_INLINE Iterator operator++(int) {  // postfix
      Iterator result = *this;
      ++*this;
      return result;
    }

   private:
    friend ElfNoteSegment;

    // notes_ holds the remainder to be iterated over.  It's always empty (the
    // end() state), or else contains at least one whole valid note.

    LIBC_INLINE explicit constexpr Iterator(Bytes notes) : _notes(notes) {
      LIBC_ASSERT(_notes.empty() || check(_notes));
    }

    Bytes _notes;
  };

  using const_iterator = Iterator;

  LIBC_INLINE constexpr ElfNoteSegment() = default;

  LIBC_INLINE constexpr ElfNoteSegment(const ElfNoteSegment&) = default;

  LIBC_INLINE explicit constexpr ElfNoteSegment(Bytes notes)
      : _notes(notes.size() < sizeof(Nhdr) ? Bytes{} : notes) {}

  LIBC_INLINE constexpr ElfNoteSegment& operator=(const ElfNoteSegment&) = default;

  LIBC_INLINE constexpr ElfNoteSegment& operator=(Bytes notes) noexcept {
    *this = ElfNoteSegment(notes);
    return *this;
  }

  LIBC_INLINE Iterator begin() const { return check(_notes) ? Iterator{_notes} : end(); }

  LIBC_INLINE Iterator end() const { return Iterator{_notes.subspan(_notes.size())}; }

 private:
  // This is safe only if the size has been checked.
  LIBC_INLINE static Nhdr header(Bytes data) {
    LIBC_ASSERT(data.size_bytes() >= sizeof(Nhdr));
    // Use memcpy just in case the data is not properly aligned in memory.
    Nhdr nhdr;
    inline_memcpy(&nhdr, data.data(), sizeof(nhdr));
    return nhdr;
  }

  // Returns true if the data starts with a valid note.
  LIBC_INLINE static bool check(Bytes data) {
    return data.size() >= sizeof(Nhdr) && check(header(data), data.size());
  }

  // Returns true if the header is valid for the given size.
  LIBC_INLINE static constexpr bool check(const Nhdr& hdr, size_t size) {
    // Take pains to avoid integer overflow.
    const size_t name_pad = Nhdr::align(hdr.namesz) - hdr.namesz;
    const size_t desc_pad = Nhdr::align(hdr.descsz) - hdr.descsz;
    return size - hdr.name_offset() >= hdr.namesz &&
           size - hdr.name_offset() - hdr.namesz >= name_pad &&
           size - hdr.desc_offset() >= hdr.descsz &&
           size - hdr.desc_offset() - hdr.descsz >= desc_pad;
  }

  Bytes _notes;
};

// This is a shared base class for elfldltl::PhdrFileNoteObserver and
// elfldltl::PhdrMemoryNoteObserver, see below.

template <ElfData Data, typename... Callback>
class PhdrNoteObserverBase {
 public:
  static_assert((cpp::is_invocable_r_v<cpp::expected<bool, cpp::failed>, Callback, ElfNote> && ...));

  using NoteSegment = ElfNoteSegment<Data>;

  PhdrNoteObserverBase() = delete;

  LIBC_INLINE constexpr PhdrNoteObserverBase(const PhdrNoteObserverBase&) = default;
  LIBC_INLINE constexpr PhdrNoteObserverBase(PhdrNoteObserverBase&&) = default;

  LIBC_INLINE constexpr PhdrNoteObserverBase& operator=(const PhdrNoteObserverBase&) = default;
  LIBC_INLINE constexpr PhdrNoteObserverBase& operator=(PhdrNoteObserverBase&&) = default;

  template <class Diag>
  LIBC_INLINE bool finish(Diag& diag) {
    return true;
  }

 protected:
  LIBC_INLINE explicit constexpr PhdrNoteObserverBase(Callback... callback)
      : _callback{cpp::forward<Callback>(callback)...} {}

  LIBC_INLINE constexpr bool all_callbacks_done() const {
    constexpr auto ALL_CALLBACKS_DONE = [](const auto&... callback) -> bool {
      return (!callback && ...);
    };
    return cpp::apply(ALL_CALLBACKS_DONE, _callback);
  }

  LIBC_INLINE constexpr bool do_callbacks(ElfNote::Bytes bytes) {
    for (const ElfNote& note : NoteSegment{bytes}) {
      auto all_callbacks_ok = [&note](auto&&... callback) -> bool {
        auto do_callback = [&note](auto& callback) -> bool {
          if (callback) {
            cpp::expected<bool, cpp::failed> result = (*callback)(note);
            if (!result.has_value()) [[unlikely]] {
              return false;
            }
            // This callback was happy.  Does it want more calls?
            if (!result.value()) {
              callback.reset();
            }
          }
          return true;
        };
        return (do_callback(callback) && ...);
      };
      if (!cpp::apply(all_callbacks_ok, _callback)) [[unlikely]] {
        return false;
      }
    }
    return true;
  }

 private:
  cpp::tuple<cpp::optional<Callback>...> _callback;
};

// elfldltl::PhdrFileNoteObserver(file_api_object, callback...) can be passed
// to elfldltl::DecodePhdrs to call each callback, as if a function with the
// type `fit::result<fit::failed, bool>(ElfNote)`, on each note in the file.
// It returns false the first time there in an error return from a callback, or
// earlier if there is a problem reading notes from the file.  The callback's
// bool success value says whether this callback needs to be called again for
// future notes.  When no callback wants to see more notes, the observer will
// stop decoding them but still return true so the calling DecodePhdrs pass
// continues to call other observers.
//
// This will read both allocated and non-allocated notes, but always read them
// from the file rather than from memory (for allocated notes, it should be the
// same data as if the file were loaded into memory and then the notes read out
// of memory, unless the note contents are writable or RELRO data).
template <ElfData Data, class File, class Allocator, typename... Callback>
class PhdrFileNoteObserver
    : public PhdrObserver<PhdrFileNoteObserver<Data, File, Allocator, Callback...>,
                          ElfPhdrType::kNote>,
      public PhdrNoteObserverBase<Data, Callback...> {
 public:
  using Base = PhdrNoteObserverBase<Data, Callback...>;

  PhdrFileNoteObserver() = delete;

  // Copyable and/or movable if Allocator and Callback are.
  LIBC_INLINE constexpr PhdrFileNoteObserver(const PhdrFileNoteObserver&) = default;
  LIBC_INLINE constexpr PhdrFileNoteObserver(PhdrFileNoteObserver&&) noexcept = default;

  template <ElfApi Elf>
  LIBC_INLINE explicit constexpr PhdrFileNoteObserver(Elf&& elf, File& file, Allocator allocator,
                                          Callback... callback)
      : Base{cpp::forward<Callback>(callback)...}, _file(&file), _allocator(cpp::move(allocator)) {
    static_assert(cpp::decay_t<Elf>::DATA == Data);
    static_assert(cpp::is_copy_constructible_v<PhdrFileNoteObserver> ==
                  (cpp::is_copy_constructible_v<Allocator> &&
                   (cpp::is_copy_constructible_v<Callback> && ...)));
    static_assert(cpp::is_move_constructible_v<PhdrFileNoteObserver> ==
                  (cpp::is_move_constructible_v<Allocator> &&
                   (cpp::is_move_constructible_v<Callback> && ...)));
    static_assert(
        cpp::is_copy_assignable_v<PhdrFileNoteObserver> ==
        (cpp::is_copy_assignable_v<Allocator> && (cpp::is_copy_assignable_v<Callback> && ...)));
    static_assert(
        cpp::is_move_assignable_v<PhdrFileNoteObserver> ==
        (cpp::is_move_assignable_v<Allocator> && (cpp::is_move_assignable_v<Callback> && ...)));
  }

  // Copy-assignable and/or move-assignable if Allocator and Callback are.
  LIBC_INLINE constexpr PhdrFileNoteObserver& operator=(const PhdrFileNoteObserver&) = default;
  LIBC_INLINE constexpr PhdrFileNoteObserver& operator=(PhdrFileNoteObserver&&) noexcept = default;

  template <class Diag, typename Phdr>
  LIBC_INLINE constexpr bool observe(Diag& diag, PhdrTypeMatch<ElfPhdrType::kNote> type, const Phdr& phdr) {
    if (phdr.filesz == 0) [[unlikely]] {
      return true;
    }

    // Short-circuit if all no more per-note callbacks are necessary.  We're
    // still getting Observe calls because we return true to indicate no error.
    if (this->all_callbacks_done()) {
      return true;
    }

    auto bytes = _file->template read_array_from_file<cpp::byte>(phdr.offset, _allocator, phdr.filesz);
    if (!bytes) [[unlikely]] {
      return diag.format_error("failed to read note segment from file");
    }

    return this->do_callbacks(*bytes);
  }

 private:
  File* _file;
  Allocator _allocator;
};

// Deduction guide.  When used without template parameters, the first
// constructor argument is an empty Elf<...> object to identify the format; the
// second is always an lvalue reference (see memory.h); the third is forwarded
// as the allocator object used by File::ReadArrayFromFile<std::byte>; while
// the later arguments (some objects invocable as if functions with type
// `fit::result<fit::failed, bool>(ElfNote)`) are moved or copied so they can
// safely be temporaries.  Use std::ref or std::cref to make the
// PhdrFileNoteObserver object hold a callback by reference instead.
template <ElfApi Elf, class File, typename Allocator, typename... Callback>
PhdrFileNoteObserver(Elf&&, File&, Allocator&&, Callback&&...)
    -> PhdrFileNoteObserver<cpp::decay_t<Elf>::DATA, File, cpp::decay_t<Allocator>,
                            cpp::decay_t<Callback>...>;

// elfldltl::PhdrMemoryNoteObserver works like elfldltl::PhdrFileNoteObserver,
// but reads PT_NOTE contents from an ELF file's in-memory image via the Memory
// API (using p_vaddr and p_memsz) in place of reading from the ELF file itself
// via the File API (using p_offset and p_filesz).
template <ElfData Data, class Memory, typename... Callback>
class PhdrMemoryNoteObserver
    : public PhdrObserver<PhdrMemoryNoteObserver<Data, Memory, Callback...>, ElfPhdrType::kNote>,
      public PhdrNoteObserverBase<Data, Callback...> {
 public:
  using Base = PhdrNoteObserverBase<Data, Callback...>;

  PhdrMemoryNoteObserver() = delete;

  // Copyable and/or movable if Callback is.
  LIBC_INLINE constexpr PhdrMemoryNoteObserver(const PhdrMemoryNoteObserver&) = default;
  LIBC_INLINE constexpr PhdrMemoryNoteObserver(PhdrMemoryNoteObserver&&) noexcept = default;

  template <ElfApi Elf>
  LIBC_INLINE explicit constexpr PhdrMemoryNoteObserver(Elf&& elf, Memory& memory, Callback... callback)
      : Base{cpp::forward<Callback>(callback)...}, _memory(&memory) {
    static_assert(cpp::decay_t<Elf>::DATA == Data);
    static_assert(cpp::is_copy_constructible_v<PhdrMemoryNoteObserver> ==
                  (cpp::is_copy_constructible_v<Callback> && ...));
    static_assert(cpp::is_move_constructible_v<PhdrMemoryNoteObserver> ==
                  (cpp::is_move_constructible_v<Callback> && ...));
    static_assert(cpp::is_copy_assignable_v<PhdrMemoryNoteObserver> ==
                  (cpp::is_copy_assignable_v<Callback> && ...));
    static_assert(cpp::is_move_assignable_v<PhdrMemoryNoteObserver> ==
                  (cpp::is_move_assignable_v<Callback> && ...));
  }

  // Copy-assignable and/or move-assignable if Callback is.
  LIBC_INLINE constexpr PhdrMemoryNoteObserver& operator=(const PhdrMemoryNoteObserver&) = default;
  LIBC_INLINE constexpr PhdrMemoryNoteObserver& operator=(PhdrMemoryNoteObserver&&) noexcept = default;

  template <class Diag, typename Phdr>
  LIBC_INLINE constexpr bool observe(Diag& diag, PhdrTypeMatch<ElfPhdrType::kNote> type, const Phdr& phdr) {
    if (phdr.memsz == 0) [[unlikely]] {
      return true;
    }

    // Short-circuit if all no more per-note callbacks are necessary.  We're
    // still getting Observe calls because we return true to indicate no error.
    if (this->all_callbacks_done()) {
      return true;
    }

    auto bytes = _memory->template read_array<cpp::byte>(phdr.vaddr, phdr.memsz);
    if (!bytes) [[unlikely]] {
      return diag.format_error("failed to read note segment from memory image");
    }

    return this->do_callbacks(*bytes);
  }

  template <class Diag>
  LIBC_INLINE bool finish(Diag& diag) {
    return true;
  }

 private:
  Memory* _memory;
  cpp::tuple<cpp::optional<Callback>...> _callback;
};

// Deduction guide, as for PhdrFileNoteObserver but with no allocator argument.
template <ElfApi Elf, class Memory, typename... Callback>
PhdrMemoryNoteObserver(Elf&&, Memory&, Callback&&...)
    -> PhdrMemoryNoteObserver<cpp::decay_t<Elf>::DATA, Memory, cpp::decay_t<Callback>...>;

// This returns a fit::result<fit::failed.bool >(ElfNote) callback object that
// can be passed to PhdrFileNoteObserver or PhdrMemoryNoteObserver.  That
// callback updates build_id to the file's (first) build ID note.  If the
// optional second argument is true, that callback returns fit::ok(false) after
// it's found the build ID, so that PhdrFileNoteObserver would continue to call
// additional callbacks on this and other notes rather than finish immediately.
LIBC_INLINE constexpr auto observe_build_id_note(cpp::optional<ElfNote>& build_id, bool keep_going = true) {
  return [keep_going, &build_id](const ElfNote& note) -> cpp::expected<bool, cpp::failed> {
    if (!build_id) {
      if (!note.is_build_id()) {
        return cpp::ok(true);
      }
      build_id = note;
    }
    if (!keep_going) {
      return cpp::unexpected(cpp::failed{});
    }
    return cpp::ok(false);
  };
}

}  // namespace elfldltl
} // namespace LIBC_NAMESPACE_DECL

#endif // LLVM_LIBC_SRC___SUPPORT_ELFLDLTL_NOTE_H
