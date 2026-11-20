//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_LIBC_SRC___SUPPORT_SYMBOLIZER_MARKUP_LINE_BUFFERED_SINK_H
#define LLVM_LIBC_SRC___SUPPORT_SYMBOLIZER_MARKUP_LINE_BUFFERED_SINK_H

#include "src/__support/macros/attributes.h"
#include "src/__support/macros/config.h"
#include "src/__support/CPP/array.h"
#include "src/__support/libc_assert.h"
#include "src/__support/CPP/span.h"
#include "src/__support/CPP/string_view.h"
#include "src/__support/CPP/utility.h"

namespace LIBC_NAMESPACE_DECL {
namespace symbolizer_markup {

// symbolizer_markup::LineBuffered<Size>::Sink wraps another Sink and buffers.
// The Sink class is a template within a template so that its template
// parameter can be deduced, as in:
//
//   `symbolizer_markup::LineBuffered<kBufSz>::Sink sink{inner_sink};`
//
// The inner sink is any callable object as taken by symbolizer_markup::Writer,
// and the wrapped object has the same callable signature.
//
// The outer template's parameter gives the fixed size of a buffer inside the
// Sink object.  The inner sink is called with whole lines including '\n' at
// the end, or with a full buffer that's a partial line because the Writer
// produced a line longer than the buffer size (or didn't finish the line
// before the Sink object was destroyed).

template <size_t BufferSize>
struct LineBuffered {
  static LIBC_INLINE_VAR constexpr size_t BUFFER_SIZE = BufferSize;

  template <typename LineSink>
  class Sink {
   public:
    LIBC_INLINE constexpr Sink() = default;

    LIBC_INLINE constexpr explicit Sink(LineSink line_sink) : _line_sink{cpp::move(line_sink)} {}

    LIBC_INLINE void operator()(cpp::string_view str) {
      cpp::span left = cpp::span{buffer}.subspan(used);
      LIBC_ASSERT(!left.empty());  // Previous call should have flushed if full.
      while (!str.empty()) {
        size_t n = str.copy(left.data(), left.size());
        LIBC_ASSERT(n > 0);
        used += n;
        left = left.subspan(n);
        const char last = str.back();
        str.remove_prefix(n);
        if (left.empty() || last == '\n') {
          // The buffer is full, or the string ended with a newline.  We know
          // the markup generator always makes a separate call for a newline,
          // so we don't need to search the whole string it passed.
          cpp::string_view chunk{buffer.data(), buffer.size() - left.size()};
          used = 0;
          left = buffer;
          _line_sink(chunk);
        }
      }
      LIBC_ASSERT(!left.empty());  // Last iteration should have flushed if empty.
    }

    LIBC_INLINE ~Sink() {
      // The last use should have been a newline, but rather than enforce that,
      // just be sure to flush.
      cpp::string_view chunk{buffer.data(), used};
      if (!chunk.empty()) {
        _line_sink(chunk);
      }
    }

   private:
    [[no_unique_address]] LineSink _line_sink;
    cpp::array<char, BUFFER_SIZE> buffer;
    size_t used = 0;
  };
};

}  // namespace symbolizer_markup
} // namespace LIBC_NAMESPACE_DECL

#endif // LLVM_LIBC_SRC___SUPPORT_SYMBOLIZER_MARKUP_LINE_BUFFERED_SINK_H
