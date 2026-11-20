//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
///
/// \file
/// Unittests for SinglyLinkedList and DoublyLinkedList intrusive containers.
///
//===----------------------------------------------------------------------===//

#include "src/__support/CPP/type_traits.h"
#include "src/__support/CPP/unique_ptr.h"
#include "src/__support/CPP/utility.h"
#include "src/__support/intrusive_containers.h"
#include "test/UnitTest/Test.h"

using LIBC_NAMESPACE::DefaultObjectTag;
using LIBC_NAMESPACE::DoublyLinkedList;
using LIBC_NAMESPACE::DoublyLinkedListable;
using LIBC_NAMESPACE::NodeOptions;
using LIBC_NAMESPACE::SinglyLinkedList;
using LIBC_NAMESPACE::SinglyLinkedListable;
using LIBC_NAMESPACE::SizeOrder;
using LIBC_NAMESPACE::cpp::is_move_assignable_v;
using LIBC_NAMESPACE::cpp::is_move_constructible_v;
using LIBC_NAMESPACE::cpp::move;
using LIBC_NAMESPACE::cpp::unique_ptr;

namespace {

struct SllNode : public SinglyLinkedListable<SllNode *> {
  explicit SllNode(int v) : val(v) {}
  int val;
};

struct OwnedSllNode : public SinglyLinkedListable<unique_ptr<OwnedSllNode>> {
  OwnedSllNode(int v, int *cnt) : val(v), dtor_count(cnt) {}
  ~OwnedSllNode() {
    if (dtor_count != nullptr)
      ++(*dtor_count);
  }
  int val;
  int *dtor_count;
};

struct DllNode : public DoublyLinkedListable<DllNode *> {
  explicit DllNode(int v) : val(v) {}
  int val;
};

struct MovableDllNode
    : public DoublyLinkedListable<MovableDllNode *, NodeOptions::AllowMove> {
  explicit MovableDllNode(int v) : val(v) {}
  MovableDllNode(MovableDllNode &&) noexcept = default;
  MovableDllNode &operator=(MovableDllNode &&) noexcept = default;
  int val;
};

struct ClearUnsafeSllNode
    : public SinglyLinkedListable<ClearUnsafeSllNode *,
                                  NodeOptions::AllowClearUnsafe> {
  explicit ClearUnsafeSllNode(int v) : val(v) {}
  int val;
};

struct ClearUnsafeDllNode
    : public DoublyLinkedListable<ClearUnsafeDllNode *,
                                  NodeOptions::AllowClearUnsafe> {
  explicit ClearUnsafeDllNode(int v) : val(v) {}
  int val;
};

struct DefaultedMoveDllNode
    : public DoublyLinkedListable<DefaultedMoveDllNode *> {
  explicit DefaultedMoveDllNode(int v) : val(v) {}
  // Matches Fuchsia RuntimeModule: defaulted move ctor on a NodeOptions::None
  // derived class must not trigger -Wdefaulted-function-deleted when unmoved.
  DefaultedMoveDllNode(DefaultedMoveDllNode &&) = default;
  int val;
};

static_assert(is_move_constructible_v<MovableDllNode>);
static_assert(is_move_assignable_v<MovableDllNode>);

} // namespace

TEST(LlvmLibcIntrusiveContainersTest, SinglyLinkedListRawAndUniquePtr) {
  SllNode n1(1);
  SllNode n2(2);
  SinglyLinkedList<SllNode *> list;
  EXPECT_TRUE(list.is_empty());
  EXPECT_TRUE(list.empty());

  list.push_front(&n1);
  list.push_front(&n2);
  EXPECT_TRUE(n1.in_container());
  EXPECT_TRUE(n2.in_container());
  EXPECT_EQ(list.size_slow(), size_t(2));
  EXPECT_EQ(list.front().val, 2);

  SllNode *popped = list.pop_front();
  ASSERT_NE(popped, nullptr);
  EXPECT_EQ(popped->val, 2);
  EXPECT_FALSE(n2.in_container());
  EXPECT_TRUE(n1.in_container());

  list.clear();
  EXPECT_FALSE(n1.in_container());

  int dtors = 0;
  {
    SinglyLinkedList<unique_ptr<OwnedSllNode>, DefaultObjectTag,
                     SizeOrder::Constant>
        owned_list;
    owned_list.push_front(
        unique_ptr<OwnedSllNode>(new OwnedSllNode(10, &dtors)));
    owned_list.push_front(
        unique_ptr<OwnedSllNode>(new OwnedSllNode(20, &dtors)));
    EXPECT_EQ(owned_list.size(), size_t(2));
    EXPECT_EQ(dtors, 0);
  }
  EXPECT_EQ(dtors, 2);
}

TEST(LlvmLibcIntrusiveContainersTest, DoublyLinkedListInsertEraseSplice) {
  DllNode a(1);
  DllNode b(2);
  DllNode c(3);
  DllNode d(4);

  DoublyLinkedList<DllNode *, DefaultObjectTag, SizeOrder::Constant> list;
  list.push_back(&a);
  list.push_back(&c);
  auto it = list.begin();
  ++it;
  list.insert(it, &b);
  list.insert_after(it, &d);
  EXPECT_EQ(list.size(), size_t(4));
  EXPECT_EQ(list.front().val, 1);
  EXPECT_EQ(list.back().val, 4);

  int forward_digits = 0;
  for (const DllNode &node : list)
    forward_digits = forward_digits * 10 + node.val;
  EXPECT_EQ(forward_digits, 1234);

  int reverse_digits = 0;
  for (auto rit = list.rbegin(); rit != list.rend(); ++rit)
    reverse_digits = reverse_digits * 10 + rit->val;
  EXPECT_EQ(reverse_digits, 4321);

  DllNode *erased = list.erase(b);
  EXPECT_EQ(erased, &b);
  EXPECT_FALSE(b.in_container());
  EXPECT_EQ(list.size(), size_t(3));

  DllNode e(5);
  DllNode f(6);
  DoublyLinkedList<DllNode *, DefaultObjectTag, SizeOrder::N> extra;
  extra.push_back(&e);
  extra.push_back(&f);

  list.splice(list.end(), extra);
  EXPECT_TRUE(extra.is_empty());
  EXPECT_EQ(list.size(), size_t(5));
  EXPECT_EQ(list.back().val, 6);

  list.clear();
  EXPECT_TRUE(list.empty());
}

TEST(LlvmLibcIntrusiveContainersTest, NodeOptionsAllowMoveAndClearUnsafe) {
  DefaultedMoveDllNode dm(5);
  EXPECT_EQ(dm.val, 5);

  MovableDllNode m1(7);
  MovableDllNode m2(move(m1));
  MovableDllNode m3(0);
  m3 = move(m2);
  EXPECT_EQ(m3.val, 7);

  DoublyLinkedList<MovableDllNode *> movable_list;
  movable_list.push_back(&m3);
  EXPECT_TRUE(m3.in_container());
  movable_list.clear();
  EXPECT_FALSE(m3.in_container());

  ClearUnsafeSllNode s1(11);
  SinglyLinkedList<ClearUnsafeSllNode *> unsafe_sll;
  unsafe_sll.push_front(&s1);
  unsafe_sll.clear_unsafe();
  EXPECT_TRUE(unsafe_sll.empty());

  ClearUnsafeDllNode d1(22);
  DoublyLinkedList<ClearUnsafeDllNode *, DefaultObjectTag, SizeOrder::Constant>
      unsafe_dll;
  unsafe_dll.push_back(&d1);
  EXPECT_EQ(unsafe_dll.size(), size_t(1));
  unsafe_dll.clear_unsafe();
  EXPECT_TRUE(unsafe_dll.empty());
  EXPECT_EQ(unsafe_dll.size(), size_t(0));
}
