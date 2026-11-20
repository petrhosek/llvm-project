//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
///
/// \file
/// Unittests for cpp::variant.
///
//===----------------------------------------------------------------------===//

#include "src/__support/CPP/utility.h"
#include "src/__support/CPP/variant.h"
#include "test/UnitTest/Test.h"

using LIBC_NAMESPACE::cpp::get;
using LIBC_NAMESPACE::cpp::get_if;
using LIBC_NAMESPACE::cpp::holds_alternative;
using LIBC_NAMESPACE::cpp::in_place_type;
using LIBC_NAMESPACE::cpp::monostate;
using LIBC_NAMESPACE::cpp::move;
using LIBC_NAMESPACE::cpp::variant;
using LIBC_NAMESPACE::cpp::visit;

namespace {
struct MoveOnlyAlt {
  int val;
  int *dtor_count;

  constexpr MoveOnlyAlt(int v, int *cnt) : val(v), dtor_count(cnt) {}
  MoveOnlyAlt(const MoveOnlyAlt &) = delete;
  MoveOnlyAlt &operator=(const MoveOnlyAlt &) = delete;
  constexpr MoveOnlyAlt(MoveOnlyAlt &&other) noexcept
      : val(other.val), dtor_count(other.dtor_count) {
    other.dtor_count = nullptr;
  }
  constexpr MoveOnlyAlt &operator=(MoveOnlyAlt &&other) noexcept {
    if (this != &other) {
      if (dtor_count)
        ++(*dtor_count);
      val = other.val;
      dtor_count = other.dtor_count;
      other.dtor_count = nullptr;
    }
    return *this;
  }
  ~MoveOnlyAlt() {
    if (dtor_count)
      ++(*dtor_count);
  }
};

constexpr int test_constexpr_variant() {
  variant<monostate, int, long> v(42);
  if (!holds_alternative<int>(v))
    return -1;
  v = 100L;
  return visit(
      [](auto x) -> int {
        if constexpr (LIBC_NAMESPACE::cpp::is_same_v<decltype(x), monostate>)
          return 0;
        else
          return static_cast<int>(x);
      },
      v);
}
static_assert(test_constexpr_variant() == 100);
static_assert(variant<int, long>(5) == variant<int, long>(5));
static_assert(variant<int, long>(5) != variant<int, long>(10L));
} // namespace

TEST(LlvmLibcVariantTest, BasicAccessAndVisit) {
  variant<monostate, int, const char *> v;
  EXPECT_EQ(v.index(), size_t(0));
  EXPECT_TRUE(holds_alternative<monostate>(v));
  EXPECT_EQ(get_if<int>(&v), nullptr);

  v = 77;
  EXPECT_EQ(v.index(), size_t(1));
  EXPECT_TRUE(holds_alternative<int>(v));
  EXPECT_EQ(get<int>(v), 77);
  EXPECT_EQ(get<1>(v), 77);
  ASSERT_NE(get_if<int>(&v), nullptr);
  EXPECT_EQ(*get_if<int>(&v), 77);

  v = "elf";
  EXPECT_EQ(v.index(), size_t(2));
  EXPECT_STREQ(get<const char *>(v), "elf");

  variant<int, long> a(5);
  variant<int, long> b(10L);
  long sum = visit([](auto x, auto y) -> long { return x + y; }, a, b);
  EXPECT_EQ(sum, 15L);
  EXPECT_NE(a.index(), b.index());
}

TEST(LlvmLibcVariantTest, MoveOnlyNonTrivialAlternative) {
  int dtors = 0;
  {
    variant<int, MoveOnlyAlt> v(in_place_type<MoveOnlyAlt>, 91, &dtors);
    EXPECT_TRUE(holds_alternative<MoveOnlyAlt>(v));
    EXPECT_EQ(get<MoveOnlyAlt>(v).val, 91);

    variant<int, MoveOnlyAlt> v2(move(v));
    EXPECT_EQ(get<MoveOnlyAlt>(v2).val, 91);

    v2.emplace<int>(3);
    EXPECT_EQ(dtors, 1);
    EXPECT_EQ(get<int>(v2), 3);
  }
  EXPECT_EQ(dtors, 1);
}
