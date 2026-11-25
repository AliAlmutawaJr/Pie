#pragma once


namespace pie::util {

    template <typename... Ts>
    struct Overload : Ts... { using Ts::operator()...; };

    template <typename... Ts>
    Overload(Ts...) -> Overload<Ts...>;

} // namespace pie::util
