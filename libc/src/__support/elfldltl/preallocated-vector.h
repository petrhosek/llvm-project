//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_LIBC_SRC___SUPPORT_ELFLDLTL_PREALLOCATED_VECTOR_H
#define LLVM_LIBC_SRC___SUPPORT_ELFLDLTL_PREALLOCATED_VECTOR_H

#include "src/__support/macros/attributes.h"
#include "src/__support/macros/config.h"
#include "src/__support/CPP/algorithm.h"
#include "src/__support/libc_assert.h"
#include "src/__support/CPP/new.h"
#include "src/__support/CPP/optional.h"
#include "src/__support/CPP/span.h"
#include "src/__support/CPP/string_view.h"
#include "src/__support/CPP/type_traits.h"
#include "src/__support/CPP/utility.h"
#include "src/__support/CPP/iterator.h"
#include "src/__support/CPP/memory.h"

namespace LIBC_NAMESPACE_DECL {
namespace elfldltl {

// elfldltl::PreallocatedVector<T> wraps a previously allocated but
// uninitialized span of T with a container interface that looks like a
// std::vector but provides the container.h API for the allocating methods.
// For an allocation failure, the Diagnostics object's ResourceLimit<N> method
// will be called with the error string (the std::string_view parameter).  The
// methods that usually return void (push_back, emplace_back) instead return
// bool, with false indicating allocation failure.  The methods that usually
// return an iterator (emplace, insert) instead return std::optional<iterator>,
// with std::nullopt indicating allocation failure.
//
// This can be default-constructed (with zero capacity) and then move-assigned
// from another object constructed with storage.  It's usually constructed via
// the deduction guide with any std::span argument.
template <typename T, size_t N = cpp::dynamic_extent>
class PreallocatedVector {
 public:
  using value_type = T;
  using pointer = T*;
  using const_pointer = const T*;
  using reference = T&;
  using const_reference = const T&;
  using iterator = typename cpp::span<T>::iterator;
  using const_iterator = typename cpp::span<const T, N>::iterator;
  using reverse_iterator = typename cpp::span<T, N>::reverse_iterator;
  using const_reverse_iterator = typename cpp::span<const T, N>::reverse_iterator;

  LIBC_INLINE constexpr PreallocatedVector() = default;

  LIBC_INLINE constexpr PreallocatedVector(PreallocatedVector&& other) noexcept
      : _size(cpp::exchange(other._size, 0)), _storage(other._storage) {
    if constexpr (N == cpp::dynamic_extent) {
      other._storage = {};
    }
  }

  template <size_t OtherN>
  LIBC_INLINE constexpr explicit PreallocatedVector(PreallocatedVector<T, OtherN>&& other) noexcept
      : _size(cpp::exchange(other._size, 0)), _storage(other._storage) {
    static_assert(N == cpp::dynamic_extent || OtherN == N);
    if constexpr (OtherN == cpp::dynamic_extent) {
      other._storage = {};
    }
  }

  LIBC_INLINE constexpr explicit PreallocatedVector(cpp::span<T, N> storage) : _storage(storage) {}

  LIBC_INLINE constexpr PreallocatedVector& operator=(PreallocatedVector&& other) noexcept {
    if (this != &other) {
      clear();
      _size = cpp::exchange(other._size, 0);
      _storage = other._storage;
      if constexpr (N == cpp::dynamic_extent) {
        other._storage = {};
      }
    }
    return *this;
  }

  template <size_t OtherN>
  LIBC_INLINE constexpr PreallocatedVector& operator=(PreallocatedVector<T, OtherN>&& other) noexcept {
    static_assert(N == cpp::dynamic_extent || OtherN == N);
    clear();
    _size = cpp::exchange(other._size, 0);
    _storage = other._storage;
    if constexpr (OtherN == cpp::dynamic_extent) {
      other._storage = {};
    }
    return *this;
  }

  LIBC_INLINE ~PreallocatedVector() { clear(); }

  // All the basic std::vector methods that don't need to allocate are here.

  LIBC_INLINE static constexpr size_t max_size() { return N; }

  LIBC_INLINE constexpr size_t capacity() const { return _storage.size(); }

  LIBC_INLINE constexpr cpp::span<T> as_span() { return _storage.subspan(0, _size); }
  LIBC_INLINE constexpr cpp::span<const T> as_span() const { return _storage.subspan(0, _size); }

  LIBC_INLINE constexpr pointer data() { return as_span().data(); }
  LIBC_INLINE constexpr const_pointer data() const { return as_span().data(); }

  LIBC_INLINE constexpr size_t size() const { return as_span().size(); }

  LIBC_INLINE constexpr bool empty() const { return as_span().empty(); }

  LIBC_INLINE constexpr iterator begin() { return as_span().begin(); }
  LIBC_INLINE constexpr iterator end() { return as_span().end(); }

  LIBC_INLINE constexpr const_iterator begin() const { return as_span().begin(); }
  LIBC_INLINE constexpr const_iterator end() const { return as_span().end(); }

  LIBC_INLINE constexpr const_iterator cbegin() const { return as_span().begin(); }
  LIBC_INLINE constexpr const_iterator cend() const { return as_span().end(); }

  LIBC_INLINE constexpr reverse_iterator rbegin() { return as_span().rbegin(); }
  LIBC_INLINE constexpr reverse_iterator rend() { return as_span().rend(); }

  LIBC_INLINE constexpr const_reverse_iterator rbegin() const { return crbegin(); }
  LIBC_INLINE constexpr const_reverse_iterator rend() const { return crend(); }

  LIBC_INLINE constexpr const_reverse_iterator crbegin() const { return as_span().rbegin(); }
  LIBC_INLINE constexpr const_reverse_iterator crend() const { return as_span().rend(); }

  LIBC_INLINE constexpr reference at(size_t pos) { return as_span()[pos]; }
  LIBC_INLINE constexpr const_reference at(size_t pos) const { return as_span()[pos]; }

  LIBC_INLINE constexpr reference operator[](size_t pos) { return at(pos); }
  LIBC_INLINE constexpr const_reference operator[](size_t pos) const { return at(pos); }

  LIBC_INLINE constexpr reference front() { return *begin(); }
  LIBC_INLINE constexpr const_reference front() const { return *begin(); }

  LIBC_INLINE constexpr reference back() { return *cpp::prev(end()); }
  LIBC_INLINE constexpr const_reference back() const { return *cpp::prev(end()); }

  LIBC_INLINE constexpr void pop_back() {
    LIBC_ASSERT(_size > 0);
    back().~T();
    --_size;
  }

  LIBC_INLINE constexpr void clear() {
    while (!empty()) {
      pop_back();
    }
  }

  LIBC_INLINE constexpr iterator erase(iterator pos) { return erase(pos, cpp::next(pos)); }

  LIBC_INLINE constexpr iterator erase(const_iterator pos) { return erase(pos, cpp::next(pos)); }

  LIBC_INLINE constexpr iterator erase(iterator first, iterator last) {
    if (first != last) {
      iterator out = first;
      for (iterator in = last; in != end(); ++in) {
        *out++ = cpp::move(*in);
      }
      while (out != end()) {
        pop_back();
      }
    }
    return first;
  }

  LIBC_INLINE constexpr iterator erase(const_iterator first, const_iterator last) {
    return erase(begin() + (first - cbegin()), begin() + (last - cbegin()));
  }

  LIBC_INLINE constexpr void resize(size_t new_size) {
    LIBC_ASSERT(new_size <= _size);
    while (new_size < _size) {
      pop_back();
    }
  }

  // The cases that require allocation are only supported via the methods
  // that use the diagnostics.h API to report failures.

  template <class Diagnostics>
  LIBC_INLINE constexpr bool resize(Diagnostics& diagnostics, cpp::string_view error, size_t new_size) {
    if (new_size > capacity()) [[unlikely]] {
      resource_limit(diagnostics, error, new_size);
      return false;
    }
    if (new_size < _size) {
      resize(new_size);
      return true;
    }

    // Default-construct the new elements.
    size_t old_size = _size;
    _size = new_size;
    for (auto& elt : as_span().subspan(old_size)) {
      new (cpp::addressof(elt)) T();
    }
    return true;
  }

  template <class Diagnostics>
  LIBC_INLINE constexpr bool push_back(Diagnostics& diagnostics, cpp::string_view error, const T& elt) {
    return emplace_back(diagnostics, error, elt);
  }

  template <class Diagnostics>
  LIBC_INLINE constexpr bool push_back(Diagnostics& diagnostics, cpp::string_view error, T&& elt) {
    return emplace_back(diagnostics, error, cpp::move(elt));
  }

  template <class Diagnostics, typename... Args>
  LIBC_INLINE constexpr bool emplace_back(Diagnostics& diagnostics, cpp::string_view error, Args&&... args) {
    if (_size >= capacity()) [[unlikely]] {
      resource_limit(diagnostics, error, capacity() + 1);
      return false;
    }
    new (cpp::addressof(data()[_size++])) T{cpp::forward<Args>(args)...};
    return true;
  }

  template <class Diagnostics, typename... Args>
  LIBC_INLINE constexpr cpp::optional<iterator> emplace(Diagnostics& diagnostics, cpp::string_view error,
                                            const_iterator it, Args&&... args) {
    if (_size >= capacity()) [[unlikely]] {
      resource_limit(diagnostics, error, capacity() + 1);
      return cpp::nullopt;
    }

    // The new element will go where the existing elements are now.
    iterator write = move_elements(it, 1);

    // Construct the new element.
    new (cpp::addressof(*write)) T{cpp::forward<Args>(args)...};

    // Return the iterator to where it was written.
    return write;
  }

  template <class Diagnostics>
  LIBC_INLINE constexpr cpp::optional<iterator> insert(Diagnostics& diagnostics, cpp::string_view error,
                                           const_iterator it, const T& value) {
    return emplace(diagnostics, error, it, value);
  }

  template <class Diagnostics>
  LIBC_INLINE constexpr cpp::optional<iterator> insert(Diagnostics& diagnostics, cpp::string_view error,
                                           const_iterator it, T&& value) {
    return emplace(diagnostics, error, it, cpp::move(value));
  }

  template <class Diagnostics, typename InputIt>
  LIBC_INLINE constexpr cpp::optional<iterator> insert(Diagnostics& diagnostics, cpp::string_view error,
                                           const_iterator it, InputIt first, InputIt last) {
    const size_t count = cpp::distance(first, last);
    if (capacity() - _size < count) [[unlikely]] {
      resource_limit(diagnostics, error, _size + count);
      return cpp::nullopt;
    }

    // The new elements will go where the existing elements are now.
    iterator write = move_elements(it, count);
    iterator ret = write;

    // Copy/move-construct the new elements.
    while (first != last) {
      new (cpp::addressof(*write++)) T{*first++};
    }

    // Return the iterator to the beginning where they were written.
    return ret;
  }

 private:
  template <class Diagnostics, typename... Args>
  LIBC_INLINE constexpr void resource_limit(Diagnostics& diag, Args... args) {
    if constexpr (N != cpp::dynamic_extent) {
      diag.template resource_limit<N>(args...);
    } else {
      diag.resource_limit(capacity(), args...);
    }
  }

  template <typename OtherT, size_t OtherN>
  friend class PreallocatedVector;

  // Return the mutable iterator corresponding to `it` after increasing size by
  // `count`, shifting existing elements at `[it, end())` up by `count` slots,
  // and leaving `[it, it + count)` as uninitialized storage ready for
  // placement new.
  LIBC_INLINE constexpr iterator move_elements(const_iterator it, size_t count) {
    const size_t pos = static_cast<size_t>(it - cbegin());
    const size_t old_size = _size;
    LIBC_ASSERT(pos <= old_size);
    if (count == 0) {
      return begin() + pos;
    }

    T* raw = _storage.data();
    for (size_t src = old_size; src-- > pos;) {
      const size_t dst = src + count;
      if (dst >= old_size) {
        new (cpp::addressof(raw[dst])) T(cpp::move(raw[src]));
      } else {
        raw[dst] = cpp::move(raw[src]);
      }
    }

    const size_t destroy_end = cpp::min(pos + count, old_size);
    for (size_t i = pos; i < destroy_end; ++i) {
      raw[i].~T();
    }

    _size += count;
    return begin() + pos;
  }

  size_t _size = 0;
  cpp::span<T, N> _storage;
};

// Deduction guide.
template <typename T, size_t N>
PreallocatedVector(cpp::span<T, N>) -> PreallocatedVector<T, N>;

}  // namespace elfldltl
} // namespace LIBC_NAMESPACE_DECL

#endif // LLVM_LIBC_SRC___SUPPORT_ELFLDLTL_PREALLOCATED_VECTOR_H
