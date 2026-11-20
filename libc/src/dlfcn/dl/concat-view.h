//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_LIBC_SRC_DLFCN_DL_CONCAT_VIEW_H
#define LLVM_LIBC_SRC_DLFCN_DL_CONCAT_VIEW_H

// This is a partial implementation of C++26 std::ranges::concat_view.  It
// doesn't do everything the spec requires, but enough for the dl code.
// Notably, it only implements a forward iterator (even if all the underlying
// iterators are more general).  It may miss some other spec nits that haven't
// come up in using it yet.

#include "src/__support/macros/attributes.h"
#include "src/__support/macros/config.h"
#include "src/__support/CPP/ranges.h"
#include "src/__support/CPP/tuple.h"
#include "src/__support/CPP/type_traits.h"
#include "src/__support/CPP/utility.h"
#include "src/__support/CPP/concepts.h"
#include "src/__support/CPP/variant.h"
#include "src/__support/CPP/functional.h"

namespace LIBC_NAMESPACE_DECL {
namespace dl {

template <class Iterator>
concept IteratorHasArrow = requires(Iterator it) {
  { it.operator->() } -> cpp::same_as<typename Iterator::value_type*>;
};

template <cpp::ranges::input_range... Views>
  requires(sizeof...(Views) > 0 &&
           (cpp::is_same_v<
                cpp::ranges::range_reference_t<Views>,
                cpp::ranges::range_reference_t<cpp::tuple_element_t<0, cpp::tuple<Views...>>>> &&
            ...))
class ConcatView : public cpp::ranges::view_interface<ConcatView<Views...>> {
 public:
  LIBC_INLINE constexpr ConcatView() = default;

  LIBC_INLINE constexpr explicit(false) ConcatView(Views... views) : _views{cpp::move(views)...} {}

  LIBC_INLINE constexpr auto begin() { return begin_iterator(this); }
  LIBC_INLINE constexpr auto begin() const
    requires(cpp::ranges::range<const Views> && ...)
  {
    return begin_iterator(this);
  }
  LIBC_INLINE constexpr auto end() { return end_iterator(this); }
  LIBC_INLINE constexpr auto end() const
    requires(cpp::ranges::range<const Views> && ...)
  {
    return end_iterator(this);
  }

 private:
  // The iterator implementation holds a pointer to the containing concat_view
  // object, and a std::variant<std::ranges::iterator_t<Views>...>.  It starts
  // at variant index 0 with the begin() of the first view.  When that hits the
  // end() of the first view, then it moves up to variant index 1 with the
  // begin() of the second view; and so on.
  //
  // This makes operator* very easy since it's just a std::visit.  Likewise,
  // operator== comes entirely for free with an explicit default (and thus an
  // implicitly defaulted operator!= from it too!) because std::variant is
  // conveniently comparable to treat different variant index as not equal and
  // same variant index as the two underlying iterators' equality.
  template <bool Const>
  class IteratorImpl {
   public:
    using value_type = cpp::ranges::range_value_t<cpp::tuple_element_t<0, cpp::tuple<Views...>>>;
    using difference_type = ptrdiff_t;  // Required by std::weakly_incrementable.
    using pointer = value_type*;
    using reference = value_type&;

    LIBC_INLINE constexpr IteratorImpl() = default;
    LIBC_INLINE constexpr IteratorImpl(const IteratorImpl&) = default;
    LIBC_INLINE constexpr IteratorImpl& operator=(const IteratorImpl&) = default;

    LIBC_INLINE constexpr bool operator==(const IteratorImpl&) const = default;

    LIBC_INLINE constexpr IteratorImpl& operator++() {  // prefix
      visit_enumerate([this](auto I, auto& it) {
        ++it;
        this->template satisfy<I>();
      });
      return *this;
    }

    LIBC_INLINE constexpr IteratorImpl operator++(int) {  // postfix
      IteratorImpl old = *this;
      ++*this;
      return old;
    }

    LIBC_INLINE constexpr decltype(auto) operator*() const {
      return cpp::visit([](const auto& it) -> decltype(auto) { return *it; }, _it);
    }

    LIBC_INLINE constexpr decltype(auto) operator->() const
      requires(IteratorHasArrow<cpp::ranges::iterator_t<Views>> && ...)
    {
      return cpp::visit([](const auto& it) -> decltype(auto) { return it.operator->(); }, _it);
    }

   private:
    friend ConcatView;

    template <typename T>
    using MaybeConst = cpp::conditional_t<Const, const T, T>;

    using Parent = MaybeConst<ConcatView>;

    template <typename... Args>
    LIBC_INLINE explicit constexpr IteratorImpl(Parent* parent, Args&&... args)
        : _parent{parent}, _it{cpp::forward<Args>(args)...} {}

    template <typename F>
    LIBC_INLINE constexpr void visit_enumerate(F&& f) {
      visit_enumerate(cpp::forward<F>(f), cpp::make_index_sequence<sizeof...(Views)>{});
    }

    template <typename F, size_t... I>
    LIBC_INLINE constexpr void visit_enumerate(F&& f, cpp::index_sequence<I...> seq) {
      auto invoke_if = [this, &f](auto Idx) -> bool {
        if (auto* it = cpp::get_if<Idx>(&_it)) {
          cpp::invoke(cpp::forward<F>(f), Idx, *it);
          return true;
        }
        return false;
      };
      (invoke_if(cpp::integral_constant<size_t, I>{}) || ...);
    }

    // This is called with the current variant index as the template parameter.
    // If the current iterator is at its end, then move to the next one.
    template <size_t I>
    LIBC_INLINE constexpr void satisfy() {
      if constexpr (I < sizeof...(Views) - 1) {
        if (cpp::get<I>(_it) == inner_end<I>(_parent)) {
          _it.template emplace<I + 1>(inner_begin<I + 1>(_parent));
          satisfy<I + 1>();
        }
      }
    }

    MaybeConst<ConcatView>* _parent = nullptr;
    cpp::variant<cpp::ranges::iterator_t<MaybeConst<Views>>...> _it;
  };

  template <size_t I, class Self>
  LIBC_INLINE static constexpr auto inner_begin(Self* self) {
    return cpp::ranges::begin(cpp::get<I>(self->_views));
  }

  template <size_t I, class Self>
  LIBC_INLINE static constexpr auto inner_end(Self* self) {
    return cpp::ranges::end(cpp::get<I>(self->_views));
  }

  template <class Self>
  using IteratorFor = IteratorImpl<cpp::is_const_v<Self>>;

  template <class Self>
  LIBC_INLINE static constexpr IteratorFor<Self> begin_iterator(Self* self) {
    IteratorFor<Self> it{self, cpp::in_place_index<0>, inner_begin<0>(self)};
    it.template satisfy<0>();
    return it;
  }

  template <class Self>
  LIBC_INLINE static constexpr IteratorFor<Self> end_iterator(Self* self) {
    constexpr size_t LAST = sizeof...(Views) - 1;
    return IteratorFor<Self>{self, cpp::in_place_index<LAST>, inner_end<LAST>(self)};
  }

  cpp::tuple<Views...> _views;
};

}  // namespace dl
} // namespace LIBC_NAMESPACE_DECL

#endif // LLVM_LIBC_SRC_DLFCN_DL_CONCAT_VIEW_H
