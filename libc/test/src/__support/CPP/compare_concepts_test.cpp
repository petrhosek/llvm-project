//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
///
/// \file
/// Unittests for cpp::compare and cpp::concepts.
///
//===----------------------------------------------------------------------===//

#include "src/__support/CPP/compare.h"
#include "src/__support/CPP/concepts.h"
#include "test/UnitTest/Test.h"

namespace {
struct OrderedPair {
  int a;
  int b;
  constexpr auto operator<=>(const OrderedPair &) const = default;
};
} // namespace

static_assert(LIBC_NAMESPACE::cpp::same_as<int, int>);
static_assert(!LIBC_NAMESPACE::cpp::same_as<int, long>);
static_assert(LIBC_NAMESPACE::cpp::integral<unsigned int>);
static_assert(LIBC_NAMESPACE::cpp::signed_integral<int>);
static_assert(LIBC_NAMESPACE::cpp::unsigned_integral<unsigned int>);
static_assert(LIBC_NAMESPACE::cpp::convertible_to<int, long>);
static_assert(LIBC_NAMESPACE::cpp::copyable<OrderedPair>);
static_assert(LIBC_NAMESPACE::cpp::equality_comparable<OrderedPair>);
static_assert(LIBC_NAMESPACE::cpp::invocable<
              LIBC_NAMESPACE::cpp::compare_three_way, int, int>);

TEST(LlvmLibcCompareConceptsTest, ThreeWayComparison) {
  constexpr OrderedPair P1{1, 2};
  constexpr OrderedPair P2{1, 5};
  constexpr OrderedPair P3{1, 2};

  static_assert((P1 <=> P2) == LIBC_NAMESPACE::cpp::strong_ordering::less);
  static_assert((P2 <=> P1) == LIBC_NAMESPACE::cpp::strong_ordering::greater);
  static_assert((P1 <=> P3) == LIBC_NAMESPACE::cpp::strong_ordering::equal);
  static_assert(P1 < P2);
  static_assert(P2 > P1);
  static_assert(P1 == P3);

  EXPECT_TRUE(LIBC_NAMESPACE::cpp::is_lt(P1 <=> P2));
  EXPECT_TRUE(LIBC_NAMESPACE::cpp::is_gt(P2 <=> P1));
  EXPECT_TRUE(LIBC_NAMESPACE::cpp::is_eq(P1 <=> P3));

  LIBC_NAMESPACE::cpp::compare_three_way cmp{};
  EXPECT_TRUE(LIBC_NAMESPACE::cpp::is_lt(cmp(10, 20)));
  EXPECT_TRUE(LIBC_NAMESPACE::cpp::is_gt(cmp(20, 10)));
  EXPECT_TRUE(LIBC_NAMESPACE::cpp::is_eq(cmp(10, 10)));
}
