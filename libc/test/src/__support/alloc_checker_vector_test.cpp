//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
///
/// \file
/// Unittests for AllocCheckerVector and AllocChecker::aligned_alloc.
///
//===----------------------------------------------------------------------===//

#include "src/__support/CPP/limits.h"
#include "src/__support/CPP/new.h"
#include "src/__support/CPP/utility.h"
#include "src/__support/alloc-checker.h"
#include "src/__support/alloc_checker_vector.h"
#include "test/UnitTest/Test.h"

#include <stdint.h>

using LIBC_NAMESPACE::AllocChecker;
using LIBC_NAMESPACE::AllocCheckerVector;
using LIBC_NAMESPACE::cpp::move;
using LIBC_NAMESPACE::cpp::numeric_limits;

namespace {

struct MoveTracked {
  int val = 0;
  int *dtor_count = nullptr;

  MoveTracked() = default;
  MoveTracked(int v, int *cnt) : val(v), dtor_count(cnt) {}
  MoveTracked(const MoveTracked &) = delete;
  MoveTracked &operator=(const MoveTracked &) = delete;

  MoveTracked(MoveTracked &&other) noexcept
      : val(other.val), dtor_count(other.dtor_count) {
    other.dtor_count = nullptr;
  }

  MoveTracked &operator=(MoveTracked &&other) noexcept {
    if (this != &other) {
      if (dtor_count != nullptr)
        ++(*dtor_count);
      val = other.val;
      dtor_count = other.dtor_count;
      other.dtor_count = nullptr;
    }
    return *this;
  }

  ~MoveTracked() {
    if (dtor_count != nullptr)
      ++(*dtor_count);
  }
};

struct alignas(64) OverAlignedItem {
  int value = 0;
};

} // namespace

TEST(LlvmLibcAllocCheckerVectorTest, BasicPushPopInsertEraseResize) {
  AllocChecker ac;
  AllocCheckerVector<int> vec;
  EXPECT_TRUE(vec.empty());
  EXPECT_TRUE(vec.is_empty());
  EXPECT_EQ(vec.size(), size_t(0));

  for (int i = 0; i < 6; ++i) {
    vec.push_back(i * 10, &ac);
    ASSERT_TRUE(ac.check());
  }
  EXPECT_EQ(vec.size(), size_t(6));
  EXPECT_EQ(vec.front(), 0);
  EXPECT_EQ(vec.back(), 50);

  vec.insert(size_t(2), 99, &ac);
  ASSERT_TRUE(ac.check());
  EXPECT_EQ(vec.size(), size_t(7));
  EXPECT_EQ(vec[2], 99);
  EXPECT_EQ(vec[3], 20);

  int removed = vec.erase(size_t(2));
  EXPECT_EQ(removed, 99);
  EXPECT_EQ(vec.size(), size_t(6));
  EXPECT_EQ(vec[2], 20);

  vec.resize(size_t(3), &ac);
  ASSERT_TRUE(ac.check());
  EXPECT_EQ(vec.size(), size_t(3));
  EXPECT_EQ(vec.back(), 20);

  vec.resize(size_t(5), &ac);
  ASSERT_TRUE(ac.check());
  EXPECT_EQ(vec.size(), size_t(5));
  EXPECT_EQ(vec[3], 0);
  EXPECT_EQ(vec[4], 0);

  AllocCheckerVector<int> moved(move(vec));
  EXPECT_TRUE(vec.empty());
  EXPECT_EQ(moved.size(), size_t(5));
  moved.reset();
  EXPECT_EQ(moved.capacity(), size_t(0));
}

TEST(LlvmLibcAllocCheckerVectorTest, MoveOnlyDestructorTracking) {
  int dtors = 0;
  {
    AllocChecker ac;
    AllocCheckerVector<MoveTracked> vec;
    vec.push_back(MoveTracked(1, &dtors), &ac);
    ASSERT_TRUE(ac.check());
    vec.push_back(MoveTracked(2, &dtors), &ac);
    ASSERT_TRUE(ac.check());
    vec.insert(size_t(1), MoveTracked(3, &dtors), &ac);
    ASSERT_TRUE(ac.check());
    EXPECT_EQ(dtors, 0);
    EXPECT_EQ(vec[0].val, 1);
    EXPECT_EQ(vec[1].val, 3);
    EXPECT_EQ(vec[2].val, 2);

    {
      MoveTracked erased = vec.erase(size_t(0));
      EXPECT_EQ(erased.val, 1);
      EXPECT_EQ(dtors, 0);
    }
    EXPECT_EQ(dtors, 1);
  }
  EXPECT_EQ(dtors, 3);
}

TEST(LlvmLibcAllocCheckerVectorTest, OverAlignedAndOverflowChecks) {
  AllocChecker ac;
  AllocCheckerVector<OverAlignedItem> aligned_vec;
  aligned_vec.push_back(OverAlignedItem{42}, &ac);
  ASSERT_TRUE(ac.check());
  EXPECT_EQ(reinterpret_cast<uintptr_t>(aligned_vec.data()) % size_t(64),
            uintptr_t(0));
  EXPECT_EQ(aligned_vec[0].value, 42);

  // Non-multiple size roundup in AllocChecker::aligned_alloc.
  void *raw = AllocChecker::aligned_alloc(size_t(13), std::align_val_t(64), ac);
  ASSERT_TRUE(ac.check());
  ASSERT_NE(raw, nullptr);
  EXPECT_EQ(reinterpret_cast<uintptr_t>(raw) % size_t(64), uintptr_t(0));
  ::free(raw);

  // Invalid non-power-of-two alignment must fail cleanly.
  void *bad_align =
      AllocChecker::aligned_alloc(size_t(16), std::align_val_t(3), ac);
  EXPECT_FALSE(ac.check());
  EXPECT_EQ(bad_align, nullptr);

  // Rounding overflow near SIZE_MAX must fail cleanly.
  void *overflow_align = AllocChecker::aligned_alloc(
      numeric_limits<size_t>::max(), std::align_val_t(64), ac);
  EXPECT_FALSE(ac.check());
  EXPECT_EQ(overflow_align, nullptr);

  // Count * sizeof(T) overflow must fail without corrupting existing elements.
  AllocCheckerVector<int> vec;
  vec.push_back(7, &ac);
  ASSERT_TRUE(ac.check());
  constexpr size_t OVERFLOW_COUNT =
      numeric_limits<size_t>::max() / sizeof(int) + 1;
  vec.reserve(OVERFLOW_COUNT, &ac);
  EXPECT_FALSE(ac.check());
  EXPECT_EQ(vec.size(), size_t(1));
  EXPECT_EQ(vec[0], 7);
}
