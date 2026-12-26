#pragma once

#include <string>
#include <fstream>
#include <filesystem>
#include <ratio>
#include <iterator>
#include <algorithm>
#include <ranges>
#include <chrono>
#include <thread>
#include <type_traits>

#include <dlfcn.h>


#include <ffi.h>
#include <stdx/tuple.hpp>
#include <boost/multiprecision/cpp_int.hpp>
#include <boost/multiprecision/cpp_bin_float.hpp>
#include <boost/random/uniform_int_distribution.hpp>


#include "ConstexprLookup.hxx"
#include "../Declarations.hxx"
#include "../Interp/TreeMaker.hxx"
#include "../Utils/utils.hxx"
#include "../Value/Value.hxx"
#include "../Http/Http.hxx"

#if WEB_PIE
#include <emscripten.h>
#endif


// for libffi
#ifndef FFI_TYPE_CSTRING 
#define FFI_TYPE_CSTRING 100
#endif


namespace pie::builtins::funcs {


inline auto handleNums(const auto& a, const auto& b, const auto& op) {
    using T1 = std::remove_cvref_t<decltype(a)>;
    using T2 = std::remove_cvref_t<decltype(b)>;

    if constexpr (std::is_same_v<T1, T2>)
        return op(a, b);
    else if constexpr (std::is_same_v<T1, BigInt>)
        return op(a.template convert_to<T2>(), b);
    else
        return op(a, b.template convert_to<T1>());
}


//* ============================ FUNCTIONS ============================
static constexpr auto functions = stdx::make_indexed_tuple<KeyFor>(
    //* META FUNCTIONS
    MapEntry<
        S<"parse">,
        Func<
            decltype([](const auto& syntax, const auto&) {
                return std::visit(interp::TreeMaker{}, syntax.node);
            }),
            TypeList<value::Code>
        >
    >{},




    //* NULLARY FUNCTIONS
    MapEntry<
        S<"input_str">,
        Func<
            decltype([](const auto&) {
                std::string out;
                std::getline(std::cin, out);
                return out;
            }),
            TypeList<>
        >
    >{},
    MapEntry<
        S<"input_int">,
        Func<
            decltype([](const auto&) {
                std::string out;
                std::getline(std::cin, out);
                if (not std::ranges::all_of(out, isdigit)) util::error("'__builtin_input_int' recieved a non-int \"" + out + "\"!");

                return BigInt{out};
            }),
            TypeList<>
        >
    >{},


    MapEntry<
        S<"statement_span">,
        Func<
            decltype([](const auto& v) {
                const auto& curr_span = v->getCurrentSpan();
                const auto& [first, last] = curr_span.span;
                return value::makeTuple({
                    curr_span.file,
                    BigInt{first.line}, BigInt{first.column},
                    BigInt{last.line},  BigInt{last.column},
                });
            }),
            TypeList<>
        >
    >{},

    MapEntry<
        S<"len">,
        Func<
            decltype([](const auto& x, const auto&) {
                using T = std::remove_cvref_t<decltype(x)>;
                if constexpr (std::is_same_v<T, std::string>)
                        return static_cast<BigInt>(x.length());

                else if constexpr (std::is_same_v<T, value::Pack>)
                    return static_cast<BigInt>(x->values.size());

                else if constexpr (std::is_same_v<T, value::List>)
                    return static_cast<BigInt>(x.elts->values.size());

                else if constexpr (std::is_same_v<T, value::Tuple>)
                    return static_cast<BigInt>(x.elts->values.size());

                else // map value
                    return static_cast<BigInt>(x.items->map.size());
            }),
            TypeList<std::string>,
            TypeList<value::Pack>,
            TypeList<value::List>,
            TypeList<value::Tuple>,
            TypeList<value::Map>
        >
    >{},

    MapEntry<
        S<"type">,
        Func<
            decltype([](const auto& x, const auto& that) {
                return that->typeOf(x);
            }),
            TypeList<Any>
        >
    >{},

    MapEntry<
        S<"neg">,
        Func<
            decltype([](const auto& x, const auto&) { return -x; }),
            TypeList<BigInt>,
            TypeList<double>
        >
    >{},

    MapEntry<
        S<"abs">,
        Func<
            decltype([](const auto& x, const auto&) {
                return x < 0 ? -1 * x : x;
            }),
            TypeList<BigInt>,
            TypeList<double>
        >
    >{},

    MapEntry<
        S<"not">,
        Func<
            decltype([](const auto& x, const auto&) { return not x; }),
            TypeList<bool>
        >
    >{},

    MapEntry<
        S<"to_int">,
        Func<
            decltype([](const auto& x, const auto&) -> BigInt {
                return BigInt{x};
            }),
            TypeList<BigInt>,
            TypeList<double>,
            TypeList<bool>,
            TypeList<std::string>
        >
    >{},

    MapEntry<
        S<"to_double">,
        Func<
            decltype([](const auto& x, const auto&) -> double {
                if constexpr (std::is_same_v<std::remove_cvref_t<decltype(x)>, std::string>)
                    return std::stod(x);

                // if constexpr (
                //     std::is_same_v<std::remove_cvref_t<decltype(x)>, BigInt> or
                //     std::is_same_v<std::remove_cvref_t<decltype(x)>, double> or
                //     std::is_same_v<std::remove_cvref_t<decltype(x)>, bool>
                // )
                else return double(x);
            }),
            TypeList<BigInt>,
            TypeList<double>,
            TypeList<bool>,
            TypeList<std::string>
        >
    >{},

    MapEntry<
        S<"to_string">,
        Func<
            decltype([](const auto& x, const auto& v) { return v->stringify(x); }),
            TypeList<Any>
        >
    >{},

    MapEntry<
        S<"str_split">,
        Func<
            decltype([](const auto& input, const auto& delim, const auto&) {
                return value::makeList(
                    input
                    | std::views::split(delim)
                    | std::views::transform([] (const auto& str) -> value::Value {
                        return std::string{std::string_view{str}};
                    })
                    | std::ranges::to<std::vector<value::Value>>()
                );
            }),
            TypeList<std::string, std::string>
        >
    >{},

    MapEntry<
        S<"as_pack">,
        Func<
            decltype([](const auto& tuple, const auto&) {
                return value::makePack(tuple.elts->values);
            }),
            TypeList<value::Tuple>
        >
    >{},

    MapEntry<
        S<"wait">,
        Func<
            decltype([](const auto& ms, const auto&) {
                if (ms < 0) util::error("`__builtin_wait` called with a negative value: " + ms.str());

                #if WEB_PIE
                    emscripten_sleep(ms.template convert_to<size_t>());
                #else
                    std::this_thread::sleep_for(std::chrono::duration<size_t, std::milli>(ms.template convert_to<size_t>()));
                #endif

                return ms;
            }),
            TypeList<BigInt>
        >
    >{},


    //* File IO
    MapEntry<
        S<"open_file">,
        Func<
            decltype([](const auto& fname, const auto&) {
                auto file = new std::fstream{
                    fname,
                    std::ios::in | std::ios::out | std::ios::app
                };

                file->seekg(0);

                // if (not file->is_open()) util::error("Couldn't open file: " + fname);

                // return reinterpret_cast<BigInt>(file);
                return value::Address{std::format("file '{}'", std::filesystem::absolute(fname).string()), file};
            }),
            TypeList<std::string>
        >
    >{},


    MapEntry<
        S<"is_file_open">,
        Func<
            decltype([](const auto& stream, const auto&) {
                auto file = reinterpret_cast<std::fstream*>(stream.pointer);

                return file->is_open();
            }),
            TypeList<value::Address>
        >
    >{},

    MapEntry<
        S<"close_file">,
        Func<
            decltype([](const auto& stream, const auto&) {
                auto file = reinterpret_cast<std::fstream*>(stream.pointer);
                file->close();
                delete file;

                return stream;
            }),
            TypeList<value::Address>
        >
    >{},

    MapEntry<
        S<"write_file">,
        Func<
            decltype([](const auto& stream, const auto& value, const auto&) -> value::Value {
                auto file = reinterpret_cast<std::fstream*>(stream.pointer);
                *file << value::stringify(value);
                file->flush();
                return stream;
            }),
            TypeList<value::Address, Any>
        >
    >{},

    MapEntry<
        S<"read_file">,
        Func<
            decltype([](const auto& stream, const auto&) -> value::Value {
                auto file = reinterpret_cast<std::fstream*>(stream.pointer);
                // std::stringstream ss;
                // ss << file->rdbuf();
                // return ss.str();

                std::string content{
                    std::istreambuf_iterator<char>{*file},
                    std::istreambuf_iterator<char>{}
                };

                return content;
            }),
            TypeList<value::Address>
        >
    >{},

    MapEntry<
        S<"read_line">,
        Func<
            decltype([](const auto& stream, const auto&) -> value::Value {
                auto file = reinterpret_cast<std::fstream*>(stream.pointer);

                std::string line;
                std::getline(*file, line);

                return line;
            }),
            TypeList<value::Address>
        >
    >{},

    MapEntry<
        S<"read_word">,
        Func<
            decltype([](const auto& stream, const auto&) -> value::Value {
                auto file = reinterpret_cast<std::fstream*>(stream.pointer);

                std::string word;
                *file >> word;

                return word;
            }),
            TypeList<value::Address>
        >
    >{},

    MapEntry<
        S<"read_char">,
        Func<
            decltype([](const auto& stream, const auto&) -> value::Value {
                auto file = reinterpret_cast<std::fstream*>(stream.pointer);

                char c;
                if(not file->get(c)) util::error("Tried to read EOF");

                return std::string{c};
            }),
            TypeList<value::Address>
        >
    >{},



    //* ASIO
    MapEntry<
        S<"server">,
        Func<
            decltype([](const auto&) -> value::Address {
                return value::Address{
                    "server",
                    new http::Server
                };
            }),
            TypeList<>
        >
    >{},

    MapEntry<
        S<"listen">,
        Func<
            decltype([](const auto& server, const auto& host, const auto& port, const auto&) {
                auto server_ptr = reinterpret_cast<http::Server*>(server.pointer);
                server_ptr->listen(host, int(port));

                return server;
            }),
            TypeList<value::Address, std::string, BigInt>
        >
    >{},

    MapEntry<
        S<"next">,
        Func<
            decltype([](const auto& server, const auto&) {
                auto server_ptr = reinterpret_cast<http::Server*>(server.pointer);
                auto [method, path, body] = server_ptr->getRequest();

                return value::makeTuple({std::move(method), std::move(path), std::move(body)});
            }),
            TypeList<value::Address>
        >
    >{},

    MapEntry<
        S<"reply">,
        Func<
            decltype([](const auto& server, const auto& status, const auto& content, const auto& content_type, const auto&) {
                auto server_ptr = reinterpret_cast<http::Server*>(server.pointer);

                if (status < 0 or status > 600) util::error("Invalid Error code: " + status.str());

                return server_ptr->reply(status.template convert_to<int>(), content, content_type);
            }),
            TypeList<value::Address, BigInt, std::string, std::string>
        >
    >{},

    MapEntry<
        S<"close_server">,
        Func<
            decltype([](const auto& server, const auto&) {
                auto server_ptr = reinterpret_cast<http::Server*>(server.pointer);
                delete server_ptr;

                return server;
            }),
            TypeList<value::Address>
        >
    >{},

    MapEntry<
        S<"mount">,
        Func<
            decltype([](const auto& server, const auto& prefix, const auto& folder, const auto&) {
                auto server_ptr = reinterpret_cast<http::Server*>(server.pointer);
                return server_ptr->mount(prefix, folder);
            }),
            TypeList<value::Address, std::string, std::string>
        >
    >{},



    MapEntry<
        S<"eval">,
        Func<
            decltype([](const auto& x, const auto& that) {
                return std::visit(*that, x.node).value;
            }),
            TypeList<value::Code>
        >
    >{},

    MapEntry<
        S<"pop">,
        Func<
            decltype([](const auto& cont, const auto&) -> value::Value {
                if (cont.elts->values.empty()) util::error("Cannot `pop` from an empty list!");

                const auto back = cont.elts->values.back();
                cont.elts->values.pop_back();
                return back;
            }),
            TypeList<value::List>
        >
    >{},

    MapEntry<
        S<"pop_front">,
        Func<
            decltype([](const auto& cont, const auto&) -> value::Value {
                if (cont.elts->values.empty()) util::error("Cannot `pop_front` from an empty list!");

                const auto front = cont.elts->values.front();
                cont.elts->values.erase(cont.elts->values.begin());
                return front;
            }),
            TypeList<value::List>
        >
    >{},

    MapEntry<
        S<"insert_at">,
        Func<
            decltype([](auto& cont, const auto& ind, const auto& value, const auto& that) -> value::Value {
                using T = std::remove_cvref_t<decltype(cont)>;

                if constexpr (std::is_same_v<T, value::List>) {
                    if (size_t(ind) > cont.elts->values.size()) {
                        util::error("Index out of range inside call to `insert_at`! If you wanna append a new element at the end, use `push`");
                    }

                    const auto type = that->typeOf(cont);
                    [[maybe_unused]] const auto& list_type = dynamic_cast<const type::List&>(*type);

                    cont.elts->values.insert(std::next(cont.elts->values.begin(), size_t(ind)), value);
                    // cont.elts->values.insert(std::next(cont.elts->values.begin(), ind), that->typeCheck(value, list_type.type));
                }
                // else if constexpr (std::is_same_v<T, value::Map>) {
                //     if (not cont.items->map.contains(ind))
                //         util::error("Tried to remove element that doesn't exist from map!");


                //     const auto item = cont.items->map.at(ind);
                //     cont.items->map.erase(ind);
                //     return item;
                // }
                else { // has to be a std::string
                    if (size_t(ind) >= cont.size()) {
                        util::error("Index out of range inside call to `insert_at`! If you wanna append a new element at the end, use `push`");
                    }

                    // if (not std::holds_alternative<std::string>(value)) {
                    //     util::error("Cannot call `insert_at` with a non-string value: " + value::stringify(value));
                    // }

                    cont.insert(size_t(ind), value);
                }

                return value;

            }),
            TypeList<value::List, BigInt, Any>,
            // TypeList<value::Map , Any, Any>, // same ass "set" for maps
            TypeList<std::string, BigInt, std::string>
        >
    >{},



    MapEntry<
        S<"remove_at">,
        Func<
            decltype([](auto& cont, const auto& ind, const auto&) -> value::Value {
                using T = std::remove_cvref_t<decltype(cont)>;

                if constexpr (std::is_same_v<T, value::List>) {
                    if (size_t(ind) >= cont.elts->values.size()) {
                        if (cont.elts->values.empty()) util::error("`remove_at` called on an empty list!");
                        else util::error("Index out of range inside call to `remove_at`!");
                    }

                    const auto value = cont.elts->values[size_t(ind)];
                    cont.elts->values.erase(std::next(cont.elts->values.begin(), size_t(ind)));
                    return value;
                }
                else if constexpr (std::is_same_v<T, value::Map>) {
                    if (not cont.items->map.contains(ind))
                        util::error("Tried to remove element that doesn't exist from map!");


                    const auto item = cont.items->map.at(ind);
                    cont.items->map.erase(ind);
                    return item;
                }
                else { // has to be a std::string
                    if (size_t(ind) >= cont.size()) {
                        if (cont.empty()) util::error("Cannot `remove_at` from an empty string!");
                        else util::error("Index out of range inside call to `remove_at`!");
                    }

                    const std::string elt = {cont[size_t(ind)]};
                    cont.erase(size_t(ind), 1);
                    return elt;
                }

            }),
            TypeList<value::List, BigInt>,
            TypeList<value::Map , Any>,
            TypeList<std::string, BigInt>
        >
    >{},



    MapEntry<
        S<"object_has">,
        Func<
            decltype([](const auto& obj, const auto& mem, const auto&) -> value::Value {
                return std::ranges::find_if(
                    obj.second->members,
                    [&mem] (const auto& member) { return get<expr::Name>(member).name == mem; }
                ) 
                !=
                obj.second->members.cend();
            }),
            TypeList<value::Object, std::string>
        >
    >{},

    MapEntry<
        S<"get">,
        Func<
            decltype([](const auto& a, const auto& ind, const auto&) -> value::Value {
                using T = std::remove_cvref_t<decltype(a)>;

                if constexpr (std::is_same_v<T, value::List>) {
                    if (ind < 0 or size_t(ind) >= a.elts->values.size())
                        util::error("Accessing list '" + stringify(a) + "' at index '" + ind.str() + "' which is out of bounds!");

                    return a.elts->values[size_t(ind)]; 
                }
                else if constexpr (std::is_same_v<T, value::Tuple>) {
                    if (ind < 0 or size_t(ind) >= a.elts->values.size())
                        util::error("Accessing tuple '" + stringify(a) + "' at index '" + ind.str() + "' which is out of bounds!");

                    return a.elts->values[size_t(ind)];
                }
                else if constexpr (std::is_same_v<T, value::Map>) {
                    if (not a.items->map.contains(ind))
                        util::error("Accessing Map '" + stringify(a) + "' at key `" + stringify(ind) + "` which doesn't exist!");

                    return a.items->map.at(ind);
                }
                else if constexpr (std::is_same_v<T, value::Object>) {
                    auto iter = std::ranges::find_if(
                        a.second->members,
                        [&ind] (const auto& member) { return get<expr::Name>(member).name == ind; }
                    );
                    if (iter == a.second->members.cend())
                        util::error("Accessing Object `" + stringify(a) + "` with member name `" + ind + "` which doesn't exist!");

                    return *get<value::ValuePtr>(*iter);
                }
                else if constexpr (std::is_same_v<T, value::Pack>) {
                    if (ind < 0 or size_t(ind) >= a->values.size())
                        util::error("Accessing list '" + stringify(a) + "' at index '" + ind.str() + "' which is out of bounds!");

                    return a->values[size_t(ind)]; 
                }
                else { // if constexpr (std::is_same_v<std::remove_cvref_t<decltype(a)>, std::string>) {
                    if (ind < 0 or size_t(ind) >= a.length())
                        util::error("Accessing string '" + a + "' at index '" + ind.str() + "' which is out of bounds!");
                    return std::string{a[size_t(ind)]};
                }
            }),
            TypeList<value::List, BigInt>,
            TypeList<value::Tuple, BigInt>,
            TypeList<value::Map, Any>,
            TypeList<value::Object, std::string>,
            TypeList<value::Pack, BigInt>,
            TypeList<std::string, BigInt>
        >
    >{},

    MapEntry<
        S<"set">,
        Func<
            decltype([](const auto& cont, const auto& at, const auto& elt, const auto& that) -> value::Value {
                using T = std::remove_cvref_t<decltype(cont)>;

                if constexpr (std::is_same_v<T, value::List>) {
                    const auto type = that->typeOf(cont);
                    const auto& list_type = dynamic_cast<const type::List&>(*type);

                    if (at < 0 or size_t(at) >= cont.elts->values.size())
                        util::error("`set` accessing list '" + stringify(cont) + "' at index '" + at.str() + "' which is out of bounds!");

                    return cont.elts->values[size_t(at)] = that->typeCheck(elt, list_type.type);
                }
                else if constexpr (std::is_same_v<T, value::Tuple>) {
                    if (at < 0 or size_t(at) >= cont.elts->values.size())
                        util::error("Accessing tuple '" + stringify(cont) + "' at index '" + at.str() + "' which is out of bounds!");

                    return cont.elts->values[size_t(at)] = elt;
                }
                else if constexpr (std::is_same_v<T, value::Map>) {
                    const auto type = that->typeOf(cont);
                    const auto& map_type = dynamic_cast<const type::Map&>(*type);

                    auto key = that->typeCheck(at, map_type.key_type);
                    return cont.items->map[key] = that->typeCheck(elt, map_type.val_type);
                }
                else if constexpr (std::is_same_v<T, value::Object>) {
                    auto iter = std::ranges::find_if(
                        cont.second->members,
                        [&at] (const auto& member) { return get<expr::Name>(member).name == at; }
                    );
                    if (iter == cont.second->members.cend())
                        util::error("Accessing Object `" + stringify(cont) + "` with member name `" + at + "` which doesn't exist!");


                    return *get<value::ValuePtr>(*iter) = that->typeCheck(elt, get<type::TypePtr>(*iter));
                }
            }),
            TypeList<value::List, BigInt, Any>,
            TypeList<value::Tuple, BigInt, Any>,
            TypeList<value::Map, Any, Any>,
            TypeList<value::Object, std::string, Any>
            // TypeList<std::string, BigInt>
        >
    >{},

    MapEntry<
        S<"push">,
        Func<
            decltype([](const auto& cont, const auto& elt, const auto& that) -> value::Value {
                // added type checking step since
                // the interpreter only type checks on assignments
                const auto cont_type = that->typeOf(cont);
                const auto& list_type = type::isList(cont_type);
                if (not list_type)
                    util::error("push called on non-list type: " + cont_type->text());

                cont.elts->values.push_back(that->typeCheck(elt, list_type->type));

                return elt;
            }),
            TypeList<value::List, Any>
        >
    >{},

    MapEntry<
        S<"reverse">,
        Func<
            decltype([](auto& cont, const auto&) -> value::Value {
                using T = std::remove_cvref_t<decltype(cont)>;

                if constexpr (std::is_same_v<T, value::List>) {
                    // cont.elts->values = cont.elts->values | std::views::reverse | std::ranges::to<std::vector>();
                    std::ranges::reverse(cont.elts->values);
                }
                else if constexpr (std::is_same_v<T, value::Pack>) {
                    // cont->values = cont->values | std::views::reverse | std::ranges::to<std::vector>();
                    std::ranges::reverse(cont->values);
                }
                else { // std::string
                    // cont = cont | std::views::reverse | std::ranges::to<std::string>();
                    std::ranges::reverse(cont);
                }

                return cont;
            }),
            TypeList<value::List>,
            TypeList<value::Pack>,
            TypeList<std::string>
        >
    >{},

    MapEntry<
        S<"contains">,
        Func<
            decltype([](const auto& cont, const auto& v, const auto&) -> value::Value {
                using T = std::remove_cvref_t<decltype(cont)>;

                if constexpr (std::is_same_v<T, value::List>) {
                    return std::ranges::find(cont.elts->values, v) != cont.elts->values.end();
                }
                else if constexpr (std::is_same_v<T, value::Pack>) {
                    return std::ranges::find(cont->values, v) != cont->values.end();
                }
                else if constexpr (std::is_same_v<T, value::Map>) {
                    return cont.items->map.contains(v);
                }
                else { // std::string AND maps!
                    return cont.contains(v);
                }

                return cont;
            }),
            TypeList<value::List, Any>,
            TypeList<value::Pack, Any>,
            TypeList<value::Map, Any>,
            TypeList<std::string, std::string>
        >
    >{},

    MapEntry<
        S<"into_pack">,
        Func<
            decltype([](const auto& cont, const auto&) -> value::Value {
                return value::makePack(cont.elts->values);
            }),
            TypeList<value::List>,
            TypeList<value::Tuple>
        >
    >{},

    MapEntry<
        S<"into_tuple">,
        Func<
            decltype([](const auto& cont, const auto&) -> value::Value {
                using T = std::remove_cvref_t<decltype(cont)>;

                if constexpr (std::is_same_v<T, value::List>) {
                    return value::makeTuple(cont.elts->values);
                }
                else {
                    return value::makeTuple(cont->values);
                }
            }),
            TypeList<value::List>,
            TypeList<value::Pack>
        >
    >{},

    MapEntry<
        S<"add">,
        Func<
            decltype([](const auto& a, const auto& b, const auto&) {
                return handleNums(a, b, [] (const auto& a, const auto& b) { return a + b; });
            }),
            TypeList<BigInt, BigInt>,
            TypeList<BigInt, double>,
            TypeList<double, BigInt>,
            TypeList<double, double>
        >
    >{},

    MapEntry<
        S<"sub">,
        Func<
            decltype([](const auto& a, const auto& b, const auto&) {
                return handleNums(a, b, [] (const auto& a, const auto& b) { return a - b; });
            }),
            TypeList<BigInt, BigInt>,
            TypeList<BigInt, double>,
            TypeList<double, BigInt>,
            TypeList<double, double>
        >
    >{},

    MapEntry<
        S<"mul">,
        Func<
            decltype([](const auto& a, const auto& b, const auto&) {
                return handleNums(a, b, [](const auto& a, const auto& b) { return a * b; });
            }),
            TypeList<BigInt, BigInt>,
            TypeList<BigInt, double>,
            TypeList<double, BigInt>,
            TypeList<double, double>
        >
    >{},

    MapEntry<
        S<"div">,
        Func<
            decltype([](const auto& a, const auto& b, const auto&) {
                if (b == 0) util::error("Division by 0(!)");

                return handleNums(a, b, [] (const auto& a, const auto& b) { return a / b; });
            }),
            TypeList<BigInt, BigInt>,
            TypeList<BigInt, double>,
            TypeList<double, BigInt>,
            TypeList<double, double>
        >
    >{},

    MapEntry<
        S<"mod">,
        Func<
            decltype([](const auto& a, const auto& b, const auto&) {
                return handleNums(a, b, [] (const auto& a, const auto& b) { return a % b; });
            }),
            TypeList<BigInt, BigInt>
        >
    >{},

    MapEntry<
        S<"bit_and">,
        Func<
            decltype([](const auto& a, const auto& b, const auto&) {
                return handleNums(a, b, [] (const auto& a, const auto& b) { return a & b; });
            }),
            TypeList<BigInt, BigInt>
        >
    >{},

    MapEntry<
        S<"bit_or">,
        Func<
            decltype([](const auto& a, const auto& b, const auto&) {
                return handleNums(a, b, [] (const auto& a, const auto& b) { return a | b; });
            }),
            TypeList<BigInt, BigInt>
        >
    >{},

    MapEntry<
        S<"xor">,
        Func<
            decltype([](const auto& a, const auto& b, const auto&) {
                return handleNums(a, b, [] (const auto& a, const auto& b) { return a ^ b; });
            }),
            TypeList<BigInt, BigInt>
        >
    >{},

    MapEntry<
        S<"rand_int">,
        Func<
            decltype([](const auto& min, const auto& max, const auto&) {
                static std::random_device rd{};
                static std::mt19937 gen{rd()};
                boost::random::uniform_int_distribution<BigInt> dist{min, max};
                return dist(gen);
            }),
            TypeList<BigInt, BigInt>
        >
    >{},

    MapEntry<
        S<"pow">,
        Func<
            decltype(
                [](const auto& a, const auto& b, const auto&) -> value::Value {
                    using T1 = std::remove_cvref_t<decltype(a)>;

                    if (b >= std::numeric_limits<size_t>::max() or b < 0)
                        util::error("Cannot pass a negative power to `__builtin_pow`" + b.str());

                    if constexpr (std::is_same_v<T1, double>) {
                        boost::multiprecision::cpp_bin_float_100 triple = a;
                        return double{boost::multiprecision::pow(triple, size_t(b))};
                    }
                    else return boost::multiprecision::pow(a, size_t(b));
                }
            ),
            TypeList<BigInt, BigInt>,
            TypeList<double, BigInt>
            // TypeList<BigInt, double>,
            // TypeList<double, double>
        >
    >{},

    MapEntry<
        S<"gt">,
        Func<
            decltype([](const auto& a, const auto& b, const auto&) {
                return handleNums(a, b, [] (const auto& a, const auto& b) { return a > b; });
            }),
            TypeList<BigInt, BigInt>,
            TypeList<BigInt, double>,
            TypeList<double, BigInt>,
            TypeList<double, double>
        >
    >{},

    MapEntry<
        S<"geq">,
        Func<
            decltype([](const auto& a, const auto& b, const auto&) {
                return handleNums(a, b, [] (const auto& a, const auto& b) { return a >= b; });
            }),
            TypeList<BigInt, BigInt>,
            TypeList<BigInt, double>,
            TypeList<double, BigInt>,
            TypeList<double, double>
        >
    >{},

    MapEntry<
        S<"eq">,
        Func<
            decltype([](auto a, auto b, const auto&) {
                // std::clog << v->stringify(a) << " vs " << v->stringify(b) << std::endl;
                // return a == b;

                return value::operator==(a, b);
            }),
            TypeList<Any, Any>
        >
    >{},

    MapEntry<
        S<"leq">,
        Func<
            decltype([](const auto& a, const auto& b, const auto&) {
                return handleNums(a, b, [] (const auto& a, const auto& b) { return a <= b; });
            }),
            TypeList<BigInt, BigInt>,
            TypeList<BigInt, double>,
            TypeList<double, BigInt>,
            TypeList<double, double>
        >
    >{},

    MapEntry<
        S<"lt">,
        Func<
            decltype([](const auto& a, const auto& b, const auto&) {
                return handleNums(a, b, [] (const auto& a, const auto& b) { return a < b; });
            }),
            TypeList<BigInt, BigInt>,
            TypeList<BigInt, double>,
            TypeList<double, BigInt>,
            TypeList<double, double>
        >
    >{}

#if not WEB_PIE
,

    //* FFI 
    MapEntry<
        S<"dlopen">,
        Func<
            decltype([](const auto& path, const auto&) {
                auto dll = dlopen(path.data(), RTLD_NOW);
                if (not dll) util::error<except::OpeningDyLib>(dlerror());

                return value::Address{std::format("dynamic library '{}'", std::filesystem::absolute(path).string()), dll};
            }),
            TypeList<std::string>
        >
    >{},

    MapEntry<
        S<"dlsym">,
        Func<
            decltype([](const auto& dll, const auto& func_name, const auto&) {
                auto sym = dlsym(dll.pointer, func_name.data());
                if (not sym) util::error<except::DyLibSymbolLookup>(dlerror());

                return value::Address{std::format("dynamic library symbol '{}'", func_name), sym};
            }),
            TypeList<value::Address, std::string>
        >
    >{},

    MapEntry<
        S<"ffi_type_void">,
        Func<
            decltype([](const auto&) { return FFI_TYPE_VOID; }),
            TypeList<>
        >
    >{},

    MapEntry<
        S<"ffi_type_int">,
        Func<
            decltype([](const auto&) { return FFI_TYPE_INT; }),
            TypeList<>
        >
    >{},

    MapEntry<
        S<"ffi_type_float">,
        Func<
            decltype([](const auto&) { return FFI_TYPE_FLOAT; }),
            TypeList<>
        >
    >{},

    MapEntry<
        S<"ffi_type_double">,
        Func<
            decltype([](const auto&) { return FFI_TYPE_DOUBLE; }),
            TypeList<>
        >
    >{},

    MapEntry<
        S<"ffi_type_long_double">,
        Func<
            decltype([](const auto&) { return FFI_TYPE_LONGDOUBLE; }),
            TypeList<>
        >
    >{},

    MapEntry<
        S<"ffi_type_uint8">,
        Func<
            decltype([](const auto&) { return FFI_TYPE_UINT8; }),
            TypeList<>
        >
    >{},

    MapEntry<
        S<"ffi_type_sint8">,
        Func<
            decltype([](const auto&) { return FFI_TYPE_SINT8; }),
            TypeList<>
        >
    >{},

    MapEntry<
        S<"ffi_type_uint16">,
        Func<
            decltype([](const auto&) { return FFI_TYPE_UINT16; }),
            TypeList<>
        >
    >{},

    MapEntry<
        S<"ffi_type_sint16">,
        Func<
            decltype([](const auto&) { return FFI_TYPE_SINT16; }),
            TypeList<>
        >
    >{},

    MapEntry<
        S<"ffi_type_uint32">,
        Func<
            decltype([](const auto&) { return FFI_TYPE_UINT32; }),
            TypeList<>
        >
    >{},

    MapEntry<
        S<"ffi_type_sint32">,
        Func<
            decltype([](const auto&) { return FFI_TYPE_SINT32; }),
            TypeList<>
        >
    >{},

    MapEntry<
        S<"ffi_type_uint64">,
        Func<
            decltype([](const auto&) { return FFI_TYPE_UINT64; }),
            TypeList<>
        >
    >{},

    MapEntry<
        S<"ffi_type_sint64">,
        Func<
            decltype([](const auto&) { return FFI_TYPE_SINT64; }),
            TypeList<>
        >
    >{},

    MapEntry<
        S<"ffi_type_struct">,
        Func<
            decltype([](const auto&) { return FFI_TYPE_STRUCT; }),
            TypeList<>
        >
    >{},

    MapEntry<
        S<"ffi_type_pointer">,
        Func<
            decltype([](const auto&) { return FFI_TYPE_POINTER; }),
            TypeList<>
        >
    >{},

    MapEntry<
        S<"ffi_type_cstring">,
        Func<
            // any arbitrary sentinel value that is different from any FFI_TYPE_*
            decltype([](const auto&) { return FFI_TYPE_CSTRING; }),
            TypeList<>
        >
    >{},

    MapEntry<
        S<"ffi_type_complex">,
        Func<
            decltype([](const auto&) { return FFI_TYPE_COMPLEX; }),
            TypeList<>
        >
    >{},

    // Pointers are just addresses jammed into a BigInt in Pie. A C function
    // that hands back a `const char*` (e.g. raylib's TextFormat) returns
    // that raw address; this reads the NUL-terminated string living there.
    MapEntry<
        S<"ptr_to_string">,
        Func<
            decltype([](const auto& ptr, const auto&) -> std::string {
                if (ptr == 0)
                    util::error("`ptr_to_string` received a null pointer!");

                if (ptr > std::numeric_limits<size_t>::max())
                    util::error("`ptr_to_string` received invalid pointer");

                return std::string{reinterpret_cast<const char*>(size_t(ptr))};
            }),
            TypeList<BigInt>
        >
    >{}

#endif

);


template <ConstexprString s>
value::Value call(const std::vector<value::Value>& args, const auto& that) {
    return execute<s, decltype(stdx::get<S<s>>(functions).value)::ARGS_COUNT>(stdx::get<S<s>>(functions).value, args, that);
}




} // namespace pie::builtins::funcs