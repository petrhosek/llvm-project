//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
///
/// \file
/// Unittests for cpp::inplace_vector.
///
//===----------------------------------------------------------------------===//

#include "src/__support/CPP/inplace_vector.h"
#include "src/__support/CPP/utility.h"
#include "test/UnitTest/Test.h"

using LIBC_NAMESPACE::cpp::inplace_vector;
using LIBC_NAMESPACE::cpp::move;

namespace {
struct TrackedItem {
  int val;
  int *dtor_count;

  constexpr TrackedItem(int v, int *cnt) : val(v), dtor_count(cnt) {}
  TrackedItem(const TrackedItem &) = delete;
  TrackedItem &operator=(const TrackedItem &) = delete;
  constexpr TrackedItem(TrackedItem &&other) noexcept
      : val(other.val), dtor_count(other.dtor_count) {
    other.dtor_count = nullptr;
  }
  constexpr TrackedItem &operator=(TrackedItem &&other) noexcept {
    if (this != &other) {
      if (dtor_count)
        ++(*dtor_count);
      val = other.val;
      dtor_count = other.dtor_count;
      other.dtor_count = nullptr;
    }
    return *this;
  }
#if __cplusplus >= 202002L
  constexpr
#endif
      ~TrackedItem() {
    if (dtor_count)
      ++(*dtor_count);
  }
};

constexpr int test_constexpr_inplace_vector() {
  inplace_vector<int, 4> vec;
  vec.push_back(10);
  vec.push_back(20);
  vec.push_back(30);
  vec.erase(vec.begin() + 1);
  return vec[0] + vec[1] + static_cast<int>(vec.size());
}
static_assert(test_constexpr_inplace_vector() == 42);

#if __cplusplus >= 202002L
constexpr bool test_constexpr_nontrivial_inplace_vector() {
  int dtors = 0;
  {
    inplace_vector<TrackedItem, 4> v;
    if (!v.empty() || v.begin() != v.end() || v.cbegin() != v.cend() ||
        v.rbegin() != v.rend() || v.data() != nullptr)
      return false;

    v.emplace_back(11, &dtors);
    v.emplace_back(22, &dtors);
    v.emplace_back(33, &dtors);
    if (v.data() == nullptr || v.front().val != 11 || v.back().val != 33)
      return false;

    int sum = 0;
    for (const auto &item : v)
      sum += item.val;
    if (sum != 66)
      return false;

    v.erase(v.begin() + 1);
    if (v.size() != 2 || v[0].val != 11 || v[1].val != 33 || dtors != 1)
      return false;

    v.pop_back();
    if (v.size() != 1 || dtors != 2)
      return false;
  }
  return dtors == 3;
}
static_assert(test_constexpr_nontrivial_inplace_vector());
#endif
} // namespace

TEST(LlvmLibcInplaceVectorTest, BasicOperations) {
  inplace_vector<int, 3> v;
  EXPECT_TRUE(v.empty());
  EXPECT_EQ(v.capacity(), size_t(3));

  v.push_back(1);
  v.emplace_back(2);
  ASSERT_NE(v.try_push_back(3), nullptr);
  EXPECT_EQ(v.try_push_back(4), nullptr);
  EXPECT_EQ(v.size(), size_t(3));
  EXPECT_EQ(v.front(), 1);
  EXPECT_EQ(v.back(), 3);

  v.pop_back();
  EXPECT_EQ(v.size(), size_t(2));

  inplace_vector<int, 0> zero_cap;
  EXPECT_TRUE(zero_cap.empty());
  EXPECT_EQ(zero_cap.try_push_back(1), nullptr);
}

TEST(LlvmLibcInplaceVectorTest, MoveOnlyDestruction) {
  int dtors = 0;
  {
    inplace_vector<TrackedItem, 4> v;
    EXPECT_EQ(v.end() - v.begin(), ptrdiff_t(0));
    EXPECT_NE(v.data(), nullptr);
    v.emplace_back(11, &dtors);
    v.emplace_back(22, &dtors);
    v.emplace_back(33, &dtors);
    EXPECT_EQ(dtors, 0);

    v.erase(v.begin() + 1);
    EXPECT_EQ(v.size(), size_t(2));
    EXPECT_EQ(v[0].val, 11);
    EXPECT_EQ(v[1].val, 33);
    EXPECT_EQ(dtors, 1);

    inplace_vector<TrackedItem, 4> v2(move(v));
    EXPECT_EQ(v2.size(), size_t(2));
    v.clear();
  }
  EXPECT_EQ(dtors, 3);
}
