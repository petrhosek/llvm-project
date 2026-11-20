//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
///
/// \file
/// Unittests for cpp::pair, cpp::exchange, and cpp::as_const.
///
//===----------------------------------------------------------------------===//

#include "src/__support/CPP/type_traits.h"
#include "src/__support/CPP/utility.h"
#include "test/UnitTest/Test.h"

using LIBC_NAMESPACE::cpp::as_const;
using LIBC_NAMESPACE::cpp::exchange;
using LIBC_NAMESPACE::cpp::is_same_v;
using LIBC_NAMESPACE::cpp::make_pair;
using LIBC_NAMESPACE::cpp::pair;

static_assert(pair<int, char>{3, 'z'} == pair<int, char>{3, 'z'});
static_assert(pair<int, char>{3, 'a'} != pair<int, char>{3, 'z'});
static_assert(pair<int, int>{1, 9} < pair<int, int>{2, 0});
static_assert(pair<int, int>{1, 2} < pair<int, int>{1, 5});

TEST(LlvmLibcPairExchangeTest, PairBasicsAndStructuredBindings) {
  pair p{10, 20L};
  static_assert(is_same_v<decltype(p), pair<int, long>>);
  auto [a, b] = p;
  EXPECT_EQ(a, 10);
  EXPECT_EQ(b, 20L);

  auto mp = make_pair(3, 'z');
  pair<int, char> expected{3, 'z'};
  EXPECT_EQ(mp.first, expected.first);
  EXPECT_EQ(mp.second, expected.second);

  pair<int, int> lhs{1, 9};
  pair<int, int> rhs{2, 0};
  EXPECT_LT(lhs.first, rhs.first);
}

TEST(LlvmLibcPairExchangeTest, ExchangeAndAsConst) {
  int v = 42;
  int old = exchange(v, 99);
  EXPECT_EQ(old, 42);
  EXPECT_EQ(v, 99);

  static_assert(is_same_v<decltype(as_const(v)), const int &>);
  EXPECT_EQ(as_const(v), 99);
}
