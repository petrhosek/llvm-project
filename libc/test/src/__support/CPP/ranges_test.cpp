//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
///
/// \file
/// Unittests for cpp::ranges and cpp::views.
///
//===----------------------------------------------------------------------===//

#include "src/__support/CPP/array.h"
#include "src/__support/CPP/ranges.h"
#include "src/__support/CPP/span.h"
#include "src/__support/CPP/string.h"
#include "test/UnitTest/Test.h"

namespace ranges = LIBC_NAMESPACE::cpp::ranges;
namespace views = LIBC_NAMESPACE::cpp::views;
using LIBC_NAMESPACE::cpp::array;
using LIBC_NAMESPACE::cpp::span;
using LIBC_NAMESPACE::cpp::string;
using LIBC_NAMESPACE::cpp::string_view;

namespace {
struct SymEntry {
  int addr;
  int size;
};

consteval bool test_consteval_string_and_views() {
  string a("elf");
  string b("ldltl");
  string combined = a + b;
  if (string_view(combined) != "elfldltl")
    return false;

  // Exercise ++str.begin() and str.insert(it, ch) matching elfldltl's
  // consteval ToString pattern.
  string num_str;
  num_str = '-';
  auto it = ++num_str.begin();
  it = num_str.insert(it, '2');
  it = num_str.insert(it, '4');
  if (string_view(num_str) != "-42")
    return false;

  // Exercise integral_constant call/conversion, numeric_limits::digits10,
  // optional::operator=, and const array structured bindings.
  if (!LIBC_NAMESPACE::cpp::true_type{} || !LIBC_NAMESPACE::cpp::true_type{}())
    return false;
  if (LIBC_NAMESPACE::cpp::numeric_limits<unsigned int>::digits10 != 9)
    return false;
  LIBC_NAMESPACE::cpp::optional<int> opt;
  opt = 7;
  opt = 9;
  if (!opt || *opt != 9)
    return false;

  const array<int, 2> PAIR_ARR = {10, 20};
  const auto &[first_elem, second_elem] = PAIR_ARR;
  if (first_elem + second_elem != 30)
    return false;

  // Exercise initializer_list max/min, converting pair, tuple<Lambda>
  // non-assignability, and move-only non-trivial optional.
  if (LIBC_NAMESPACE::cpp::max({3, 9, 5}) != 9 ||
      LIBC_NAMESPACE::cpp::min({3, 9, 5}) != 3)
    return false;
  static_assert(LIBC_NAMESPACE::cpp::is_convertible_v<
                LIBC_NAMESPACE::cpp::pair<unsigned int, bool>,
                LIBC_NAMESPACE::cpp::pair<unsigned long long, bool>>);
  int captured = 1;
  auto cap_lambda = [&captured]() { return captured; };
  static_assert(!LIBC_NAMESPACE::cpp::is_copy_assignable_v<
                LIBC_NAMESPACE::cpp::tuple<decltype(cap_lambda)>>);

  array<int, 4> nums = {1, 2, 3, 4};
  auto pipeline = nums | views::filter([](int x) { return x % 2 == 0; }) |
                  views::transform([](int x) { return x * 10; }) |
                  views::reverse;
  int expected[] = {40, 20};
  return ranges::equal(pipeline, expected);
}
static_assert(test_consteval_string_and_views());
} // namespace

TEST(LlvmLibcRangesTest, ViewsPipelineAndJoinPrvalues) {
  int chunk1[] = {1, 2};
  int chunk3[] = {3, 4, 5};
  span<int> chunks[] = {span<int>(chunk1), span<int>(), span<int>(chunk3)};

  // Exercise join_view over a transform_view returning prvalue subranges,
  // matching elfldltl's LayoutLinker segment-to-subrange join pattern.
  auto joined = chunks | views::transform([](span<int> s) {
                  return ranges::subrange(s.begin(), s.end());
                }) |
                views::join;

  int out[5] = {};
  size_t idx = 0;
  for (int v : joined) {
    ASSERT_LT(idx, size_t(5));
    out[idx++] = v;
  }
  ASSERT_EQ(idx, size_t(5));
  EXPECT_EQ(out[0], 1);
  EXPECT_EQ(out[1], 2);
  EXPECT_EQ(out[2], 3);
  EXPECT_EQ(out[3], 4);
  EXPECT_EQ(out[4], 5);

  int iota_sum = 0;
  for (int v : views::iota(1, 5))
    iota_sum += v;
  EXPECT_EQ(iota_sum, 10);
}

TEST(LlvmLibcRangesTest, AlgorithmsWithMemberProjections) {
  SymEntry table[] = {{100, 16}, {200, 32}, {300, 8}};

  auto it = ranges::find(table, 200, &SymEntry::addr);
  ASSERT_NE(it, ranges::end(table));
  EXPECT_EQ(it->size, 32);

  auto ub = ranges::upper_bound(table, 150, ranges::less{}, &SymEntry::addr);
  ASSERT_NE(ub, ranges::end(table));
  EXPECT_EQ(ub->addr, 200);

  EXPECT_TRUE(
      ranges::all_of(table, [](int sz) { return sz > 0; }, &SymEntry::size));
  EXPECT_TRUE(
      ranges::any_of(table, [](int sz) { return sz == 32; }, &SymEntry::size));
  EXPECT_TRUE(
      ranges::none_of(table, [](int sz) { return sz < 0; }, &SymEntry::size));
}
