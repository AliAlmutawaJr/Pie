#define CATCH_CONFIG_MAIN
#include "catch.hpp"

#include <stdexcept>

#include "../src/Type/Type.hxx"
#include "../src/Diagnostic/Exceptions.hxx"
#include "TestSuite.hxx"


// stress test those at some point
/*
.: .: list
.: l = { 1, 2, 3};
.: .: map
.: m = { x: y, "three": 4};
.: .: comprehension
.: c = { loop i : 10 => i };
.: .: scope
.: s = { 1; 2; 3; };

.: std::print(l);
.: std::print(m);
.: std::print(c);
.: std::print(s);

.: a = { loop i : 10 => i  };
.: b = { loop i : 10    i; };
.: c = { loop i : 10    i  };

.: std::print(a);
.: std::print(b);
.: std::print(c);



.: .: man
.: show = (x: String) => std::print(x);
.: shows = (xs: {String}) => {
.:     __builtin_push(xs, "meow");
.:     std::print(xs);
.: };

.: .: r: Role = "user";
.: l: {Role} = {"user", "admin"};
.: std::print(l);
.: __builtin_push(l, "meow");
.: std::print(l);
.: .: shows(l);
.: .: std::print(l);






.: a = (1, true, "hi");
.: x: (Int, Bool) = a;

.: std::print(a);
.: std::print(x);
.: __builtin_set(x, 1, false);
.: std::print(a);
.: std::print(x);


.: c = {1, true, "hi"};
.: z = c;

.: std::print(c);
.: std::print(z);
.: __builtin_set(z, 1, false);
.: std::print(c);
.: std::print(z);
*/


TEST_CASE("Environment Aware Syntax", "[Syntax]") {
{
    const auto src = R"PIE(

infix + = (a, b) => __builtin_add(a, b);

func = () => {
    a = 1;
    `a + b`;
};

expr = func();
a = 2;
b = 3;

__builtin_print(expr());

)PIE";

    REQUIRE(pie::test::run(src) == "4");
}
}


TEST_CASE("Nested Classes", "[Var][Class]") {
{
    const auto src = R"PIE(
C = class {
    a = 1;
    C2 = class {
        b = 2;
        f = () => __builtin_print(a, b);
    };

    f1 = () => C2().f();
    f2 = C2().f;
};
C().f1();
C().f2();
)PIE";

    REQUIRE(pie::test::run(src) == "1 2\n1 2");
}
}



TEST_CASE("Operator References", "[Operator]") {
{
    const auto src = R"PIE(
infix + = (a, b) => __builtin_add(a, b);
infix + = (a: String, b: String) => __builtin_concat(a, b);

__builtin_print(infix::+("Hello", "World!"));
)PIE";

    REQUIRE(pie::test::run(src) == "HelloWorld!");
}
{
    const auto src = R"PIE(
infix + = (a, b) => __builtin_add(a, b);
infix + = (a: String, b: String) => __builtin_concat(a, b);

space test {
    infix + = (a: Bool, b: Bool) => "bool";
};

x = space test { infix::+; };
__builtin_print(x(1, 2));
__builtin_print(x("1", "2"));
__builtin_print(x(true, false));
)PIE";

    REQUIRE(pie::test::run(src) == R"(3
12
bool)");
}
{
    const auto src = R"PIE(
infix + = (a, b) => __builtin_add(a, b);
infix + = (a: String, b: String) => __builtin_concat(a, b);

space test {
    infix + = (a: Bool, b: Bool) => "bool";
};

x = infix::+;
__builtin_print(x(1, 2));
__builtin_print(x("1", "2"));
__builtin_print(x(true, false));
)PIE";

    REQUIRE_THROWS(pie::test::run(src) == R"(3
12)");
}
}



TEST_CASE("Mixing Prefix and Other Operatos using Mixfix Declaraton", "[Operator]") {
{
    const auto src = R"PIE(
mixfix(+) - : = (_) => 10;
mixfix(+) : - = (_) => 20;

__builtin_print(- 1);
__builtin_print(1 -);
)PIE";

    REQUIRE(pie::test::run(src) == R"(10
20)");
}
{
    const auto src = R"PIE(
mixfix(+) : - = (_) => 20;
mixfix(+) - : = (_) => 10;

__builtin_print(- 1);
__builtin_print(1 -);
)PIE";

    REQUIRE(pie::test::run(src) == R"(10
20)");
}
{
    const auto src = R"PIE(
mixfix(+) : - = (_) => 20;
mixfix(+) - : = (_) => 10;

__builtin_print(1 -);
__builtin_print(- 1);
)PIE";

    REQUIRE(pie::test::run(src) == R"(20
10)");
}
{
    const auto src = R"PIE(
mixfix(+) - : = (_) => 10;
mixfix(+) : - = (_) => 20;

__builtin_print(1 -);
__builtin_print(- 1);
)PIE";

    REQUIRE(pie::test::run(src) == R"(20
10)");
}
}


TEST_CASE("Universal Namespace Access", "[Space]") {
{
    const auto src = R"PIE(
space x { 5 = 1; };
__builtin_print(x::{5});
)PIE";

    REQUIRE(pie::test::run(src) == "1");
}
{
    const auto src = R"PIE(
space x { 5 = 1; };
__builtin_print(x::5);
)PIE";

    REQUIRE_THROWS(pie::test::run(src));
}
{
    const auto src = R"PIE(
space sabsab {
    infix + = (a, b) => __builtin_add(a, b);
    x = 1;
    x + 5 = 10;
};

__builtin_print(sabsab::{x + 5});
)PIE";

    REQUIRE(pie::test::run(src) == "10");
}
{
    const auto src = R"PIE(
space ns {
    infix + = (a, b) => __builtin_add(a, b);
    x = 1;
    x + 5 = 10;
};

__builtin_print(ns::{x + 5});
__builtin_print(1 + 2);
)PIE";

    REQUIRE_THROWS(pie::test::run(src));
}
}


TEST_CASE("Operator Visibility Across different Declrations of The Same Namespace", "[Space][Operator]") {
{
    const auto src = R"PIE(

space x {
    infix + = (_, _) => "worked!";
};

space x {
    b = 2 + 3;
};


use x::b;
__builtin_print(b);
)PIE";

    REQUIRE(pie::test::run(src) == "worked!");
}
}


TEST_CASE("Named Destructuring introducing Packs", "[Unpack][Pack]") {
{
    const auto src = R"PIE(
C = class {
    a = 1;
    b = 2;
    c = 3;
    e = 4;
    f = 5;
    g = 6;
};

{.b, x, ...rest} = C();
__builtin_print(b, x, __builtin_len(rest));
)PIE";

    REQUIRE(pie::test::run(src) == "2 1 4");
}
{
    const auto src = R"PIE(
C = class {
    a = 1;
    b = 2;
    c = 3;
    e = 4;
    f = 5;
    g = 6;
};

{.f, ...} = C();
__builtin_print(f);
)PIE";

    REQUIRE(pie::test::run(src) == "5");
}
{
    const auto src = R"PIE(
C = class {
    a = 1;
    b = 2;
    c = 3;
    e = 4;
    f = 5;
    g = 6;
};

{.z} = C();
)PIE";

    REQUIRE_THROWS(pie::test::run(src));
}
{
    const auto src = R"PIE(
C = class {
    a = 1;
    b = 2;
    c = 3;
    e = 4;
    f = 5;
    g = 6;
};

r = match C() {
    {.z} => "z";
    {.e} => "e {e}";
};
__builtin_print(r);
)PIE";

    REQUIRE(pie::test::run(src) == "e 4");
}
}



TEST_CASE("Named Destructuring with Duplicate Members", "[Unpack]") {
{
    const auto src = R"PIE(
C = class {
    a = 1;
    b = 2;
    a = 3;
};

{.a, .a} = C();
__builtin_print(a);
)PIE";

    REQUIRE(pie::test::run(src) == "3");
}
{
    const auto src = R"PIE(
C = class {
    a = 1;
    b = 2;
    a = 3;
};

{.b, x, y} = C();
__builtin_print(b, x, y);
)PIE";

    REQUIRE(pie::test::run(src) == "2 1 3");
}
{
    const auto src = R"PIE(
C = class {
    a = 1;
    b = 2;
    a = 3;
};

{.a, x, y} = C();
__builtin_print(a, x, y);
)PIE";

    REQUIRE(pie::test::run(src) == "1 2 3");
}
{
    const auto src = R"PIE(
C = class {
    a = 1;
    b = 2;
    a = 3;
};

{.a, .a, .a} = C();
)PIE";

    REQUIRE_THROWS(pie::test::run(src));
}
{
    const auto src = R"PIE(
C = class {
    a = 1;
    b = 2;
    a = 3;
};

{x, y, z} = C(a = 10, a = 30);
__builtin_print(x, y, z);
)PIE";

    REQUIRE(pie::test::run(src) == R"(10 2 30)");
}
}



TEST_CASE("Named Unpackments", "[Unpack]") {
{
    const auto src = R"PIE(
Human = class {
    name = "";
    age = 0;
    greet = () => "hi, {name}";
};

{.age, .name} = Human("Pie", 2);
__builtin_print(name, age);
)PIE";

    REQUIRE(pie::test::run(src) == "Pie 2");
}
{
    const auto src = R"PIE(
Human = class {
    name = "";
    age = 0;
    greet = () => "hi, {name}";
};

{.age: Int} = Human("Pie", 2);
__builtin_print(age);
)PIE";

    REQUIRE(pie::test::run(src) == "2");
}
{
    const auto src = R"PIE(
Human = class {
    name = "";
    age = 0;
    greet = () => "hi, {name}";
};

{.age: String} = Human("Pie", 2);
)PIE";

    REQUIRE_THROWS(pie::test::run(src));
}
{
    const auto src = R"PIE(
Human = class {
    name = "";
    age = 0;
    greet = () => "hi, {name}";
};

{.greet} = Human("Pie", 2);
__builtin_print(greet());
)PIE";

    REQUIRE(pie::test::run(src) == "hi, Pie");
}
{
    const auto src = R"PIE(
Human = class {
    name = "";
    age = 0;
    greet = () => "hi, {name}";
};

{_, _, greet} = Human("Cake", 1);
__builtin_print(greet());
)PIE";

    REQUIRE(pie::test::run(src) == "hi, Cake");
}
}




TEST_CASE("Named Variant Values with Duplicates", "[Enum]") {
{
    const auto src = R"PIE(
E = enum { P { a: Int, a: Int } };


{x, y} = E.P(a = 1, a = 2);
__builtin_print(x, y);
)PIE";

    REQUIRE(pie::test::run(src) == "1 2");
}
{
    const auto src = R"PIE(
E = enum { P { a: Int, a: Int } };

{.a, y} = E.P(5, 6);
__builtin_print(a, y);
)PIE";

    REQUIRE(pie::test::run(src) == "5 6");
}
{
    const auto src = R"PIE(
E = enum { P { a: Int, a: Int } };

E.P(a = 1, a = 2, a = 3);
)PIE";

    REQUIRE_THROWS(pie::test::run(src));
}
{
    const auto src = R"PIE(
E = enum { P { a: Int, a: Int } };

E.P(a = 1, a = 2, 3);
)PIE";

    REQUIRE_THROWS(pie::test::run(src));
}
{
    const auto src = R"PIE(
E = enum { P { a: Int, a: Int } };

E.P(1, 2, 3);
)PIE";

    REQUIRE_THROWS(pie::test::run(src));
}
{
    const auto src = R"PIE(
E = enum { P { a: Int, a: Int } };

{x, y} = E.P(a = 1, 2);
__builtin_print(x, y);
)PIE";

    REQUIRE(pie::test::run(src) == "1 2");
}
{
    const auto src = R"PIE(
E = enum { P { a: Int, a: Int } };

{x, y} = E.P(2, a = 1);
__builtin_print(x, y);
)PIE";

    REQUIRE(pie::test::run(src) == "1 2");
}
}



TEST_CASE("Argument Evaluating Once", "[Func]") {
{
    const auto src = R"PIE(
makeG = (...args) => () => {
    __builtin_print("!");
    args;
};

g = makeG();

f = (...args) => 0;
__builtin_print(f(g()..., 1, 2, 3, 4, 5));
)PIE";

    REQUIRE(pie::test::run(src) == "!\n0");
}
}



TEST_CASE("Universal Access", "[Class]") {
{
    const auto src = R"PIE(
infix + = (_, _) => _;

C = class {
    1 + 2 = "hi";
};

c = C(C("woo"));
__builtin_print(c.{1 + 2}.{1 + 2});
)PIE";

    REQUIRE(pie::test::run(src) == "woo");
}
}


TEST_CASE("Repeated Named Arguments", "[Param]") {
{
    const auto src = R"PIE(
f = (; a, a) => __builtin_print(a);
g = f(a = 1);
g(a = 2);
f(a = 1, a = 3);
)PIE";

    REQUIRE(pie::test::run(src) == "2\n3");
}
{
    const auto src = R"PIE(
func = (a, a, b) => __builtin_print(a, b);
func(a = 1, a = 2)(5);
func(a = 1, a = 2, 3);
)PIE";

    REQUIRE(pie::test::run(src) == "2 5\n2 3");
}
{
    const auto src = R"PIE(
infix + = (a, b) => __builtin_add(a, b);

C = class { a = 1; b = 2; b: Int = b + 2; };
c = C(b = 20, b = 30);
__builtin_print(c);
)PIE";

    REQUIRE(pie::test::run(src) == R"(Object {
    a = 1;
    b = 20;
    b = 30;
})");
}
}


TEST_CASE("Named Arguments for Constructors", "[Class]") {
{
    const auto src = R"PIE(
infix + = (a, b) => __builtin_add(a, b);

C = class { a = 1; b = 2; b: Int = b + 2; };
c = C(b = 20);
__builtin_print(c.a);
)PIE";

    REQUIRE(pie::test::run(src) == "1");
}
}


TEST_CASE("Enum Construction and Types", "[Enum]") {
    const auto prelude = std::string{R"PIE(
Option = enum {
    None,
    Some { Any };

    unwrapOr = (or_v) => match self {
        {v}: Some => v;
        _ => or_v;
    };
};

E = enum { A, B { }, C { Int }, Pair { Int, String } };
)PIE"};

{
    const auto src = R"PIE(
e1: E = E.A();
e2: E = E.B();
e3: E = E.C(1);
e4: E = E.Pair(1, "one");
__builtin_print("ok");
)PIE";

    REQUIRE(pie::test::run((prelude + src).c_str()) == R"(ok)");
}
{
    const auto src = R"PIE(
r1: E.A = E.A();
r2: E.B = E.B();
r3: E.C = E.C(1);
__builtin_print("ok");
)PIE";

    REQUIRE(pie::test::run((prelude + src).c_str()) == R"(ok)");
}
{
    const auto src = R"PIE(
x1: Type = E.A;
x2: Type = E.B;
x3: Type = E.C;
__builtin_print("ok");
)PIE";

    REQUIRE(pie::test::run((prelude + src).c_str()) == R"(ok)");
}
{
    const auto src = R"PIE(
make = Option.Some;
__builtin_print(make(3).unwrapOr(0));
)PIE";

    REQUIRE(pie::test::run((prelude + src).c_str()) == R"(3)");
}
{
    const auto src = R"PIE(
os = {Option.Some(1), Option.None()};
__builtin_print(__builtin_get(os, 0).unwrapOr(9), __builtin_get(os, 1).unwrapOr(9));
)PIE";

    REQUIRE(pie::test::run((prelude + src).c_str()) == R"(1 9)");
}
{
    const auto src = R"PIE(
f = (o: Option) => o.unwrapOr(0);
__builtin_print(f(Option.Some(4)), f(Option.None()));
)PIE";

    REQUIRE(pie::test::run((prelude + src).c_str()) == R"(4 0)");
}
}



TEST_CASE("Enum Members", "[Enum]") {
{
    const auto src = R"PIE(
E = enum { A, C { Int }; a = 1; };
__builtin_print(E.A().a, E.C(5).a);
)PIE";

    REQUIRE(pie::test::run(src) == R"(1 1)");
}
{
    const auto src = R"PIE(
E = enum { C { Int }; again = () => self; };

match E.C(7).again() {
    {n}: E.C => __builtin_print("c", n);
    _ => __builtin_print("lost");
};
)PIE";

    REQUIRE(pie::test::run(src) == R"(c 7)");
}
}



TEST_CASE("Enum Matching", "[Enum]") {
    const auto prelude = std::string{R"PIE(
E = enum { A, B { }, C { Int }, D { Int }, Pair { Int, String } };

name = (e: E) => match e {
    : E.A => "a";
    : E.B => "b";
    {n}: E.C => "c {n}";
    {n}: E.D => "d {n}";
    {n, s}: E.Pair => "pair {n} {s}";
};
)PIE"};

{
    const auto src = R"PIE(
__builtin_print(name(E.A()), name(E.B()), name(E.C(1)), name(E.D(2)), name(E.Pair(3, "x")));
)PIE";

    REQUIRE(pie::test::run((prelude + src).c_str()) == R"(a b c 1 d 2 pair 3 x)");
}
{
    const auto src = R"PIE(
__builtin_print(name(E.D(1)));
)PIE";

    REQUIRE(pie::test::run((prelude + src).c_str()) == R"(d 1)");
}
{
    const auto src = R"PIE(
E = enum { B { } };

match E.B() {
    {}: E.B => __builtin_print("braces");
    _ => __builtin_print("no");
};
)PIE";

    REQUIRE(pie::test::run(src) == R"(braces)");
}
{
    const auto src = R"PIE(
E = enum { C { Int } };

match {1} {
    {v}: E.C => __builtin_print("variant");
    _ => __builtin_print("list");
};
)PIE";

    REQUIRE(pie::test::run(src) == R"(list)");
}
{
    const auto src = R"PIE(
E = enum { C { Int } };

match E.C(1) {
    {a, b}: E.C => __builtin_print("two");
    _ => __builtin_print("other");
};
)PIE";

    REQUIRE(pie::test::run(src) == R"(other)");
}
{
    const auto src = R"PIE(
E = enum { A };

match E.A() {
    _ => __builtin_print("first");
    : E.A => __builtin_print("second");
};
)PIE";

    REQUIRE(pie::test::run(src) == R"(first)");
}
{
    const auto src = R"PIE(
infix == = (a, b) => __builtin_eq(a, b);
Option = enum { None, Some { Any } };

check = (o) => match o {
    {v}: Option.Some, v == 0 => "zero";
    {v}: Option.Some => "some";
    _ => "none";
};
__builtin_print(check(Option.Some(0)), check(Option.Some(5)), check(Option.None()));
)PIE";

    REQUIRE(pie::test::run(src) == R"(zero some none)");
}
}



TEST_CASE("Nested and Recursive Enums", "[Enum]") {
    const auto prelude = std::string{R"PIE(
Option = enum {
    None,
    Some { Any };

    unwrapOr = (or_v) => match self {
        {v}: Some => v;
        _ => or_v;
    };
};
)PIE"};

{
    const auto src = R"PIE(
__builtin_print(Option.Some(Option.Some(5)).unwrapOr(0).unwrapOr(0));
)PIE";

    REQUIRE(pie::test::run((prelude + src).c_str()) == R"(5)");
}
{
    const auto src = R"PIE(
inner = (o) => match o {
    {{v}: Option.Some}: Option.Some => v;
    _ => 0;
};
__builtin_print(inner(Option.Some(Option.Some(5))), inner(Option.Some(Option.None())), inner(Option.None()));
)PIE";

    REQUIRE(pie::test::run((prelude + src).c_str()) == R"(5 0 0)");
}
{
    const auto src = R"PIE(
infix + = (a, b) => __builtin_add(a, b);

List = enum {
    Nil,
    Cons { Any, Any };

    len = () => match self {
        : Nil => 0;
        {_, rest}: Cons => 1 + rest.len();
    };
};

l = List.Cons(1, List.Cons(2, List.Cons(3, List.Nil())));
__builtin_print(l.len(), List.Nil().len());
)PIE";

    REQUIRE(pie::test::run(src) == R"(3 0)");
}
}



TEST_CASE("Enum Equality", "[Enum]") {
{
    const auto src = R"PIE(
infix == = (a, b) => __builtin_eq(a, b);
E = enum { A, C { Int } };

__builtin_print(E.A() == E.A(), E.C(1) == E.C(1), E.C(1) == E.C(2));
)PIE";

    REQUIRE(pie::test::run(src) == R"(true true false)");
}
{
    const auto src = R"PIE(
infix == = (a, b) => __builtin_eq(a, b);
E = enum { A, B { }, C { Int }, D { Int } };

__builtin_print(E.A() == E.B(), E.C(1) == E.D(1));
)PIE";

    REQUIRE(pie::test::run(src) == R"(false false)");
}
{
    const auto src = R"PIE(
infix == = (a, b) => __builtin_eq(a, b);
Option = enum { None, Some { Any } };

__builtin_print(Option.Some(Option.None()) == Option.Some(Option.None()));
)PIE";

    REQUIRE(pie::test::run(src) == R"(true)");
}
}



TEST_CASE("Structural Enums", "[Enum]") {
{
    const auto src = R"PIE(
E1 = enum { A, B { Int } };
E2 = enum { A, B { Int } };

x: E1 = E2.B(3);
match x {
    {n}: E1.B => __builtin_print(n);
    _ => __builtin_print("lost");
};
)PIE";

    REQUIRE(pie::test::run(src) == R"(3)");
}
{
    const auto src = R"PIE(
E1 = enum { A; f = () => 1; };
E2 = enum { A; f = () => 2; };

x: E1 = E2.A();
__builtin_print(x.f());
)PIE";

    REQUIRE(pie::test::run(src) == R"(2)");
}
{
    const auto src = R"PIE(
infix == = (a, b) => __builtin_eq(a, b);
E1 = enum { A, B { Int }; f = () => 1; };
E2 = enum { A, B { Int }; f = () => 1; };

__builtin_print(E1.A() == E2.A(), E1.B(1) == E2.B(1));
)PIE";

    REQUIRE(pie::test::run(src) == R"(true true)");
}
{
    const auto src = R"PIE(
infix == = (a, b) => __builtin_eq(a, b);
E1 = enum { A, B { Int }; f = () => 1; };
E2 = enum { A, B { Int }; f = () => 2; };

__builtin_print(E1.A() == E2.A(), E1.B(1) == E2.B(1));
)PIE";

    REQUIRE(pie::test::run(src) == R"(false false)");
}
{
    const auto src = R"PIE(
E1 = enum { A };
E2 = enum { Other };

x: E1 = E2.Other();
)PIE";

    REQUIRE_THROWS_AS(pie::test::run(src), pie::except::TypeMismatch);
}
}



TEST_CASE("Generic Enums", "[Enum]") {
{
    const auto src = R"PIE(
makeOption = (T: Type) => enum { None, Some { T } };
IntOption = makeOption(Int);

match IntOption.Some(1) {
    {v}: IntOption.Some => __builtin_print(v);
    _ => __builtin_print("none");
};
)PIE";

    REQUIRE(pie::test::run(src) == R"(1)");
}
{
    const auto src = R"PIE(
makeOption = (T: Type) => enum { None, Some { T } };

x: makeOption(Int) = makeOption(Int).Some(1);
)PIE";

    REQUIRE_NOTHROW(pie::test::run(src));
}
{
    const auto src = R"PIE(
makeOption = (T: Type) => enum { None, Some { T } };

makeOption(Int).Some("x");
)PIE";

    REQUIRE_THROWS_AS(pie::test::run(src), pie::except::TypeMismatch);
}
}



TEST_CASE("Enum Errors", "[Enum]") {
{
    const auto src = R"PIE(
E = enum { A, C { Int } };
r: E.A = E.C(1);
)PIE";

    REQUIRE_THROWS_AS(pie::test::run(src), pie::except::TypeMismatch);
}
{
    const auto src = R"PIE(
E = enum { A };
f = (e: E) => 0;
f(5);
)PIE";

    REQUIRE_THROWS_AS(pie::test::run(src), pie::except::TypeMismatch);
}
{
    const auto src = R"PIE(
E = enum { A, B };

match E.B() {
    : E.A => __builtin_print("a");
};
)PIE";

    REQUIRE_THROWS(pie::test::run(src));
}
{
    const auto src = R"PIE(
E = enum { C { Int } };
E.C();
)PIE";

    REQUIRE_THROWS(pie::test::run(src));
}
{
    const auto src = R"PIE(
E = enum { C { Int } };
E.C(1, 2);
)PIE";

    REQUIRE_THROWS(pie::test::run(src));
}
{
    const auto src = R"PIE(
E = enum { C { Int } };
E.C("x");
)PIE";

    REQUIRE_THROWS_AS(pie::test::run(src), pie::except::TypeMismatch);
}
{
    const auto src = R"PIE(
E = enum { C { Int }; a = 1; };
E.C.a;
)PIE";

    REQUIRE_THROWS(pie::test::run(src));
}
{
    const auto src = R"PIE(
E = enum { C { }; a = 1; };
E.C.a;
)PIE";

    REQUIRE_THROWS(pie::test::run(src));
}
{
    const auto src = R"PIE(
E = enum { C; a = 1; };
E.C.a;
)PIE";

    REQUIRE_THROWS(pie::test::run(src));
}
}




TEST_CASE("Enum Methods", "[Enum]") {
    const auto prelude = std::string{R"PIE(
infix / = (a, b) => __builtin_div(a, b);
infix == = (a, b) => __builtin_eq(a, b);

mixfix(keyword) : ? : else : =
    (cond, `thn`, `els`) =>
        __builtin_eval(
            __builtin_conditional(cond, thn, els)
        );

Option = enum {
    None,
    Some { Any };

    unwrapOr = (or_v) => match self {
        {v}: Some => v;
        _ => or_v;
    };

    unwrap = () => match self {
        {v}: Some => v;
        _ => "Unchecked access!!";
    };
};


div = (a, b) => b == 0 ? Option.None() else Option.Some(a / b);
)PIE"};

{
    const auto src = R"PIE(
x = div(1.0, 2).unwrap();
__builtin_print(x);
)PIE";

    REQUIRE(pie::test::run((prelude + src).c_str()) == R"(0.500000)");
}
{
    const auto src = R"PIE(
x = div(1.0, 0).unwrapOr(0);
__builtin_print(x);
)PIE";

    REQUIRE(pie::test::run((prelude + src).c_str()) == R"(0)");
}
{
    const auto src = R"PIE(
x = div(1.0, 0).unwrap();
__builtin_print(x);
)PIE";

    REQUIRE(pie::test::run((prelude + src).c_str()) == "Unchecked access!!");
    // REQUIRE_THROWS_AS(pie::test::run((prelude + src).c_str()), pie::except::Panic);
}
}



TEST_CASE("Matchin Enums", "[Enum]") {
    const auto prelude = std::string{R"PIE(
infix / = (a, b) => __builtin_div(a, b);
infix == = (a, b) => __builtin_eq(a, b);

mixfix(keyword) : ? : else : =
    (cond, `thn`, `els`) =>
        __builtin_eval(
            __builtin_conditional(cond, thn, els)
        );

Option = enum {
    None,
    Some { Any }
};


div = (a, b) => b == 0 ? Option.None() else Option.Some(a / b);
)PIE"};

{
    const auto src = R"PIE(
match div(1.0, 2) {
    : Option.None => __builtin_print("tried to divide by zero!!");
    {v}: Option.Some => __builtin_print("some:", v);
};
)PIE";

    REQUIRE(pie::test::run((prelude + src).c_str()) == R"(some: 0.500000)");
}
{
    const auto src = R"PIE(
match div(1.0, 0) {
    : Option.None => __builtin_print("tried to divide by zero!!");
    {v}: Option.Some => __builtin_print("some:", v);
};
)PIE";

    REQUIRE(pie::test::run((prelude + src).c_str()) == R"(tried to divide by zero!!)");
}
}



TEST_CASE("Matching Against Value Types", "[Match]") {
{
    const auto src = R"PIE(

match 1 {
    : 1 => __builtin_print("one!");
    _ => __builtin_print("none");
};

)PIE";

    REQUIRE(pie::test::run(src) == R"(one!)");
}
}


TEST_CASE("Customized Pattern Matching!", "[Match]") {
{
    const auto src = R"PIE(
Human = class {
    name = "";
    age = 0;

    matched = () => {1, 2, 3};
};

z = Human("Aziz", 24);

match z {
    {name: String, age: Int} => __builtin_print("{name} is {age} years old!");
    x => __builtin_print(x);
};
)PIE";

    REQUIRE(pie::test::run(src) == R"({1, 2, 3})");
}
{
    const auto src = R"PIE(
Human = class {
    name = "";
    age = 0;

    matched = () => {1, 2, 3};
};

z = Human("Aziz", 24);

match z {
    {name: String, age: Int} => __builtin_print("{name} is {age} years old!");
    {a, b, c} => __builtin_print(b);
    x => __builtin_print(x);
};
)PIE";

    REQUIRE(pie::test::run(src) == R"(2)");
}
}

TEST_CASE("Code Patterns", "[Match][Syntax][Hole]") {
{
    const auto src = R"PIE(
infix + = (a, b) => __builtin_add(a, b);
print = __builtin_print;
match `1 + 2` { `$a + $b` => print(a, b); };
)PIE";

    REQUIRE(pie::test::run(src) == R"(`1` `2`)");
}
{
    const auto src = R"PIE(
infix + = (a, b) => __builtin_add(a, b);
x = 1; y = 2;
same = (`code`) => match code { `$a + $a` => "same"; _ => "different"; };
__builtin_print(same(x + x), same(x + y));
)PIE";

    REQUIRE(pie::test::run(src) == R"(same different)");
}
{
    const auto src = R"PIE(
infix + = (a, b) => __builtin_add(a, b);
infix * = (a, b) => __builtin_mul(a, b);
kind = (`code`) => match code { `$a * $b` => "product"; `$a + $b` => "sum"; _ => "other"; };
__builtin_print(kind(1 + 2), kind(1 * 2), kind(1));
)PIE";

    REQUIRE(pie::test::run(src) == R"(sum product other)");
}
{
    const auto src = R"PIE(
infix + = (a, b) => __builtin_add(a, b);
match `1 + 2` { `${2 + 3} + 2` => __builtin_print(2 + 3); };
)PIE";

    REQUIRE(pie::test::run(src) == R"(`1`)");
}
{
    const auto src = R"PIE(
infix * = (a, b) => __builtin_mul(a, b);
match `2 * 3` { `$+ * $1` => __builtin_print(+, 1); };
)PIE";

    REQUIRE(pie::test::run(src) == R"(`2` `3`)");
}
{
    const auto src = R"PIE(
infix + = (a, b) => __builtin_add(a, b);
kind = (`code`) => match code {
    `($p) => $p + 1` => "adds one";
    `(x) => $body`   => "takes x";
    _                => "other";
};
__builtin_print(kind((y) => y + 1), kind((x) => 0), kind((y) => 0));
)PIE";

    REQUIRE(pie::test::run(src) == R"(adds one takes x other)");
}
{
    const auto src = R"PIE(
x = 1;
kind = (`code`) => match code { `match $e { = 0 => $z; $n => $m; }` => "zero or else"; _ => "other"; };
__builtin_print(kind(match x { = 0 => 1; n => n; }), kind(match x { = 1 => 1; n => n; }));
)PIE";

    REQUIRE(pie::test::run(src) == R"(zero or else other)");
}
{
    const auto src = R"PIE(
f = (a, b) => a;
match `f(1, b = 2)` { `f($a, b = $b)` => __builtin_print(a, b); };
)PIE";

    REQUIRE(pie::test::run(src) == R"(`1` `2`)");
}
}


TEST_CASE("Splicing", "[Match][Syntax][Hole]") {
{
    const auto src = R"PIE(
infix + = (a, b) => __builtin_add(a, b);
infix * = (a, b) => __builtin_mul(a, b);
swap = (`code`) => match code { `$a + $b` => `$b + $a`; };
__builtin_print(swap(1 + 2 * 3));
)PIE";

    REQUIRE(pie::test::run(src) == R"(`((2 * 3) + 1)`)");
}
{
    const auto src = R"PIE(
infix + = (a, b) => __builtin_add(a, b);
n = 10; s = "hi"; b = true;
__builtin_print(`f($n, $s, $b)`);
)PIE";

    REQUIRE(pie::test::run(src) == R"(`f(10, "hi", true)`)");
}
{
    const auto src = R"PIE(
infix + = (a, b) => __builtin_add(a, b);
infix * = (a, b) => __builtin_mul(a, b);
n = 10;
__builtin_print(__builtin_eval(`${n * 2} + 1`));
)PIE";

    REQUIRE(pie::test::run(src) == R"(21)");
}
{
    const auto src = R"PIE(
infix + = (a, b) => __builtin_add(a, b);
v = 0;
make = (`param`, `body`) => `($param) => $body`;
inc = __builtin_eval(make(v, v + 1));
__builtin_print(inc(41));
)PIE";

    REQUIRE(pie::test::run(src) == R"(42)");
}
{
    const auto src = R"PIE(
infix * = (a, b) => __builtin_mul(a, b);
y = 2;
simplify = (`code`) => match code { `$a * 1` => a; other => other; };
__builtin_print(__builtin_eval(simplify(y * 1)), __builtin_eval(simplify(y * y)));
)PIE";

    REQUIRE(pie::test::run(src) == R"(2 4)");
}
{
    const auto src = R"PIE(
f = (...xs) => 0;
forward = (`code`) => match code { `f($...args)` => `g(0, $...args)`; };
__builtin_print(forward(f(1, 2)), forward(f()));
)PIE";

    REQUIRE(pie::test::run(src) == R"(`g(0, 1, 2)` `g(0)`)");
}
{
    const auto src = R"PIE(
pieces = __builtin_into_pack({1, "two", true});
__builtin_print(`g($...pieces)`);
)PIE";

    REQUIRE(pie::test::run(src) == R"(`g(1, "two", true)`)");
}
{
    const auto src = R"PIE(
g = (x) => x;
__builtin_print(`f($g)`);
)PIE";

    REQUIRE_THROWS(pie::test::run(src));
}
{
    const auto src = R"PIE(
__builtin_print(`f($nothing)`);
)PIE";

    REQUIRE_THROWS(pie::test::run(src));
}
{
    const auto src = R"PIE(
n = 5;
__builtin_print(`f($...n)`);
)PIE";

    REQUIRE_THROWS(pie::test::run(src));
}
{
    const auto src = R"PIE(
infix + = (a, b) => __builtin_add(a, b);
__builtin_print(`f(1 +`);
)PIE";

    REQUIRE_THROWS(pie::test::run(src));
}
}


TEST_CASE("Pack Holes", "[Match][Syntax][Hole]") {
{
    const auto src = R"PIE(
f = (...xs) => 0;
count = (`code`) => match code { `f($...args)` => __builtin_len({args...}); };
__builtin_print(count(f()), count(f(1)), count(f(1, 2, 3)));
)PIE";

    REQUIRE(pie::test::run(src) == R"(0 1 3)");
}
{
    const auto src = R"PIE(
f = (...xs) => 0;
match `f(1, 2, 3, 4)` { `f($first, $...middle, $last)` => __builtin_print(first, last, middle...); };
)PIE";

    REQUIRE(pie::test::run(src) == R"(`1` `4` `2` `3`)");
}
{
    const auto src = R"PIE(
f = (...xs) => 0;
mirrored = (`code`) => match code { `f($...a, 0, $...a)` => "yes"; _ => "no"; };
__builtin_print(mirrored(f(1, 2, 0, 1, 2)), mirrored(f(0)), mirrored(f(1, 0, 2)), mirrored(f(1, 2, 0, 1)));
)PIE";

    REQUIRE(pie::test::run(src) == R"(yes yes no no)");
}
{
    const auto src = R"PIE(
infix + = (a, b) => __builtin_add(a, b);
match `f(10, 20)` { `f($...{1 + 2})` => __builtin_print(1 + 2...); };
)PIE";

    REQUIRE(pie::test::run(src) == R"(`10` `20`)");
}
{
    const auto src = R"PIE(
match `{1, 2, 3}` { `{$head, $..._}` => __builtin_print(head); };
)PIE";

    REQUIRE(pie::test::run(src) == R"(`1`)");
}
{
    const auto src = R"PIE(
match `{1, 2, 3}` { `{$head, $...tail}` => __builtin_print(`{$...tail, $head}`); };
)PIE";

    REQUIRE(pie::test::run(src) == R"(`{2, 3, 1}`)");
}
{
    const auto src = R"PIE(
match `f(1)` { `f($...)` => 0; };
)PIE";

    REQUIRE_THROWS(pie::test::run(src));
}
{
    const auto src = R"PIE(
match `f(1, 2)` { `f($...a, $...b)` => 0; };
)PIE";

    REQUIRE_THROWS(pie::test::run(src));
}
{
    const auto src = R"PIE(
infix + = (a, b) => __builtin_add(a, b);
match `1 + 2` { `$...a + 2` => 0; };
)PIE";

    REQUIRE_THROWS(pie::test::run(src));
}
}


TEST_CASE("Hole Prefix", "[Match][Syntax][Hole]") {
{
    const auto src = R"PIE(
infix + = (a, b) => __builtin_add(a, b);
$x = 10;
match `$$x + 1` { `$$x + $n` => __builtin_print(n); };
n = 3;
__builtin_print(__builtin_eval(`$$x + $n`));
)PIE";

    REQUIRE(pie::test::run(src) == R"(`1`
13)");
}
{
    const auto src = R"PIE(
prefix(LOW +) $ = (x) => __builtin_neg(x);
match `$$ 5` { `$$ $x` => __builtin_print(x); };
)PIE";

    REQUIRE(pie::test::run(src) == R"(`5`)");
}
{
    const auto src = R"PIE(
match `f(1)` { `$ x` => 0; };
)PIE";

    REQUIRE_THROWS(pie::test::run(src));
}
{
    const auto src = R"PIE(
prefix(LOW +) $ = (x) => __builtin_neg(x);
match `f(1)` { `$ 5` => 0; };
)PIE";

    REQUIRE_THROWS(pie::test::run(src));
}
{
    const auto src = R"PIE(
infix + = (a, b) => __builtin_add(a, b);
match `f(1)` { `${$a + 1}` => 0; };
)PIE";

    REQUIRE_THROWS(pie::test::run(src));
}
}



TEST_CASE("Pos, Either, and KW Arguments", "[Param]") {
{
    const auto src = R"PIE(
f0 = (a, b)   => __builtin_print(a, b);
f1 = (a, b;)  => __builtin_print(a, b);
f2 = (; a, b) => __builtin_print(a, b);
f3 = (a; b)   => __builtin_print(a, b);
f4 = (a; b;)  => __builtin_print(a, b);
f5 = (; a; b) => __builtin_print(a, b);
f6 = (a; b; c) => __builtin_print(a, b, c);

f0(1, 2);
f1(1, 2);
f2(a = 1, b = 2);
f3(1, b = 2);
f4(1, 2);
f5(1, b = 2);
f6(1, 2, c = 3);
)PIE";

    REQUIRE(pie::test::run(src) == R"(1 2
1 2
1 2
1 2
1 2
1 2
1 2 3)");
}
{
    const auto src = R"PIE(
h = (; mode = "fast", target) => __builtin_print(mode, target);
h(target = "out");
h(target = "out", mode = "slow");

d = (a; k = a) => __builtin_print(a, k);
d(5);

p = (...xs; sep = "|") => __builtin_print(xs..., sep);
p(1, 2, 3);
p(1, 2, 3, sep = "-");
p();

e = (a; ...xs;) => __builtin_print(a, xs...);
e(1, 2, 3);

u = (; {a, b} = {1, 2}) => __builtin_print(a, b);
u();

v1 = (a = 1; b = 2; c) => __builtin_print(a, b, c);
v1(c = 3);
)PIE";

    REQUIRE(pie::test::run(src) == R"(fast out
slow out
5 5
1 2 3 |
1 2 3 -
|
1 2 3
1 2
1 2 3)");
}
{
    const auto src = R"PIE(
s = (a, b, c) => __builtin_print(a, b, c);
{...pack} = {1, 2};
s(pack..., b = 100);

z = (a; b, c; d = 0) => __builtin_print(a, b, c, d);
z(1, 3, b = 2);
z(1, c = 3, b = 2, d = 4);

w = (a; b, c;) => __builtin_print(a, b, c);
w(pack..., c = 9);

x1 = (x; x)   => __builtin_print(x);
x2 = (x; ; x) => __builtin_print(x);
x1(1, x = 2);
x2(1, x = 2);
)PIE";

    REQUIRE(pie::test::run(src) == R"(1 100 2
1 2 3 0
1 2 3 4
1 2 9
2
2)");
}
}



TEST_CASE("Pos, Either, and KW Arguments 2", "[Param]") {
{
    const auto src = R"PIE(
f = (a; b) => __builtin_print(a, b);
f1 = f(1);
f1(b = 2);
f2 = f(b = 2);
f2(1);

g = (a, b; k) => __builtin_print(a, b, k);
g1 = g(1);
g1(2, k = 3);
g2 = g(1, k = 3);
g2(2);

c = (a; b, k = 5) => __builtin_print(a, b, k);
c1 = c(1);
c1(b = 2);

d = (a, b = 7; k) => __builtin_print(a, b, k);
d1 = d(1);
d1(k = 3);
d2 = d(1, 8);
d2(k = 3);

v = (a, ...xs; k) => __builtin_print(a, xs..., k);
v1 = v(1, 2, 3);
v1(k = 4);
)PIE";

    REQUIRE(pie::test::run(src) == R"(1 2
1 2
1 2 3
1 2 3
1 2 5
1 7 3
1 8 3
1 2 3 4)");
}
}


TEST_CASE("Pos, Either, and KW and Types Arguments 3", "[Param][Type]") {
{
    const auto src = R"PIE(
__builtin_print((a, b) => 0);
__builtin_print((; a, b) => 0);
__builtin_print((a; b) => 0);
__builtin_print((; a; b) => 0);
__builtin_print((a; b; c) => 0);
__builtin_print((a; ...xs; k) => 0);

f = (a: Int; b: Int): Int => 0;
__builtin_print(f(1));
__builtin_print(__builtin_type(f));
__builtin_print(__builtin_type(f(1)));
__builtin_print(__builtin_type(f(b = 2)));
)PIE";

    REQUIRE(pie::test::run(src) == R"((a: Any, b: Any): Any => 0
(; a: Any, b: Any): Any => 0
(a: Any; b: Any): Any => 0
(; a: Any; b: Any): Any => 0
(a: Any; b: Any; c: Any): Any => 0
(a: Any; ...xs: ...Any; k: Any): Any => 0
(; b: Int): Int => 0
(Int; b: Int) -> Int
(; b: Int) -> Int
(Int;) -> Int)");
}
{
    const auto src = R"PIE(
T1 = (Int; Double; x: String) -> Any;
T2 = (Int, Double;) -> Any;
T3 = (; a: Int, b: String) -> Any;
T4 = (width: Int, height: Int) -> Any;
T5 = ({a, {b, c}}: (Int, (Int, Int))) -> Int;
T6 = ((Int; k: Int) -> Any; f: (Int) -> Any) -> Any;
T7 = (Int) -> (Int) -> Int;

__builtin_print(T1);
__builtin_print(T2);
__builtin_print(T3);
__builtin_print(T4);
__builtin_print(T5);
__builtin_print(T6);
__builtin_print(T7);
)PIE";

    REQUIRE(pie::test::run(src) == R"((Int; Double; x: String) -> Any
(Int, Double;) -> Any
(; a: Int, b: String) -> Any
(Int, Int) -> Any
((Int, (Int, Int))) -> Int
((Int; k: Int) -> Any; f: (Int) -> Any) -> Any
(Int) -> (Int) -> Int)");
}
}



TEST_CASE("Pos, Either, and KW Arguments Type Checking 3", "[Param][Type]") {
{
    const auto src = R"PIE(
f: (; a: Any) -> Any = (; b = 1, a = b) => __builtin_print(a, b);
f();
f(a = 5);

g: (; a: Any) -> Any = (; a = 2, b = a) => __builtin_print(a, b);
g();
g(a = 7);

h: (Int; k: Any) -> Any = (x: Int, y = 10; k = y) => __builtin_print(x, y, k);
h(1);
h(1, k = 3);

m: (; b: Any) -> Any = (; a = 1, b = a, c = b) => __builtin_print(a, b, c);
m();
m(b = 5);
)PIE";

    REQUIRE(pie::test::run(src) == R"(1 1
5 1
2 2
7 7
1 10 10
1 10 3
1 1 1
1 5 5)");
}
}

TEST_CASE("Pos, Either, and KW Arguments Type Checking 2", "[Param][Type]") {
{
    const auto src = R"PIE(
f: (Int) -> Any = (a: Int, b: String = "Hello") => __builtin_print(a, b);
f(1);
 
g: (; a: String, b: Int) -> Any = (; b: Int, a: String, c = 3) => __builtin_print(a, b, c);
g(b = 2, a = "x");
 
h: (Int, Int) -> Any = (x: Int, y: Int = 10, z: Int = y) => __builtin_print(x, y, z);
h(1, 2);
k: (Int) -> Any = h;
k(1);
 
__builtin_print(f);
__builtin_print(__builtin_type(f));
)PIE";
 
    REQUIRE(pie::test::run(src) == R"(1 Hello
x 2 3
1 2 2
1 10 10
(a: Int): Any => __builtin_print(a, b)
(Int) -> Any)");
}
{
    const auto src = R"PIE(
f: (Int) -> Any = (a: Int, b: String = "Hello") => 0;
f(1, "meow");
)PIE";
 
    REQUIRE_THROWS(pie::test::run(src));
}
{
    const auto src = R"PIE(
f: (Int) -> Any = (a: Int, b: String = "Hello") => 0;
f(1, b = "meow");
)PIE";
 
    REQUIRE_THROWS(pie::test::run(src));
}
{
    const auto src = R"PIE(
g: (; a: Int) -> Any = (; a: Int, c = 3) => 0;
g(a = 1, c = 4);
)PIE";
 
    REQUIRE_THROWS(pie::test::run(src));
}
}



TEST_CASE("Pos, Either, and KW Arguments Type Checking", "[Param][Type]") {

{
    const auto src = R"PIE(
T = (Int; Double; x: String) -> Any;
f1: T = (n: Int; d: Double; x: String) => 0;
f2: T = (x: Int; d: Double; x: String, y: String = "wow") => 0;

f3: (Int)  -> Any = (x: Int;) => 0;
f4: (Int;) -> Any = (x: Int)  => 0;

U = (; a: Int, b: Int) -> Any;
f5: U = (; b: Int, a: Int) => 0;

f6: (Int) -> Any = (a: Int, b: String = "Hello") => 0;
f7: (Int; k: Int) -> Any = (x: Any; k: Any) => 0;

f8: ((; a: Int, b: Int) -> Any) -> Any = (g: (; b: Int, a: Int) -> Any) => 0;
f9: ((Int;) -> Any) -> Any = (g: (Int) -> Any) => 0;

apply = (g: (Int; k: Int) -> Any) => g(1, k = 2);
__builtin_print(apply((x: Int; k: Int, extra = 3) => __builtin_add(x, k)));
)PIE";

    REQUIRE(pie::test::run(src) == "3");
}
{
    const auto src = R"PIE(
f: (Int) -> Any = (a: Int, b: Int) => 0;
)PIE";

    REQUIRE_THROWS_AS(pie::test::run(src), pie::except::TypeMismatch);
}
{
    const auto src = R"PIE(
f: (Int, Double) -> Int = (x: Int) => 0;
)PIE";

    REQUIRE_THROWS_AS(pie::test::run(src), pie::except::TypeMismatch);
}
{
    const auto src = R"PIE(
f: (; a: Int, b: Int) -> Any = (; a: Int, b: Int, c: Int) => 0;
)PIE";

    REQUIRE_THROWS_AS(pie::test::run(src), pie::except::TypeMismatch);
}
{
    const auto src = R"PIE(
f: (; a: Int, b: Int) -> Any = (; a: Int) => 0;
)PIE";

    REQUIRE_THROWS_AS(pie::test::run(src), pie::except::TypeMismatch);
}
{
    const auto src = R"PIE(
f: (; a: Int) -> Any = (a: Int;) => 0;
)PIE";

    REQUIRE_THROWS_AS(pie::test::run(src), pie::except::TypeMismatch);
}
{
    const auto src = R"PIE(
f: (; k: Any) -> Any = (; k: Int) => 0;
)PIE";

    REQUIRE_THROWS_AS(pie::test::run(src), pie::except::TypeMismatch);
}
{
    const auto src = R"PIE(
f: ((; a: Int) -> Any) -> Any = (g: (; a: Int, b: Int) -> Any) => 0;
)PIE";

    REQUIRE_THROWS_AS(pie::test::run(src), pie::except::TypeMismatch);
}
}



TEST_CASE("Invalid Pos, Either, and KW Arguments", "[Param]") {
{
    const auto src = R"PIE(
f = (a; b; c; d) => 0;
)PIE";

    REQUIRE_THROWS(pie::test::run(src));
}
{
    const auto src = R"PIE(
f = (a b) => 0;
)PIE";

    REQUIRE_THROWS(pie::test::run(src));
}
{
    const auto src = R"PIE(
f = (a, ; b) => 0;
)PIE";

    REQUIRE_THROWS(pie::test::run(src));
}
{
    const auto src = R"PIE(
f = (a; b;) => 0;
f(2, a = 1);
)PIE";

    REQUIRE_THROWS(pie::test::run(src));
}
{
    const auto src = R"PIE(
f = (a; b) => 0;
f(1, 2);
)PIE";

    REQUIRE_THROWS(pie::test::run(src));
}
{
    const auto src = R"PIE(
f = (a; b) => 0;
{...pack} = {1, 2};
f(pack...);
)PIE";

    REQUIRE_THROWS(pie::test::run(src));
}
{
    const auto src = R"PIE(
f = (a; b) => 0;
f(1, c = 2);
)PIE";

    REQUIRE_THROWS(pie::test::run(src));
}
{
    const auto src = R"PIE(
f = (a = 1; b; c) => 0;
)PIE";

    REQUIRE_THROWS(pie::test::run(src));
}
{
    const auto src = R"PIE(
f = (; {a, b}) => 0;
)PIE";

    REQUIRE_THROWS(pie::test::run(src));
}
{
    const auto src = R"PIE(
f = (a; ...xs) => 0;
)PIE";

    REQUIRE_THROWS(pie::test::run(src));
}
{
    const auto src = R"PIE(
f = (a; b) => 0;
m = f(b = 2);
m(a = 1);
)PIE";

    REQUIRE_THROWS(pie::test::run(src));
}
{
    const auto src = R"PIE(
Q = (Int; String; Bool) -> Any;
)PIE";

    REQUIRE_THROWS(pie::test::run(src));
}
{
    const auto src = R"PIE(
infix + = (a; b) => 0;
)PIE";

    REQUIRE_THROWS(pie::test::run(src));
}
}



TEST_CASE("Eager Unpackmeters", "[Param][Type]") {
{
    const auto src = R"PIE(
func = ({T1, T2}, x: T2) => __builtin_print(x);
func((String, Int), 1);
)PIE";

    REQUIRE(pie::test::run(src) == R"(1)");
}
{
    const auto src = R"PIE(
func = ({T1, T2}, x: T2) => __builtin_print(x);
func((String, Double), 1);
)PIE";

    REQUIRE_THROWS_AS(pie::test::run(src), pie::except::TypeMismatch);
}
{
    const auto src = R"PIE(
    func = ({T1, T2}, x: T2) => __builtin_print(x);
    func((String, Int), "1");
)PIE";

    REQUIRE_THROWS_AS(pie::test::run(src), pie::except::TypeMismatch);
}
{
    const auto src = R"PIE(
    func = ({T1, T2}, x: T2) => __builtin_print(x);
    f = func((String, Int));
    f(1);
)PIE";

    REQUIRE(pie::test::run(src) == R"(1)");
}
{
    const auto src = R"PIE(
    func = ({T1, T2}, x: T2) => __builtin_print(x);
    f = func((String, Int));
    f("1");
)PIE";

    REQUIRE_THROWS_AS(pie::test::run(src), pie::except::TypeMismatch);
}
{
    const auto src = R"PIE(
    func = ({T1, T2}, x: T2) => __builtin_print(x);
    f = func((Int, Bool));
    f("1");
)PIE";

    REQUIRE_THROWS_AS(pie::test::run(src), pie::except::TypeMismatch);
}
}


TEST_CASE("Tuple Types Compare Types, Not Pointers", "[Tuple][Type]") {
{
    // regression: operator>= used to compare TypePtrs (addresses), so this failed at random
    const auto src = R"PIE(
x: (Int, String) = (1, "a");
y: (Int, String) = x;
z: (Int, String) = y;
__builtin_print(z);
)PIE";

    REQUIRE(pie::test::run(src) == R"((1, a))");
}
{
    const auto src = R"PIE(
x: (String, Int) = (1, "a");
)PIE";

    REQUIRE_THROWS_AS(pie::test::run(src), pie::except::TypeMismatch);
}
}


TEST_CASE("Tuples in Function Types", "[Tuple][Type][Function]") {
{
    // a function taking a shorter tuple can stand in for one taking a longer tuple:
    // it only looks at the first two elements anyway (contravariance + width)
    const auto src = R"PIE(
g: ((Int, Bool, Double)) -> Any = (t: (Any, Any)) => t;
__builtin_print(g((1, true, 2.0)));
)PIE";

    REQUIRE_NOTHROW(pie::test::run(src));
}
{
    // ...but not the other way around: it would be handed too few elements
    const auto src = R"PIE(
g: ((Any, Any)) -> Any = (t: (Int, Bool, Double)) => t;
)PIE";

    REQUIRE_THROWS_AS(pie::test::run(src), pie::except::TypeMismatch);
}
{
    const auto src = R"PIE(
g: ((Int, Bool)) -> Any = (t: (String, Bool)) => t;
)PIE";

    REQUIRE_THROWS_AS(pie::test::run(src), pie::except::TypeMismatch);
}
{
    const auto src = R"PIE(
swap = (t: (Int, String)) => {
    {a, b} = t;
    (b, a);
};
__builtin_print(swap((1, "one")));
)PIE";

    REQUIRE(pie::test::run(src) == R"((one, 1))");
}
}


TEST_CASE("Tuples with Concepts, Unions and Nesting", "[Tuple][Type]") {
{
    const auto src = R"PIE(
Pos = (n: Int): Bool => __builtin_gt(n, 0);
f = (p: (Pos, Pos)) => p;
__builtin_print(f((3, 4)));
)PIE";

    REQUIRE(pie::test::run(src) == R"((3, 4))");
}
{
    const auto src = R"PIE(
Pos = (n: Int): Bool => __builtin_gt(n, 0);
f = (p: (Pos, Pos)) => p;
f((3, 0));
)PIE";

    REQUIRE_THROWS_AS(pie::test::run(src), pie::except::TypeMismatch);
}
{
    const auto src = R"PIE(
x: union { (Int, Int); String; } = (1, 2);
y: union { (Int, Int); String; } = "two";
__builtin_print(x, y);
)PIE";

    REQUIRE(pie::test::run(src) == R"((1, 2) two)");
}
{
    const auto src = R"PIE(
x: ((Int, Int), String) = ((1, 2), "a");
__builtin_print(x);
)PIE";

    REQUIRE(pie::test::run(src) == R"(((1, 2), a))");
}
{
    const auto src = R"PIE(
x: ((Int, Int), String) = (("1", 2), "a");
)PIE";

    REQUIRE_THROWS_AS(pie::test::run(src), pie::except::TypeMismatch);
}
{
    const auto src = R"PIE(
xs: {(Int, String)} = {(1, "a"), (2, "b")};
__builtin_print(xs);
)PIE";

    REQUIRE(pie::test::run(src) == R"({(1, a), (2, b)})");
}
{
    const auto src = R"PIE(
m = {(0, 0): "origin", (1, 0): "east"};
__builtin_print(__builtin_get(m, (1, 0)));
)PIE";

    REQUIRE(pie::test::run(src) == "east");
}
}


TEST_CASE("Unit", "[Tuple][Unit]") {
{
    const auto src = R"PIE(
u: () = ();
__builtin_print(u, __builtin_type(u), __builtin_eq((), ()));
)PIE";

    REQUIRE(pie::test::run(src) == R"(() () true)");
}
{
    const auto src = R"PIE(
f = () => ();
__builtin_print(f());
)PIE";

    REQUIRE(pie::test::run(src) == "()");
}
}


TEST_CASE("Tuple Return Types", "[Tuple][Type]") {
{
    const auto src = R"PIE(
pair = (n: Int): (Int, Bool) => (n, true);
__builtin_print(pair(1));
)PIE";

    REQUIRE(pie::test::run(src) == R"((1, true))");
}
{
    const auto src = R"PIE(
f: () -> () = (): () => ();
__builtin_print(f());
)PIE";

    REQUIRE(pie::test::run(src) == "()");
}
}


TEST_CASE("Tuple Loop!", "[Tuple][Loop]") {
{
    const auto src = R"PIE(
    loop e : (1, 2.3, "4", false, {10, 20}, {"six": 7}) __builtin_print(e);
)PIE";

    REQUIRE(pie::test::run(src) == R"(1
2.300000
4
false
{10, 20}
{six: 7})");
}
}


TEST_CASE("Func with Tuples and Lists and Packs", "[Tuple][List][Pack]") {
{
    const auto src = R"PIE(
    {..., last} = {__builtin_as_pack((1, true, "meow"))...};
    __builtin_print(last);
)PIE";

    REQUIRE(pie::test::run(src) == "meow");
}
}


TEST_CASE("Invalid Tuples!", "[Tuple][Type]") {
{
    const auto src = R"PIE(
x: (Double, Bool, Double) = (1, true, 3.14);
)PIE";

    REQUIRE_THROWS_AS(pie::test::run(src), pie::except::TypeMismatch);
}
{
    const auto src = R"PIE(
x: (Any, Any, Any, Any) = (1, true, 3.14);
)PIE";

    REQUIRE_THROWS_AS(pie::test::run(src), pie::except::TypeMismatch);
}
{
    const auto src = R"PIE(
x: (Int, Bool, Double, Any) = (1, true, 3.14);
)PIE";

    REQUIRE_THROWS_AS(pie::test::run(src), pie::except::TypeMismatch);
}
{
    const auto src = R"PIE(
    Even = (n: Int): Bool => __builtin_eq(__builtin_mod(n, 2), 0);
    x: (Even, Bool, Double) = (1, true, 3.14);
)PIE";

    REQUIRE_THROWS_AS(pie::test::run(src), pie::except::TypeMismatch);
}
}

TEST_CASE("Tuples!", "[Tuple][Type]") {
{
    const auto src = R"PIE(
x: (Any, Any) = (1, true, 3.14);
__builtin_print(x);
x: (Any, Bool) = (1, true, 3.14);
__builtin_print(x);
x: (Int, Any) = (1, true, 3.14);
__builtin_print(x);
x: (Any, Any) = (1, true, 3.14);
__builtin_print(x);
)PIE";

    REQUIRE(pie::test::run(src) == R"((1, true)
(1, true)
(1, true)
(1, true))");
}
{
    const auto src = R"PIE(
x = (1, true, 3.14);
__builtin_print(x);
__builtin_print(__builtin_type(x));
__builtin_print(__builtin_decltype(x));
)PIE";

    REQUIRE(pie::test::run(src) == R"((1, true, 3.140000)
(Int, Bool, Double)
Any)");
}
{
    const auto src = R"PIE(
x = (1, true, 3.14);
y: (Int, Bool, Double) = x;
__builtin_print(y);
__builtin_print(__builtin_type(y));
__builtin_print(__builtin_decltype(y));
)PIE";

    REQUIRE(pie::test::run(src) == R"((1, true, 3.140000)
(Int, Bool, Double)
(Int, Bool, Double))");
}
{
    const auto src = R"PIE(
x = (1, true, 3.14);
y: (Int, Bool, Double) = x;
z: (Any, Any, Any) = y;
__builtin_print(z);
__builtin_print(__builtin_type(z));
__builtin_print(__builtin_decltype(z));

)PIE";

    REQUIRE(pie::test::run(src) == R"((1, true, 3.140000)
(Int, Bool, Double)
(Any, Any, Any))");
}
{
    const auto src = R"PIE(
x = (1, true, 3.14);
y: (Int, Bool, Double) = x;
z: (Any, Any, Any) = y;
w: (Any, Any) = z;
__builtin_print(w);
__builtin_print(__builtin_type(w));
__builtin_print(__builtin_decltype(w));

)PIE";

    REQUIRE(pie::test::run(src) == R"((1, true)
(Int, Bool)
(Any, Any))");
}
{
    const auto src = R"PIE(
x = (1, true, 3.14);
y: (Int, Bool, Double) = x;
z: (Any, Any, Any) = y;
w: (Any, Any) = z;
Odd = (n: Int): Bool => __builtin_eq(__builtin_mod(n, 2), 1);
v: (Odd, Bool) = w;
)PIE";

    REQUIRE_NOTHROW(pie::test::run(src));
}
}



TEST_CASE("Operators Keep Their Namespace Across Calls", "[Operator][Space]") {
    const auto src = R"PIE(
space s {
    helper = (x) => x;
    prefix(!) twice = (x) => helper(x);
};
use s::;

__builtin_print(twice 1);
__builtin_print(twice 2);
)PIE";

    REQUIRE(pie::test::run(src) == "1\n2");
}


TEST_CASE("Contravariant Parameters and Covariant Returns", "[Type][Func]") {
    // a function that accepts *more* can stand in for one that accepts less
    REQUIRE_NOTHROW(pie::test::run(R"PIE(f: (Int) -> Any = (x: Any): Int => x;)PIE"));
    REQUIRE_THROWS_AS(pie::test::run(R"PIE(f: (Any) -> Any = (x: Int): Int => x;)PIE"), pie::except::TypeMismatch);

    // a function that returns *less* can stand in for one that returns more
    REQUIRE_NOTHROW(pie::test::run(R"PIE(f: (Int) -> Any = (x: Int): Int => x;)PIE"));
    REQUIRE_THROWS_AS(pie::test::run(R"PIE(f: (Int) -> Int = (x: Int): Any => x;)PIE"), pie::except::TypeMismatch);

    // both at once
    REQUIRE_NOTHROW(pie::test::run(R"PIE(f: (Int) -> Any = (x: Any): Int => 1;)PIE"));
    REQUIRE_THROWS_AS(pie::test::run(R"PIE(f: (Any) -> Int = (x: Int): Any => x;)PIE"), pie::except::TypeMismatch);

    // the number of parameters has to match
    REQUIRE_THROWS_AS(pie::test::run(R"PIE(f: (Int) -> Int = (x: Int, y: Int): Int => x;)PIE"), pie::except::TypeMismatch);
    REQUIRE_THROWS_AS(pie::test::run(R"PIE(f: (Int, Int) -> Int = (x: Int): Int => x;)PIE"), pie::except::TypeMismatch);
}


TEST_CASE("Higher-Order-Parameters", "[Type][Func][Param]") {
    const auto prelude = std::string{R"PIE(
Role = union { "user"; "admin"; };

greetAnyone = (names: String) => names;
greetUsers  = (names: Role  ) => names;

register       = (fun: (Role  ) -> Any) => 0;
registerAnyone = (fun: (String) -> Any) => 0;
)PIE"};


    REQUIRE_NOTHROW(pie::test::run((prelude + "register(greetAnyone);").c_str()));
    REQUIRE_NOTHROW(pie::test::run((prelude + "register(greetUsers);").c_str()));
    REQUIRE_NOTHROW(pie::test::run((prelude + "registerAnyone(greetAnyone);").c_str()));


    REQUIRE_THROWS_AS(pie::test::run((prelude + "registerAnyone(greetUsers);").c_str()), pie::except::TypeMismatch);


    REQUIRE_NOTHROW(pie::test::run(R"PIE(apply: ((Any) -> Any) -> Any = (f: (Int) -> Any) => 0;)PIE"));
    REQUIRE_THROWS_AS(pie::test::run(R"PIE(apply: ((Int) -> Any) -> Any = (f: (Any) -> Any) => 0;)PIE"), pie::except::TypeMismatch);
}


TEST_CASE("Member-wise Union Comparison", "[Type][Union]") {
    REQUIRE_NOTHROW(pie::test::run(R"PIE(f: (Int) -> union { Int; String; } = (x: Int): Int => x;)PIE"));
    REQUIRE_NOTHROW(pie::test::run(R"PIE(f: (Int) -> Any = (x: union { Int; String; }) => x;)PIE"));
    REQUIRE_THROWS_AS(pie::test::run(R"PIE(f: (union { Int; String; }) -> Any = (x: Int) => x;)PIE"), pie::except::TypeMismatch);


    REQUIRE_NOTHROW(pie::test::run(R"PIE(f: (union { Int; String; }) -> Any = (x: union { Int; String; }) => x;)PIE"));
    REQUIRE_NOTHROW(pie::test::run(R"PIE(f: (union { Int; String; }) -> Any = (x: union { String; Int; }) => x;)PIE"));
    REQUIRE_NOTHROW(pie::test::run(R"PIE(f: (union { Int; String; }) -> Any = (x: union { Int; String; Bool; }) => x;)PIE"));
    REQUIRE_THROWS_AS(pie::test::run(R"PIE(f: (union { Int; String; Bool; }) -> Any = (x: union { Int; String; }) => x;)PIE"), pie::except::TypeMismatch);

    // unions of values
    REQUIRE_NOTHROW(pie::test::run(R"PIE(f: (union { "user"; "admin"; }) -> Any = (x: union { "admin"; "user"; }) => x;)PIE"));
    REQUIRE_THROWS_AS(pie::test::run(R"PIE(f: (union { "user"; "admin"; }) -> Any = (x: union { "user"; }) => x;)PIE"), pie::except::TypeMismatch);
}


TEST_CASE("Value Types are Compared as Values", "[Type][Value]") {
    REQUIRE_THROWS_AS(pie::test::run(R"PIE(g: ("Int") -> Any = (a: Int) => a;)PIE"), pie::except::TypeMismatch);
    REQUIRE_THROWS_AS(pie::test::run(R"PIE(g: (42) -> Any = (a: "42") => a;)PIE"), pie::except::TypeMismatch);

    // a value is accepted by the type it belongs to
    REQUIRE_NOTHROW(pie::test::run(R"PIE(g: (42) -> Any = (a: Int) => a;)PIE"));
    REQUIRE_NOTHROW(pie::test::run(R"PIE(g: ("large") -> Any = (a: String) => a;)PIE"));

    // and plain assignment still works as before
    REQUIRE_NOTHROW(pie::test::run(R"PIE(size: union { "small"; "large"; } = "large";)PIE"));
    REQUIRE_THROWS_AS(pie::test::run(R"PIE(size: union { "small"; "large"; } = "medium";)PIE"), pie::except::TypeMismatch);
}


TEST_CASE("Global Scope Resolution Operator", "[Space]") {
{
    const auto src = R"(
x = 1;

func = () => {
    x: Int = 10;
    __builtin_print(::x);
    __builtin_print(x);
    ::x = 20;
    x = 100;
    __builtin_print(::x);
    __builtin_print(x);
};

func();
)";

    REQUIRE(pie::test::run(src) == "1\n10\n20\n100");
}
}


TEST_CASE("Fun FString", "[FString]") {
{
    const auto src = R"(
x = "WOW: {{
    x = {
        1;
        2;
        3;
    };

    __builtin_print(x);
}}";

__builtin_print(x);
)";

    REQUIRE(pie::test::run(src) == R"(3
WOW: 1)");
}
}


TEST_CASE("FString Calls and Grouping", "[FString]") {
{
    const auto src = R"(
f = (a) => a;
g = (a, b) => b;
h = (a, b, c) => __builtin_add(a, __builtin_add(b, c));
x = 7;

__builtin_print("{f( 1 )}");
__builtin_print("{f(10)}");
__builtin_print("{h(f(1), g(2, 3), (4))}");
__builtin_print("{((x))}");
__builtin_print("{ (x)}");
__builtin_print("{f(f(f(f(1))))}");
__builtin_print("{f(1)}{g(1, 2)}");
__builtin_print("[{f(1)}] and [{g(1, 2)}]");
)";

    REQUIRE(pie::test::run(src) == R"(1
10
8
7
7
1
12
[1] and [2])");
}
}



TEST_CASE("FString Operators and Members", "[FString]") {
{
    const auto src = R"(
infix + = (a, b) => __builtin_add(a, b);
infix * = (a, b) => __builtin_mul(a, b);
f = (a) => a;
x = 7;

C = class {
    v = 3;
    get = (a, b) => __builtin_add(v, __builtin_add(a, b));
};
c = C();

__builtin_print("{(1 + 2) * 3}");
__builtin_print("{x + 1} | {f(x)}");
__builtin_print("{c.get(1, 2)}");
)";

    REQUIRE(pie::test::run(src) == R"(9
8 | 7
6)");
}
}


TEST_CASE("FString Collections and Blocks", "[FString]") {
{
    const auto src = R"(
__builtin_print("{ {1, 2, 3} }");
__builtin_print("{__builtin_len({1, 2, 3})}");
__builtin_print("{ {"a": 1} }");
__builtin_print("{ {1; 2;} }");
)";

    REQUIRE(pie::test::run(src) == R"({1, 2, 3}
3
{a: 1}
2)");
}
}


TEST_CASE("FString Strings Inside Interpolations", "[FString]") {
{
    const auto src = R"PIE(
f = (a) => a;
g = (a, b) => b;
x = 7;

__builtin_print("{g("a, b", "c)")}");
__builtin_print("{f("(")}");
__builtin_print("{ "in {f(1)}" }");
__builtin_print("a{ "b{ "c{x}" }" }d");
__builtin_print("\{{x}\}");
)PIE";

    REQUIRE(pie::test::run(src) == R"(c)
(
in 1
abc7d
{7})");
}



    REQUIRE(pie::test::run(R"(__builtin_print("{ "a}b" }");)") == R"(a}b)");
    REQUIRE_THROWS(pie::test::run(R"(__builtin_print("{ "a{b" }");)"));
}


TEST_CASE("Invalid FString 2", "[FString]") {
    REQUIRE_THROWS(pie::test::run(R"(__builtin_print("{(}");)"));
    REQUIRE_THROWS(pie::test::run(R"(__builtin_print("{)(}");)"));
    REQUIRE_THROWS(pie::test::run(R"(__builtin_print("{ ) }");)"));
    REQUIRE_THROWS(pie::test::run(R"(__builtin_print("{f(1}");)"));
    REQUIRE_THROWS(pie::test::run(R"(__builtin_print("{f 1)}");)"));
    REQUIRE_THROWS(pie::test::run(R"(__builtin_print("abc{");)"));
    REQUIRE_THROWS(pie::test::run(R"(__builtin_print("{ }");)"));
    REQUIRE_THROWS(pie::test::run(R"(__builtin_print("{1; 2}");)"));
}


TEST_CASE("Invalid FString", "[FString]") {
{
    const auto src = R"(
    __builtin_print("{1}");
    __builtin_print("{(1)}");
    __builtin_print("{((1) )}");
)";

    REQUIRE(pie::test::run(src) == R"(1
1
1)");
}
{
    const auto src = R"(
    __builtin_print("{1)}");
)";

    REQUIRE_THROWS(pie::test::run(src));
}
{
    const auto src = R"(
__builtin_print("{(1}");
)";

    REQUIRE_THROWS(pie::test::run(src));
}
{
    const auto src = R"(
__builtin_print("{(1) )}");
)";

    REQUIRE_THROWS(pie::test::run(src));
}
{
    const auto src = R"(
__builtin_print("{((1) }");
)";

    REQUIRE_THROWS(pie::test::run(src));
}
}



TEST_CASE("FString Lexing", "[Lex][FString]") {
{
    const auto src = R"(
func = (a, b, c) => 0;

__builtin_print("{func(1)}");
__builtin_print("{func(1, 2)}");
__builtin_print("{func(1, 2, 3)}");

)";

    REQUIRE(pie::test::run(src) == R"((b: Any, c: Any): Any => 0
(c: Any): Any => 0
0)");
}
}



TEST_CASE("Include Ordering and Variable IDs", "[Space][Var]") {
{
    const auto src = R"(
import Tests::ns1;
import Tests::ns2;

use space ns1;
use space ns2;

print = __builtin_print;
print(a);
print(x);

print(ns1::a);
print(ns2::a);
a = 30;
print(ns1::a);
print(ns2::a);

)";

    REQUIRE(pie::test::run(src) == R"(11
10
1
11
1
30)");
}
{
    const auto src = R"(
import Tests::ns1;
import Tests::ns2;

use space ns2;
use space ns1;

print = __builtin_print;
print(a);
print(x);

print(ns1::a);
print(ns2::a);
a = 30;
print(ns1::a);
print(ns2::a);

)";

    REQUIRE(pie::test::run(src) == R"(1
10
1
11
30
11)");
}
}



TEST_CASE("Loop Controls Assignment", "[Loop]") {
{
    const auto src = R"(
loop 10 {
    (break 5) = 10;
    __builtin_print(_);
    break _;
};
)";

    REQUIRE(pie::test::run(src) == "0");
}
{
    const auto src = R"(
loop 10 {
    continue = 10;
    __builtin_print(_);
    break _;
};
)";

    REQUIRE(pie::test::run(src) == "0");
}
}




TEST_CASE("Unpackment Pack Matching", "[Unpack]") {
{
    const auto src = R"(
makePack = (...args) => args;

{...{y, z} = makePack({1, 2})} = {{1, 2}};
{...{y = 1, z}} = {{1, 2}};
)";

    REQUIRE_THROWS(pie::test::run(src));
}
{
    const auto src = R"(
makePack = (...args) => args;

{a, b, c, d, ...x = makePack(5)} = {1, 2, 3, 4, 5};
)";

    REQUIRE_NOTHROW(pie::test::run(src));
}
{
    const auto src = R"(
{a, b, c, d, ...x = 5} = {1, 2, 3, 4, 5};
)";

    REQUIRE_THROWS(pie::test::run(src));
}
{
    const auto src = R"(
{a, b, c, d, x = 5} = {1, 2, 3, 4, 5};
)";

    REQUIRE_NOTHROW(pie::test::run(src));
}
{
    const auto src = R"(
makePack = (...args) => args;

{a, b, c, d, x = makePack(5)} = {1, 2, 3, 4, 5};
)";

    REQUIRE_THROWS(pie::test::run(src));
}
{
    const auto src = R"(
{...x: ...Int} = {1, "two"};
)";

    REQUIRE_THROWS(pie::test::run(src));
}
{
    const auto src = R"(
{...x: ...Int} = {1, 2};
)";

    REQUIRE_NOTHROW(pie::test::run(src));
}
}


TEST_CASE("Nested List Flattening", "[Unpack]") {
{
    const auto src = R"(
{... {...x}} = {{1}, {10, 20}, {100, 200, 300}};
__builtin_print({x...});
)";

    REQUIRE(pie::test::run(src) == "{1, 10, 20, 100, 200, 300}");
}
}



TEST_CASE("Pack Unpackment", "[Pack][Unpack]") {
{
    const auto src = R"(
Human = class { name = ""; age = 0; };

l = {Human("one", 1), Human("two", 2)};
{...{names, ages}} = l;
__builtin_print(names);
)";

    REQUIRE(pie::test::run(src) == "one, two");
}
{
    const auto src = R"(
{...{first, ...rest}} = {{1, 2, 3}, {4, 5}};
__builtin_print(first, "|", rest);
)";

    REQUIRE(pie::test::run(src) == "1, 4 | 2, 3, 5");
}
{
    const auto src = R"(
{...{x, ...{y, z}}} = {{1, {2, 3}}, {4, {5, 6}}};
__builtin_print(x, "|", y, "|", z);
)";

    REQUIRE(pie::test::run(src) == "1, 4 | 2, 5 | 3, 6");
}
}



TEST_CASE("Variadic Unpackmeter", "[Variadic][Unpack]") {
{
    const auto src = R"(
Human = class { name = ""; age = 0; };

func = (...{names, ages}) => __builtin_print(names, sep = "\n", ages);
func(Human("one", 1), Human("two", 2));
)";

    REQUIRE(pie::test::run(src) == "one, two\n1, 2");
}
{
    const auto src = R"(
f = (...{first, ...rest}) => __builtin_print(first, "|", rest...);
f({1, 2, 3}, {4, 5});
)";

    REQUIRE(pie::test::run(src) == "1, 4 | 2, 3 5");
}
{
    const auto src = R"(
g = (...{x, ...{y, z}}) => __builtin_print(x, "|", y, "|", z);
g({1, {2, 3}}, {4, {5, 6}});
)";

    REQUIRE(pie::test::run(src) == "1, 4 | 2, 5 | 3, 6");
}
}



TEST_CASE("Member Assignment", "[Class][Assign]") {
{
    const auto src = R"(
C = class {
    func = (cond) => {
        a = "first call";

        __builtin_conditional(
            cond,
            (a = "recursive"),
            {
                func(true);
                __builtin_print(a);
            }
        );
    };
};
C().func(false);
)";

    REQUIRE(pie::test::run(src) == "first call");
}
{
    const auto src = R"(
C = class {
    a = "meow";
    func = (cond) => {
        a = "first call";

        __builtin_conditional(
            cond,
            (a = "recursive"),
            {
                func(true);
                __builtin_print(a);
            }
        );
    };
};
C().func(false);
)";

    REQUIRE(pie::test::run(src) == "recursive");
}
}



TEST_CASE("Local Assignment", "[Var][Assign]") {
{
    const auto src = R"(
outer = () => {
    a = 0;
    f = () => a = 1;
    f();
    __builtin_print(a);
};
outer();
)";

    REQUIRE(pie::test::run(src) == "1");
}
{
    const auto src = R"(
outer = () => {
    a = 0;
    f = () => a: Any = 1;
    f();
    __builtin_print(a);
};
outer();
)";

    REQUIRE(pie::test::run(src) == "0");
}
}


TEST_CASE("Assigning to Literals", "[Assign]") {
{
    const auto src = R"(
{
    1 = 2;
    __builtin_print(1);
};
__builtin_print(1);
)";

    REQUIRE(pie::test::run(src) == "2\n1");
}
}



TEST_CASE("Assigning to Builtins", "[Builtin][Assign]") {
{
    const auto src = R"(
changeAny = () => Any = 1;
__builtin_print(Any);
changeAny();
__builtin_print(Any);
)";

    REQUIRE(pie::test::run(src) == "Any\n1");
}
{
    const auto src = R"(
changeAny = () => Any: Int = 1;
__builtin_print(Any);
changeAny();
__builtin_print(Any);
)";

    REQUIRE(pie::test::run(src) == "Any\nAny");
}
{
    const auto src = R"(
changeAny = () => Any: Any = 1;
__builtin_print(Any);
changeAny();
__builtin_print(Any);
)";

    REQUIRE(pie::test::run(src) == "Any\nAny");
}
}


TEST_CASE("Flatten List", "[Algorithm]") {
{
    const auto src = R"(
isEmpty  = (cont) => __builtin_eq(__builtin_len(cont), 0);

flatten = (list) => {

    __builtin_conditional(
        isEmpty(list),
        {},
        {
            out = {};
            loop e : list
                __builtin_conditional(
                    __builtin_eq(__builtin_type(e), Int),
                    __builtin_push(out, e),
                    loop elt : flatten(e) __builtin_push(out, elt) => {}
                );
            out;
        }
    );
};

l = {};

flattened = flatten(l);
__builtin_print(flattened);
)";

    REQUIRE(pie::test::run(src) == "{}");
}
{
    const auto src = R"(
isEmpty  = (cont) => __builtin_eq(__builtin_len(cont), 0);

flatten = (list) => {

    __builtin_conditional(
        isEmpty(list),
        {},
        {
            out = {};
            loop e : list
                __builtin_conditional(
                    __builtin_eq(__builtin_type(e), Int),
                    __builtin_push(out, e),
                    loop elt : flatten(e) __builtin_push(out, elt) => {}
                );
            out;
        }
    );
};

flattened = flatten({1, 2, 3});
__builtin_print(flattened);
)";

    REQUIRE(pie::test::run(src) == "{1, 2, 3}");
}
{
    const auto src = R"(
isEmpty  = (cont) => __builtin_eq(__builtin_len(cont), 0);

flatten = (list) => {

    __builtin_conditional(
        isEmpty(list),
        {},
        {
            out = {};
            loop e : list
                __builtin_conditional(
                    __builtin_eq(__builtin_type(e), Int),
                    __builtin_push(out, e),
                    loop elt : flatten(e) __builtin_push(out, elt) => {}
                );
            out;
        }
    );
};


flattened = flatten({{}, {1}, {2, 3}, {4, 5, 6}});
__builtin_print(flattened);
)";

    REQUIRE(pie::test::run(src) == "{1, 2, 3, 4, 5, 6}");
}
{
    const auto src = R"(
isEmpty  = (cont) => __builtin_eq(__builtin_len(cont), 0);

flatten = (list) => {

    __builtin_conditional(
        isEmpty(list),
        {},
        {
            out = {};
            loop e : list
                __builtin_conditional(
                    __builtin_eq(__builtin_type(e), Int),
                    __builtin_push(out, e),
                    loop elt : flatten(e) __builtin_push(out, elt) => {}
                );
            out;
        }
    );
};



flattened = flatten({{}, {{}}, {1, 2, 3}, {{1, 2}, {{10, 20}, {{{1000, 2000}}}, {100}, {{{5000}}}}}});
__builtin_print(flattened);
)";

    REQUIRE(pie::test::run(src) == "{1, 2, 3, 1, 2, 10, 20, 1000, 2000, 100, 5000}");
}
}



TEST_CASE("Recursive Shadowing", "[Var]") {
{
    const auto src = R"(
func = (cond) => {
    a = "first call";

    __builtin_conditional(
        cond,
        (a = "recursive"),
        {
            func(true);
            __builtin_print(a);
        }
    );
};

func(false);

)";

    REQUIRE(pie::test::run(src) == "first call");
}
}



TEST_CASE("Big Int Literal", "[Big]") {
{
    const auto src = R"(
x = 12346789987654321234567898765432134567876543213456789019283746565748392010298376483981272;
__builtin_print(x);
)";

    REQUIRE(pie::test::run(src) == "12346789987654321234567898765432134567876543213456789019283746565748392010298376483981272");
}
}


TEST_CASE("Big Int!", "[Big]") {
{
    const auto src = R"(
a = 1;
b = 0;

i = 0;
loop {
    __builtin_conditional(
        __builtin_gt(i, 298),
        break "",
        ""
    );

    x = a;
    a = __builtin_add(a, b);
    b = x;
    i = __builtin_add(i, 1);
};
i = __builtin_add(i, 1);


__builtin_print("fib of {i} is {a}");

)";

    REQUIRE(pie::test::run(src) == "fib of 300 is 222232244629420445529739893461909967206666939096499764990979600");
}
}



TEST_CASE("Unpackmeters Packs with Nested Packs", "[Class][Param]") {
{
    const auto src = R"(
func = (a, b, a) => __builtin_print(a);

Pair = class {
    T = Int;
    member = 0;
};

func = ({t, x: __builtin_type(t)}) => 0;
func(Pair("", ""));
)";

    REQUIRE_NOTHROW(pie::test::run(src));
}
{
    const auto src = R"(
func = (a, b, a) => __builtin_print(a);

Pair = class {
    T = Int;
    member = 0;
};

func = ({t, x: __builtin_type(t)}) => 0;
func(Pair(""));
)";

    REQUIRE_THROWS_AS(pie::test::run(src), pie::except::TypeMismatch);
}
}



TEST_CASE("Unpackmeters Packs with Nested Packs", "[Pack][Unpack][Variadic]") {
{
    const auto src = R"(
r = (...{first, ...rest}) => __builtin_print(first, "|", rest);
r({1, 2, 3}, {4, 5});
)";

    REQUIRE(pie::test::run(src) == "1, 4 | 2, 3, 5");
}
}



TEST_CASE("Unpackmeters Packs", "[Pack][Unpack][Variadic]") {
{
    const auto src = R"(
Human = class {
    name = "";
    age = 0;
    child = 0;
};

g = (...{name: ...String}: ...Human) => name;
__builtin_print(__builtin_type(g(Human("Pie", 3))));
)";

    REQUIRE(pie::test::run(src) == "...String");
}
{
    const auto src = R"(
Human = class {
    name = "";
    age = 0;
};

makePack = (...args) => args;

h = (...{name = makePack("Pie", "C++")}: ...Human) => 0;
h(Human("Pie", 3), Human("C++", 40));
)";

    REQUIRE_NOTHROW(pie::test::run(src));
}
{
    const auto src = R"(
Human = class {
    name = "";
    age = 0;
};

makePack = (...args) => args;

h = (...{name = makePack("Pie", "C++")}: ...Human) => 0;
h(Human("C++", 40), Human("Pie", 3));
)";

    REQUIRE_THROWS(pie::test::run(src));
}
{
    const auto src = R"(
func = (...{first, second}) => __builtin_print("pack:", second);

func();
func({1, 2});
func({1, 2}, {3, 4});
)";

    REQUIRE(pie::test::run(src) == "pack: \npack: 2\npack: 2, 4");
}
}



TEST_CASE("Pack Propogation", "[Pack]") {
{
    const auto src = R"(
Human = class {
    name = "";
    age = 0;
    child = 0;
};


g = (...args) => args.child.name;
a = g(Human(0, 0, Human("1")), Human(0, 0, Human("2")), Human(0, 0, Human("3")));
__builtin_print(a);
)";

    REQUIRE(pie::test::run(src) == "1, 2, 3");
}
}


TEST_CASE("Variadic Parameter with non-variadic type", "[Func][Variadic]") {
{
    const auto src = R"(
(...c: Int) => "";
)";

    REQUIRE_THROWS(pie::test::run(src));
}
}


TEST_CASE("Match Disallowing Structural Sub-typing", "[Match]") {
{
    const auto src = R"(
Human = class { name = ""; age = 0; };
Named = class { name = ""; };
makePack = (...args) => args;

list = {Human(), Named(), Named()};
match list {
    {a: Human, ...b: ...Human} => __builtin_print(1);
    {a: Named, ...b: ...Human} => __builtin_print(2);
    {a: Human, ...b: ...Named} => __builtin_print(3);
    {a: Named, ...b: ...Named} => __builtin_print(4);
};

)";

    REQUIRE(pie::test::run(src) == R"(3)");
}
{
    const auto src = R"(
Human = class { name = ""; age = 0; };
Named = class { name = ""; };
makePack = (args: ...) => args;

list = {Human(), Named(), Named(), Human()};
match list {
    {a: Human, ...b: ...Human} => __builtin_print(1);
    {a: Named, ...b: ...Human} => __builtin_print(2);
    {a: Human, ...b: ...Named} => __builtin_print(3);
    {a: Named, ...b: ...Named} => __builtin_print(4);
};

)";

    REQUIRE_THROWS(pie::test::run(src));
}
}


TEST_CASE("Unpackmeters Introduce a Pack Member", "[Unpack][Pack][Param]") {
{
    const auto src = R"(
Human = class { name = ""; age = 0; };
makePack = (...args) => args;

f = (...{name, age}: ...Human) => __builtin_print(name, "|", age);

f();
f(Human("Pie", 3));
f(Human("Pie", 3), Human("C++", 40));
)";

    REQUIRE(pie::test::run(src) == R"( | 
Pie | 3
Pie, C++ | 3, 40)");
}
}



TEST_CASE("Pack Match Against Type", "[Pack][Match]") {
{
    const auto src = R"(
l = {1, 2, 3, 4};

match l {
    {x: String, ...rest: ...Int   } => __builtin_print("str int:", x, rest);
    {x: Int   , ...rest: ...String} => __builtin_print("int str", x, rest);
    {x: Int   , ...rest: ...Int   } => __builtin_print("int int", x, rest);
};
)";

    REQUIRE(pie::test::run(src) == R"(int int 1 2, 3, 4)");
}
}


TEST_CASE("Pack Match Against Type ", "[Pack][Match]") {
{
    const auto src = R"(
l = {1, 2, 3, 4};

match l {
    {x: String, ...rest: ...Int   } => __builtin_print("str int:", x, rest);
    {x: Int   , ...rest: ...String} => __builtin_print("int str", x, rest);
    {x: Int   , ...rest: ...Int   } => __builtin_print("int int", x, rest);
};
)";

    REQUIRE(pie::test::run(src) == R"(int int 1 2, 3, 4)");
}
}



TEST_CASE("Variadic Functions Testing", "[Pack][Param][Variadic]") {
{
    const auto src = R"(
func = (a, b, ...c) => __builtin_print(a, __builtin_type(a), b, __builtin_type(b), c, __builtin_type(c));
func(10, 20, 1);
func(10, 20);
)";

    REQUIRE(pie::test::run(src) == R"(10 Int 20 Int 1 ...Int
10 Int 20 Int  ...)");
}
{
    const auto src = R"(
func = (a, b, ...c) => __builtin_print(a, __builtin_type(a), b, __builtin_type(b), c, __builtin_type(c));
func(c = 110, 20);
)";

    REQUIRE_THROWS_AS(pie::test::run(src), pie::except::TypeMismatch);
}
{
    const auto src = R"(
makePack = (...args) => args;
func = (a, b, c, x = 5) => __builtin_print(a, b, c, x);
f = func(1, 2);
f(3);
f(3, 10);
func(x = 10, makePack(1, 2, 3)...);

)";

    REQUIRE(pie::test::run(src) == R"(1 2 3 5
1 2 3 10
1 2 3 10)");
}
}


TEST_CASE("Default Values and Variadics", "[Pack][Param][Variadic]") {
{
    const auto src = R"(

f5 = (...a, b = 5) => __builtin_print(a, "|", b);
f5();
f5(1);
f5(1, 2);
f5(1, 2, 3);
)";

    REQUIRE(pie::test::run(src) == R"( | 5
 | 1
1 | 2
1, 2 | 3)");
}
{
    const auto src = R"(
f5 = (...a, b = 5) => __builtin_print(a, "|", b);
f5();
f5(1);
f5(1, 2);
f5(1, 2, 3);
)";

    REQUIRE(pie::test::run(src) == R"( | 5
 | 1
1 | 2
1, 2 | 3)");
}
{
    const auto src = R"(
makePack = (...args) => args;
f55 = (...a = makePack(5)) => __builtin_print("A:", a);
f55();
f55(1);
f55(1, 2);
)";

    REQUIRE(pie::test::run(src) == R"(A: 5
A: 1
A: 1, 2)");
}
{
    const auto src = R"(
makePack = (...args) => args;
f55 = (...a = makePack(5), b = 10) => __builtin_print("A:", a, "|", b);
f55();
f55(1);
f55(1, 2);
f55(1, 2, 3);
)";

    REQUIRE(pie::test::run(src) == R"(A: 5 | 10
A:  | 1
A: 1 | 2
A: 1, 2 | 3)");
}
{
    const auto src = R"(
makePack = (...args) => args;
f555 = (a = 1, b = 2, ...c = makePack(3)) => __builtin_print(a, b, c);
f555();
f555(10);
f555(10, 20);
f555(10, 20, 30);
f555(10, 20, 30, 40);
)";

    REQUIRE(pie::test::run(src) == R"(1 2 3
10 2 3
10 20 3
10 20 30
10 20 30, 40)");
}
{
    const auto src = R"(
makePack = (...args) => args;
f7 = (a, ...b = makePack(3), c = 1) => __builtin_print(a, b, c);
f7(1);          .: a = 1
f7(1, 2);       .: a = 1, c = 2
f7(1, 2, 3);    .: a = 1, b = (2), c = 2

)";

    REQUIRE(pie::test::run(src) == R"(1 3 1
1  2
1 2 3)");
}
}



TEST_CASE("Packs Type Checking", "[Pack][Type][Param]") {
{
    const auto src = R"(
makePack = (...args) => args;
f = (...xs: ...Int = makePack("a")) => xs;
f();
)";

    REQUIRE_THROWS_AS(pie::test::run(src), pie::except::TypeMismatch);
}
{
    const auto src = R"(
makePack = (...args) => args;
f = (...xs: ...Int = makePack("a")) => xs;
f(1);
)";

    REQUIRE_NOTHROW(pie::test::run(src));
}
}


TEST_CASE("No Double Evaluation For Unpackmeters", "[Param]") {
{
    const auto src = R"(
getName = () => __builtin_print("Ali");
func = ({name = getName()}) => 0;
func({1});
)";

    REQUIRE(pie::test::run(src) == "Ali");
}
}


TEST_CASE("Slicing for Packs!", "[Param]") {
{
    const auto src = R"(
Named = class { name = ""; };
Person = class { name = ""; age = 0; };

func = (...nameds: ...Named) => __builtin_print(__builtin_get(nameds, 1).name);

func(Named("ali"), Person("Pie", 3));
)";

    REQUIRE(pie::test::run(src) == "Pie");
}
{
    const auto src = R"(
Named = class { name = ""; };
Person = class { name = ""; age = 0; };

func = (...nameds: ...Named) => __builtin_get(nameds, 1).age;

func(Named("ali"), Person("Pie", 3));
)";

    REQUIRE_THROWS(pie::test::run(src));
}
}



TEST_CASE("Eager Parameters for Default Values", "[Param]") {
{
    const auto src = R"(
f = (a, b = a) => __builtin_print(a, b);
f(1);
f(1, 2);
)";

    REQUIRE(pie::test::run(src) == "1 1\n1 2");
}
}



TEST_CASE("Use Space Pulling Operators!", "[Space]") {
{
    const auto src = R"(

space N {
    infix + = (a, b) => "PLUS";
};

use space N::;
__builtin_print(1 + 2);
)";

    REQUIRE(pie::test::run(src) == "PLUS");
}
}


TEST_CASE("Leaky Overloaded Operator with Namespaces", "[Operator]") {
{
    const auto src = R"(
space N {
    infix(+) <> = (a: Int, b: Int) => "int";
};

{
    use N::;
    infix(+) <> = (a: String, b: String) => "string";
};
use N::;

__builtin_print("x" <> "y");
)";

    REQUIRE_THROWS_AS(pie::test::run(src), pie::except::TypeMismatch);
}
}



TEST_CASE("Leaky Overloaded Operator 2", "[Operator]") {
{
    const auto src = R"(
infix(+) <> = (a: Int, b: Int) => "int";

{
    infix(+) <> = (a: String, b: String) => "string";
};

__builtin_print("p" <> "q");
)";

    REQUIRE_THROWS_AS(pie::test::run(src), pie::except::TypeMismatch);
}
{
    const auto src = R"(
f = () => {
    infix(+) <> = (a: String, b: String) => "string";
    "a" <> "b";
};

infix(+) <> = (a: Int, b: Int) => "int";

__builtin_print("a" <> "b");
)";

    REQUIRE_THROWS_AS(pie::test::run(src), pie::except::TypeMismatch);
}
{
    const auto src = R"(
f = () => {
    infix(+) <> = (a: String, b: String) => "string";
    "a" <> "b";
};

infix(+) <> = (a: Int, b: Int) => "int";

__builtin_print(f());
__builtin_print(f());
)";

    REQUIRE(pie::test::run(src) == "string\nstring");
}
}



TEST_CASE("Leaky Overloaded Operator", "[Operator]") {
{
    const auto src = R"(

infix(+) <> = (a: Int, b: Int) => "int";

f = () => {
    infix(+) <> = (a: String, b: String) => "string";
    "x" <> "y";
};
__builtin_print(f());
)";

    REQUIRE(pie::test::run(src) == "string");
}
{
    const auto src = R"(

infix(+) <> = (a: Int, b: Int) => "int";

f = () => {
    infix(+) <> = (a: String, b: String) => "string";
    "x" <> "y";
};
__builtin_print(f());
__builtin_print("p" <> "q");
)";

    REQUIRE_THROWS_AS(pie::test::run(src), pie::except::TypeMismatch);
}
}


TEST_CASE("Operator Templates (type invalidation)", "[Type]") {
{
    const auto src = R"(
first = (T: Type, x: T, y: T) => {
    infix(+) <+> = (a: T, b: T) => a;
    x <+> y;
};
__builtin_print(first(Int, 1, 2));
__builtin_print(first(String, "a", "b"));
)";

    REQUIRE(pie::test::run(src) == "1\na");
}
}


TEST_CASE("Moving out of Packs by accident", "[Pack]") {
{
    const auto src = R"(
    infix + = (a, b) => 0;
    makePack = (...args) => args;
    pack = makePack("a", "b", "c");
    (pack + ...);
    __builtin_print(pack);
    l = {pack...};
    __builtin_print(pack);
)";

    REQUIRE(pie::test::run(src) == "a, b, c\na, b, c");
}
}


TEST_CASE("Type Substitution", "[Type]") {
{
    const auto src = R"(
   f = (T: Type) => { xs: {T} = {T(), T(), T()}; };
   a = f(Int);
   __builtin_print(a);
   b = f(String);
   __builtin_print(b);
)";

    REQUIRE_NOTHROW(pie::test::run(src));
}
}


TEST_CASE("Default Arguments 1", "[Param]") {
{
    const auto src = R"(
f1 = (a = 3) => __builtin_print(a);
f1();
f1(1);
)";

    REQUIRE(pie::test::run(src) == R"(3
1)");
}
{
    const auto src = R"(

f2 = (a = 3, b = 1) => __builtin_print(a, b);
f2();
f2(10);
f2(10, 20);
f2(a = 10);
f2(b = 10);
f2(a = 10, 100);
f2(b = 10, 100);
f2(a = 10, b = 20);
f2(b = 10, a = 20);

)";

    REQUIRE(pie::test::run(src) == R"(3 1
10 1
10 20
10 1
3 10
10 100
100 10
10 20
20 10)");
}
{
    const auto src = R"(

f3 = (a, b = 1) => __builtin_print(a, b);
f = f3();
f(10);
f3(10);
f3(10, 20);
f3(a = 10);
ff = f3(b = 10);
fff = f();
fff(3);
f3(a = 100, 200);
f3(100, a = 200);
f3(a = 100, b = 200);
f3(b = 100, a = 200);

)";

    REQUIRE(pie::test::run(src) == R"(10 1
10 1
10 20
10 1
3 1
100 200
200 100
100 200
200 100)");
}
{
    const auto src = R"(

f3 = (a, b = 1) => __builtin_print(a, b);

f4 = (a, b = 1, c = 4) => __builtin_print(a, b, c);
f4();
f4(3);
f4(3, 10, 400);
f4(b = 3, 10);
ff = f4(c = 3, b = 10);
ff(3);
f4(a = 3, c = 10, 400);

)";

    REQUIRE(pie::test::run(src) == R"(3 1 4
3 10 400
10 3 4
3 10 3
3 400 10)");
}
}



TEST_CASE("Complex Pack", "[Pack][Fold]") {
{
    const auto src = R"(
infix + = (a, b) => __builtin_add(a, b);

C = class {
    pack: ...Int = 0;
};
makeC = (...x: ...Int) => C(x);
__builtin_print((makeC(5, 6, 7).pack + ...));

)";

    REQUIRE(pie::test::run(src) == R"(18)");
}
{
    const auto src = R"(
infix + = (a, b) => __builtin_add(a, b);

makePack = (...args) => args;
sum = (makePack(1, 2, 3) + ...);
__builtin_print(sum);
)";

    REQUIRE(pie::test::run(src) == R"(6)");
}
}


TEST_CASE("insert_at", "[Builtin]") {
{
    const auto src = R"(
l = {"hello", "world"};
__builtin_insert_at(l,  1, {"middle", "text!"});
__builtin_print(l);
)";

    REQUIRE(pie::test::run(src) == R"({hello, {middle, text!}, world})");
}
}



TEST_CASE("Hidden Members with Print", "[Class]") {
{
    const auto src = R"(
C = class {
    name = "catsu";
    __namerr = 1;
    _nae = "wow";
    a = 5;
    _ = 10;
    __ = 15;
    __hidden = "woah";
};

__builtin_print(C());
__builtin_print(C(), show_hidden = true);
)";

    REQUIRE(pie::test::run(src) == R"(Object {
    name = "catsu";
    _nae = "wow";
    a = 5;
    _ = 10;
}
Object {
    name = "catsu";
    __namerr = 1;
    _nae = "wow";
    a = 5;
    _ = 10;
    __ = 15;
    __hidden = "woah";
})");
}
}



TEST_CASE("Global Variable Access", "[Space][Var]") {
{
    const auto src = R"(
x = 5;

match 1 {
    x => {
        ::x = 10;
    };
};

__builtin_print(x);


)";

    REQUIRE(pie::test::run(src) == "10");
}
}


TEST_CASE("Matching Against Primitives", "[Unpack][Match]") {
{
    const auto src = R"(
list = {1, 2, 3, 4, 5, 6, 7};
match list {
    {a, ...b: ...Any, c: Int} => __builtin_print(b);
};
)";

    REQUIRE(pie::test::run(src) == "2, 3, 4, 5, 6");
}
{
    const auto src = R"(
list = {1, 2, 3, 4, 5, 6, 7};
match list {
    {a: String, ...b: ...Any, c: Int} => __builtin_print(b);
};
)";

    REQUIRE_THROWS(pie::test::run(src));
}
{
    const auto src = R"(
list = {"",1, 2, 3, 4, 5, 6, 7};
match list {
    {a: String, ...b: ...Any, c: Int} => __builtin_print(b);
};
)";

    REQUIRE(pie::test::run(src) == "1, 2, 3, 4, 5, 6");
}
}


TEST_CASE("Single Line Match (no name)", "[Unpack]") {
{
    const auto src = R"(
Human = class {
    name = "";
    age = 0;
};

{name, = 5} = Human("", 5);
)";

    REQUIRE_NOTHROW(pie::test::run(src));
}
{
    const auto src = R"(
Human = class {
    name = "";
    age = 0;
};

{name, = 4} = Human("", 5);
)";

    REQUIRE_THROWS(pie::test::run(src));
}
}


TEST_CASE("Single Line Match 2", "[Unpack]") {
{
    const auto src = R"(
Human = class {
    name = "";
    age = 0;
    child = 0;
};

getHuman = () => Human("Pie", 9, Human("cake", 1));



lessThan10 = (n) => __builtin_lt(n, 10);
{name: String, age: lessThan10}: Human = 5 = getHuman();
)";

    REQUIRE_NOTHROW(pie::test::run(src));
}
{
    const auto src = R"(
Human = class {
    name = "";
    age = 0;
    child = 0;
};

getHuman = () => Human("Pie", 11, Human("cake", 1));



lessThan10 = (n) => __builtin_lt(n, 10);
{name: String, age: lessThan10}: Human = 5 = getHuman();
)";

    REQUIRE_THROWS_AS(pie::test::run(src), pie::except::TypeMismatch);
}
}


TEST_CASE("Single Line Match 1", "[Unpack]") {
{
    const auto src = R"(
Human = class {
    name = "";
    age = 0;
    child = 0;
};

getHuman = () => Human("Pie", 9, Human("cake", 1));


match getHuman() {
    {parent_name: String, : Int, {child_name = "cake", = 1}: Human}: Human => {
        __builtin_print("{parent_name} is cake's parent!");
    };
};
)";

    REQUIRE(pie::test::run(src) == "Pie is cake's parent!");
}
{
    const auto src = R"(
Human = class {
    name = "";
    age = 0;
    child = 0;
};

getHuman = () => Human("Pie", 9, Human("cake", 1));


match getHuman() {
    {parent_name: Int, : Int, {child_name = "cake", = 1}: Human}: Human => {
        __builtin_print("{parent_name} is cake's parent!");
    };
};
)";

    // Not a type error, but a match error (no case matched)
    REQUIRE_THROWS(pie::test::run(src));
}
{
    const auto src = R"(
Human = class {
    name = "";
    age = 0;
    child = 0;
};

getHuman = () => Human("Pie", 9, Human("cake", 1));


match getHuman() {
    {parent_name: String, : Int = 1, {child_name = "cake", = 1}: Human}: Human => {
        __builtin_print("{parent_name} is cake's parent!");
    };
};
)";

    REQUIRE_THROWS(pie::test::run(src));
}
}


TEST_CASE("Invalid Single Line Match 1", "[Unpack]") {
{
    const auto src = R"(
{a, b, c, d, ...x = 5} = {1, 2, 3, 4, 5};
)";

    REQUIRE_THROWS(pie::test::run(src));
}
{
    const auto src = R"(
{a, b, c, d, ...x = 5} = {1, 2, 3, 4, 5, 6};
)";

    REQUIRE_THROWS(pie::test::run(src));
}
}


TEST_CASE("Typed Unpackments", "[Unpack][Type]") {
{
    const auto src = R"(
Cat = class {
    name = "Cake";
    age  =  3;
};


{a, b}: Cat = Cat();
__builtin_print(b, a);
)";

    REQUIRE(pie::test::run(src) == R"(3 Cake)");
}
{
    const auto src = R"(
Cat = class {
    name = "Cake";
    age  =  3;
};



{a, b}: Cat = {1, 2};
__builtin_print(b, a);
)";

    REQUIRE_THROWS_AS(pie::test::run(src), pie::except::TypeMismatch);
}
}


TEST_CASE("Unpackmeters", "[Unpack]") {
{
    const auto src = R"(
Cat = class {
    name = "Cake";
    age  =  3;
};

func = ({meow, gurrr}) => {
    __builtin_print("meow is", meow);
};

func(Cat());
func({1, 2});
)";

    REQUIRE(pie::test::run(src) == R"(meow is Cake
meow is 1)");
}
{
    const auto src = R"(
Cat = class {
    name = "Cake";
    age  =  3;
};

func = ({meow, gurrr}: Cat) => {
    __builtin_print("meow is", meow);
};

func(Cat());
)";

    REQUIRE(pie::test::run(src) == R"(meow is Cake)");
}
{
    const auto src = R"(
Cat = class {
    name = "Cake";
    age  =  3;
};

func = ({meow, gurrr}: Cat) => {
    __builtin_print("meow is", meow);
};

func({1, 2});
)";

    REQUIRE_THROWS_AS(pie::test::run(src), pie::except::TypeMismatch);
}
{
    const auto src = R"(
func = ({first, second, ...mid, last}) => __builtin_print(second, last, mid, first);
func({1, 2, 3, 4, 5, 6, 7, 8, 9});
)";

    REQUIRE(pie::test::run(src) == R"(2 9 3, 4, 5, 6, 7, 8 1)");
}
}



TEST_CASE("Invalid toString()", "[Class][Object][Func]") {
{
    const auto src = R"(
Human = class {
    name = "";
    age = 0;

    toString = () => 0;
};

__builtin_print(Human("Ali", 3));
)";

    REQUIRE_THROWS(pie::test::run(src));
}
}


TEST_CASE("toString() method", "[Class][Object][Func]") {
{
    const auto src = R"(
Human = class {
    name = "";
    age = 0;
};

__builtin_print(Human("Ali", 3));
)";

    REQUIRE(pie::test::run(src) == R"(Object {
    name = "Ali";
    age = 3;
})");
}
{
    const auto src = R"(
Human = class {
    name = "";
    age = 0;

    toString = () => "{name} is {age} years old!";
};

__builtin_print(Human("Ali", 3));
__builtin_print(__builtin_to_string(Human("Ali", 3)));
)";

    REQUIRE(pie::test::run(src) == "Ali is 3 years old!\nAli is 3 years old!");
}
}


TEST_CASE("Stack Overflow Issue.", "[BugFix]") {
{
    const auto src = R"(
space Extended {
  space Types {

    generic: Type = class {
      object: Any = "";
      toString = () => object.value;
    };

    string: Type = class {
      value: String = "";
      metadata: Any = "";

      init = () => self.metadata = generic(self);

      length = (): Int => __builtin_len(value);
      add  = (str) => __builtin_concat(self.value, str); .: returns a new value.
      add! = (str) => self.value = self.add(str); .: changes the value itself and returns it.
      empty? = (): Bool => __builtin_lt(self.length(), 1);

      __builtin_stringify = () => "I'm a string!";
    };

  };

  space Utils {
    print = (arg) => __builtin_print(arg.__builtin_stringify());
  };
};

String: Type = Extended::Types::string;

infix + = (a: String, b: String) => String(__builtin_concat(a.value, b.value));

s = String("Hello World");
s.init();
f = String("Goodbye World");
__builtin_print(s.length());
__builtin_print(s.add(", pie."));
__builtin_print(s.value);
__builtin_print(s.add!(", pie."));
__builtin_print(s.value);
n = s + f;
__builtin_print(n.value);
__builtin_print(s.empty?());


)";

    REQUIRE_NOTHROW(pie::test::run(src));
}
}



TEST_CASE("Class Member Inspection", "[Class][Builtin]") {
{
    const auto src = R"(
    Human = class {
        name = "";
        age = 0;
    };

    Named = class { name = ""; };


__builtin_print(__builtin_object_has(Human(), "name"));
__builtin_print(__builtin_object_has(Human(), "age"));

)";

    REQUIRE(pie::test::run(src) == "true\ntrue");
}
{
    const auto src = R"(
    Human = class {
        name = "";
        age = 0;
    };

    Named = class { name = ""; };


__builtin_print(__builtin_object_has(Named(), "name"));
__builtin_print(__builtin_object_has(Named(), "age"));

)";

    REQUIRE(pie::test::run(src) == "true\nfalse");
}
}


TEST_CASE("Weird Namespace Bug", "[BugFix]") {
{
    const auto src = R"(
    space outer {
        C1 = class { };
        C2 = class { };
    };

    space outer {
        CLASS = class {
            x = outer::C1 = outer::C2();
        };
    };

    outer::CLASS();
)";

    REQUIRE_NOTHROW(pie::test::run(src));
}
}


TEST_CASE("Builtin Function Type", "[Type]") {
{
    const auto src = R"(
BF = __builtin_type(__builtin_print);
x: BF = __builtin_print;
x: BF = __builtin_add;
)";

    REQUIRE_NOTHROW(pie::test::run(src));
}
{
    const auto src = R"(
    BF = __builtin_type(__builtin_print);
    x: BF = 1;
)";

    REQUIRE_THROWS_AS(pie::test::run(src), pie::except::TypeMismatch);
}
}


TEST_CASE("Multiple Expression FString", "[FString]") {
{
    const auto src = R"(
name = "piee";
cake = "cake";

__builtin_print("B{name}C B{name}C B{name}C");
__builtin_print("B{name}{cake}C B{name}C");
__builtin_print("B{name}{cake}C B{name}{cake}C");
__builtin_print("B{name}{cake}C B{name}{cake}C B{name}{cake}C");
)";

    REQUIRE(pie::test::run(src) == R"(BpieeC BpieeC BpieeC
BpieecakeC BpieeC
BpieecakeC BpieecakeC
BpieecakeC BpieecakeC BpieecakeC)");
}
{
    const auto src = R"(
    __builtin_print("1{2}3");
)";

    REQUIRE(pie::test::run(src) == "123");
}
}


TEST_CASE("Nameless Pack inside Unpackment", "[Unpack]") {
{
    const auto src = R"(
    {one, ..., end} = {1, 2, 3, 4};
    __builtin_print(one, end);
)";

    REQUIRE(pie::test::run(src) == "1 4");
}
{
    const auto src = R"(
    {one, ..., end} = {1, 4};
    __builtin_print(one, end);
)";

    REQUIRE(pie::test::run(src) == "1 4");
}
}


TEST_CASE("Empty Pack inside Unpackment", "[Unpack]") {
{
    const auto src = R"(
    {one, ...mid, end} = {1, 4};
    __builtin_print(one, end);
)";

    REQUIRE(pie::test::run(src) == "1 4");
}
}


TEST_CASE("Expansions inside lists", "[List]") {
{
    const auto src = R"(

makeList =
    (...args1) =>
        (...args2) =>
            (...args3) =>
                { args1..., args2..., args3... };


__builtin_print(makeList(1, 2, 3)(4, 5, 6)(7, 8, 9));

)";

    REQUIRE(pie::test::run(src) == "{1, 2, 3, 4, 5, 6, 7, 8, 9}");
}
}



TEST_CASE("Invalid Unpackment", "[Unpack]") {
{
    const auto src = R"({i, e} =  true;)";

    REQUIRE_THROWS(pie::test::run(src));
}
}



TEST_CASE("Expansion In Union", "[Variadic][Union][Type]") {

{
    const auto src = R"(

makeUnion = (...types) => union { types...; };

Int = 1;
U = makeUnion(Int, String, Bool, class { name = ""; });
__builtin_print(U);

x: U = 1;
x: U = "hey";
x: U = true;
x: U = class { name = ".."; }("Yo");

)";

    REQUIRE(pie::test::run(src) ==
R"(union {
    1;
    String;
    Bool;
    class {
        name: Any = "";
    };
})");
}

// nested union case
{
    const auto src = R"(

makeUnion = (...types) => union { types...; };

Int = 1;
U = makeUnion(Int, String, Bool, class { name = ""; });

x: U = 2;

)";

    REQUIRE_THROWS_AS(pie::test::run(src), pie::except::TypeMismatch);
}

}



TEST_CASE("Subtyping through Union", "[Type][Union]") {

{
    const auto src = R"(

Human = class {
    name = "";
    age  =  0;
};

Named = class { name = ""; };

U = union { Named; Int; };

h = Human("meow");

x: U = h;
__builtin_print(x);

x.name = "catsu";

__builtin_print(h.name);

)";

    REQUIRE(pie::test::run(src) == R"(Object {
    name = "meow";
}
catsu)");
}

// nested union case
{
    const auto src = R"(

Human = class {
    name = "";
    age  =  0;
};

Named = class { name = ""; };

U = union { Int; union { Named; }; };

h = Human("meow");

x: U = h;
__builtin_print(x);

x.name = "catsu";

__builtin_print(h.name);

)";

    REQUIRE(pie::test::run(src) == R"(Object {
    name = "meow";
}
catsu)");
}

}


TEST_CASE("Dual Seperated Fold Expressions", "[Fold]") {

{
    const auto src = R"(

infix + = (a, b) => __builtin_add(a, b);
infix - = (a, b) => __builtin_sub(a, b);

func = (...args) => (args + ... - 1);
__builtin_print(func(1, 2, 3, 4));

)";

    REQUIRE(pie::test::run(src) == R"(7)");
}

}



TEST_CASE("Dynamic Lookup in Syntax Expressions", "[Syntax]") {

{
    const auto src = R"(
infix + = (a, b) => __builtin_add(a, b);

x: Syntax = `1 + a`;

a = 5;
__builtin_print(__builtin_eval(x));
)";

    REQUIRE(pie::test::run(src) == R"(6)");
}

{
    const auto src = R"(
infix + = (a, b) => __builtin_add(a, b);

x: Syntax = `1 + a`;

a = 5;
1 = 10;
__builtin_print(__builtin_eval(x));
)";

    REQUIRE(pie::test::run(src) == R"(15)");
}

{
    const auto src = R"(
infix + = (a, b) => __builtin_add(a, b);

x: Syntax = `1 + a`;

a = 5;
1 + a = 22;
1 = 10;
__builtin_print(__builtin_eval(x));
)";

    REQUIRE(pie::test::run(src) == R"(22)");
}

{
    const auto src = R"(
infix + = (a, b) => __builtin_add(a, b);

x: Syntax = `1 + a`;

__builtin_print(__builtin_eval(x));
)";

    REQUIRE_THROWS(pie::test::run(src));
}

}



TEST_CASE("Operator Defer (Defer with Depth)", "[Defer]") {

{
    const auto src = R"(


prefix(!) defer = (`expr`) => __builtin_defer(__builtin_eval(expr), 1);

func = () => {
    defer __builtin_print("first");
    defer {
        __builtin_print("second");
        __builtin_print("third");
    };
};

func();


)";

    REQUIRE(pie::test::run(src) == R"(second
third
first)");
}

}



TEST_CASE("Loop Defer", "[Defer]") {

{
    const auto src = R"(

    loop 3 {
        __builtin_defer(__builtin_print("first"));
        __builtin_print("zero");
        break "";
        __builtin_defer(__builtin_print("third"));
    };

)";

    REQUIRE(pie::test::run(src) == R"(zero
first)");
}

}


TEST_CASE("Global Defer", "[Defer]") {

{
    const auto src = R"(

    __builtin_defer(__builtin_print("first"));
    __builtin_defer({
        __builtin_print("second");
        __builtin_print("third");
    });

)";

    REQUIRE(pie::test::run(src) == R"(second
third
first)");
}

}


TEST_CASE("Defer", "[Defer]") {

{
    const auto src = R"(

    func = () => {
        __builtin_defer(__builtin_print("first"));
        __builtin_defer({
            __builtin_print("second");
            __builtin_print("third");
        });
    };

    func();


)";

    REQUIRE(pie::test::run(src) == R"(second
third
first)");
}

}



TEST_CASE("Invalid Mixfix Operator", "[Operator]") {

{
    const auto src = R"(

mixfix(LOW +) : five six seven = (_) => "WHAT!";
ten six six seven;

)";

    REQUIRE_THROWS(pie::test::run(src));
}

}



TEST_CASE("Nested F Strings", "[FString]") {

{
    const auto src = R"(

__builtin_print("Hello, { "this is a nested fstring { "look! {"nested"}" }" }!");

)";

    REQUIRE(pie::test::run(src) == R"(Hello, this is a nested fstring look! nested!)");
}

}


TEST_CASE("F Strings", "[FString]") {

{
    const auto src = R"(

name = "Pie";
__builtin_print("Hello, {name}!");

)";

    REQUIRE(pie::test::run(src) == R"(Hello, Pie!)");
}

{
    const auto src = R"(

infix + = (s1, s2) => __builtin_concat(s1, s2);
str = "!{"yes" + "no"}..";
__builtin_print("{str}");

)";

    REQUIRE(pie::test::run(src) == R"(!yesno..)");
}

}



TEST_CASE("Recursive Operators", "[Operator]") {

    {
    const auto src = R"(
prefix ! = (x) =>
    __builtin_conditional(
        __builtin_gt(x, 0),
        {
            __builtin_print(x);
            ! __builtin_sub(x, 1);
        },
        0
    );

! 5;
)";

    REQUIRE(pie::test::run(src) == R"(5
4
3
2
1)");
}

{
    const auto src = R"(
infix + = (x, _) =>
    __builtin_conditional(
        __builtin_gt(x, 0),
        {
            __builtin_print(x);
            __builtin_sub(x, 1) + _;
        },
        0
    );

5 + 0;
)";

    REQUIRE(pie::test::run(src) == R"(5
4
3
2
1)");
}

{
    const auto src = R"(
suffix ! = (x) =>
    __builtin_conditional(
        __builtin_gt(x, 0),
        {
            __builtin_print(x);
            __builtin_sub(x, 1) !;
        },
        0
    );

5 !;
)";

    REQUIRE(pie::test::run(src) == R"(5
4
3
2
1)");
}

{
    const auto src = R"(
exfix !:! = (x) =>
    __builtin_conditional(
        __builtin_gt(x, 0),
        {
            __builtin_print(x);
            ! __builtin_sub(x, 1) !;
        },
        0
    );

! 5 !;
)";

    REQUIRE(pie::test::run(src) == R"(5
4
3
2
1)");
}

{
    const auto src = R"(
mixfix(LOW +) : do : : = (a, b, c) =>
    __builtin_conditional(
        __builtin_gt(a, 0),
        {
            __builtin_print(a);
            __builtin_sub(a, 1) do b c;
        },
        0
    );

5 do 0 0;
)";

    REQUIRE(pie::test::run(src) == R"(5
4
3
2
1)");
}

}




TEST_CASE("Division by 0") {
{
    const auto src = R"(
__builtin_div(1, 0);
)";

    REQUIRE_THROWS(pie::test::run(src));
}
}



TEST_CASE("Implicit Syntax Params", "[Func][Syntax]") {
{
    const auto src = R"(
mixfix(LOW +) : ? : else : =
    (cond, `thn`, `els`) =>
        __builtin_eval(
            __builtin_conditional(cond, thn, els)
        );


__builtin_eq(1, 0) ? __builtin_print("yes") else __builtin_print("no");
__builtin_eq(1, 1) ? __builtin_print("yes") else __builtin_print("no");

)";

    REQUIRE(pie::test::run(src) == "no\nyes");
}
}



TEST_CASE("Syntax Operators!", "[Operator][Syntax]") {

{
    const auto src = R"(
infix + = (a, b) => __builtin_add(a, b);

prefix(LOW +) log = (`expr`) => {
    __builtin_print("Logging:", expr);
    __builtin_eval(expr);
};

x = log 1 + 2;

__builtin_print(x);
)";

    REQUIRE(pie::test::run(src) == R"(Logging: `(1 + 2)`
3)");
}

{
    const auto src = R"(
infix + = (a, b) => __builtin_add(a, b);

prefix(LOW +) log = (expr: Int) => {
    __builtin_print("Logging:", expr);
    expr;
};

x = log 1 + 2;

__builtin_print(x);
)";

    REQUIRE(pie::test::run(src) == R"(Logging: 3
3)");
}

{
    const auto src = R"(
infix + = (a, b) => __builtin_add(a, b);

prefix(LOW +) log = (`expr`) => {
    __builtin_print("Logging:", expr);
    __builtin_eval(expr);
};

prefix(LOW +) log = (expr: Int) => {
    __builtin_print("Logging:", expr);
    expr;
};

x = log 1 + 2;

__builtin_print(x);
)";

    REQUIRE_THROWS(pie::test::run(src));
}

}



TEST_CASE("Assigning Namespaces to Improper Names!", "[Func]") {
{
    const auto src = R"(
1 = space x {
    "meow";
    "woof!";
};

__builtin_print(1);
)";

    REQUIRE(pie::test::run(src) == "woof!");
}
}



TEST_CASE("Not IILE", "[Func]") {
    const auto src1 = R"(
    () => __builtin_print("World!");
)";

    REQUIRE(pie::test::run(src1) == "");


    const auto src2 = R"(
    () => (__builtin_print)("World!");
)";

    REQUIRE(pie::test::run(src2) == "");


    const auto src3 = R"(
    () => ({__builtin_print;})("World!");
)";

    REQUIRE(pie::test::run(src3) == "");


    const auto src4 = R"(
    (() => __builtin_print)("Hellope!");
)";

    REQUIRE_THROWS(pie::test::run(src4));
}



TEST_CASE("IILEs", "[Func]") {
    const auto src1 = R"(
() => {
    __builtin_print("Hello!");
    __builtin_print("World!");
}();
)";

    REQUIRE(pie::test::run(src1) == "Hello!\nWorld!");
}



TEST_CASE("Qualified Names As Type Names in Match Expression", "[Match][Space]") {
    const auto src1 = R"(

space std {
    Some = class { data = 0; };
    None = "Some Sentinal Value";
    Result = union { Some; None; };
};

divide = (n, m) => __builtin_conditional(
        __builtin_eq(m, 0),
        std::None,
        std::Some(__builtin_div(n, m))
    );

a = 1.0;
b = 2;

match divide(a, b) {
    {value}: std::Some => __builtin_print(a, "/", b, " = ", value, sep = "");
    = std::None      => __builtin_print("Cannot divide by zero!!");
};


)";

    REQUIRE_NOTHROW(pie::test::run(src1));
}




TEST_CASE("Guarded Map and List Comprehensions", "[Comp]") {
    const auto src1 = R"(
isEven = (n) => __builtin_eq(__builtin_mod(n, 2), 0);

l = { loop i: 10, __builtin_not(isEven(i)) => i };
m = { loop i: 10, isEven(i) => i: __builtin_mul(i, 2) };

__builtin_print(l);

when = (cond, expr: Syntax) =>
    __builtin_conditional(cond, __builtin_eval(expr), 0);

loop key : 10 {
    when(__builtin_not(isEven(key)), `continue`);

    value = __builtin_get(m, key);
    __builtin_print(key, ": ", value, sep = "");
};

)";

    REQUIRE(pie::test::run(src1) == R"({1, 3, 5, 7, 9}
0: 0
2: 4
4: 8
6: 12
8: 16)");
}


TEST_CASE("Map and List Comprehensions", "[Comp]") {
    const auto src1 = R"(
l = { loop i: 10 => i };
m = { loop i: 10 => i: __builtin_mul(i, 2) };

__builtin_print(l);

loop key : 10 {
    value = __builtin_get(m, key);
    __builtin_print(key, ": ", value, sep = "");
};

)";

    REQUIRE(pie::test::run(src1) == R"({0, 1, 2, 3, 4, 5, 6, 7, 8, 9}
0: 0
1: 2
2: 4
3: 6
4: 8
5: 10
6: 12
7: 14
8: 16
9: 18)");
}



TEST_CASE("Loop Expression Used As NOT A Statement", "[Loop]") {
    const auto src1 = R"(
x = {loop i: {
    __builtin_print("hello");
    __builtin_conditional(__builtin_eq(i, 2), break "done", 0);
}};

__builtin_print(x);
)";

    REQUIRE(pie::test::run(src1) == "hello\nhello\nhello\n{done}");
}




// TEST_CASE("Chained Unpackment!", "[Unpack]") {
//     const auto src1 = R"(
// print = __builtin_print;


// {...w: Int = 5, end}    = 
// {x: a, y: {...b}, z: c} =
// {1, 2.5, 3}             =
// {"one", {"two", "two and a half"}, "three", "four", "five", "six"};


// print((w: Int = 5));
// print(end);

// print(1);
// print(2.5);
// print(3);

// print(x, a);
// print(y, b);
// print(z, c);

// )";

//     REQUIRE(pie::test::run(src1) == R"(one, {two, two and a half}, three, four, five
// six
// one
// {two, two and a half}
// three
// 0 one
// 1 two, two and a half
// 2 three)");
// }



TEST_CASE("Chained Unpackment!", "[Unpack]") {
    const auto src1 = R"(
print = __builtin_print;


{...w, end}         = 
{a, {...b}, c, ...} =
{1, 2.5, 3, ...}    =
{"one", {"two", "two and a half"}, "three", "four", "five", "six"};


print(w);
print(end);

print(1);
print(2.5);
print(3);

print(a);
print(b);
print(c);

)";

    REQUIRE(pie::test::run(src1) == R"(one, {two, two and a half}, three, four, five
six
one
{two, two and a half}
three
one
two, two and a half
three)");
}



TEST_CASE("Unpackment Reassignments!", "[Unpack]") {
    const auto src1 = R"(
infix + = (_, _) => _; .: I just need it to parse

Human = class {
    name = "";
    age = 0;
    human = 0;
};

me = Human("Ali", 24, Human("Meow", 23, Human("Pie", 3)));

space x {
    name = "haha";
};

another_human = Human();


{x::name, 1 + 5, {name2, another_human.age, {...2 + 2, _}}} = me;


__builtin_print(x::name, another_human.age, 1 + 5, 2 + 2);
)";

    REQUIRE(pie::test::run(src1) == "Ali 23 24 Pie, 3");
}


TEST_CASE("Sub Typing a Member Variable", "[Class][Type]") {
    const auto src1 = R"(
Named = class { name = ""; };
Human = class {
    name = "";
    age = 0;
};


C = class {
    n: Named = Named("named");
};

c = C();
__builtin_print(c.n);
h = Human("Ali", 20);
c.n = h;
__builtin_print(c.n);
c.n.name = "meow";
__builtin_print(h);
)";

    REQUIRE(pie::test::run(src1) == R"(Object {
    name = "named";
}
Object {
    name = "Ali";
}
Object {
    name = "meow";
    age = 20;
})");
}




TEST_CASE("Unpackment", "[Unpack]") {
    const auto src1 = R"(
a = 10;
c: Int = 20;

Human = class {
    name = "";
    age = 0;
    height = 100;
    weight = 50;

    p = () => __builtin_print(name, ":", age);
};


h = Human("Moew", 33, 57, 32);
{z} = h;
__builtin_print(z);

{
    1;

    {n, a, h, w} := h;

    __builtin_print(n, a, h, w);
};

__builtin_print(a, h.age);

{
    {x, y, a} = Human("", 0, 50);
};

__builtin_print(a);
)";

    REQUIRE(pie::test::run(src1) == R"(Moew
Moew 33 57 32
10 33
50)");
}




TEST_CASE("Exprs (improper names) as Members", "[Class]") {
    const auto src1 = R"(
x = 1;
C = class {
    x = 2;

    10 = 20;

    f = () => {
        x = 5;
    };

    p = () => __builtin_print(x, 10);
};


c = C();

__builtin_print(x);
c.p();
c.f();
c.p();
__builtin_print(x);
)";

    REQUIRE(pie::test::run(src1) == R"(1
2 20
5 20
1)");
}



TEST_CASE("Dylib & FFI Calls with Pointers!", "[FFI][DYLIB]") {
    const auto src1 = R"(
V = __builtin_ffi_type_void();
I = __builtin_ffi_type_int();
S = __builtin_ffi_type_struct();

CIF = class {
    __param_types = {};
    __return_type = V;
};

S1 = class {
    x = 0;
    __types = {I};
};

S2 = class {
    a = 0;
    n = S1();
    __types = {I, S};
};

getS2_cif = CIF({}, S2());

dylib = __builtin_dlopen("Tests/dylib");

getS2_handle = __builtin_dlsym(dylib, "getS2");


result = __builtin_ffi_call(getS2_handle, getS2_cif);

__builtin_print(result.a);
__builtin_print(result.n.x);
)";

    REQUIRE(pie::test::run(src1) == "1\n2");


    const auto src2 = R"(
V = __builtin_ffi_type_void();
I = __builtin_ffi_type_int();
S = __builtin_ffi_type_struct();
P = __builtin_ffi_type_pointer();

CIF = class {
    __param_types = {};
    __return_type = V;
};

S1 = class {
    x = 0;
    __types = {I};
};

S2 = class {
    a = 0;
    n = S1();
    __types = {I, S};
};


modify_cif = CIF({S});
modifyS1_cif = CIF({P});

dylib = __builtin_dlopen("Tests/dylib");

modifyS1_handle    = __builtin_dlsym(dylib, "modifyS1"   );
modifyS1Ref_handle = __builtin_dlsym(dylib, "modifyS1Ref");
modifyS1Ptr_handle = __builtin_dlsym(dylib, "modifyS1Ptr");


s = S1(7);
__builtin_print(s.x);
__builtin_ffi_call(modifyS1_handle, modify_cif, s);
__builtin_print(s.x);

s = S1(5);
__builtin_print(s.x);
__builtin_ffi_call(modifyS1Ref_handle, modifyS1_cif, s);
__builtin_print(s.x);

s = S1(3);
__builtin_print(s.x);
__builtin_ffi_call(modifyS1Ptr_handle, modifyS1_cif, s);
__builtin_print(s.x);
)";

    REQUIRE(pie::test::run(src2) == "7\n7\n5\n10\n3\n12");


    const auto src3 = R"(
V = __builtin_ffi_type_void();
C = __builtin_ffi_type_cstring();

CIF = class {
    __param_types = {};
    __return_type = V;
};


getStr_cif = CIF({}, C);

dylib = __builtin_dlopen("Tests/dylib");

getStr_handle = __builtin_dlsym(dylib, "getStr");


s = __builtin_ffi_call(getStr_handle, getStr_cif);

__builtin_print(s);
)";

    REQUIRE(pie::test::run(src3) == R"(Hello!)");


    const auto src4 = R"(
V = __builtin_ffi_type_void();
C = __builtin_ffi_type_cstring();

CIF = class {
    __param_types = {};
    __return_type = V;
};


printText_cif = CIF({C});

dylib = __builtin_dlopen("Tests/dylib");

printText_handle = __builtin_dlsym(dylib, "printText");


__builtin_ffi_call(printText_handle, printText_cif, "Meow :3");
)";

    REQUIRE(pie::test::run(src4) == R"(Meow :3)");
}



TEST_CASE("Walrus Operator with Fold Expression", "[Assign][Fold]") {
    const auto src1 = R"(
infix + = (a, b) => __builtin_add(a, b);

func = (...ints) => {
    x := (0 + ints + ...);

    __builtin_print(__builtin_decltype(x));
};

func();
)";

    REQUIRE(pie::test::run(src1) == R"(Int)");


    const auto src2 = R"(
infix + = (a, b) => __builtin_add(a, b);

func = (...ints) => {
    x := (0 + ints + ...);

    __builtin_print(__builtin_decltype(x));
};

func(1);
)";

    REQUIRE(pie::test::run(src2) == R"(Any)");
}


TEST_CASE("Walrus Operator (inferred assignment)", "[Assign]") {
    const auto src1 = R"(
x = 1;
y := 1;
__builtin_print(__builtin_decltype(x));
__builtin_print(__builtin_decltype(y));
)";

    REQUIRE(pie::test::run(src1) == R"(Any
Int)");


    const auto src2 = R"(
func = (): union { Int; String; } => "hi";

y := func();

__builtin_print(__builtin_type(y));
__builtin_print(__builtin_decltype(y));
)";

    REQUIRE(pie::test::run(src2) == R"(String
union {
    Int;
    String;
})");


    const auto src3 = R"(
infix(+) add1 = (a, b): Int => __builtin_add(a, b);
infix(+) add2 = (a, b) => __builtin_add(a, b);

a := 1 add1 2;
b := 1 add2 2;
__builtin_print(__builtin_decltype(a));
__builtin_print(__builtin_decltype(b));
)";

    REQUIRE(pie::test::run(src3) == R"(Int
Any)");
}


TEST_CASE("Assigning to Closures in Operators", "[Operator]") {
    const auto src1 = R"(
((a, b) => __builtin_add(a, b)) = "tf!";
__builtin_add(a, b) = "ok?";

infix + = (a, b) => __builtin_add(a, b);

__builtin_print(5 + 2);
__builtin_print((a, b) => __builtin_add(a, b));
)";

//     REQUIRE(pie::test::run(src1) == R"(ok?
// tf!)");

    REQUIRE_THROWS(pie::test::run(src1));
}



TEST_CASE("Prefix Operators as Parameters", "[Param]") {
    const auto src1 = R"(
prefix(!) not = (x) => __builtin_not(x);
f = (not true) => __builtin_print(not true);
f("meow");
)";

    REQUIRE(pie::test::run(src1) == "meow");
}



TEST_CASE("Dylib & FFI Calls!", "[FFI]") {
    const auto src1 = R"(
V = __builtin_ffi_type_void();

CIF = class {
    __param_types = {};
    __return_type = V;
};

void_cif = CIF();

dylib = __builtin_dlopen("Tests/dylib");

greet_handle = __builtin_dlsym(dylib, "greet");


__builtin_ffi_call(greet_handle, void_cif); .: prints "Hello, World!"
)";

    REQUIRE(pie::test::run(src1) == "Hello, World!");


    const auto src2 = R"(
I = __builtin_ffi_type_int();

CIF = class {
    __param_types = {};
    __return_type = 0;
};

dylib = __builtin_dlopen("Tests/dylib");

add_handle = __builtin_dlsym(dylib, "add");


add_cif = CIF({I, I}, I);

x = __builtin_ffi_call(add_handle, add_cif, 1, 2);
y = __builtin_ffi_call(add_handle, add_cif, 3, 4);

__builtin_print(x, y);
)";

    REQUIRE(pie::test::run(src2) == "3 7");


    const auto src3 = R"(
V = __builtin_ffi_type_void  ();
S = __builtin_ffi_type_struct();
I = __builtin_ffi_type_int   ();

dylib = __builtin_dlopen("Tests/dylib");

printS_handle = __builtin_dlsym(dylib, "printS2");


CIF = class {
    __param_types = {};
    __return_type = V;
};


printS_cif = CIF({S});


S1 = class {
    x = 0;

    __types = {I};
};

S2 = class {
    a = 0;
    n = S1();

    __types = {I, S};
};


__builtin_ffi_call(printS_handle, printS_cif, S2(1, S1(2)));
__builtin_ffi_call(printS_handle, printS_cif, S2(3, S1(4)));
)";

    REQUIRE(pie::test::run(src3) == R"(a: 1, Nested.x: 2
a: 3, Nested.x: 4)");
}



TEST_CASE("Accessing Unqualified Namespace Objects outside of Namesapce (via function call)", "[Space][Var]") {
    const auto src1 = R"(

space x {
    a = 1;

    printA = () => __builtin_print(a);
};

x::printA();
)";

    REQUIRE(pie::test::run(src1) == R"(1)");
}



TEST_CASE("Expansion Expression inside Constructor Call", "[Variadic][Class]") {
    const auto src1 = R"(
C = class {
    a = 0;
    b = 0;
    c = 0;
    d = a;
};


makeC = (...args) => C(args...);

c = makeC(1, 2);

__builtin_print(c);

)";

    REQUIRE(pie::test::run(src1) == R"(Object {
    a = 1;
    b = 2;
    c = 0;
    d = 1;
})");
}



TEST_CASE("Invalid Operators Import", "[Operator]") {
    const auto src1 = R"(
space std {
    mixfix(LOW +) if : : else : =
        (cond: Bool, thn, els) =>
            __builtin_conditional(cond, thn, els);
};


use std::if;
)";

    REQUIRE_THROWS(pie::test::run(src1));
}



TEST_CASE("Importing Mixfix With Prefix and Latter Operator Name", "[Operator]") {
    const auto src1 = R"(
space std {
    mixfix(LOW +) if : : else : =
        (cond: Bool, thn, els) =>
            __builtin_conditional(cond, thn, els);
};


use mixfix std::else;

print = __builtin_print;

if (false) 1 else 2;
)";

    REQUIRE_NOTHROW(pie::test::run(src1));

    const auto src2 = R"(
space std {
    mixfix(LOW +) if : : else : =
        (cond: Bool, thn, els) =>
            __builtin_conditional(cond, thn, els);
};


use mixfix std::if;

print = __builtin_print;

if (false) 1 else 2;
)";

    REQUIRE_NOTHROW(pie::test::run(src2));
}




TEST_CASE("Importing Operators Filter By Type", "[Operator]") {
    const auto src1 = R"(
import Tests::module;

use prefix std::-;

std::print(- 1);
)";

    REQUIRE(pie::test::run(src1) == "-1");

    const auto src2 = R"(
import Tests::module;

use infix std::-;

std::print(1 - 1);
)";

    REQUIRE(pie::test::run(src2) == "0");

    const auto src3 = R"(
import Tests::module;

use infix std::-;

std::print(- 1);
)";

    REQUIRE_THROWS(pie::test::run(src3));

    const auto src4 = R"(
import Tests::module;

use prefix std::-;

std::print(1 - 1);
)";

    REQUIRE_THROWS(pie::test::run(src4));
}



TEST_CASE("Importing All Operators", "[Operator]") {
    const auto src1 = R"(
import Tests::module;
use std::;

std::print(- 10);
std::print(1 + 2);
std::print("1" + "2");
std::print(3 - 4);
)";

    REQUIRE(pie::test::run(src1) == "-10\n3\n12\n-1");
}


TEST_CASE("Importing Operators Filter By Symbol", "[Operator]") {
    const auto src1 = R"(
import Tests::module;

use infix std::+;

std::print(1 + 2);
std::print("1" + "2");
)";

    REQUIRE(pie::test::run(src1) == "3\n12");


    const auto src2 = R"(
import Tests::module;
use infix std::+;

std::print(3 - 4);
)";

    REQUIRE_THROWS(pie::test::run(src2));
}



TEST_CASE("Unions in Collection Types", "[Type][List][Map]") {
    const auto src1 = R"(
Number = union { Int; Double; };

m: {Number: Bool} = {1: true, 1.2: false};
l: {Number} = {1, 2.3, 4, 5.6};
)";

    REQUIRE_NOTHROW(pie::test::run(src1));
}



TEST_CASE("Use Directives for Names Introduced in Use Declarations", "[Space][Use][Var]") {
    const auto src1 = R"(
print = __builtin_print;

space x {
    space detail {
        x = 1;
    };

    use detail::x;
};


use space x;

print(x);

)";

    REQUIRE(pie::test::run(src1) == "1");
}



// using static operators
// until further notice
// TEST_CASE("Dynamic...Operators", "[Operator][Overload]") {
//     const auto src1 = R"(
// print = __builtin_print;


// infix + = (a, b) => print("Any + Any");

// func = () => "" + "";
// func();

// infix + = (a: String, b: String) => print("String + String");

// func();
// )";

//     REQUIRE(pie::test::run(src1) == R"(Any + Any
// String + String)");
// }



TEST_CASE("Presistent Operators in Returned/Pulled Closures", "[Operator][Scope]") {
    const auto src1 = R"(
print = __builtin_print;


space lib {
    __C = class { };
    infix + = (a: __C, b: __C) => print("added __C");

    space provide {
        C = __C;
        doWork = (c1: C, c2: C) => c1 + c2;
    };
};


use space lib::provide;

a = C();
b = C();

doWork(a, b);
)";

    REQUIRE(pie::test::run(src1) == "added __C");
}




TEST_CASE("Lexical Scoping", "[Scope]") {
    const auto src1 = R"(
print = __builtin_print;

var = 1;

func = () => {
    inner = () => print(var);
    inner();

    var: Int = 2;

    inner();
    inner;
};


inner = func();
inner();

)";

    REQUIRE(pie::test::run(src1) == "1\n1\n1");
}




TEST_CASE("Namespaces and Imports", "[Space][Import]") {
    const auto src1 = R"(
print = __builtin_print;

space g {
    space sheesh {
        import Tests::module;
    };
};

space wow {
    use space g::sheesh::testing;
};

use wow::x;
x = 10;

print(g::sheesh::testing::x);
print(wow::x);
)";

    REQUIRE(pie::test::run(src1) == R"(10
10)");



    const auto src2 = R"(
print = __builtin_print;

space g {
    space sheesh {
        import Tests::module;
    };
};

space wow {
    use space g::sheesh::testing;
};


space ok {
    use space g::sheesh;
};

g::sheesh::testing::x = 5;

print(g::sheesh::testing::x);
print(wow::x);
print(ok::testing::x);
)";

    REQUIRE(pie::test::run(src2) == R"(5
5
5)");
}



TEST_CASE("Scoped Namespaces", "[Space]") {
    const auto src1 = R"(
{
    space wow {
        x = 1;
    };
};

wow::x;
)";

    REQUIRE_THROWS(pie::test::run(src1));
}


TEST_CASE("Valid vs Invalid use space directive", "[Space]") {
    const auto src1 = R"(
print = __builtin_print;

space interesting {

    space mayo { x = 2; };

    fuck = 1;
};

space wow { use space interesting; };

print(interesting::mayo::x);
print(wow::fuck);
print(wow::mayo::x);
)";

    REQUIRE(pie::test::run(src1) == R"(2
1
2)");


    const auto src2 = R"(
print = __builtin_print;

space interesting { fuck = 1; };

space wow { use space interesting; };

print(mayo::x);
)";

    REQUIRE_THROWS(pie::test::run(src2));
}



TEST_CASE("Names Inside Scopes in Namespaces", "[Var][Space]") {
    const auto src1 = R"(
print = __builtin_print;


space ns {
    infix(+) add = (a, n) => __builtin_add(a, n);

    x = 1;
    y = 2;

    space nested {
        a = 3;
        b = 4;
    };
};

print(ns::nested::a);

)";

    REQUIRE(pie::test::run(src1) == R"(3)");
}



TEST_CASE("Different Prefix/Infix Operators", "[Operator]") {
    const auto src1 = R"(
print = __builtin_print;

prefix - = (a)    => __builtin_neg(a);
infix  - = (a, b) => __builtin_sub(a, b);


print(- - - 2 - - - - - - 5);

)";

    REQUIRE(pie::test::run(src1) == R"(3)");


    const auto src2 = R"(
exfix [ : ] = (a)    => __builtin_print("exfix");
suffix  ] = (a) => __builtin_print("suffix");
)";

    REQUIRE_THROWS(pie::test::run(src2));


    const auto src3 = R"(
print = __builtin_print;

prefix - = (x)    => __builtin_neg(x);
infix  - = (a, b) => __builtin_sub(a, b);

infix < = (a, b) => __builtin_lt(a, b);

exfix | : | = (x) => __builtin_conditional(x < 0, - x, x);


print(| 1 |);
print(| - 1 - 5 |);
)";

    REQUIRE(pie::test::run(src3) == "1\n6");
}



TEST_CASE("Assigned Operators", "[Operator]") {
    const auto src1 = R"(
(infix + = (a, b) => __builtin_add(a, b)) = 5;
__builtin_print(infix + = (a, b) => __builtin_add(a, b));
)";

    REQUIRE(pie::test::run(src1) == R"(5)");


    const auto src2 = R"(
(infix + = (a, b) => __builtin_add(a, b)) = 5;
infix + = (a, b) => __builtin_add(a, b);

1 + 2;
)";

    REQUIRE_THROWS(pie::test::run(src2));
}




TEST_CASE("Scoped Operators", "[Operator]") {
    const auto src1 = R"(
{
    infix + = (a, b) => __builtin_add(a, b);
    __builtin_print(1 + 2);
};
)";

    REQUIRE(pie::test::run(src1) == R"(3)");


    const auto src2 = R"(
{
    infix + = (a, b) => __builtin_add(a, b);
};
1 + 2;
)";

    REQUIRE_THROWS(pie::test::run(src2));
}




TEST_CASE("Shaw's Test", "[Var]") {
    const auto src1 = R"(
print = __builtin_print;

infix + = (a, b) => __builtin_add(a, b);
infix - = (a, b) => __builtin_sub(a, b);

infix > = (a, b) => __builtin_gt(a, b);
infix < = (a, b) => __builtin_lt(a, b);


xact = (f, g, r) => __builtin_conditional(
    g.k,
    {
        g.k = f();
        __builtin_conditional(r > 0, xact(f, g, r - 1), "");
    },
    ""
);

act = (f) => {
  xact(f, class{ k = true; }(), 5);
};

while = (c, f) => {
    act(() => __builtin_conditional(c(), { f(); true; }, false));
};


main = () => {
    x = "meow";
    x = 0;
    while(() => x < 10, () => {
        x = x + 1;
        print(x);
    });
};

main();
)";

    REQUIRE(pie::test::run(src1) == R"(1
2
3
4
5
6)");



    const auto src2 = R"(

print = __builtin_print;

infix + = (a, b) => __builtin_add(a, b);
infix - = (a, b) => __builtin_sub(a, b);

infix > = (a, b) => __builtin_gt(a, b);
infix < = (a, b) => __builtin_lt(a, b);


xact = (f, g, r) => __builtin_conditional(
    g.k,
    {
        g.k = f();
        __builtin_conditional(r > 0, xact(f, g, r - 1), "");
    },
    ""
);

act = (f) => {
  xact(f, class{ k = true; }(), 5);
};

while = (c, f) => {
    act(() => {
        __builtin_conditional(c(), { f(); true; }, false);
    });
};



x = 0;
while(() => x < 10, () => {
    x = x + 1;
    print(x);
});
)";

    REQUIRE(pie::test::run(src2) == R"(1
2
3
4
5
6)");
}





TEST_CASE("Shadowing Loop Variables", "[Loop][Var]") {
    const auto src1 = R"(
loop i : 5 {
    loop i : 3 {
        __builtin_print(i);
    };
    __builtin_print(i);
};
)";

    REQUIRE(pie::test::run(src1) == R"(0
1
2
0
0
1
2
1
0
1
2
2
0
1
2
3
0
1
2
4)");
}


TEST_CASE("Nested Loops", "[Loop]") {
    const auto src1 = R"(
loop i : 5 {
    x = loop e : 3 {
        __builtin_conditional(
            __builtin_eq(e, 2), break "broken", __builtin_print(i)
        );
    };
    __builtin_conditional(
        __builtin_eq(i, 3), continue, 0
    );

    __builtin_print(x);
};
)";

    REQUIRE(pie::test::run(src1) == R"(0
0
broken
1
1
broken
2
2
broken
3
3
4
4
broken)");
}



TEST_CASE("Break 1", "[Loop]") {
    const auto src1 = R"(
r = loop i : 5
    __builtin_conditional(__builtin_eq(i, 2), break "meow", __builtin_print(i));

__builtin_print(r);
)";

    REQUIRE(pie::test::run(src1) == R"(0
1
meow)");
}



TEST_CASE("Continue 1", "[Loop]") {
    const auto src1 = R"(
loop i : 5 __builtin_conditional(__builtin_eq(i, 2), __builtin_print(continue), __builtin_print(i));
)";

    REQUIRE(pie::test::run(src1) == R"(0
1
2
3
4)");


    const auto src2 = R"(
loop i : 5 __builtin_conditional(__builtin_eq(i, 2), continue, __builtin_print(i));
)";

    REQUIRE(pie::test::run(src2) == R"(0
1
3
4)");
}


TEST_CASE("Break/Continue Outside Loop", "[Loop]") {
    const auto src1 = R"(
func1 = (x) => continue;
func2 = (x, y) => __builtin_print(y);

loop e : {1, 2, 3} {
  func2(func1(e), "hey");
  __builtin_print("hi");
};
)";

    REQUIRE_THROWS(pie::test::run(src1));
}



TEST_CASE("Fib 10", "[Func]") {
    const auto src1 = R"(
fib = (n) => __builtin_conditional(
    __builtin_lt(n, 2),
    1,
    __builtin_add(fib(__builtin_sub(n, 1)), fib(__builtin_sub(n, 2)))
);

loop i : 10 __builtin_print(fib(i));
)";

    REQUIRE(pie::test::run(src1) == R"(1
1
2
3
5
8
13
21
34
55)");
}



TEST_CASE("Arguments of Recursive Functions", "[Func][Param][Var]") {
    const auto src1 = R"(
func = (a, b) => __builtin_conditional(
    a,
    __builtin_print(a, b),
    {
        func(true, 100);
        __builtin_print(a, b);
    }
);

func(false, 1);
)";

    REQUIRE(pie::test::run(src1) == R"(true 100
false 1)");
}



TEST_CASE("Transitive Namespace", "[Space][Var]") {
    const auto src1 = R"(
space ns { a = 1; };

space ns { x = a; };

__builtin_print(ns::x);
)";

    REQUIRE(pie::test::run(src1) == "1");
}



TEST_CASE("Namespace Extension", "[Space][Var]") {
    const auto src1 = R"(
space ns {
    a = 1;
    b = 2;
    c = 3;
};

space ns {
    a = 5;
    x = 10;
    y = 20;
};

__builtin_print(ns::a);
__builtin_print(ns::b);
__builtin_print(ns::x);
)";

    REQUIRE(pie::test::run(src1) == "5\n2\n10");
}



TEST_CASE("Namespaces Aliases", "[Space][Var]") {
    const auto src1 = R"(

print = __builtin_print;

space x {
    a = 1;
    space y {
        b = 2;
    };
};

print(x::a);
print(x::y::b);

x::y::b = 5;

use space x;

print(x::y::b);
print(y::b);


y::b = 10;

print(x::y::b);
print(y::b);

use y::b;

print(b);

b = 20;

print(b);
print(x::y::b);
print(y::b);

)";

    REQUIRE(pie::test::run(src1) == R"(1
2
5
5
10
10
10
20
20
20)");
}



TEST_CASE("Namespaces 2", "[Space]") {
    const auto src1 = R"(
print = __builtin_print;
space x { a = 1; };
print(a);
)";

    REQUIRE_THROWS_AS(pie::test::run(src1), pie::except::NameLookup);
}


TEST_CASE("Using Declaration Introduces References", "[Space][var]") {
    const auto src1 = R"(
print = __builtin_print;

space x { a = 1; };

use x::a;

a = 5;
print(a);
print(x::a);

)";

    REQUIRE(pie::test::run(src1) == "5\n5");
}




TEST_CASE("Operator Precedence", "[Operator][Prec]") {
    const auto src1 = R"(
infix(*  -) L1 = (a, b) => 1;
infix(L1 -) L2 = (a, b) => 2;
infix(L2 -) L3 = (a, b) => 3;

infix(+) p = (a, b) => 0;

x = 1 L3 2 p 3;

__builtin_print(x);
)";

    REQUIRE(pie::test::run(src1) == "0");
}



TEST_CASE("Passing Variadic Eager Param Function", "[Func][Param][Variadic]") {
    const auto src1 = R"(
callFunc = (f) => {
    T = Bool;

    f(Double);
};

func = (T, ...x: ...T) => 0;

callFunc(func);
)";

    REQUIRE_NOTHROW(pie::test::run(src1));
}



TEST_CASE("Returning Variadic Eager Param Function", "[Func][Param][Variadic]") {
    const auto src1 = R"(
getFunc = () => {
    T = Double;

    (...a: ...T, T, x: T) => "";
};

func = getFunc();

func(2.1, 5.4, 9.8, Int, 1);

)";

    REQUIRE_NOTHROW(pie::test::run(src1));


    const auto src2 = R"(
getFunc = () => {
    T = Double;

    (a, T, ...x: ...T) => "";
};

func = getFunc();

func(true, Int, 1, 2, 3);
)";

    REQUIRE_NOTHROW(pie::test::run(src2));
}


TEST_CASE("Returning Eager Param Function", "[Func][Param]") {
    const auto src1 = R"(
getFunc = () => {
    T = Double;

    (a: T, T, x: T) => "";
};

func = getFunc();

func(2.1, Int, 1);
)";

    REQUIRE_NOTHROW(pie::test::run(src1));
}


TEST_CASE("Closure Captures - Blocks vs Non-blocks", "[Func]") {
    const auto src1 = R"(
print = __builtin_print;

f = (a, s) => a();

s = "Hello";
func1 = () => { print(s); };
func2 = () => print(s);

f(func1, 3);
f(func2, 3);
)";

    REQUIRE(pie::test::run(src1) == "Hello\nHello");
}


TEST_CASE("Variadic Function Eager Parameter", "[Func][Param][Variadic]") {
    const auto src1 = R"(
func = (T: Type, ...args: ...T, w, z) => 1;

func(Int, 1, 2, 3, "meow", 3.14);
func(Bool, true, false, "meow", 3.14);
)";

    REQUIRE_NOTHROW(pie::test::run(src1));


    const auto src2 = R"(
func = (T: Type, ...args: ...T, w, z) => 1;

func(Int, 1, "", 2, 3);
)";

    REQUIRE_THROWS_AS(pie::test::run(src2), pie::except::TypeMismatch);


    const auto src3 = R"(
func = (T: Type, ...args: ...T, w, z) => 1;

call = (...args: ...Any) => func(Int, args...);

call(1, 2, 3);
)";

    REQUIRE_NOTHROW(pie::test::run(src3));


    const auto src4 = R"(
func = (T: Type, ...args: ...T, w, z) => 1;

call = (...args: ...Any) => func(Int, args...);

call(true, false, 3.14, 2);
)";

    REQUIRE_THROWS_AS(pie::test::run(src4), pie::except::TypeMismatch);
}




TEST_CASE("Union Eager Type Params", "[Param][Union][Func]") {
    const auto src1 = R"(
func = (T, x: T, y: union { T; Int; }) => __builtin_print(T, x, y);
func(Double, 1.2, 3);
func(Int, 1, 3);
)";

    REQUIRE_NOTHROW(pie::test::run(src1));
}


TEST_CASE("Names Across Functions", "[Var][Func]") {
    const auto src1 = R"(

func = () => {
    x = __builtin_add(x, 1);
    std::print(x);
};


f = (a) => {
    x: Any = 10;
    a();
    a();
    a();
};

f(func);

)";

    REQUIRE_THROWS_AS(pie::test::run(src1), pie::except::NameLookup);
}


TEST_CASE("Comments", "") {
    const auto src1 = R"(
.: wuegfiqywefi; x: String = 1; f()
x = 1;
.:: meow
oweuh
random stuff 
ddf .:
hi
:.
:: .
: :.
: : .
::.
x = 2;
)";

    REQUIRE_NOTHROW(pie::test::run(src1));
}



TEST_CASE("Refering to Previous Members in Member Init", "[Class]") {
    const auto src = R"(
print = __builtin_print;


C = class {
    x = print(5);
    y = __builtin_add(x, 20);
};

x = C();
y = C(10);

print(x);
print(y);
)";

    REQUIRE(pie::test::run(src) == R"(5
Object {
    x = 1;
    y = 21;
}
Object {
    x = 10;
    y = 30;
})");
}




// TEST_CASE("Implicit Parameter Pack", "[Func][Param][Variadic]") {

//     const auto src1 =
// R"(
// print = __builtin_print;

// func: (Int, ...Bool, String): Any = (a, b, c) => print(b);
// func(1, true, false, true, true, "what");
// )";


//     REQUIRE(pie::test::run(src1) == "true, false, true, true");


//     const auto src2 =
// R"(
// print = __builtin_print;

// func: (Int, ...Bool, String): Any = (a, b, c) => print(a, b, c);
// func(1, false, "what");
// )";


//     REQUIRE(pie::test::run(src2) == "1 false what");


//     const auto src3 =
// R"(
// print = __builtin_print;

// func: (Int, ...Bool, String): Any = (a, b, c) => print(a, b, c);
// func(1, 2, 3);
// )";


//     REQUIRE_THROWS_AS(pie::test::run(src3), pie::except::TypeMismatch);


//     const auto src4 =
// R"(
// print = __builtin_print;

// func: (Int, ...Bool, String): Any = (a, b, c) => print(a, b, c);
// func(1, true, 3);
// )";


//     REQUIRE_THROWS_AS(pie::test::run(src4), pie::except::TypeMismatch);
// }




TEST_CASE("Double as Object", "[Double][Object]") {

    const auto src1 =
R"(

C = class {
    x = "hi";
};

2 = C();
__builtin_print(2.x);
__builtin_print(2.1);

)";


    REQUIRE(pie::test::run(src1) == "hi\n2.100000");



    const auto src2 =
R"(
C = class {  x = "hi"; };

2.1 = C();
__builtin_print(2.1);
__builtin_print(2.1.x);
)";


    REQUIRE(pie::test::run(src2) ==
R"(Object {
    x = "hi";
}
hi)");
}


TEST_CASE("Invalid Double", "[Double]") {

    const auto src =
R"(
print = __builtin_print;
add = (x: Int, y, a: Int, b, c, d: Int, e: String, f, g, z: Double): Int => 0;

print(add(g = 7, 1, c = 3, 2, 4, 5, f = 6, 1, "", 1.));
)";


    REQUIRE_THROWS(pie::test::run(src));
}



TEST_CASE("Structural Subtyping + Functions", "[Class][Func]") {
    const auto src = R"(
print = __builtin_print;

Named = class { name = "doesn't matter"; };

changeName = (x: Named) => x.name = "bye";

Human = class {
    name = "";
    age = 0;
};

h = Human("hi");
print(h);
changeName(h);
print(h);
)";

    REQUIRE(pie::test::run(src) == R"(Object {
    name = "hi";
    age = 0;
}
Object {
    name = "bye";
    age = 0;
})");
}


TEST_CASE("Shaw's Shinanegans", "[Class]") {
    const auto src = R"(
print = __builtin_print;

A = class {};
B = class {};
f = (x: B) => x;

a = A();
print(__builtin_eq(f(a), a));
)";

    REQUIRE(pie::test::run(src) == "true");
}



TEST_CASE("Structural Subtyping", "[Class]") {
    const auto src = R"(
print = __builtin_print;

Named = class {
    name = "";
};

Human = class {
    name = "John";
    age = 0;
};


h = Human("Ali", 22);

x: Named = h;

print(h);
print(x);

x.name = "meow";

print(h);
print(x);

)";

    REQUIRE(pie::test::run(src) == R"(Object {
    name = "Ali";
    age = 22;
}
Object {
    name = "Ali";
}
Object {
    name = "meow";
    age = 22;
}
Object {
    name = "meow";
})");
}


TEST_CASE("Self Outside Class", "[Class]") {
    const auto src = R"(
f = () => print(self);
C = class {
    x = 1;

    func = () => {
        f();
    };
};
C(10).func();
)";

    REQUIRE_THROWS_AS(pie::test::run(src), pie::except::NameLookup);
}


TEST_CASE("Using Variable Before Definition", "[Var]") {
    const auto src = R"(
func1 = () => print(x);
func2 = () => {
    x = 22;
    func1();
};
func2();

)";

    REQUIRE_THROWS_AS(pie::test::run(src), pie::except::NameLookup);
}



TEST_CASE("Mutual Rec still Valid in Class Definition", "[Class]") {
    const auto src = R"(
    class {
        f1 = () => f2();
        f2 = () => f1();
    };
)";

    REQUIRE_NOTHROW(pie::test::run(src));
}




TEST_CASE("Previous Member in Other Member Init", "[Class]") {
    const auto src = R"(
    class {
        x = 1;
        y = x;
    };
)";

    REQUIRE_NOTHROW(pie::test::run(src));
}


TEST_CASE("Match Invalid Name Case Scope", "[Match][Type][Scope]") {
    const auto src = R"(
print = __builtin_print;

C = class {
    T: Type = Int;
    v = 0;
};


c = C(Bool, "meow");

match c {
    {type, v: type} => print(type, v);

    {type} => print("not matched:", v);
};
)";

    REQUIRE_THROWS_AS(pie::test::run(src), pie::except::NameLookup);
}


TEST_CASE("Match Invalid Structure Type Name", "[Match][Type][Scope]") {
    const auto src = R"(
print = __builtin_print;

C = class {
    T: Type = Int;
    v = 0;
};

c = C(Bool, "meow");

match c {
    {type, v: type} => print(type, v);

    {type}: SomeNonexistantTypeName => print("not matched");
};
)";

    REQUIRE_THROWS_AS(pie::test::run(src), pie::except::NameLookup);
}



TEST_CASE("Assignment in Union", "[Type][Union]") {
    const auto src = R"(
U = union {
    (T = Int);
    T;
};
__builtin_print(U);
)";

    REQUIRE(pie::test::run(src) ==
R"(union {
    Int;
    Int;
})");
}



TEST_CASE("Type Of", "[Type][Builtin]") {
    const auto src1 = R"(
type = __builtin_type;

f = (x, y: type(x), z: type(y)) => 1;
f("1", "2", "3");


f = (x, y: type(x), z: type(y)) => 2;
f(1, 2, 3);
)";

    REQUIRE_NOTHROW(pie::test::run(src1));

    const auto src2 = R"(
type = __builtin_type;

f = (x, y: type(x), z: type(y)) => 3;
f("1", "2", 3);
)";

    REQUIRE_THROWS(pie::test::run(src2));
}


TEST_CASE("Self 2", "[Class][Var]") {
    const auto src1 = R"(
    self = 5;
    __builtin_print(self);
)";

    REQUIRE(pie::test::run(src1) == R"(5)");


    const auto src2 = R"(
    __builtin_print(self);
)";

    REQUIRE_THROWS(pie::test::run(src2));
}



TEST_CASE("Self", "[Class][Var]") {
    const auto src = R"(
Human = class {
    name = "";
    age = 0;

    printSelf = () => __builtin_print(self);
};

Human("x", 2).printSelf();
)";

    REQUIRE(pie::test::run(src) == R"(Object {
    name = "x";
    age = 2;
    printSelf = (): Any => __builtin_print(self);
})");
}



TEST_CASE("Types as Values 2", "[Func][Type]") {
    const auto src = R"(
:Int = 4;
f = (x: Int): Int => x;
f(5);
)";

    REQUIRE_THROWS(pie::test::run(src));
}

TEST_CASE("Types as Values", "[Func][Type]") {
    const auto src = R"(
:(Int, Double) -> String = :(Any, Any) -> Any;
f: (Int, Double) -> String = (a, b) => 1;
f(4, false);
)";

    REQUIRE_NOTHROW(pie::test::run(src));
}

TEST_CASE("Lazy Function Return Type", "[Func][Param][Type]") {
    const auto src = R"(
f = (T): T => 1;
f(Int);
)";

    REQUIRE_NOTHROW(pie::test::run(src));
}


TEST_CASE("Lazy Function Parameter Types", "[Func][Param][Type]") {
    const auto src = R"(
House1 = class { T = String; };
House2 = class { T = Int; };

X = Int;
func = (h, a: h.T, x: X) => 1;

func(House1(), "1", 1);

X = Bool;
func(House2(), 1, 1);
)";

    REQUIRE_NOTHROW(pie::test::run(src));
}



TEST_CASE("Function Type Checking", "[Func][Type]") {
    const auto src = R"(
func: (Int) -> Bool = (x: Int, s: String): Bool => true;
)";

    REQUIRE_THROWS(pie::test::run(src));
}


TEST_CASE("Complex Lazy Param Types", "[Func][Param][Type]") {
    const auto src1 = R"(
infix + = (a, b) => __builtin_add(a, b);
infix | = (a, b) => union {a; b;};

func = (1 + 2, x: (1 + 2) | 4) => x;
func(String, "hi");
func(String, 4);
)";

    REQUIRE_NOTHROW(pie::test::run(src1));

    const auto src2 = R"(
infix + = (a, b) => __builtin_add(a, b);
infix | = (a, b) => union {a; b;};

func = (1 + 2, x: (1 + 2) | 4) => x;
func(String, 1 + 2);
)";

    REQUIRE_THROWS(pie::test::run(src2));
}


TEST_CASE("Leaky Argument 2", "[Func][Param][Type]") {
    const auto src1 = R"(
    func = (T, a: T) => __builtin_print(1);
    func2 = func(Type);
    func2(T);
)";

    REQUIRE_THROWS(pie::test::run(src1));
}


TEST_CASE("Testing Leaky Argument", "[Func][Param][Type]") {
    const auto src1 = R"(
func = (T, x: T) => __builtin_print(x);
func(Int, 1);
)";

    REQUIRE(pie::test::run(src1) == "1");


    const auto src2 = R"(
func = (T, x: T) => __builtin_print(x);
func(Int, T);
)";

    REQUIRE_THROWS_WITH(pie::test::run(src2), Catch::Matchers::ContainsSubstring("not found"));
}


TEST_CASE("Concepts 2", "[Type]") {
    const auto src = R"(
MoreThan10 = (x: Int) => __builtin_gt(x, 10);
LessThan20 = (x: Int) => __builtin_lt(x, 20);
func = (x: MoreThan10): LessThan20 => __builtin_add(x, 5);
func("meow");
)";

    REQUIRE_THROWS_AS(pie::test::run(src), pie::except::TypeMismatch);
}


TEST_CASE("Concepts", "[Type]") {
    const auto src1 = R"(
MoreThan10 = (x: Int) => __builtin_gt(x, 10);
LessThan20 = (x: Int) => __builtin_lt(x, 20);
a: MoreThan10 = 15;
func = (x: MoreThan10): LessThan20 => __builtin_add(x, 5);
func(13);
)";

    REQUIRE_NOTHROW(pie::test::run(src1));

    const auto src2 = R"(
MoreThan10 = (x: Int) => __builtin_gt(x, 10);
a: MoreThan10 = 5;
)";

    REQUIRE_THROWS_AS(pie::test::run(src2), pie::except::TypeMismatch);

    const auto src3 = R"(
MoreThan10 = (x: Int) => __builtin_gt(x, 10);
LessThan20 = (x: Int) => __builtin_lt(x, 20);
func = (x: MoreThan10): LessThan20 => __builtin_add(x, 5);
func(17);
)";

    REQUIRE_THROWS_AS(pie::test::run(src3), pie::except::TypeMismatch);
}



TEST_CASE("Types as Values - List of Bool vs {Bool}", "[Type]") {
    const auto src1 = R"(a: {Bool} = {true, false};)";
    REQUIRE_NOTHROW(pie::test::run(src1));

    const auto src2 = R"(v: {Type} = {Bool};)";
    REQUIRE_NOTHROW(pie::test::run(src2));

    const auto src3 = R"(v: Type = {Bool};)";
    REQUIRE_THROWS_AS(pie::test::run(src3), pie::except::TypeMismatch);

    const auto src4 = R"(v: Type = :{Bool};)";
    REQUIRE_NOTHROW(pie::test::run(src4));

    const auto src5 = R"(x: {Bool} = {Bool};)";
    REQUIRE_THROWS_AS(pie::test::run(src5), pie::except::TypeMismatch);
}



TEST_CASE("Expanding Pack in Partial Application", "[Func]") {
    const auto src = R"(
print = __builtin_print;
f = (a, b, c, z) => print(a, b, c, z);
caller = (...args: ...Any) => f(10, args...);
new_closure = caller(1, 2);
new_closure(1000);
)";


    REQUIRE(pie::test::run(src) == "10 1 2 1000");
}




TEST_CASE("Values as types w unions", "[Type]") {
    const auto src1 = R"(
print = __builtin_print;

l1 = {1, 2, 3};
l2 = {5, 6};
x: union { l1; l2; } = {5, 6};
print(x);
x = {1, 2,3};
print(x);

y: union { 1; "hi"; Bool; } = 1;
print(y);
y = "hi";
print(y);
y = true;
print(y);
y = false;
print(y);
)";

    REQUIRE(pie::test::run(src1) == R"({5, 6}
{1, 2, 3}
1
hi
true
false)");

    const auto src2 = R"(
l1 = {1, 2, 3};
l2 = {5, 6};
x: union { l1; l2; } = {1, 2, 3, 5, 6};
)";

    REQUIRE_THROWS_AS(pie::test::run(src2), pie::except::TypeMismatch);

    const auto src3 = R"(
y: union { 1; "hi"; Bool; } = "bye";
)";

    REQUIRE_THROWS_AS(pie::test::run(src3), pie::except::TypeMismatch);
}


TEST_CASE("Redefining builtin type, espacially Any", "[Type]") {
    const auto src = R"(
Any = class { };

f = (a) => a;
f("");

f = (a: Any): Any => a;
f(Any());
)";


    REQUIRE_NOTHROW(pie::test::run(src));
}


// TEST_CASE("Class + Object Equality", "[Object][Class]") {
//     const auto src = R"(
// print = __builtin_print;

// x = 1;
// y = 1;
// ns = space {
//     x: Any = 2;
//     y = 2;

//     printX1 = () => print(::x);
//     printX2 = () => print(x);

//     printY1 = () => print(::y);
//     printY2 = () => print(y);
// };

// ns::printX1();
// ns::printX2();

// ns::printY1();
// ns::printY2();
// )";


//     REQUIRE(pie::test::run(src) == R"(1
// 2
// 2
// 2)");
// }


// TEST_CASE("Class + Object Equality", "[Object][Class]") {
//     const auto src = R"(
// print = __builtin_print;

// X = class { a = 1; b = a; };
// Y = class { a = 1; b = 1; };
// print(__builtin_eq(X, Y));
// print(__builtin_eq(X(2), Y(2)));
// print(X(2));
// print(Y(2));
// )";

// // maybe the first shouldn't be true
//     REQUIRE(pie::test::run(src) == R"(true
// true
// Object {
//     a = 2;
//     b = 1;
// }
// Object {
//     a = 2;
//     b = 1;
// })");
// }



// * No NaNs at this point
// TEST_CASE("Class + Object Equality with NaN", "[Object][Class][Type]") {
//     const auto src = R"(
// print = __builtin_print;
//
// A = class { value = __builtin_div(0.0, 0.0); };
// x = __builtin_div(0.0, 0.0);
// print(__builtin_eq(A(), A()));
// print(__builtin_eq(x, x));
// )";
//
//     REQUIRE(pie::test::run(src) == "false\nfalse");
// }



TEST_CASE("Class + Object Equality", "[Object][Class][Type]") {
    const auto src = R"(
print = __builtin_print;

B = class { value = __builtin_neg(0.0); };
C = class { value = 0.0; };
print(__builtin_eq(B, C));
print(__builtin_eq(B(), C()));

)";

    REQUIRE(pie::test::run(src) == "false\ntrue");
}


TEST_CASE("Returning Function with Member Variable Capture", "[Var][Func][Class]") {
    const auto src = R"(
print = __builtin_print;

C = class {
    s = "";

    makeSModifier = () => {
        (new_s) => s = new_s;
    };
};

o = C();

func = o.makeSModifier();
func("hmm");
print(o.s);
)";

    REQUIRE(pie::test::run(src) == "hmm");
}


TEST_CASE("Returning Function with Local Variable Capture - Multiple Scopes", "[Var][Func]") {
    const auto src = R"(
print = __builtin_print;

makeFunc = (z) => {
    x: Int = 1;
    {
        x: Int = 2;
        () => print(x);
    };
};

func = makeFunc(100);
func();
)";

    REQUIRE(pie::test::run(src) == "2");
}


TEST_CASE("Returning Function with Local Variable Capture (Eager Params) - Scope", "[Var][Func]") {
    const auto src = R"(
print = __builtin_print;

makeFunc = () => {
    f = (x, T, a: T) => print(T);

    T = Double;
    f(5);
};
func = makeFunc();
func(Int, 10);
)";

    REQUIRE(pie::test::run(src) == R"(Int)");
}


TEST_CASE("Returning Function with Local Variable Capture (Multiple Decls) - Scope", "[Var][Func]") {
    const auto src = R"(
print = __builtin_print;


makeFunc = (z) => {
    print(z);
    z: Any = 999;
    print(z);
    z: String = "what!";
    print(z);
    () => print(z);
};
func = makeFunc(100);
func();
)";

    REQUIRE(pie::test::run(src) == R"(100
999
what!
what!)");
}


TEST_CASE("Returning Function with Local Variable Capture (Declare new var) - Scope", "[Var][Func]") {
    const auto src = R"(
print = __builtin_print;

makeFunc = (z) => {
    {
        z: Any = "Fuck";
        print("z =", z);
    };
    print("z =", z);
    () => print("z =", z);
};
func = makeFunc(100);
func();

)";

    REQUIRE(pie::test::run(src) == R"(z = Fuck
z = 100
z = 100)");
}


TEST_CASE("Returning Function with Local Variable Capture (Reassign) - Scope", "[Var][Func]") {
    const auto src = R"(
print = __builtin_print;

makeFunc = (z) => {
    {
        z = "Fuck";
        print("z =", z);
    };
    print("z =", z);
    () => print("z =", z);
};
func = makeFunc(100);
func();

)";

    REQUIRE(pie::test::run(src) == R"(z = Fuck
z = Fuck
z = Fuck)");
}


TEST_CASE("Returning Function with Local Variable Capture - No Scope", "[Var][Func]") {
    const auto src = R"(
print = __builtin_print;

makeFunc = (z) => () => print(z);

func = makeFunc(100);
func();
)";

    REQUIRE(pie::test::run(src) == "100");
}


TEST_CASE("Returning Function with Local Variable Capture", "[Var][Func]") {
    const auto src = R"(
print = __builtin_print;

makeFunc = (z) => {
    () => print(z);
};

func = makeFunc(100);
func();
)";

    REQUIRE(pie::test::run(src) == "100");
}


TEST_CASE("Reassignment", "[Var][Func]") {
    const auto src = R"(
print = __builtin_print;

makeFunc = (z) => {
    z = 999;
    () => print(z);
};

func = makeFunc(100);
func();
)";

    REQUIRE(pie::test::run(src) == "999");
}


TEST_CASE("Shadowing", "[Var][Func]") {
    const auto src = R"(
print = __builtin_print;

makeFunc = (z) => {
    z: Any = 999;
    z: String = "what!";
    () => print(z);
};

func = makeFunc(100);
func();
)";

    REQUIRE(pie::test::run(src) == "what!");
}


TEST_CASE("Eager Type Parameters For Expanded Calls", "[Type][Func]") {
    const auto src = R"(
func = (T, a: Int, x) => __builtin_print("called with T =", T, "and a =", a, "and x =", x);
call = (...args: ...Any) => func(args...);
f = call(Int, 1, "hi");
)";

    REQUIRE(pie::test::run(src) == "called with T = Int and a = 1 and x = hi");
}


TEST_CASE("Eager Type Parameters For Partial Application", "[Type][Func]") {
    const auto src = R"(
T = Type;
func = (t: T, T: t, a: T, T) => T;
f = func(Type, Int);
f(1, String);
)";

    REQUIRE_NOTHROW(pie::test::run(src));
}


TEST_CASE("Eager Type Parameters 2", "[Type]") {
    const auto src = R"(
func = (T, a: T) => T;

func(Int, 1);
)";

    REQUIRE_NOTHROW(pie::test::run(src));
}


TEST_CASE("Multiple Named Arguments", "[Func]") {
    const auto src = R"(
func = (T, T: T) => T;

func(T=Type, T=Int);
)";

    REQUIRE_THROWS(pie::test::run(src));
}


TEST_CASE("Invalid Eager Type Parameters", "[Type]") {
    const auto src = R"(
func = (T, T: T) => T;

func(Type, T=Int);
)";

    REQUIRE_THROWS(pie::test::run(src));
}

TEST_CASE("Eager Type Parameters", "[Type]") {
    const auto src = R"(
func = (T, T: T) => T;

func(Type, Int);
)";

    REQUIRE_NOTHROW(pie::test::run(src));
}


TEST_CASE("Type Alias 3", "[Type]") {
    const auto src = R"(
print = __builtin_print;

Func = :(Int, Int, Double) -> Any;

f: Func = (a: Int, c: Any, b: String): String => "hi";
)";

    REQUIRE_THROWS(pie::test::run(src));
}


TEST_CASE("Type Alias 2", "[Type]") {
    const auto src = R"(
print = __builtin_print;

Func = :(Int, Int, String) -> Any;

f: Func = (a: Int, c: Any, b: String): String => "hi";

print(Func);
)";

    REQUIRE(pie::test::run(src) == R"((Int, Int, String) -> Any)");
}


// do I want this behaviour to change?
TEST_CASE("Eager Function Parameter Type Evaluation", "[Type]") {
    const auto src = R"(
print = __builtin_print;


d: Type = Double;

func = (x: d) => print(x);

d = Int;

func(1.2);
)";

    REQUIRE(pie::test::run(src) == R"(1.200000)");
}


TEST_CASE("Type Alias", "[Type]") {
    const auto src = R"(
d: Type = Double;
i = Int;
x: i = 1;
i = d;
y: i = 1.2;
)";

    REQUIRE_NOTHROW(pie::test::run(src));
}


TEST_CASE("Invalid Type Alias", "[Type]") {
    const auto src = R"(
d = Int;
x: d = 1.2;
)";

    REQUIRE_THROWS(pie::test::run(src));
    REQUIRE_THROWS_MATCHES(pie::test::run(src), pie::except::TypeMismatch, Catch::Matchers::MessageMatches(Catch::Matchers::ContainsSubstring("Type mis-match!")));
}


TEST_CASE("Lists vs Maps 2", "[List][Map]") {
    const auto src = R"(
print = __builtin_print;


.: m: {Any: Any} = {"one": 2, class {}: 3, 4: "five", 0: () -> 1, () => 0: 1};
.: print(m);

m: {Any: Any} = {"one": 2};
print(m);

m: {Any: Any} = {class {}: 3};
print(m);

m: {Any: Any} = {4: "five"};
print(m);

m: {Any: Any} = {0: () => 1};
print(m);

m: {Any: Any} = {() => 0: 1};
print(m);


name1 = 1;
name3 = 3;
name4 = 4;

res = { name1: Int = name3; }; 
print(res);

res = { name1: String = "hello" }; 
print(res);

res = { (name1: Int = name3): name4 }; .: { expr: expr }; MAP
print(res);

res = { class { }; };
print(res);

res = { class { func = (): Int => 1; }; };
print(res);

res = { class { func = (): Int => 1; } };
print(res);

res = { class { func = (): Int => 1; }: 1 };
print(res);
)";

    REQUIRE(pie::test::run(src) == R"({one: 2}
{class { }: 3}
{4: five}
{0: (): Any => 1}
{(): Any => 0: 1}
3
{1: hello}
{3: 4}
class { }
class {
    func: Any = (): Int => 1;
}
{class {
    func: Any = (): Int => 1;
}}
{class {
    func: Any = (): Int => 1;
}: 1})");
}



TEST_CASE("Lists vs Maps", "[List][Map]") {
    const auto src = R"(
print = __builtin_print;
name1 = 1;
name3 = 3;
name4 = 4;

scope =  {    name1: Int = name3; };
map1  =  {    name1: String = name3  };
map2  =  {    name1: String: Int = name3  };
list  =  { 1, name1: Int = name3  };

print(scope);
print(map1);
print(map2);
print(list);
)";

    REQUIRE(pie::test::run(src) == R"(3
{1: 3}
{1: 3}
{1, 3})");
}


TEST_CASE("Single Element List", "[List]") {
    const auto src = R"(
print = __builtin_print;

list1 = {1};
list2: {Int} = {2};
list3: {Any} = {3};

print(list1);
print(list2);
print(list3);
)";

    REQUIRE(pie::test::run(src) == R"({1}
{2}
{3})");
}

TEST_CASE("Empty List", "[List]") {
    const auto src = R"(
print = __builtin_print;

list1 = {};
list2: {Int} = {};
list3: {Any} = {};

print(list1);
print(list2);
print(list3);
)";

    REQUIRE(pie::test::run(src) == R"({}
{}
{})");
}

TEST_CASE("Looping Over List", "[List][Loop]") {
    const auto src = R"(
print = __builtin_print;

list = {1, "Hi", 3.14, true, class {}};


loop e : list print(e);
)";

    REQUIRE(pie::test::run(src) == R"(1
Hi
3.140000
true
class { })");
}


TEST_CASE("List Types", "[Type]") {
    auto Any  = pie::type::builtins::Any();
    auto Int  = pie::type::builtins::Int();
    auto Int_list = std::make_shared<pie::type::List>(pie::type::builtins::Int());
    auto Any_list = std::make_shared<pie::type::List>(pie::type::builtins::Any());


    REQUIRE_FALSE(*Int_list >  *Int);
    REQUIRE_FALSE(*Int_list >= *Int);

    REQUIRE(*Any_list >  *Int_list);
    REQUIRE(*Any_list >= *Int_list);

    REQUIRE_FALSE(*Any_list >  *Any);
    REQUIRE_FALSE(*Any_list >= *Any);

    REQUIRE(*Any >  *Any_list);
    REQUIRE(*Any >= *Any_list);

    REQUIRE_FALSE(*Int_list == *Int);
    REQUIRE_FALSE(*Int == *Int_list);

    REQUIRE_FALSE(*Int >  *Int_list);
    REQUIRE_FALSE(*Int >= *Int_list);
}



//* Unwanted Behaviour Anyway
// TEST_CASE("See Through Value Mutability", "[Mutability]") {
//     const auto src = R"(
// print = __builtin_print;

// infix + = (a, b) => __builtin_add(a, b);


// x = 1;

// old = x("Hello 1");
// x = "Hello x"; .: different

// print(old);
// print(1);
// print(x);

// (6 + 7)("Hi");
// 6 + 7 = "Bye";

// print(7 + 6); .: 13
// print(13); .: Hi
// print(6 + 7); .: Bye
// )";

//     REQUIRE(pie::test::run(src) == R"(1
// Hello 1
// Hello x
// 13
// Hi
// Bye)");
// }



TEST_CASE("Looping Over Pack Without Loop Var", "[Loop]") {
    const auto src = R"(
func = (...pack: ...Any) => loop pack __builtin_print(0);

func(1, "Hi", 3.14);
)";

    REQUIRE(pie::test::run(src) == R"(0
0
0)");
}


TEST_CASE("Looping Over Pack", "[Loop]") {
    const auto src = R"(
func = (...pack: ...Any) => loop e : pack __builtin_print(e);

func(1, "Hi", 3.14);
)";

    REQUIRE(pie::test::run(src) == R"(1
Hi
3.140000)");
}


TEST_CASE("Looping Over Range Without Loop Var", "[Loop]") {
    const auto src = R"(
loop 5 __builtin_print("fuck");
)";

    REQUIRE(pie::test::run(src) == R"(fuck
fuck
fuck
fuck
fuck)");
}


TEST_CASE("Looping Over Range", "[Loop]") {
    const auto src = R"(
loop i : 5 __builtin_print(i);
)";

    REQUIRE(pie::test::run(src) == R"(0
1
2
3
4)");
}


TEST_CASE("Iterator", "[Loop][Self Mutation]") {
    const auto src = R"(
Iota: Type = class {
    limit = __builtin_neg(1);

    i = 0;

    hasNext = (): Bool => __builtin_not(__builtin_eq(i, limit));
    next = () => {
        x = i;
        i = __builtin_add(i, 1);
        x;
    };
};

loop num: Iota(10) __builtin_print(num);
)";

    REQUIRE(pie::test::run(src) == R"(0
1
2
3
4
5
6
7
8
9)");
}


TEST_CASE("Empty Pack", "[General]") {
    const auto src = R"(
print = __builtin_print;

printPack = (first, ...rest: ...Any) => __builtin_conditional(
    __builtin_eq(
        __builtin_len(rest), 0),
            print(first),
            {
                print(first);
                printPack(rest...);
            }
    );

printPack("Ali", "Ben", "Con", "Byte");
)";

    REQUIRE(pie::test::run(src) == R"(Ali
Ben
Con
Byte)");
}



TEST_CASE("linked lists", "[General]") {
    const auto src = R"(
print = __builtin_print;


Node: Type = class {
    val = "None";
    next = "None";
};

printList = (l: Node) => match l {
    {n, : Node}: Node => {
        print(n);
        printList(l.next);
    };

    {n: Int, = "None"}: Node => print(n);
    {_, = "None"}: Node => print("Empty List!");
};

list = Node(1, Node(2, Node(3)));

printList(Node());
printList(list);
)";

    REQUIRE(pie::test::run(src) == R"(Empty List!
1
2
3)");
}


TEST_CASE("unary separated left fold", "[Fold]") {
    const auto src = R"(
print = __builtin_print;
infix - = (a: Int, b: Int) => __builtin_sub(a, b);

func = (...args: ...Any) => (args - ... - 10); .: (1 - 10 - 2 - 10 - 3 - 10 - 4)
print(func(1, 2, 3, 4));
)";

    REQUIRE(pie::test::run(src) == R"(-38)");
}


TEST_CASE("unary separated right fold", "[Fold]") {
{
    const auto src = R"(
print = __builtin_print;
infix - = (a: Int, b: Int) => __builtin_sub(a, b);

func = (...args: ...Any) => (10 - ... - args); .: (1 - (10 - (2 - (10 - (3 - (4 - 10))))))
print(func(1, 2, 3, 4));
)";

    REQUIRE(pie::test::run(src) == R"(-20)");
}
{
    const auto src = R"(
infix + = (a, b) => __builtin_add(a, b);
infix - = (a, b) => __builtin_sub(a, b);
right = (...xs) => (10 - ... - xs);
__builtin_print(right(1, 2, 3, 4));
)";

    REQUIRE(pie::test::run(src) == "-20");
}
{
    const auto src = R"(
infix + = (a, b) => __builtin_add(a, b);
infix - = (a, b) => __builtin_sub(a, b);
dual  = (...xs) => (xs + ... - 1);
__builtin_print(dual(1, 2, 3, 4));
)";

    REQUIRE(pie::test::run(src) == "7");
}
}


TEST_CASE("binary separated left fold", "[Fold]") {
    const auto src = R"(
print = __builtin_print;
infix + = (a: Int, b: Int) => __builtin_add(a, b);
infix + = (a: String, b: String) => __builtin_concat(a, b);


greet = (greetings: String, ...names: ...String, delim: String) => greetings + ("Teach" + names + ... + delim) + "!";
print(greet("Hello ", "Ali", "Ben", "Byt", ", "));
)";

    REQUIRE(pie::test::run(src) == R"(Hello Teach, Ali, Ben, Byt!)");
}


TEST_CASE("binary left fold", "[Fold]") {
    const auto src = R"(
print = __builtin_print;
infix - = (a: Int, b: Int) => __builtin_sub(a, b);

func = (...args: ...Any) => (10 - args - ...); .: ((((10 - 1) - 2) - 3) - 4)

print(func(1, 2, 3, 4));
)";

    REQUIRE(pie::test::run(src) == R"(0)");
}



TEST_CASE("unary right fold", "[Fold]") {
    const auto src = R"(
print = __builtin_print;
infix - = (a: Int, b: Int) => __builtin_sub(a, b);

func = (...args: ...Any) => (... - args); .: (1 - (2 - (3 - 4)))

print(func(1, 2, 3, 4));
)";

    REQUIRE(pie::test::run(src) == R"(-2)");
}



TEST_CASE("binary right fold", "[Fold]") {
    const auto src = R"(
print = __builtin_print;
infix - = (a: Int, b: Int) => __builtin_sub(a, b);

func = (...args: ...Any) => (... - args - 10); .: (1 - (2 - (3 - (4 - 10))))

print(func(1, 2, 3, 4));
)";

    REQUIRE(pie::test::run(src) == R"(8)");
}


TEST_CASE("left fold", "[Fold]") {
    const auto src = R"(
print = __builtin_print;
infix - = (a: Int, b: Int) => __builtin_sub(a, b);

func = (...args: ...Any) => (args - ...); .: (((1 - 2) - 3) - 4)

print(func(1, 2, 3, 4));
)";

    REQUIRE(pie::test::run(src) == R"(-8)");
}



TEST_CASE("literals", "[Assingment]") {
    const auto src = R"(
print = __builtin_print;
1 = "hi";
true = 5;
print(1);
print(true);
)";

    REQUIRE(pie::test::run(src) == R"(hi
5)");
}



TEST_CASE("Arbitrary function", "[Params]") {
    const auto src = R"(
print = __builtin_print;
infix(+) + = (a, b) => __builtin_add(a, b);

x: Int = 5;

func = (x: String, x + 2, "hi") => {
    print(x);
    print(x + 2);
    print("hi");
};

func("meow", "hehe", "bye");
)";

    REQUIRE(pie::test::run(src) == R"(meow
hehe
bye)");
}



TEST_CASE("Operator Overloading", "[Overload]") {
    const auto src1 = R"(
print = __builtin_print;

mixfix(HIGH -) if : : else : = (cond: Bool  , thn, els) => 1;
mixfix(HIGH -) if : : else : = (cond: Int   , thn, els) => 2;
mixfix(HIGH -) if::else: = (cond: String, thn, els) => 3;

print(if (true) { 1; } else { 2; });
print(if (0) { 1; } else { 2; });
print(if ("") { 1; } else { 2; });

)";

    REQUIRE(pie::test::run(src1) == R"(1
2
3)");

    const auto src2 = R"(
print = __builtin_print;

infix + = (a: Int, b: Int) => __builtin_add(a, b); 
infix + = (a: String, b: String) => __builtin_concat(a, b); 

print(1 + 2);
print("1" + "2");
)";

    REQUIRE(pie::test::run(src2) == R"(3
12)");

}



TEST_CASE("nested unions", "[Union]") {
    const auto src = R"(
print = __builtin_print;

Class = class {
    x: Int = 0;
    s: String = "";
};

Num = union { Int; Double; };
Union = union { Num; Class; };

u: Union = 1;
print(u);
u: Union = 1.4;
print(u);
u = Class(10, "hi");
print(u);
WithStr = union { Union; String; };
u: WithStr = "a string";
print(u);

print(Union);
)";

    REQUIRE(pie::test::run(src) == R"(1
1.400000
Object {
    x = 10;
    s = "hi";
}
a string
union {
    union {
        Int;
        Double;
    };
    class {
        x: Int = 0;
        s: String = "";
    };
})");

}


TEST_CASE("operator overloading", "[Type]") {
    const auto src = R"(
print = __builtin_print;

cls = class { woof: String = ""; };

infix(+) + = (a: cls, b: cls) => 1;
infix(+) + = (a: Int, b: Int) => 2;

a = cls();
b: cls = cls();
print(cls() + cls());
print(a + b);
print(1 + 1);
)";

    REQUIRE(pie::test::run(src) == "1\n1\n2");
}


// TEST_CASE("recursive namespaces", "[Space]") {
//     const auto src = R"(
// print = __builtin_print;

// x = space {
//     a = 1;
//     y = 1;
// };

// x::y = x;

// print(x::y::y::y::y::a);

// )";

//     REQUIRE(pie::test::run(src) == "1");
// }



// TEST_CASE("namespaces2", "[Space]") {
//     const auto src = R"(
// print = __builtin_print;

// x = space {
//     cls = class { meow: Int = 0; };

//     v: String = "hi";

//     o: cls = cls(1);

//     func = (e: cls) => e.meow;

//     infix(+) + = (a: cls, b: cls) => __builtin_add(a.meow, b.meow);

//     y = space {
//         n = 1;
//     };
// };


// a = x::y::n;
// print(a);
// print(x::y::n);
// x::y::n = 10;
// print(a);
// print(x::y::n);
// a = 20;
// print(a);
// print(x::y::n);

// )";

//     REQUIRE(pie::test::run(src) == "1\n1\n1\n10\n20\n10");
// }



TEST_CASE("namespaces1", "[Space]") {
    const auto src = R"(
print = __builtin_print;

space x {
    cls = class { meow: Int = 0; };

    v: String = "hi";

    o: cls = cls(1);

    func = (e: cls) => e.meow;

    infix(+) + = (a: cls, b: cls) => __builtin_add(a.meow, b.meow);

    space y {
        n = 1;
    };
};


v = x :: v;
print(v);
print(x::v);

x::v = "hello";
print(v);
print(x::v);

v = "bye";
print(v);
print(x::v);

)";

    REQUIRE(pie::test::run(src) == "hi\nhi\nhi\nhello\nbye\nhello");
}





TEST_CASE("Trees", "[Match]") {
    const auto src = R"(
print = __builtin_print;
Nil = "";
Node = class {
    v = 0;
    l = Nil;
    r = Nil;
};
Leaf = class { v = 0; };


test = (x) => match x {
    {k}: Leaf, __builtin_geq(k, 0) => 1;
    {k}: Leaf, __builtin_leq(k, 0) => 2;
    {k}: Leaf, __builtin_eq (k, 0) => 3;
    {k, {_}: Leaf, rChild}: Node, __builtin_geq(k, 0) => 4;
    {k, _, _}: Node => 5;
};


x = Leaf(10);
result = test(x);
print(result);

x = Leaf(0);
result = test(x);
print(result);

x = Node(10, Leaf(20), Node(5, Leaf(10), Leaf(10)));
result = test(x);
print(result);

x = Node(10, Node(5, Leaf(10), Leaf(10)), Leaf(20));
result = test(x);
print(result);

x = Node(__builtin_neg(5), Leaf(__builtin_neg(5)), Node(5, Leaf(10), Leaf(10)));
result = test(x);
print(result);
)";


    REQUIRE(pie::test::run(src) == "1\n1\n4\n5\n5");

}



TEST_CASE("Class member", "[Type]") {
    const auto src = R"(
wow = class { inner = class { hmm = 1; }; };
w = wow();
a: w.inner = w.inner();
)";

    REQUIRE_NOTHROW(pie::test::run(src));
}



TEST_CASE("Var args4", "[Variadic]") {
    const auto src = R"(
print = __builtin_print;
f = (a, b, c, ...es: ...String, x, y, z) => {
    print(a);
    print(b);
    print(c);
    print(es);
    print(x);
    print(y);
    print(z);
};

print(f(4, 2, 0, "Hi", "there", 1, 0, 1));
)";


    REQUIRE(pie::test::run(src) == "4\n2\n0\nHi, there\n1\n0\n1\n1");
}



TEST_CASE("Infix operators", "[Parsing]") {
    const auto src =
R"(
print = __builtin_print;
infix(+) + = (a, b) => __builtin_add(a, b);
infix(+) - = (a, b) => __builtin_sub(a, b);
x = 1 + 2 + 3 + 4;
y = 4 - 3 - 2 - 1;
print(x);
print(y);
)";

    REQUIRE(pie::test::run(src) == "10\n-2");
}


TEST_CASE("Var args3", "[Variadic]") {
    const auto src =
R"(
print = __builtin_print;

func1 = (a: String, ...args: ...Any, b: String): ...Int => args;

x: ...Int = func1("first", "last");
y: ...Int = func1("first", 1, 2, 3, "last");
print(x);
print(x...);
)";

    REQUIRE(pie::test::run(src) == ""); // not sure why it's not "\n\n" :)! I think Catch2 strips it
}


TEST_CASE("Var args2", "[Variadic]") {
    const auto src =
R"(
print = __builtin_print;

(es) => 1;
f = (...es: ...Any) => 1;
f();

f = (x, ...es: ...Any) => 1;
f();

f = (x, y, ...es: ...Any) => 1;
f();

f = (...es: ...Any, a) => 1;
f();

f = (...es: ...Any, a, b) => 1;
f();

f = (a, ...es: ...Any, b) => 1;
f();

)";

    REQUIRE_NOTHROW(pie::test::run(src));
}


TEST_CASE("Var args", "[Variadic]") {
    const auto src =
R"(
print = __builtin_print;

func2 = (x, y, z, a) => {
    print("x = ", x);
    print("y = ", y);
    print("z = ", z);
    print("a = ", a);

    "done";
};

out = (...As: ...Any) => {
    func = (a, b, c, ...args: ...Any) => func2(a = 300, As..., args...);

    func(1, 2, 3, 5);
};

out(10, 20);
)";



    REQUIRE(
        pie::test::run(src)
        == R"(x =  10
y =  20
z =  5
a =  300)"
    );
}



TEST_CASE("Any vs Func", "[Type]") {
    auto Any  = pie::type::builtins::Any();

    auto func = std::make_shared<pie::type::Func>( // functions taking 2 ints and returns an int
        std::vector{pie::type::builtins::Int(), pie::type::builtins::Int()},
        std::vector<pie::type::TypePtr>{},
        std::vector<pie::type::TypePtr>{},
        pie::type::builtins::Int()
    );


    REQUIRE(*Any  >  *func);
    REQUIRE(*Any  >= *func);

    REQUIRE_FALSE(*func >  *Any);
    REQUIRE_FALSE(*func >= *Any);
}


TEST_CASE("Variadics", "[Type]") {
    auto Any  = pie::type::builtins::Any();
    auto Int  = pie::type::builtins::Int();
    auto Int_var = std::make_shared<pie::type::Variadic>(pie::type::builtins::Int());
    auto Any_var = std::make_shared<pie::type::Variadic>(pie::type::builtins::Any());


    REQUIRE(*Int_var >  *Int);
    REQUIRE(*Int_var >= *Int);

    REQUIRE(*Any_var >  *Int_var);
    REQUIRE(*Any_var >= *Int_var);

    REQUIRE(*Any_var >  *Any);
    REQUIRE(*Any_var >= *Any);

    REQUIRE(*Any >  *Any_var);
    REQUIRE(*Any >= *Any_var);

    REQUIRE_FALSE(*Int_var == *Int);
    REQUIRE_FALSE(*Int == *Int_var);

    REQUIRE_FALSE(*Int >  *Int_var);
    REQUIRE_FALSE(*Int >= *Int_var);
}



TEST_CASE("Invalid Named Arguments", "[Params]") {
    const auto src1 =
R"(
print = __builtin_print;
add = (a, z: Double): Int => 0;

add(h = 1);
)";

    const auto src2 =
R"(
print = __builtin_print;
add = (a, z: Double): Int => 0;

add(z = 1);
)";


    REQUIRE_THROWS_MATCHES(pie::test::run(src1), std::runtime_error, Catch::Matchers::MessageMatches(Catch::Matchers::ContainsSubstring("Named argument")));
    REQUIRE_THROWS_MATCHES(pie::test::run(src2), pie::except::TypeMismatch, Catch::Matchers::MessageMatches(Catch::Matchers::ContainsSubstring("Type mis-match!")));
}


TEST_CASE("Named Arguments", "[Params]") {

    const auto src1 =
R"(
print = __builtin_print;
add = (x: Int, y, a: Int, b, c, d: Int, e: String, f, g, z: Double): Int => 0;

print(add(g = 7, 1, c = 3, 2, 4, 5, f = 6, 1, "", 1.0));
)";


    REQUIRE(pie::test::run(src1) == "0");
}

