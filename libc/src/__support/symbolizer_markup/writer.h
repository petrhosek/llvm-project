//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_LIBC_SRC___SUPPORT_SYMBOLIZER_MARKUP_WRITER_H
#define LLVM_LIBC_SRC___SUPPORT_SYMBOLIZER_MARKUP_WRITER_H

#include "src/__support/macros/attributes.h"
#include "src/__support/macros/config.h"
#include "src/__support/CPP/array.h"
#include "src/__support/libc_assert.h"
#include "hdr/limits_macros.h"
#include "src/__support/CPP/concepts.h"
#include "src/__support/CPP/cstddef.h"
#include "hdr/stdint_proxy.h"
#include "src/__support/CPP/initializer_list.h"
#include "src/__support/CPP/limits.h"
#include "src/__support/CPP/span.h"
#include "src/__support/CPP/string_view.h"
#include "src/__support/CPP/utility.h"

namespace LIBC_NAMESPACE_DECL {
namespace symbolizer_markup {

// A supported output color, whose value derives from the corresponding SGR
// control sequence.
enum class Color : uint8_t {
  kDefault = 0,
  kBlack = 30,
  kRed = 31,
  kGreen = 32,
  kYellow = 33,
  kBlue = 34,
  kMagenta = 35,
  kCyan = 36,
  kWhite = 37,
};

// Permissions attached to a region of memory.
struct MemoryPermissions {
  bool read = false;
  bool write = false;
  bool execute = false;
};

// Writer emits symbolizer markup. Writing is abstracted by way of Sink, which
// is any type that is callable with a std::string_view argument.
//
// Each call represents a single markup element.
//
// Example usage:
// ```
//  symbolizer_markup::Writer writer(std::ref(sink));
//
//  // Color will persist until `red` goes out of scope, at which point it will
//  // return to the default.
//  auto red = writer.ChangeColor(symbolizer_markup::Color::kRed);
//
//  // Apart from ChangeColor(), calls can be chained.
//  writer.Reset()
//      .Newline()
//      .Symbol("foobar")
//      .Newline()
//      .Data("baz")
//      .Newline();
//
// ```
template <cpp::invocable<cpp::string_view> Sink>
class Writer {
 public:
  LIBC_INLINE explicit Writer(Sink sink) : _sink(cpp::move(sink)) {}

  //
  // Colorization.
  //
  // https://fuchsia.dev/fuchsia-src/reference/kernel/symbolizer_markup?hl=en#colorization
  //

  // Changes the output color, optionally boldened. Once the return value goes
  // out of scope, the color is changed back to the default. Among subsequent
  // calls, 'last wins'.
  LIBC_INLINE auto change_color(Color color, bool bold = false) {
    using namespace cpp::literals::string_view_literals;

    struct ResetColor {
      LIBC_INLINE ~ResetColor() { writer.literal("\033[0m"sv); }
      Writer& writer;
    };

    literal("\033["sv).decimal_digits(static_cast<unsigned int>(color)).literal('m');
    if (bold) {
      literal("\033[1m"sv);
    }

    return ResetColor{*this};
  }

  //
  // Presentation elements.
  //
  // https://fuchsia.dev/fuchsia-src/reference/kernel/symbolizer_markup?hl=en#presentation_elements
  //

  // Emits the markup for a symbol or type, given its linkage name.
  //
  // {{{symbol:$name}}}
  LIBC_INLINE Writer& symbol(cpp::string_view name) { return begin_element(SYMBOL).field(name).end_element(); }

  // Emits the markup for the memory address of a code location.
  //
  // {{{pc:$addr}}}
  LIBC_INLINE Writer& code(uint64_t pc) { return begin_element(PC).hex_field(pc).end_element(); }

  // Emits the markup for the memory address of a data location.
  //
  // {{{data:$addr}}}
  LIBC_INLINE Writer& data(uint64_t addr) { return begin_element(DATA).hex_field(addr).end_element(); }

  // Emits the markup for a backtrace frame off of the callstack.
  //
  // {{{bt:$frame:$pc:ra}}}
  LIBC_INLINE Writer& return_address_frame(unsigned int frame, uint64_t pc) {
    return begin_element(BT).decimal_field(frame).hex_field(pc).field(RA).end_element();
  }

  // Emits the markup for a backtrace frame leading into an interrupt.
  //
  // {{{bt:$frame:$pc:pc}}}
  LIBC_INLINE Writer& exact_pc_frame(unsigned int frame, uint64_t pc) {
    return begin_element(BT).decimal_field(frame).hex_field(pc).field(PC).end_element();
  }

  // TODO(https://fxbug.dev/42172753): Support the "hexdict" field.

  //
  // Trigger elements.
  //
  // https://fuchsia.dev/fuchsia-src/reference/kernel/symbolizer_markup?hl=en#trigger_elements
  //

  // Emits the markup for a dumpfile, given its type and name.
  //
  // {{{dumpfile:$type:$name}}}
  LIBC_INLINE Writer& dumpfile(cpp::string_view type, cpp::string_view name,
                   cpp::string_view name_suffix = "") {
    return begin_element(DUMPFILE).field(type).field(name).literal(name_suffix).end_element();
  }

  //
  // Contextual elements.
  //
  // https://fuchsia.dev/fuchsia-src/reference/kernel/symbolizer_markup?hl=en#contextual_elements
  //

  // Emits the markup to reset the context.
  //
  // {{{reset}}}
  LIBC_INLINE Writer& reset() { return begin_element(RESET).end_element(); }

  // Emits the markup for a given ELF module.
  //
  // {{{module:$id:$name:elf:$build_id}}}
  LIBC_INLINE Writer& elf_module(unsigned int id, cpp::string_view name, cpp::span<const cpp::byte> build_id) {
    return begin_element(MODULE)
        .decimal_field(id)
        .field(name)
        .field(ELF)
        .hex_field(build_id)
        .end_element();
  }

  // Emits the markup for the load image of a module. The given permissions
  // must admit at least one of reading, writing, or execution.
  //
  // {{mmap:$start:$size:load:$module_id:$perms:$static_start}}
  LIBC_INLINE Writer& load_image_mmap(uint64_t start, uint64_t size, unsigned int module_id,
                        const MemoryPermissions& perms, uint64_t static_start) {
    LIBC_ASSERT(perms.read || perms.write || perms.execute);
    char perm_str[3];
    size_t perm_size = 0;
    if (perms.read) {
      perm_str[perm_size++] = 'r';
    }
    if (perms.write) {
      perm_str[perm_size++] = 'w';
    }
    if (perms.execute) {
      perm_str[perm_size++] = 'x';
    }

    return begin_element(MMAP)
        .hex_field(start)
        .hex_field(size)
        .field(LOAD)
        .decimal_field(module_id)
        .field({perm_str, perm_size})
        .hex_field(static_start)
        .end_element();
  }

  //
  // Helpers for writing markup fragments.
  //

  LIBC_INLINE constexpr Writer& literal(cpp::string_view str) {
    if (!str.empty()) {
      _sink(str);
    }
    return *this;
  }

  LIBC_INLINE constexpr Writer& literal(cpp::initializer_list<cpp::string_view> strs) {
    for (cpp::string_view str : strs) {
      literal(str);
    }
    return *this;
  }

  LIBC_INLINE constexpr Writer& literal(char c) { return literal({&c, 1}); }

  LIBC_INLINE constexpr Writer& newline() { return literal('\n'); }

  // Emits "$prefix: ", a conventional way of establishing the context of a
  // line of emitted markup.
  LIBC_INLINE constexpr Writer& prefix(cpp::string_view prefix) {
    if (!prefix.empty()) {
      literal(prefix).literal(": ");
    }
    return *this;
  }

  // Emits the decimal digits for a given unsigned integer. Leading zeroes are
  // not emitted.
  LIBC_INLINE constexpr Writer& decimal_digits(uint64_t n) { return digits<10>(n); }

  // Emits the hexadecimal digits for a given unsigned integer. Leading zeroes
  // are not emitted, but a leading "0x is.
  LIBC_INLINE constexpr Writer& hex_digits(uint64_t n) { return literal(HEX_PREFIX).template digits<16>(n); }

  // Emits plain hex digits for each byte with no separators.
  LIBC_INLINE constexpr Writer& hex_string(cpp::span<const cpp::byte> bytes) {
    for (const cpp::byte byte : bytes) {
      const uint8_t b = static_cast<uint8_t>(byte);
      const char hex[2] = {HEX_DIGITS[b >> 4], HEX_DIGITS[b & 0xf]};
      literal({hex, 2});
    }
    return *this;
  }

 private:
  static LIBC_INLINE_VAR constexpr cpp::string_view DECIMAL_DIGITS = "0123456789";
  static LIBC_INLINE_VAR constexpr cpp::string_view HEX_DIGITS = "0123456789abcdef";

  // Defined here to limit `using namespace std::string_view_literals`
  //  everywhere.
  static LIBC_INLINE_VAR constexpr cpp::string_view BT = "bt";
  static LIBC_INLINE_VAR constexpr cpp::string_view DATA = "data";
  static LIBC_INLINE_VAR constexpr cpp::string_view DUMPFILE = "dumpfile";
  static LIBC_INLINE_VAR constexpr cpp::string_view ELF = "elf";
  static LIBC_INLINE_VAR constexpr cpp::string_view LOAD = "load";
  static LIBC_INLINE_VAR constexpr cpp::string_view MMAP = "mmap";
  static LIBC_INLINE_VAR constexpr cpp::string_view MODULE = "module";
  static LIBC_INLINE_VAR constexpr cpp::string_view PC = "pc";
  static LIBC_INLINE_VAR constexpr cpp::string_view RA = "ra";
  static LIBC_INLINE_VAR constexpr cpp::string_view RESET = "reset";
  static LIBC_INLINE_VAR constexpr cpp::string_view SYMBOL = "symbol";

  static LIBC_INLINE_VAR constexpr cpp::string_view BEGIN_ELEMENT = "{{{";
  static LIBC_INLINE_VAR constexpr cpp::string_view END_ELEMENT = "}}}";
  static LIBC_INLINE_VAR constexpr cpp::string_view HEX_PREFIX = "0x";

  // Emits the digits for a given unsigned integer, for a base of either 10 or
  // 16. Leading zeroes are not emitted.
  template <unsigned int Base>
  [[gnu::always_inline]] LIBC_INLINE constexpr Writer& digits(uint64_t n) {
    static_assert(Base == 10 || Base == 16);

    if (n == 0) {
      return literal('0');
    }

    constexpr size_t MAX_DIGITS = []() {
      if constexpr (Base == 16) {
        return sizeof(n) * CHAR_BIT / 4;
      } else {
        return cpp::numeric_limits<decltype(n)>::digits10;
      }
    }();
    cpp::array<char, MAX_DIGITS> digits_fn{};

    auto it = digits_fn.end();
    do {
      *--it = HEX_DIGITS[static_cast<size_t>(n % Base)];
      n /= Base;
    } while (n > 0);

    cpp::string_view str{it, digits_fn.end()};
    str.remove_prefix(str.find_first_not_of('0'));
    return literal(str);
  }

  LIBC_INLINE Writer& separator() { return literal(':'); }

  LIBC_INLINE Writer& begin_element(cpp::string_view name) { return literal(BEGIN_ELEMENT).literal(name); }

  LIBC_INLINE Writer& end_element() { return literal(END_ELEMENT); }

  //
  // Helpers for writing markup fields.
  //

  LIBC_INLINE Writer& field(cpp::string_view str) { return separator().literal(str); }

  LIBC_INLINE Writer& decimal_field(uint64_t n) { return separator().decimal_digits(n); }

  LIBC_INLINE Writer& hex_field(uint64_t n) { return separator().hex_digits(n); }

  LIBC_INLINE Writer& hex_field(cpp::span<const cpp::byte> bytes) {
    separator();
    return hex_string(bytes);
  }

  Sink _sink;
};

}  // namespace symbolizer_markup
} // namespace LIBC_NAMESPACE_DECL

#endif // LLVM_LIBC_SRC___SUPPORT_SYMBOLIZER_MARKUP_WRITER_H
