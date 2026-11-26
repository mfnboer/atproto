// Copyright (C) 2026 Michel de Boer
// License: GPLv3
#pragma once
#include <functional>

namespace ATProto {

template <typename T, std::size_t N>
struct func_arg;

template <typename R, typename... Args, std::size_t N>
struct func_arg<std::function<R(Args...)>, N> {
    using type = std::tuple_element_t<N, std::tuple<Args...>>;
};

template <typename T, std::size_t N>
using func_arg_t = typename func_arg<T, N>::type;

}