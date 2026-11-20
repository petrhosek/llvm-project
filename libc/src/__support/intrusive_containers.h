//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
///
/// \file
/// Intrusive singly and doubly linked list containers.
///
//===----------------------------------------------------------------------===//

#ifndef LLVM_LIBC_SRC___SUPPORT_INTRUSIVE_CONTAINERS_H
#define LLVM_LIBC_SRC___SUPPORT_INTRUSIVE_CONTAINERS_H

#include "hdr/types/size_t.h"
#include "src/__support/CPP/iterator.h"
#include "src/__support/CPP/type_traits.h"
#include "src/__support/CPP/unique_ptr.h"
#include "src/__support/CPP/utility.h"
#include "src/__support/libc_assert.h"
#include "src/__support/macros/attributes.h"
#include "src/__support/macros/config.h"

#include <stddef.h>

namespace LIBC_NAMESPACE_DECL {

struct DefaultObjectTag {};

enum class SizeOrder {
  N,
  Constant,
  CONSTANT = Constant,
};

enum class NodeOptions : unsigned {
  None = 0,
  NONE = 0,
  AllowMove = 1,
  ALLOW_MOVE = 1,
  AllowClearUnsafe = 2,
  ALLOW_CLEAR_UNSAFE = 2,
};

namespace intrusive_detail {

template <typename PtrType> struct PtrTraits;

template <typename T> struct PtrTraits<T *> {
  using ValueType = T;
  using RefType = T &;
  using ConstRefType = const T &;
  using Ptr = T *;
  using RawPtr = T *;
  using ConstRawPtr = const T *;

  LIBC_INLINE static constexpr RawPtr get_raw(const Ptr &p) noexcept {
    return p;
  }
  LIBC_INLINE static constexpr RawPtr leak(Ptr &p) noexcept {
    RawPtr r = p;
    p = nullptr;
    return r;
  }
  LIBC_INLINE static constexpr Ptr reclaim(RawPtr p) noexcept { return p; }
};

template <typename T> struct PtrTraits<cpp::unique_ptr<T>> {
  using ValueType = T;
  using RefType = T &;
  using ConstRefType = const T &;
  using Ptr = cpp::unique_ptr<T>;
  using RawPtr = T *;
  using ConstRawPtr = const T *;

  LIBC_INLINE static constexpr RawPtr get_raw(const Ptr &p) noexcept {
    return p.get();
  }
  LIBC_INLINE static constexpr RawPtr leak(Ptr &p) noexcept {
    return p.release();
  }
  LIBC_INLINE static constexpr Ptr reclaim(RawPtr p) noexcept { return Ptr(p); }
};

template <SizeOrder Order> struct SizeTracker {
  LIBC_INLINE constexpr void inc(size_t = 1) noexcept {}
  LIBC_INLINE constexpr void dec(size_t = 1) noexcept {}
  LIBC_INLINE constexpr void reset() noexcept {}
};

template <> struct SizeTracker<SizeOrder::Constant> {
  size_t count = 0;
  LIBC_INLINE constexpr void inc(size_t n = 1) noexcept { count += n; }
  LIBC_INLINE constexpr void dec(size_t n = 1) noexcept { count -= n; }
  LIBC_INLINE constexpr void reset() noexcept { count = 0; }
};

LIBC_INLINE constexpr bool has_node_option(NodeOptions opts,
                                           NodeOptions flag) noexcept {
  return (static_cast<unsigned>(opts) & static_cast<unsigned>(flag)) != 0;
}

} // namespace intrusive_detail

template <typename PtrType, NodeOptions Options = NodeOptions::None>
struct SinglyLinkedListNodeState {
  using Traits = intrusive_detail::PtrTraits<PtrType>;
  using RawPtr = typename Traits::RawPtr;

  LIBC_INLINE_VAR static constexpr NodeOptions NODE_OPTIONS = Options;

  RawPtr next = nullptr;

  LIBC_INLINE constexpr SinglyLinkedListNodeState() noexcept = default;
  SinglyLinkedListNodeState(const SinglyLinkedListNodeState &) = delete;
  SinglyLinkedListNodeState &
  operator=(const SinglyLinkedListNodeState &) = delete;

  LIBC_INLINE
  SinglyLinkedListNodeState(SinglyLinkedListNodeState &&other) noexcept {
    static_assert(
        intrusive_detail::has_node_option(Options, NodeOptions::AllowMove),
        "Node does not allow move construction");
    LIBC_ASSERT(!other.in_container());
  }

  LIBC_INLINE SinglyLinkedListNodeState &
  operator=(SinglyLinkedListNodeState &&other) noexcept {
    static_assert(
        intrusive_detail::has_node_option(Options, NodeOptions::AllowMove),
        "Node does not allow move assignment");
    LIBC_ASSERT(!in_container());
    LIBC_ASSERT(!other.in_container());
    return *this;
  }

  LIBC_INLINE constexpr bool in_container() const noexcept {
    return next != nullptr;
  }
};

template <typename PtrType, NodeOptions Options = NodeOptions::None,
          typename TagType = DefaultObjectTag>
class SinglyLinkedListable {
public:
  SinglyLinkedListNodeState<PtrType, Options> sll_node_state;

  LIBC_INLINE constexpr SinglyLinkedListable() noexcept = default;
  SinglyLinkedListable(const SinglyLinkedListable &) = delete;
  SinglyLinkedListable &operator=(const SinglyLinkedListable &) = delete;
  LIBC_INLINE SinglyLinkedListable(SinglyLinkedListable &&) noexcept = default;
  LIBC_INLINE SinglyLinkedListable &
  operator=(SinglyLinkedListable &&) noexcept = default;

  LIBC_INLINE constexpr bool in_container() const noexcept {
    return sll_node_state.in_container();
  }
};

template <typename PtrType, typename TagType = DefaultObjectTag,
          SizeOrder Order = SizeOrder::N>
class SinglyLinkedList {
  using Traits = intrusive_detail::PtrTraits<PtrType>;
  using ValueType = typename Traits::ValueType;
  using RawPtr = typename Traits::RawPtr;

  // Sentinel pointer marks the tail's `next` so `in_container()` is true even
  // for the last element in the list.
  LIBC_INLINE static RawPtr sentinel() noexcept {
    return reinterpret_cast<RawPtr>(static_cast<uintptr_t>(1));
  }

  template <NodeOptions Opts>
  LIBC_INLINE static SinglyLinkedListNodeState<PtrType, Opts> &
  node_state_base(SinglyLinkedListable<PtrType, Opts, TagType> *base) noexcept {
    return base->sll_node_state;
  }

  template <NodeOptions Opts>
  LIBC_INLINE static const SinglyLinkedListNodeState<PtrType, Opts> &
  node_state_base(
      const SinglyLinkedListable<PtrType, Opts, TagType> *base) noexcept {
    return base->sll_node_state;
  }

  LIBC_INLINE static auto &node_state(ValueType *obj) noexcept {
    return node_state_base(obj);
  }

  LIBC_INLINE static const auto &node_state(const ValueType *obj) noexcept {
    return node_state_base(obj);
  }

  RawPtr head_ptr = sentinel();
  LIBC_NO_UNIQUE_ADDRESS intrusive_detail::SizeTracker<Order> size_tracker;

  template <bool IsConst> class IteratorImpl {
    using NodePtr = cpp::conditional_t<IsConst, const ValueType *, ValueType *>;
    NodePtr cur_node = nullptr;

    LIBC_INLINE static bool is_end(NodePtr p) noexcept {
      return p == nullptr ||
             reinterpret_cast<uintptr_t>(p) == static_cast<uintptr_t>(1);
    }

  public:
    using difference_type = ptrdiff_t;
    using value_type = ValueType;
    using pointer = NodePtr;
    using reference =
        cpp::conditional_t<IsConst, const ValueType &, ValueType &>;
    using iterator_category = cpp::forward_iterator_tag;

    LIBC_INLINE constexpr IteratorImpl() noexcept = default;
    LIBC_INLINE explicit IteratorImpl(NodePtr p) noexcept
        : cur_node(is_end(p) ? nullptr : p) {}

    template <bool OtherConst,
              cpp::enable_if_t<IsConst && !OtherConst, int> = 0>
    LIBC_INLINE IteratorImpl(const IteratorImpl<OtherConst> &other) noexcept
        : cur_node(other.operator->()) {}

    LIBC_INLINE reference operator*() const { return *cur_node; }
    LIBC_INLINE pointer operator->() const { return cur_node; }

    LIBC_INLINE IteratorImpl &operator++() {
      RawPtr nxt = SinglyLinkedList::node_state(cur_node).next;
      cur_node = is_end(nxt) ? nullptr : nxt;
      return *this;
    }

    LIBC_INLINE IteratorImpl operator++(int) {
      IteratorImpl tmp = *this;
      ++(*this);
      return tmp;
    }

    LIBC_INLINE friend bool operator==(const IteratorImpl &a,
                                       const IteratorImpl &b) noexcept {
      return a.cur_node == b.cur_node;
    }
    LIBC_INLINE friend bool operator!=(const IteratorImpl &a,
                                       const IteratorImpl &b) noexcept {
      return a.cur_node != b.cur_node;
    }
  };

public:
  using value_type = ValueType;
  using iterator = IteratorImpl<false>;
  using const_iterator = IteratorImpl<true>;

  LIBC_INLINE SinglyLinkedList() noexcept = default;
  SinglyLinkedList(const SinglyLinkedList &) = delete;
  SinglyLinkedList &operator=(const SinglyLinkedList &) = delete;

  LIBC_INLINE SinglyLinkedList(SinglyLinkedList &&other) noexcept
      : head_ptr(other.head_ptr), size_tracker(other.size_tracker) {
    other.head_ptr = sentinel();
    other.size_tracker.reset();
  }

  LIBC_INLINE SinglyLinkedList &operator=(SinglyLinkedList &&other) noexcept {
    if (this != &other) {
      clear();
      head_ptr = other.head_ptr;
      size_tracker = other.size_tracker;
      other.head_ptr = sentinel();
      other.size_tracker.reset();
    }
    return *this;
  }

  LIBC_INLINE ~SinglyLinkedList() { clear(); }

  // Alias for empty() matching migrated Fuchsia container conventions.
  LIBC_INLINE bool is_empty() const noexcept { return head_ptr == sentinel(); }
  LIBC_INLINE bool empty() const noexcept { return is_empty(); }

  template <SizeOrder O = Order,
            cpp::enable_if_t<O == SizeOrder::Constant, int> = 0>
  LIBC_INLINE size_t size() const noexcept {
    return size_tracker.count;
  }

  LIBC_INLINE size_t size_slow() const noexcept {
    size_t n = 0;
    for (auto it = begin(); it != end(); ++it)
      ++n;
    return n;
  }

  LIBC_INLINE ValueType &front() {
    LIBC_ASSERT(!is_empty());
    return *head_ptr;
  }
  LIBC_INLINE const ValueType &front() const {
    LIBC_ASSERT(!is_empty());
    return *head_ptr;
  }

  LIBC_INLINE void push_front(PtrType ptr) {
    RawPtr raw = Traits::leak(ptr);
    LIBC_ASSERT(raw != nullptr);
    auto &ns = node_state(raw);
    LIBC_ASSERT(!ns.in_container());
    ns.next = head_ptr;
    head_ptr = raw;
    size_tracker.inc();
  }

  LIBC_INLINE PtrType pop_front() {
    if (is_empty())
      return PtrType(nullptr);
    RawPtr raw = head_ptr;
    auto &ns = node_state(raw);
    head_ptr = ns.next;
    ns.next = nullptr;
    size_tracker.dec();
    return Traits::reclaim(raw);
  }

  LIBC_INLINE void clear() {
    while (!is_empty())
      (void)pop_front();
  }

  LIBC_INLINE void clear_unsafe() {
    using StateType = cpp::remove_reference_t<decltype(node_state(
        static_cast<ValueType *>(nullptr)))>;
    static_assert(intrusive_detail::has_node_option(
                      StateType::NODE_OPTIONS, NodeOptions::AllowClearUnsafe),
                  "clear_unsafe requires NodeOptions::AllowClearUnsafe");
    head_ptr = sentinel();
    size_tracker.reset();
  }

  LIBC_INLINE iterator begin() noexcept { return iterator(head_ptr); }
  LIBC_INLINE const_iterator begin() const noexcept {
    return const_iterator(head_ptr);
  }
  LIBC_INLINE const_iterator cbegin() const noexcept {
    return const_iterator(head_ptr);
  }
  LIBC_INLINE iterator end() noexcept { return iterator(nullptr); }
  LIBC_INLINE const_iterator end() const noexcept {
    return const_iterator(nullptr);
  }
  LIBC_INLINE const_iterator cend() const noexcept {
    return const_iterator(nullptr);
  }
};

template <typename PtrType, NodeOptions Options = NodeOptions::None>
struct DoublyLinkedListNodeState {
  using Traits = intrusive_detail::PtrTraits<PtrType>;
  using RawPtr = typename Traits::RawPtr;

  LIBC_INLINE_VAR static constexpr NodeOptions NODE_OPTIONS = Options;

  RawPtr prev = nullptr;
  RawPtr next = nullptr;

  LIBC_INLINE constexpr DoublyLinkedListNodeState() noexcept = default;
  DoublyLinkedListNodeState(const DoublyLinkedListNodeState &) = delete;
  DoublyLinkedListNodeState &
  operator=(const DoublyLinkedListNodeState &) = delete;

  LIBC_INLINE
  DoublyLinkedListNodeState(DoublyLinkedListNodeState &&other) noexcept {
    static_assert(
        intrusive_detail::has_node_option(Options, NodeOptions::AllowMove),
        "Node does not allow move construction");
    LIBC_ASSERT(!other.in_container());
  }

  LIBC_INLINE DoublyLinkedListNodeState &
  operator=(DoublyLinkedListNodeState &&other) noexcept {
    static_assert(
        intrusive_detail::has_node_option(Options, NodeOptions::AllowMove),
        "Node does not allow move assignment");
    LIBC_ASSERT(!in_container());
    LIBC_ASSERT(!other.in_container());
    return *this;
  }

  LIBC_INLINE constexpr bool in_container() const noexcept {
    return next != nullptr;
  }
};

template <typename PtrType, NodeOptions Options = NodeOptions::None,
          typename TagType = DefaultObjectTag>
class DoublyLinkedListable {
public:
  DoublyLinkedListNodeState<PtrType, Options> dll_node_state;

  LIBC_INLINE constexpr DoublyLinkedListable() noexcept = default;
  DoublyLinkedListable(const DoublyLinkedListable &) = delete;
  DoublyLinkedListable &operator=(const DoublyLinkedListable &) = delete;
  LIBC_INLINE DoublyLinkedListable(DoublyLinkedListable &&) noexcept = default;
  LIBC_INLINE DoublyLinkedListable &
  operator=(DoublyLinkedListable &&) noexcept = default;

  LIBC_INLINE constexpr bool in_container() const noexcept {
    return dll_node_state.in_container();
  }
};

template <typename PtrType, typename TagType = DefaultObjectTag,
          SizeOrder Order = SizeOrder::N>
class DoublyLinkedList {
  template <typename, typename, SizeOrder> friend class DoublyLinkedList;

  using Traits = intrusive_detail::PtrTraits<PtrType>;
  using ValueType = typename Traits::ValueType;
  using RawPtr = typename Traits::RawPtr;

  // Circular doubly-linked list with non-null sentinel pointer for `tail->next`
  // so `in_container()` holds for every element. `head_ptr` points to the first
  // element (`nullptr` when empty), and `head_ptr->prev` points to the tail.
  LIBC_INLINE static RawPtr tail_sentinel() noexcept {
    return reinterpret_cast<RawPtr>(static_cast<uintptr_t>(1));
  }

  template <NodeOptions Opts>
  LIBC_INLINE static DoublyLinkedListNodeState<PtrType, Opts> &
  node_state_base(DoublyLinkedListable<PtrType, Opts, TagType> *base) noexcept {
    return base->dll_node_state;
  }

  template <NodeOptions Opts>
  LIBC_INLINE static const DoublyLinkedListNodeState<PtrType, Opts> &
  node_state_base(
      const DoublyLinkedListable<PtrType, Opts, TagType> *base) noexcept {
    return base->dll_node_state;
  }

  LIBC_INLINE static auto &node_state(ValueType *obj) noexcept {
    return node_state_base(obj);
  }

  LIBC_INLINE static const auto &node_state(const ValueType *obj) noexcept {
    return node_state_base(obj);
  }

  RawPtr head_ptr = nullptr;
  LIBC_NO_UNIQUE_ADDRESS intrusive_detail::SizeTracker<Order> size_tracker;

  LIBC_INLINE RawPtr tail() const noexcept {
    return head_ptr ? node_state(head_ptr).prev : nullptr;
  }

  template <bool IsConst> class IteratorImpl {
    friend class DoublyLinkedList;
    using ListPtr = cpp::conditional_t<IsConst, const DoublyLinkedList *,
                                       DoublyLinkedList *>;
    using NodePtr = cpp::conditional_t<IsConst, const ValueType *, ValueType *>;

    ListPtr owner_list = nullptr;
    NodePtr cur_node = nullptr;

  public:
    using difference_type = ptrdiff_t;
    using value_type = ValueType;
    using pointer = NodePtr;
    using reference =
        cpp::conditional_t<IsConst, const ValueType &, ValueType &>;
    using iterator_category = cpp::bidirectional_iterator_tag;

    LIBC_INLINE constexpr IteratorImpl() noexcept = default;
    LIBC_INLINE IteratorImpl(ListPtr list, NodePtr node) noexcept
        : owner_list(list), cur_node(node) {}

    template <bool OtherConst,
              cpp::enable_if_t<IsConst && !OtherConst, int> = 0>
    LIBC_INLINE IteratorImpl(const IteratorImpl<OtherConst> &other) noexcept
        : owner_list(other.owner_list), cur_node(other.cur_node) {}

    LIBC_INLINE reference operator*() const { return *cur_node; }
    LIBC_INLINE pointer operator->() const { return cur_node; }

    LIBC_INLINE IteratorImpl &operator++() {
      if (cur_node != nullptr) {
        RawPtr nxt = DoublyLinkedList::node_state(cur_node).next;
        cur_node = (nxt == DoublyLinkedList::tail_sentinel()) ? nullptr : nxt;
      }
      return *this;
    }

    LIBC_INLINE IteratorImpl operator++(int) {
      IteratorImpl tmp = *this;
      ++(*this);
      return tmp;
    }

    LIBC_INLINE IteratorImpl &operator--() {
      if (cur_node == nullptr) {
        cur_node = owner_list ? owner_list->tail() : nullptr;
      } else {
        cur_node = DoublyLinkedList::node_state(cur_node).prev;
      }
      return *this;
    }

    LIBC_INLINE IteratorImpl operator--(int) {
      IteratorImpl tmp = *this;
      --(*this);
      return tmp;
    }

    LIBC_INLINE friend bool operator==(const IteratorImpl &a,
                                       const IteratorImpl &b) noexcept {
      return a.cur_node == b.cur_node;
    }
    LIBC_INLINE friend bool operator!=(const IteratorImpl &a,
                                       const IteratorImpl &b) noexcept {
      return a.cur_node != b.cur_node;
    }
  };

public:
  using value_type = ValueType;
  using iterator = IteratorImpl<false>;
  using const_iterator = IteratorImpl<true>;
  using reverse_iterator = cpp::reverse_iterator<iterator>;
  using const_reverse_iterator = cpp::reverse_iterator<const_iterator>;

  LIBC_INLINE constexpr DoublyLinkedList() noexcept = default;
  DoublyLinkedList(const DoublyLinkedList &) = delete;
  DoublyLinkedList &operator=(const DoublyLinkedList &) = delete;

  LIBC_INLINE DoublyLinkedList(DoublyLinkedList &&other) noexcept
      : head_ptr(other.head_ptr), size_tracker(other.size_tracker) {
    other.head_ptr = nullptr;
    other.size_tracker.reset();
  }

  LIBC_INLINE DoublyLinkedList &operator=(DoublyLinkedList &&other) noexcept {
    if (this != &other) {
      clear();
      head_ptr = other.head_ptr;
      size_tracker = other.size_tracker;
      other.head_ptr = nullptr;
      other.size_tracker.reset();
    }
    return *this;
  }

  LIBC_INLINE ~DoublyLinkedList() { clear(); }

  // Alias for empty() matching migrated Fuchsia container conventions.
  LIBC_INLINE constexpr bool is_empty() const noexcept {
    return head_ptr == nullptr;
  }
  LIBC_INLINE constexpr bool empty() const noexcept {
    return head_ptr == nullptr;
  }

  template <SizeOrder O = Order,
            cpp::enable_if_t<O == SizeOrder::Constant, int> = 0>
  LIBC_INLINE constexpr size_t size() const noexcept {
    return size_tracker.count;
  }

  LIBC_INLINE size_t size_slow() const noexcept {
    size_t n = 0;
    for (auto it = begin(); it != end(); ++it)
      ++n;
    return n;
  }

  LIBC_INLINE ValueType &front() {
    LIBC_ASSERT(!is_empty());
    return *head_ptr;
  }
  LIBC_INLINE const ValueType &front() const {
    LIBC_ASSERT(!is_empty());
    return *head_ptr;
  }

  LIBC_INLINE ValueType &back() {
    LIBC_ASSERT(!is_empty());
    return *tail();
  }
  LIBC_INLINE const ValueType &back() const {
    LIBC_ASSERT(!is_empty());
    return *tail();
  }

  LIBC_INLINE void push_back(PtrType ptr) {
    RawPtr raw = Traits::leak(ptr);
    LIBC_ASSERT(raw != nullptr);
    auto &ns = node_state(raw);
    LIBC_ASSERT(!ns.in_container());
    if (head_ptr == nullptr) {
      ns.prev = raw;
      ns.next = tail_sentinel();
      head_ptr = raw;
    } else {
      RawPtr old_tail = node_state(head_ptr).prev;
      ns.prev = old_tail;
      ns.next = tail_sentinel();
      node_state(old_tail).next = raw;
      node_state(head_ptr).prev = raw;
    }
    size_tracker.inc();
  }

  LIBC_INLINE void push_front(PtrType ptr) {
    RawPtr raw = Traits::leak(ptr);
    LIBC_ASSERT(raw != nullptr);
    auto &ns = node_state(raw);
    LIBC_ASSERT(!ns.in_container());
    if (head_ptr == nullptr) {
      ns.prev = raw;
      ns.next = tail_sentinel();
      head_ptr = raw;
    } else {
      RawPtr cur_tail = node_state(head_ptr).prev;
      ns.prev = cur_tail;
      ns.next = head_ptr;
      node_state(head_ptr).prev = raw;
      head_ptr = raw;
    }
    size_tracker.inc();
  }

  LIBC_INLINE void insert(iterator pos, PtrType ptr) {
    if (pos.cur_node == nullptr) {
      push_back(cpp::move(ptr));
      return;
    }
    if (pos.cur_node == head_ptr) {
      push_front(cpp::move(ptr));
      return;
    }
    RawPtr raw = Traits::leak(ptr);
    LIBC_ASSERT(raw != nullptr);
    RawPtr after = pos.cur_node;
    RawPtr before = node_state(after).prev;
    auto &ns = node_state(raw);
    LIBC_ASSERT(!ns.in_container());
    ns.prev = before;
    ns.next = after;
    node_state(before).next = raw;
    node_state(after).prev = raw;
    size_tracker.inc();
  }

  LIBC_INLINE void insert_after(iterator pos, PtrType ptr) {
    LIBC_ASSERT(pos.cur_node != nullptr);
    ++pos;
    insert(pos, cpp::move(ptr));
  }

  LIBC_INLINE PtrType erase(ValueType &obj) {
    RawPtr raw = &obj;
    auto &ns = node_state(raw);
    LIBC_ASSERT(ns.in_container());
    LIBC_ASSERT(head_ptr != nullptr);

    if (raw == head_ptr && ns.next == tail_sentinel()) {
      head_ptr = nullptr;
    } else if (raw == head_ptr) {
      RawPtr cur_tail = ns.prev;
      RawPtr new_head = ns.next;
      node_state(new_head).prev = cur_tail;
      head_ptr = new_head;
    } else if (ns.next == tail_sentinel()) {
      RawPtr new_tail = ns.prev;
      node_state(new_tail).next = tail_sentinel();
      node_state(head_ptr).prev = new_tail;
    } else {
      RawPtr before = ns.prev;
      RawPtr after = ns.next;
      node_state(before).next = after;
      node_state(after).prev = before;
    }

    ns.prev = nullptr;
    ns.next = nullptr;
    size_tracker.dec();
    return Traits::reclaim(raw);
  }

  LIBC_INLINE PtrType erase(iterator pos) {
    if (pos.cur_node == nullptr)
      return PtrType(nullptr);
    return erase(*pos.cur_node);
  }

  LIBC_INLINE PtrType pop_front() {
    if (head_ptr == nullptr)
      return PtrType(nullptr);
    return erase(*head_ptr);
  }

  LIBC_INLINE PtrType pop_back() {
    if (head_ptr == nullptr)
      return PtrType(nullptr);
    return erase(*tail());
  }

  template <SizeOrder OtherOrder>
  LIBC_INLINE void
  splice(iterator pos, DoublyLinkedList<PtrType, TagType, OtherOrder> &other) {
    if (other.is_empty())
      return;
    LIBC_ASSERT(static_cast<const void *>(this) !=
                static_cast<const void *>(&other));

    size_t moved_count = 0;
    if constexpr (Order == SizeOrder::Constant) {
      if constexpr (OtherOrder == SizeOrder::Constant)
        moved_count = other.size();
      else
        moved_count = other.size_slow();
    }

    RawPtr other_head = other.head_ptr;
    RawPtr other_tail = node_state(other_head).prev;
    other.head_ptr = nullptr;
    other.size_tracker.reset();

    if (head_ptr == nullptr) {
      head_ptr = other_head;
    } else if (pos.cur_node == nullptr) {
      // Append at end.
      RawPtr cur_tail = node_state(head_ptr).prev;
      node_state(cur_tail).next = other_head;
      node_state(other_head).prev = cur_tail;
      node_state(head_ptr).prev = other_tail;
    } else if (pos.cur_node == head_ptr) {
      // Prepend at front.
      RawPtr cur_tail = node_state(head_ptr).prev;
      node_state(other_tail).next = head_ptr;
      node_state(head_ptr).prev = other_tail;
      node_state(other_head).prev = cur_tail;
      head_ptr = other_head;
    } else {
      RawPtr after = pos.cur_node;
      RawPtr before = node_state(after).prev;
      node_state(before).next = other_head;
      node_state(other_head).prev = before;
      node_state(other_tail).next = after;
      node_state(after).prev = other_tail;
    }

    size_tracker.inc(moved_count);
  }

  LIBC_INLINE void clear() {
    while (!is_empty())
      (void)pop_front();
  }

  LIBC_INLINE void clear_unsafe() {
    using StateType = cpp::remove_reference_t<decltype(node_state(
        static_cast<ValueType *>(nullptr)))>;
    static_assert(intrusive_detail::has_node_option(
                      StateType::NODE_OPTIONS, NodeOptions::AllowClearUnsafe),
                  "clear_unsafe requires NodeOptions::AllowClearUnsafe");
    head_ptr = nullptr;
    size_tracker.reset();
  }

  LIBC_INLINE iterator make_iterator(ValueType &obj) noexcept {
    return iterator(this, &obj);
  }
  LIBC_INLINE const_iterator
  make_iterator(const ValueType &obj) const noexcept {
    return const_iterator(this, &obj);
  }

  LIBC_INLINE iterator begin() noexcept { return iterator(this, head_ptr); }
  LIBC_INLINE const_iterator begin() const noexcept {
    return const_iterator(this, head_ptr);
  }
  LIBC_INLINE const_iterator cbegin() const noexcept {
    return const_iterator(this, head_ptr);
  }

  LIBC_INLINE iterator end() noexcept { return iterator(this, nullptr); }
  LIBC_INLINE const_iterator end() const noexcept {
    return const_iterator(this, nullptr);
  }
  LIBC_INLINE const_iterator cend() const noexcept {
    return const_iterator(this, nullptr);
  }

  LIBC_INLINE reverse_iterator rbegin() noexcept {
    return reverse_iterator(end());
  }
  LIBC_INLINE const_reverse_iterator rbegin() const noexcept {
    return const_reverse_iterator(end());
  }
  LIBC_INLINE const_reverse_iterator crbegin() const noexcept {
    return const_reverse_iterator(cend());
  }

  LIBC_INLINE reverse_iterator rend() noexcept {
    return reverse_iterator(begin());
  }
  LIBC_INLINE const_reverse_iterator rend() const noexcept {
    return const_reverse_iterator(begin());
  }
  LIBC_INLINE const_reverse_iterator crend() const noexcept {
    return const_reverse_iterator(cbegin());
  }
};

} // namespace LIBC_NAMESPACE_DECL

#endif // LLVM_LIBC_SRC___SUPPORT_INTRUSIVE_CONTAINERS_H
