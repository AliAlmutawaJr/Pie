#pragma once

#include <cstddef>
#include <stdx/tuple.hpp>
#include <string>
#include <tuple>
#include <vector>

#include "../Value/Value.hxx"
#include "../Utils/utils.hxx"


namespace pie::builtins {


template<size_t Sz>
struct ConstexprString
{
  static constexpr size_t buffer_size = Sz + 1;
  char _str[buffer_size];

  template<size_t InnerSz>
  constexpr ConstexprString(char const (&str)[InnerSz]) { std::ranges::copy(str, _str); }

  constexpr auto begin() const { return _str; }
  constexpr auto end() const { return _str + buffer_size; }
};

template<size_t InnerSz>
ConstexprString(char const (&)[InnerSz]) -> ConstexprString<InnerSz - 1>;


template <ConstexprString s> struct S;

template <typename Key, typename Value> struct MapEntry {
  using key_t = Key;
  using value_t = Value;
  value_t value;
};
template <typename T> using KeyFor = typename T::key_t;




template <typename... Ts>
struct TypeList {
  inline constexpr static size_t count = sizeof...(Ts);

  template <size_t N>
  using T = std::tuple_element_t<N, std::tuple<Ts...>>;
};


template <typename Lambda, typename... Ts>
struct Func {
    Lambda func;
    static inline constexpr size_t ARGS_COUNT = std::tuple_element_t<0, std::tuple<Ts...>>::count;
    inline static constexpr size_t OVERLOAD_COUNT = sizeof...(Ts); // + 1 for First


    template <size_t N, size_t I>
    using T = typename std::tuple_element_t<N, std::tuple<Ts...>>::template T<I>;
};


// using Value = std::variant<int, double, bool, std::string, Closure>;
struct Any { };


template <ConstexprString NAME>
std::string errMsg(const std::vector<value::Value>& args, const auto& that) {
    std::string msg;

    for (const char c : NAME) msg.push_back(c);
    msg.pop_back(); // removes null character

    msg += ": Wrong type passed to builtin function:\n";
    for (size_t i{}; const auto& arg : args) {
        msg +=  "Arg " + std::to_string(++i) + ": " + that->stringify(arg) + '\n';
    }

    return msg;
}


template <ConstexprString NAME, size_t SIZE, size_t N = 0, typename L, typename First>
requires (SIZE == 0)
static value::Value execute(Func<L, First> func, const std::vector<value::Value>&, const auto& that) {
    return func.func(that);
}

template <ConstexprString NAME, size_t SIZE, size_t N = 0, typename L, typename... Ts>
requires (SIZE == 1)
value::Value execute(Func<L, Ts...> func, const std::vector<value::Value>& args, const auto& that) {
    if constexpr (N < decltype(func)::OVERLOAD_COUNT) {
        using T = typename Func<L, Ts...>::template T<N, 0>;

        if constexpr (not std::is_same_v<T, Any>)
            if (not std::holds_alternative<T>(args[0])) 
                return execute<NAME, SIZE, N + 1, L, Ts...>({func.func}, args, that); // try the next type list


        constexpr bool is_any1 = std::is_same_v<T, Any>;
        std::conditional_t<is_any1, value::Value, T> v1 = [args] {
            if constexpr (is_any1) return args[0];
            else return std::get<T>(args[0]);
        }();

        return func.func(v1, that);
    }


    pie::util::error(errMsg<NAME>(args, that));
}

template <ConstexprString NAME, size_t SIZE, size_t N = 0, typename L, typename... Ts>
requires (SIZE == 2)
value::Value execute(Func<L, Ts...> func, const std::vector<value::Value>& args, const auto& that) {
    if constexpr (N < decltype(func)::OVERLOAD_COUNT) {
        // using T1 = decltype(func.template get2<N, 0>());
        // using T2 = decltype(func.template get2<N, 1>());
        using T1 = typename Func<L, Ts...>::template T<N, 0>;
        using T2 = typename Func<L, Ts...>::template T<N, 1>;

        if constexpr (not std::is_same_v<T1, Any>)
            if (not std::holds_alternative<T1>(args[0])) 
                return execute<NAME, SIZE, N + 1, L, Ts...>({func.func}, args, that);

        if constexpr (not std::is_same_v<T2, Any>)
            if (not std::holds_alternative<T2>(args[1])) 
                return execute<NAME, SIZE, N + 1, L, Ts...>({func.func}, args, that);


        constexpr bool is_any1 = std::is_same_v<T1, Any>;
        typename std::conditional<is_any1, value::Value, T1>::type v1 = [args] {
            if constexpr (is_any1) return args[0];
            else return std::get<T1>(args[0]);
        }();


        constexpr bool is_any2 = std::is_same_v<T2, Any>;
        typename std::conditional<is_any2, value::Value, T2>::type v2 = [args] {
            if constexpr (is_any2) return args[1];
            else return std::get<T2>(args[1]);
        }();


        return func.func(v1, v2, that);
    }

    else  pie::util::error(errMsg<NAME>(args, that));

}

template <ConstexprString NAME, size_t SIZE, size_t N = 0, typename L, typename... Ts>
requires (SIZE == 3)
value::Value execute(Func<L, Ts...> func, const std::vector<value::Value>& args, const auto& that) {
    if constexpr (N < decltype(func)::OVERLOAD_COUNT) {
        // using T1 = decltype(func.template get2<N, 0>());
        // using T2 = decltype(func.template get2<N, 1>());
        // using T3 = decltype(func.template get2<N, 2>());
        using T1 = typename Func<L, Ts...>::template T<N, 0>;
        using T2 = typename Func<L, Ts...>::template T<N, 1>;
        using T3 = typename Func<L, Ts...>::template T<N, 2>;

        if constexpr (not std::is_same_v<T1, Any>)
            if (not std::holds_alternative<T1>(args[0])) 
                return execute<NAME, SIZE, N + 1, L, Ts...>({func.func}, args, that);

        if constexpr (not std::is_same_v<T2, Any>)
            if (not std::holds_alternative<T2>(args[1])) 
                return execute<NAME, SIZE, N + 1, L, Ts...>({func.func}, args, that);

        if constexpr (not std::is_same_v<T3, Any>)
            if (not std::holds_alternative<T3>(args[2])) 
                return execute<NAME, SIZE, N + 1, L, Ts...>({func.func}, args, that);


        constexpr bool is_any1 = std::is_same_v<T1, Any>;
        std::conditional_t<is_any1, value::Value, T1> v1 = [args] {
            if constexpr (is_any1) return args[0];
            else return std::get<T1>(args[0]);
        }();


        constexpr bool is_any2 = std::is_same_v<T2, Any>;
        std::conditional_t<is_any2, value::Value, T2> v2 = [args] {
            if constexpr (is_any2) return args[1];
            else return std::get<T2>(args[1]);
        }();


        constexpr bool is_any3 = std::is_same_v<T3, Any>;
        std::conditional_t<is_any3, value::Value, T3> v3 = [args] {
            if constexpr (is_any3) return args[2];
            else return std::get<T3>(args[2]);
        }();


        return func.func(v1, v2, v3, that);
    }

    else pie::util::error(errMsg<NAME>(args, that));
}

template <ConstexprString NAME, size_t SIZE, size_t N = 0, typename L, typename... Ts>
requires (SIZE == 4)
value::Value execute(Func<L, Ts...> func, const std::vector<value::Value>& args, const auto& that) {
    if constexpr (N < decltype(func)::OVERLOAD_COUNT) {
        // using T1 = decltype(func.template get2<N, 0>());
        // using T2 = decltype(func.template get2<N, 1>());
        // using T3 = decltype(func.template get2<N, 2>());
        // using T4 = decltype(func.template get2<N, 3>());
        using T1 = typename Func<L, Ts...>::template T<N, 0>;
        using T2 = typename Func<L, Ts...>::template T<N, 1>;
        using T3 = typename Func<L, Ts...>::template T<N, 2>;
        using T4 = typename Func<L, Ts...>::template T<N, 3>;

        if constexpr (not std::is_same_v<T1, Any>)
            if (not std::holds_alternative<T1>(args[0])) 
                return execute<NAME, SIZE, N + 1, L, Ts...>({func.func}, args, that);

        if constexpr (not std::is_same_v<T2, Any>)
            if (not std::holds_alternative<T2>(args[1])) 
                return execute<NAME, SIZE, N + 1, L, Ts...>({func.func}, args, that);

        if constexpr (not std::is_same_v<T3, Any>)
            if (not std::holds_alternative<T3>(args[2])) 
                return execute<NAME, SIZE, N + 1, L, Ts...>({func.func}, args, that);

        if constexpr (not std::is_same_v<T4, Any>)
            if (not std::holds_alternative<T4>(args[3])) 
                return execute<NAME, SIZE, N + 1, L, Ts...>({func.func}, args, that);


        constexpr bool is_any1 = std::is_same_v<T1, Any>;
        std::conditional_t<is_any1, value::Value, T1> v1 = [args] {
            if constexpr (is_any1) return args[0];
            else return std::get<T1>(args[0]);
        }();


        constexpr bool is_any2 = std::is_same_v<T2, Any>;
        std::conditional_t<is_any2, value::Value, T2> v2 = [args] {
            if constexpr (is_any2) return args[1];
            else return std::get<T2>(args[1]);
        }();


        constexpr bool is_any3 = std::is_same_v<T3, Any>;
        std::conditional_t<is_any3, value::Value, T3> v3 = [args] {
            if constexpr (is_any3) return args[2];
            else return std::get<T3>(args[2]);
        }();


        constexpr bool is_any4 = std::is_same_v<T4, Any>;
        std::conditional_t<is_any4, value::Value, T4> v4 = [args] {
            if constexpr (is_any4) return args[3];
            else return std::get<T4>(args[3]);
        }();


        return func.func(v1, v2, v3, v4, that);
    }

    else pie::util::error(errMsg<NAME>(args, that));
}


// template <typename... Ts>
// value::Value execute(const auto& func, const std::vector<value::Value>& args, const auto& that) {
//     return execute<Func<Ts...>::ARGS_COUNT>(func, args, that);
// }


} // namespace pie::builtins