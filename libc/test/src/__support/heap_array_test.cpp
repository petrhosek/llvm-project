//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
///
/// \file
/// Unittests for HeapArray and make_heap_array.
///
//===----------------------------------------------------------------------===//

#include "src/__support/CPP/limits.h"
#include "src/__support/CPP/unique_ptr.h"
#include "src/__support/CPP/utility.h"
#include "src/__support/alloc-checker.h"
#include "src/__support/heap_array.h"
#include "test/UnitTest/Test.h"

using LIBC_NAMESPACE::AllocChecker;
using LIBC_NAMESPACE::HeapArray;
using LIBC_NAMESPACE::make_heap_array;
using LIBC_NAMESPACE::cpp::move;
using LIBC_NAMESPACE::cpp::numeric_limits;
using LIBC_NAMESPACE::cpp::unique_ptr;

namespace {

struct DtorCounter {
  int *count = nullptr;
  ~DtorCounter() {
    if (count != nullptr)
      ++(*count);
  }
};

} // namespace

TEST(LlvmLibcHeapArrayTest, ZeroAndNonZeroAllocations) {
  AllocChecker ac;
  HeapArray<int> empty_arr = make_heap_array<int>(ac, size_t(0));
  EXPECT_TRUE(ac.check());
  EXPECT_TRUE(empty_arr.empty());
  EXPECT_TRUE(empty_arr.is_empty());
  EXPECT_FALSE(static_cast<bool>(empty_arr));
  EXPECT_EQ(empty_arr.size(), size_t(0));

  HeapArray<int> arr = make_heap_array<int>(ac, size_t(4));
  ASSERT_TRUE(ac.check());
  ASSERT_TRUE(static_cast<bool>(arr));
  EXPECT_EQ(arr.size(), size_t(4));
  for (size_t i = 0; i < arr.size(); ++i) {
    EXPECT_EQ(arr[i], 0);
    arr[i] = static_cast<int>((i + 1) * 10);
  }

  int reverse_sum = 0;
  for (auto it = arr.rbegin(); it != arr.rend(); ++it)
    reverse_sum = reverse_sum * 10 + (*it / 10);
  EXPECT_EQ(reverse_sum, 4321);

  HeapArray<int> other;
  arr.swap(other);
  EXPECT_TRUE(arr.empty());
  EXPECT_EQ(other.size(), size_t(4));
  EXPECT_EQ(other[3], 40);
}

TEST(LlvmLibcHeapArrayTest, ReleaseResetAndOverflow) {
  int dtors = 0;
  {
    AllocChecker ac;
    HeapArray<DtorCounter> arr = make_heap_array<DtorCounter>(&ac, size_t(3));
    ASSERT_TRUE(ac.check());
    for (size_t i = 0; i < arr.size(); ++i)
      arr[i].count = &dtors;

    HeapArray<DtorCounter> moved(move(arr));
    EXPECT_TRUE(arr.empty());
    EXPECT_EQ(dtors, 0);

    unique_ptr<DtorCounter[]> owned(moved.release());
    EXPECT_TRUE(moved.empty());
    EXPECT_EQ(dtors, 0);
    owned.reset();
    EXPECT_EQ(dtors, 3);
  }

  AllocChecker ac;
  constexpr size_t OVERFLOW_COUNT =
      numeric_limits<size_t>::max() / sizeof(int) + 1;
  HeapArray<int> bad = make_heap_array<int>(ac, OVERFLOW_COUNT);
  EXPECT_FALSE(ac.check());
  EXPECT_TRUE(bad.empty());
}
