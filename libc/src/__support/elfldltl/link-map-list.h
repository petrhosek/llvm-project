//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_LIBC_SRC___SUPPORT_ELFLDLTL_LINK_MAP_LIST_H
#define LLVM_LIBC_SRC___SUPPORT_ELFLDLTL_LINK_MAP_LIST_H

#include "src/__support/macros/attributes.h"
#include "src/__support/macros/config.h"
#include "src/__support/libc_assert.h"
#include "src/__support/CPP/iterator.h"
#include "src/__support/CPP/type_traits.h"
#include "src/__support/CPP/utility.h"

#include "src/__support/elfldltl/layout.h"
#include "src/__support/elfldltl/svr4-abi.h"

namespace LIBC_NAMESPACE_DECL {
namespace elfldltl {

// Forward declaration; see below.
struct LinkMapListDefaultTraits;

// This provides a container API with bidirectional iterators for a
// doubly-linked list that uses the traditional `struct link_map` (see
// elfldltl::Elf<...>::LinkMap<...> in <lib/elfldltl/svr4-abi.h>) as part
// of its element type layout.  The first template parameter gives the type
// of elements, what will be `value_type` in the container and its
// iterators.  The second template parameter defines how the LinkMap member
// is found therein via a "traits" type (see below).
template <typename ElementType = Elf<>::LinkMap<>, class Traits = LinkMapListDefaultTraits>
class LinkMapList {
  template <bool Reverse, bool Const>
  class IteratorImpl;

 public:
  using value_type = ElementType;
  using pointer = value_type*;
  using reference = value_type&;
  using const_reference = const value_type&;
  using difference_type = ptrdiff_t;
  using size_type = size_t;

  using iterator = IteratorImpl<false, false>;
  using reverse_iterator = IteratorImpl<true, false>;
  using const_iterator = IteratorImpl<false, true>;
  using const_reverse_iterator = IteratorImpl<true, true>;

  LIBC_INLINE constexpr LinkMapList() = default;

  LIBC_INLINE constexpr LinkMapList(const LinkMapList&) = default;

  LIBC_INLINE constexpr explicit LinkMapList(const value_type* head) : _head(head) {}

  LIBC_INLINE constexpr LinkMapList& operator=(const LinkMapList&) = default;

  LIBC_INLINE constexpr iterator begin() { return iterator(this, _head); }

  LIBC_INLINE constexpr iterator end() { return iterator(this, nullptr); }

  LIBC_INLINE constexpr const_iterator begin() const { return const_iterator(this, _head); }

  LIBC_INLINE constexpr const_iterator end() const { return const_iterator(this, nullptr); }

  LIBC_INLINE constexpr reverse_iterator rbegin() {
    reverse_iterator it(this, nullptr);
    if (_head) {
      ++it;
    }
    return it;
  }

  LIBC_INLINE constexpr reverse_iterator rend() {
    reverse_iterator it(this, _head);
    if (_head) {
      ++it;
    }
    return it;
  }

  LIBC_INLINE constexpr const_reverse_iterator rbegin() const { return crbegin(); }

  LIBC_INLINE constexpr const_reverse_iterator rend() const { return crend(); }

  LIBC_INLINE constexpr const_iterator cbegin() const { return begin(); }

  LIBC_INLINE constexpr const_iterator cend() const { return end(); }

  LIBC_INLINE constexpr const_reverse_iterator crbegin() const {
    const_reverse_iterator it(this, nullptr);
    if (_head) {
      ++it;
    }
    return it;
  }

  LIBC_INLINE constexpr const_reverse_iterator crend() const {
    const_reverse_iterator it(this, _head);
    if (_head) {
      ++it;
    }
    return it;
  }

  LIBC_INLINE constexpr bool empty() const { return !_head; }

 private:
  LIBC_INLINE constexpr const value_type* next(const value_type* pos) const {
    if (!pos) {
      // Moving "forwards" from rend() gets the head.
      LIBC_ASSERT(_head);
      return _head;
    }
    if (auto* next_fn = Traits::element_to_link_map(*pos).next.get()) {
      return &(Traits::link_map_to_element(*next_fn));
    }
    // We've reached the end, so cache the tail if not already known.
    if (!tail) {
      tail = pos;
    }
    return nullptr;
  }

  LIBC_INLINE constexpr const value_type* prev(const value_type* pos) const {
    if (!pos) {
      // Moving backwards from the end gets the tail.
      if (!tail) {
        // It's not already known, so find it forward from the head and
        // cache it.  Note this takes O(n) time.
        LIBC_ASSERT(_head);
        const value_type* pos = _head;
        do {
          pos = next(pos);
        } while (pos);
        LIBC_ASSERT(tail);
      }
      return tail;
    }
    if (auto* prev_fn = Traits::element_to_link_map(*pos).prev.get()) {
      return &(Traits::link_map_to_element(*prev_fn));
    }
    return nullptr;
  }

  const value_type* _head = nullptr;
  mutable const value_type* tail = nullptr;
};

// This is the default "traits" type for LinkMapList, which only works when
// the element type is LinkMap itself, or really is any type with members
// named `next` and `prev` that are pointers to that same type.
struct LinkMapListDefaultTraits {
  // This must translate a `const LinkMap&` to a `const value_type&`.
  template <class Element>
  LIBC_INLINE static constexpr Element& link_map_to_element(Element& map) {
    return map;
  }

  // This must translate a `const value_type&` to a `const LinkMap&`.
  template <class Element>
  LIBC_INLINE static constexpr Element& element_to_link_map(Element& map) {
    return map;
  }
};

// This defines the "traits" type for a struct with a first member named
// `link_map` that is of the LinkMap type.
template <class ElementType>
struct LinkMapListInFirstMemberTraits {
  using LinkMapType = decltype(cpp::declval<ElementType>().link_map);

  LIBC_INLINE static const ElementType& link_map_to_element(const LinkMapType& map) {
    if constexpr (cpp::is_standard_layout_v<ElementType>) {
      static_assert(offsetof(ElementType, link_map) == 0);
    } else {
      // It's not kosher to use offsetof here, but this should get compiled
      // away so there's no runtime test at all (but maybe a runtime failure).
      LIBC_ASSERT(&(reinterpret_cast<const ElementType&>(map).link_map) == &map);
    }
    return reinterpret_cast<const ElementType&>(map);
  }

  LIBC_INLINE static const LinkMapType& element_to_link_map(const ElementType& element) {
    return element.link_map;
  }
};

template <typename ElementType, class Traits>
template <bool Reverse, bool Const>
class LinkMapList<ElementType, Traits>::IteratorImpl {
 public:
  using value_type = LinkMapList::value_type;
  using pointer = cpp::conditional_t<Const, const value_type*, value_type*>;
  using reference = cpp::conditional_t<Const, const value_type&, value_type&>;
  using difference_type = LinkMapList::difference_type;
  using iterator_category = cpp::bidirectional_iterator_tag;

  LIBC_INLINE constexpr IteratorImpl() = default;

  LIBC_INLINE constexpr IteratorImpl(const IteratorImpl&) = default;

  // const_iterator is constructible from iterator.
  LIBC_INLINE constexpr IteratorImpl(const IteratorImpl<Reverse, false>& other)
    requires Const
      : _list(other._list), _pos(other._pos) {}

  LIBC_INLINE constexpr IteratorImpl& operator=(const IteratorImpl&) = default;

  LIBC_INLINE constexpr bool operator==(const IteratorImpl& other) const { return _pos == other._pos; }

  LIBC_INLINE constexpr bool operator!=(const IteratorImpl& other) const { return !(*this == other); }

  LIBC_INLINE constexpr auto& operator*() const { return *operator->(); }

  LIBC_INLINE constexpr auto* operator->() const {
    if constexpr (Const) {
      return _pos;
    } else {
      return const_cast<value_type*>(_pos);
    }
  }

  LIBC_INLINE constexpr IteratorImpl& operator++() {  // prefix
    _pos = (_list->*NEXT)(_pos);
    return *this;
  }

  LIBC_INLINE constexpr IteratorImpl operator++(int) {  // postfix
    IteratorImpl old = *this;
    ++*this;
    return old;
  }

  LIBC_INLINE constexpr IteratorImpl& operator--() {  // prefix
    _pos = (_list->*PREV)(_pos);
    return *this;
  }

  LIBC_INLINE constexpr IteratorImpl operator--(int) {  // postfix
    IteratorImpl old = *this;
    --*this;
    return old;
  }

 private:
  friend LinkMapList;

  static LIBC_INLINE_VAR constexpr auto NEXT = Reverse ? &LinkMapList::prev : &LinkMapList::next;
  static LIBC_INLINE_VAR constexpr auto PREV = !Reverse ? &LinkMapList::prev : &LinkMapList::next;

  LIBC_INLINE constexpr IteratorImpl(const LinkMapList* list, const value_type* pos) : _list{list}, _pos{pos} {}

  const LinkMapList* _list = nullptr;
  const value_type* _pos = nullptr;
};

}  // namespace elfldltl
} // namespace LIBC_NAMESPACE_DECL

#endif // LLVM_LIBC_SRC___SUPPORT_ELFLDLTL_LINK_MAP_LIST_H
