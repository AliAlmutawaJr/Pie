# The Pie Programming Language Official Specification

### Index:
- [Chapter 1: Philosophy](#chapter-1-philosophy)
- [Chapter 2: Lexical Grammar](#chapter-2-lexical-grammar)
    - [2.1 Reserved Keywords](#21-reserved-keywords)
    - [2.2 Reserved Punctuation](#22-reserved-punctuation)
    - [2.3 Literal Values](#23-literal-values)
    - [2.4 Comments](#24-comments)
- [Chapter 3: Grammar](#chapter-3-grammar)
- [Chapter 4: Expressions](#chapter-4-expressions)
    - [4.1 Numbers](#41-numbers)
    - [4.2 Booleans](#42-booleans)
    - [4.3 Strings](#43-strings)
    - [4.4 Identifiers](#44-identifiers)
    - [4.5 Assignments](#45-assignments)
    - [4.6 Blocks](#46-blocks)
    - [4.7 Functions](#47-functions)
    - [4.8 Packs](#48-packs)
    - [4.9 Classes](#49-classes)
    - [4.10 Unions](#410-unions)
    - [4.11 Enums](#411-enums)
    - [4.12 Types](#412-types)
    - [4.13 Collections](#413-collections)
    - [4.14 Loops](#414-loops)
    - [4.15 Unpacking](#415-unpacking)
    - [4.16 Pattern Matching](#416-pattern-matching)
    - [4.17 Namespaces](#417-namespaces)
    - [4.18 Imports](#418-imports)
- [Chapter 5: Types](#chapter-5-types)
    - [5.1 Where Can Types Appear?](#51-where-can-types-appear)
    - [5.2 Builtin Types](#52-builtin-types)
    - [5.3 Custom Types](#53-custom-types)
    - [5.4 Values as Types](#54-values-as-types)
    - [5.5 Concepts](#55-concepts)
    - [5.6 Type Conversions](#56-type-conversions)
    - [5.7 Type Aliases](#57-type-aliases)
    - [5.8 Types as Parameters](#58-types-as-parameters)
- [Chapter 6: Operators](#chapter-6-operators)
    - [6.1 Syntax](#61-syntax)
    - [6.2 Operator Overloading](#62-operator-overloading)
    - [6.3 Scope](#63-scope)
    - [6.4 Syntax Parameters in Operators](#64-syntax-parameters-in-operators)
    - [6.5 Operator References](#65-operator-references)
- [Chapter 7: Syntax and Macros](#chapter-7-syntax-and-macros)
    - [7.1 Syntax Literals](#71-syntax-literals)
    - [7.2 Evaluation](#72-evaluation)
    - [7.3 Syntax Parameters](#73-syntax-parameters)
    - [7.4 Syntax Patterns](#74-syntax-patterns)
    - [7.5 Splicing](#75-splicing)
- [Chapter 8: Built-in Functions](#chapter-8-built-in-functions)


## Chapter 1: Philosophy
Pie is an expression-based language with dynamic, strong, gradual typing & user-defined operators aiming to be powerfully flexible and expressive.
At its core, Pie is just a collection of features deemed "cool" by its creator, Ali Almutawa Jr.

Pie has no built-in operators. Every operator, including `+`, is defined by the program (see [Chapter 6: Operators](#chapter-6-operators)).




## Chapter 2: Lexical Grammar


### 2.1 Reserved Keywords

**Keywords** are modifiers, in the sense that they modify the next token (or tokens) to something of a different meaning than it would be otherwise. Keywords may **not** be assigned to.

Pie has 15 keywords:
- `break`
- `class`
- `continue`
- `enum`
- `exfix`
- `import`
- `infix`
- `loop`
- `match`
- `mixfix`
- `prefix`
- `space`
- `suffix`
- `union`
- `use`

`true`, `false`, `self` and the built-in type names are values, not keywords (see [2.3 Literal Values](#23-literal-values)).

### 2.2 Reserved Punctuation

**Punctuation** are sigils and symbols (not including letters).
Punctuation may **not** be assigned to.


Pie reserves 16 punctuators:
- `(`
- `)`
- `{`
- `}`
- `,`
- `;`
- `:`
- `::`
- `=`
- `:=`
- `=>`
- `->`
- `.`
- `..`
- `...`
- `` ` `` (backtick)


### 2.3 Literal Values
**Literal Values or Built-in Values** are values which do not need importing. They are readily available in the language. These values include numbers, strings, built-in types, and functions with names that start with `__builtin_`. These values may be [assigned](#45-assignments) to.

Literal Values are summarized in the following list:
- `Any`
- `Bool`
- `Double`
- `false`
- `Int`
- `String`
- `Syntax`
- `true`
- `Type`
- `__builtin_*`
- All String Literals
- All number literals

`self` is not a literal value, but like the values above it is an ordinary name: inside a method it is bound to the object (see [4.9.1 Self](#491-self)).


### 2.4 Comments
There are 2 types of comments in Pie:

#### 2.4.1 Line Comments
Any text that is between `.:` and either a newline character `'\n'` or the end of file.

#### 2.4.2 Block Comments
Any text that is between `.::` and `::.`.



## Chapter 3: Grammar
A Pie program consists of 1 or more expressions, each followed by a `;`.
The grammar is stateful, so the grammar below is ambiguous, especially in `unary_op`, `binary_op`, `post_op`, `circum_op`, and `op_call`.

A more specified grammar with judgment rules to disambiguate it will be provided soon in newer versions of Pie. As of now, this should suffice.


```
program := (expr ";")+

expr :=
      num
    | bool
    | string
    | name
    | global_name
    | list
    | map
    | tuple
    | unit
    | grouping
    | block
    | comprehension
    | typing_context_type
    | syntax
    | assignment
    | inferred_assignment
    | unpackment
    | expansion
    | fix
    | unary_op
    | binary_op
    | post_op
    | circum_op
    | op_call
    | op_ref
    | closure
    | call
    | class
    | access
    | cascade
    | namespace
    | space_access
    | use
    | use_space
    | use_ops
    | use_fix
    | import
    | union
    | enum
    | match
    | loop
    | break
    | continue
    | unary_fold
    | separated_unary_fold
    | binary_fold
    | separated_binary_fold



int :=
      [0-9]+


double :=
      [0-9]+\.[0-9]+


num :=
      int | double


bool :=
      "true"|"false"


string :=
      \"([^\"\\]|\\.)*\"


name :=
      ^(?!\d+$)[a-zA-Z0-9\?!@#$%^&|*+~\-_\\\'\/<>\[\]]+$


global_name :=
      "::" name


list :=
      "{" (expr ("," expr)*)? "}"


map :=
      "{" ":" "}"
    | "{" expr ":" expr ("," expr ":" expr)* "}"


tuple :=
      "(" expr "," ")"
    | "(" expr ("," expr)+ ")"


unit :=
      "(" ")"


grouping :=
      "(" expr ")"


block :=
      "{" (expr ";")+ "}"


comprehension :=
      "{" "loop" (pattern ":")? expr ("," expr)? "=>" (expr | expr ":" expr) "}"


type :=
      expr
    | function_type
    | "(" (type ("," type)*)? ")"
    | "{" type "}"
    | "{" type ":" type "}"
    | "..." type


function_type :=
      "(" type_entries? (";" type_entries?)? (";" type_entries?)? ")" "->" type


type_entries :=
      type_entry ("," type_entry)*


type_entry :=
      type
    | name ":" type


typing_context_type :=
      ":" type


type_annotation :=
      ":" type


syntax :=
      "`" expr "`"


assignment :=
      expr "=" expr
    | name type_annotation? "=" expr


inferred_assignment :=
      name ":=" expr


unpack :=
      "{" (slot ("," slot)*)? "}"


slot :=
      expr? type_annotation? ("=" expr)?
    | "." name type_annotation? ("=" expr)?
    | "..." expr?
    | "..." unpack
    | unpack type_annotation?


unpackment :=
      unpack ("="|":=") expr


expansion :=
      expr "..."


closure :=
      "(" parameters ")" type_annotation? "=>" expr


parameters :=
      param_list? (";" param_list?)? (";" param_list?)?


param_list :=
      param ("," param)*


param :=
      "`" name "`"
    | "..." (name | unpack) (":" "..." type)?
    | (name | unpack | expr) type_annotation? ("=" expr)?


fix :=
      prefix
    | infix
    | suffix
    | exfix
    | mixfix


prec :=
      level ("+" | "-")?
    | ("LOW" | "HIGH") ("+" | "-")


level :=
      "keyword"
    | name


prefix :=
      "prefix" ("(" prec ")")? name "=" closure


infix :=
      "infix" ("(" prec ")")? name "=" closure


suffix :=
      "suffix" ("(" prec ")")? name "=" closure


exfix :=
      "exfix" name ":" name "=" closure


mixfix :=
      "mixfix" "(" prec ")" ":"? name (name | ":")* "=" closure


fix_kind :=
      "prefix" | "infix" | "suffix" | "exfix" | "mixfix"


op_ref :=
      fix_kind "::" name
    | fix_kind "::" "{" (name | ":")+ "}"


unary_op :=
      name expr


binary_op :=
      expr name expr


post_op :=
      expr name


circum_op :=
      name expr name


op_call :=
      (name (name|expr)*) | (expr name (name|expr)*)


call :=
      expr "(" (arg ("," arg)*)? ")"


arg :=
      expr
    | name "=" expr
    | expansion


class :=
      "class" "{" (assignment ";")* "}"


union :=
      "union" "{" ((type | expansion) ";")* "}"


variant :=
      name ("{" (variant_field ("," variant_field)*)? "}")?


variant_field :=
      type
    | name ":" type


enum :=
      "enum" "{" (variant ("," variant)*)? (";" (assignment ";")*)? "}"


access :=
      expr "." name
    | expr "." "{" expr "}"


cascade :=
      expr ".." name "(" (arg ("," arg)*)? ")"


namespace :=
      "space" name "{" (expr ";")+ "}"


space_access :=
      "::"? name "::" member
    | space_access "::" member


member :=
      name
    | "{" expr "}"


use :=
      "use" name ("::" name)+


use_space :=
      "use" "space" name ("::" name)*


use_ops :=
      "use" name ("::" name)* "::"


use_fix :=
      "use" fix_kind name ("::" name)* "::" name?


import :=
      "import" name


pattern :=
      "_"
    | slot
    | syntax


match :=
      "match" expr "{" (pattern ("," expr)? "=>" expr ";")+ "}"


loop :=
      "loop" ((pattern ":")? expr)? expr


break :=
      "break" expr


continue :=
      "continue"


unary_fold :=
      "(" expr name "..." ")"
    | "(" "..." name expr ")"


separated_unary_fold :=
      "(" expr name "..." name expr ")"


binary_fold :=
      "(" expr name expr name "..." ")"
    | "(" "..." name expr name expr ")"


separated_binary_fold :=
      "(" expr name expr name "..." name expr ")"
    | "(" expr name "..." name expr name expr ")"

```





## Chapter 4: Expressions

### 4.1 Numbers
Any number, integer or double, is a valid expression in Pie.
Pie uses big nums for its integer types, so `Int`s never overflow.

There are no negative number literals. `-3` is a [proper name](#441-proper-names), not a number. A negative number is made by applying an operator or a built-in function to a positive one, e.g. `__builtin_neg(3)`.

A number literal followed by `.` and digits is a `Double` literal: `2.1` is a number, even if `2` has been assigned an object.

The arithmetic built-ins keep whole numbers whole: dividing two `Int`s gives an `Int`, dropping the fractional part. If either argument is a `Double`, the result is a `Double`.

### 4.2 Booleans
Pie booleans have 2 literals: `true` and `false`.

### 4.3 Strings
Anything that starts and ends with quotes (`"`) is considered a string.

#### 4.3.1 Escapes
The following escape sequences are recognized:
- `\n`: new line
- `\t`: tab
- `\"`: double quote
- `\\`: backslash
- `\{` and `\}`: literal braces

#### 4.3.2 Interpolation
Every string is a format string. Braces inside a string hold an expression, whose value is converted to a string and inserted in its place:
```pie
name = "Pie";
age = 3;
s = "{name} is {age} years old.";
```
`s` is `"Pie is 3 years old."`.

The braces hold any expression, including ones that contain strings and collections:
```pie
s = "{ {3, 1, 4} } has three things";
```

### 4.4 Identifiers
Identifiers are names that bind to values. In other words, these practically behave like variables.

Identifier names can either be proper or improper as explained below.

#### 4.4.1 Proper Names
A name is proper if it has these three properties:
- Contain **NO** spaces
- Must **NOT** purely consist of numbers.
- Consist of the following sigils only:
    `abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789!@#$%^&|*+~-_\'/<>[]`

These identifiers are special because they can be annotated with a type, unlike improper names.

Since names may contain symbols, `n-1` is a single name, not `n` minus `1`. Operators must be separated from their operands by spaces.

#### 4.4.2 Improper Names
Any valid Pie expression, that is not a proper name already, is a valid improper name. This means that all the following are valid identifiers:
- `5`
- `"hello"`
- `func(x, y)`
- `1 + 2`

These identifiers cannot be annotated with a type.


### 4.5 Assignments
One can see the assignment operation as doing a _binding_ of the LHS item to the RHS once the assignment is done. Each scope is like a dictionary of LHS to RHS entries.

Assignments yield their newly bound value. For example, `1 + 1 = 11` is like creating an entry relating `'1 + 1'` to the _original_ value behind `11`. An original value comes from recursively following the mappings from LHS to RHS in the scopes until a value is found that has not been assigned to.

For example, if `11` has not been assigned to:
```
1 + 1 = 11;
.:: this gives 11 ::.
__builtin_print(1 + 1);
```

Otherwise, if `11` has been assigned to, including if `11` itself is assigned and so on:
```
.:: (other code before) ::.
11 = something;
1 + 1 = 11;
.:: this gives something's original value ::.
__builtin_print(1 + 1);
```

Only the exact expression is affected. Other expressions that happen to yield the same value are not:
```pie
2 + 2 = 5;
a = 2 + 2; .: 5
b = 2 * 2; .: 4
```

#### 4.5.1 Order Of Evaluation
Assignments evaluate their RHS before evaluating the LHS.

This means chained assignments will work as expected:
`x = y = z` will assign both `x` and `y` to the value of `z`.

#### 4.5.2 Generality Of Assignments
Any expression may be assigned to any other expression, which means the following assignments are all valid:
- `1 + 2 = "hi"`
- `func(1, 2) = true`
- `3 = 2 + 3`
- `1 = 0`

Expressions that are assigned to stay assigned until the end of their scope, like any other variable. `__builtin_reset(x)` undoes an assignment to the expression `x`.

#### 4.5.3 Type Annotations
Assignments can optionally have a type annotation.
Only proper names may be annotated:
- `x: Int = 1;`
- `y: String = "hi";`
- `true: Int = 5;`

The following programs are ill-formed:
- `1: Int = 5;`
- `1: String = "hi";`
- `1 + 2: Any = "hi";`
- `"bye": Any = true;`

A name declared without a type annotation has the type `Any`.

The program is ill-formed if a value that does not fit a variable's declared type is assigned to it.

#### 4.5.4 Declarations vs Assignments
When assigning to a variable for the first time, the assignment also declares the variable as a new variable. Any subsequent assignments will reassign to the existing variable.
*However*, if a subsequent assignment contained a type annotation, then that assignment will declare a new variable with a possibly different type.

**Example:**
The following program is well-formed:
```pie
x = 1;
x = 2;
x = "hi";


a: Bool = true;
a = false;


var: Int = 5;
var: String = "five";
```

The following program is ill-formed:
```pie
var: Int = 5;
var = "five";
```

#### 4.5.5 Scopes
Blocks, function bodies, class bodies and namespaces introduce scopes. An assignment to a name that already exists in an enclosing scope reassigns that name. An assignment with a type annotation always declares a new name in the current scope.

The following program is well-formed:
```pie
x = 5;
y = "hi";
{
    x = 10;
    y: Any = "bye";
};
.: x is 10 here
.: y is "hi" here
```

A name prefixed with `::` refers to the global name, even when an inner name hides it:
```pie
x = "global";
{
    x: String = "local";
    ::x = "changed from inside";
};
.: x is "changed from inside" here
```

#### 4.5.6 Inferred Types
`name := expr` declares `name` with the type of the value of `expr`:
```pie
x := 314;
y = 314;
```
The declared type of `x` is `Int`, and the declared type of `y` is `Any`.


### 4.6 Blocks
Blocks allow you to run multiple expression-statements as a single expression. They evaluate the expressions in order before then yielding the last value in them.
```pie
a = {
    x = 1;
    func(true);
    "hi";
};
```
`a` is assigned to `"hi"`.

**Note:** there is no such thing as an empty scope. The expression `{}` is an empty list. The semicolons are what separate blocks from lists: `{1, 2}` is a list, and `{1; 2;}` is a block that yields `2`.

### 4.7 Functions

Functions consist of 2 main parts, the parameter list, and the body.
`(a, b) => 1;`
This is a function that takes 2 arguments, `a` and `b`, and returns 1.

There is no `return`: a function yields the value of its body.

The parameter list may optionally contain type annotations for any of the parameters. The return type is also optional (before the fat arrow):
```pie
(i: Int, s: String, b: Bool, a: Any): Int => 0;
```
If a parameter or the return type is left un-annotated, its type becomes `Any`.

The program is ill-formed if an argument does not fit its parameter's type, or if a returned value does not fit the return type.

#### 4.7.1 Scope and Closures
A function body is a scope. Names are looked up where the function is written, not where it is called, and a function keeps access to the names around it after the enclosing function has finished:
```pie
adder = (n) => (x) => __builtin_add(x, n);
addTwo = adder(2);
r = addTwo(71);
```
`r` is `73`.

A name declared later in the enclosing scope does not change what an existing function refers to:
```pie
flavor = "apple";
make = () => {
    say = () => flavor;
    a = say();
    flavor: String = "cherry";
    b = say();
};
```
Both `a` and `b` are `"apple"`.

#### 4.7.2 Named Arguments
```pie
func = (a, b, c) => b;
result = func(5, c=10, a = 20);
```
`result` will be `5`.

Mixing between named arguments and positional arguments is allowed. Named arguments bind their parameters first, and positional arguments then fill the remaining parameters in order. If the name of a named-argument argument is not found in the parameter list, the program is ill-formed.

#### 4.7.3 Default Values
A parameter may have a default value, which is used when no argument is passed for it:
```pie
describe = (name, food = "pie") => food;

describe("Ali");               .: returns "pie"
describe("Sam", "muffins");    .: returns "muffins"
describe("Pie", food = "tarts"); .: returns "tarts"
```
Positional parameters with defaults must come after the positional parameters without defaults.

A default may refer to the parameters before it:
```pie
rectangle = (w, h = w) => __builtin_mul(w, h);
rectangle(3);     .: returns 9
rectangle(3, 14); .: returns 42
```

#### 4.7.4 Parameter Packs
A parameter pack is a parameter that swallows all the extra arguments in a function call.
To indicate that a parameter is a pack, its name is preceded by an ellipsis (`...`).
Packs are allowed to be empty!
```pie
reduce_to_one = (...x) => 1;

one      = reduce_to_one(1, "hi", true, {});
also_one = reduce_to_one();
```
A pack may be annotated with a pack type (see [5.2.4 Pack Types](#524-pack-types)): `(...xs: ...Int) => xs`.

At most, one parameter pack may be introduced per function.
The following program is ill-formed:
`(...p1, ...p2) => 0;`


However, other regular parameters are allowed, before and after the pack. They take their arguments first, and the pack gets what's left:

```pie
getFirstNum  = (first: Int, ...rest: ...Int) => first;
getFirstNum(1);       .: returns 1
getFirstNum(1, 2, 3); .: returns 1

getLastString = (...pack: ...String, last: String) => last;
getLastString("hi");                 .: returns "hi"
getLastString("hi", "bye", "what!"); .: returns "what!"

someOtherFunc = (a, b, ...pack, z) => z;
someOtherFunc(1, 2, 3);          .: returns 3
someOtherFunc(1, 2, 3, 4, 5, 6); .: returns 6
```

For more information about packs, check out [section 4.8 Packs](#48-packs).

#### 4.7.5 Walls
A `;` in a parameter list is a **wall**. A parameter list may contain up to 2 walls.
- Parameters before the first wall are **positional-only**: they can only be passed by position.
- Parameters after the last wall are **keyword-only**: they can only be passed by name.
- With 2 walls, the parameters between them can be passed either way.

| Parameter list | Positional-only | Either | Keyword-only |
| --- | --- | --- | --- |
| `(a, b)` | | `a`, `b` | |
| `(a, b;)` | `a`, `b` | | |
| `(; a, b)` | | | `a`, `b` |
| `(a; b)` | `a` | | `b` |
| `(a; b;)` | `a` | `b` | |
| `(; a; b)` | | `a` | `b` |
| `(a; b; c)` | `a` | `b` | `c` |

The program is ill-formed if a positional-only parameter is passed by name, or a keyword-only parameter by position.

Since keyword-only parameters are never filled by position, their defaults may appear in any order: `(; mode = "fast", target)` is well-formed.

A wall after a pack lets parameters follow the pack without being swallowed by it:
```pie
row = (...cells; end = "|") => end;
row(3, 1, 4);            .: returns "|"
row(3, 1, 4, end = "-"); .: returns "-"
```

#### 4.7.6 Syntax Parameters
A parameter written in backticks is a syntax parameter. Its argument is not evaluated: the parameter receives the argument's code as a `Syntax` value. See [7.3 Syntax Parameters](#73-syntax-parameters).

#### 4.7.7 Pattern Parameters
A parameter may be any unpacking pattern (see [4.15 Unpacking](#415-unpacking)). The argument is unpacked into the pattern when the function is called. A type annotation after the pattern is checked before the argument is unpacked:
```pie
Cat = class { name = "Cake"; age = 3; };

intro = ({name, age}: Cat) => name;
```
A pack may also be a pattern, in which case every argument it collects is unpacked with that pattern, and each name in the pattern collects into a pack:
```pie
namesOf = (...{names, ages}) => names;
namesOf({"Ali", 30}, {"Pie", 3}); .: returns the pack "Ali", "Pie"
```

A parameter may also be named by an improper name, since a parameter is an assignment that happens when the function is called:
```pie
infix + = (a, b) => __builtin_add(a, b);
f = (1 + 1) => 1 + 1;
f(3); .: returns 3
```

#### 4.7.8 Duplicate Parameter Names
Parameters may share a name. Named arguments fill parameters with the same name in order, and inside the body, the name refers to the last of them:
```pie
f = (a, a, b) => a;
f(a = 1, a = 2, 3); .: returns 2
```

#### 4.7.9 Auto Currying
Functions in Pie will be curried if the number of arguments is less than the number of parameters.

```pie
add = (a, b) => __builtin_add(a, b);
add3 = add(3);

eight = add3(5);
```

A missing keyword-only argument without a default also curries:
```pie
greet = (; name, greeting = "Hello") => __builtin_concat(greeting, name);
welcome = greet(greeting = "Welcome");
s = welcome(name = "Ali");
```

Calling a function that expects arguments without any arguments will yield the same function back:
```pie
f1 = (a, b, c) => 1;
f2 = f1();
```
`f1` and `f2` are the same function.

\
If a parameter pack is present in the function's parameter list, then currying will only happen if the number of arguments is less than the number of non-pack parameters.
If the number of arguments is more than the index of the position of the pack in the parameter list, then the pack is consumed from the parameter list and is introduced as an empty pack inside the environment of the resulting function. Basically, as if an empty pack was passed as an implicit argument to the pack parameter.
Example:
```pie
func = (a, b, ...pack, c, d) => 0;

f1 = func(1);
f2 = func(1, 2);
f3 = func(1, 2, 3);
f4 = func(1, 2, 3, 4);
f5 = func(1, 2, 3, 4, 5);
```
- `f1` is `(b, ...pack, c, d) => 0`
- `f2` is `(...pack, c, d) => 0`
- `f3` is `(d) => 0`
- `f4` is `0`
- `f5` is `0`

#### 4.7.10 Function Types
Variables assigned to functions could be annotated with function types:
```pie
Int2Int: (Int) -> Int = (x: Int): Int => 1;

String2Int: (String) -> Int = (s: String): Int => 1;

getBool: () -> Bool = (): Bool => true;
```

See [5.2.3 Function Types](#523-function-types) and [5.6.3 Function Types Conversions](#563-function-types-conversions) to see what conversions are allowed.


#### 4.7.11 Everything Is A Function
Any variable is considered to be a nullary function which yields its own value:
```pie
x = 5;
a = x;
b = x();
```
Both `a` and `b` are `5`.


### 4.8 Packs
A pack is a sequence of values that travels together. Packs are introduced by:
- parameter packs (see [4.7.4 Parameter Packs](#474-parameter-packs)),
- rest slots in unpacking patterns (see [4.15.3 Rest Slots](#4153-rest-slots)),
- `__builtin_into_pack(list)`, which turns a list into a pack.

`__builtin_len` and `__builtin_get` work on packs, and `loop` iterates over them. A pack is printed as its values separated by commas.

#### 4.8.1 Expansions
Packs may be expanded using a trailing ellipsis (`...`). Expansions are allowed in function calls (including constructor calls), lists, tuples and unions.
```pie
makePack = (...ps) => ps;
func = (a, b, c) => c;

pack = makePack(1, 2, 3);

func(pack...);
```
The last line is the expansion. Parameters `a`, `b`, and `c` become `1`, `2`, and `3` respectively.

Note that if the ellipsis weren't present, then parameter `a` would become the pack containing `1, 2, 3`:
```pie
func(pack, true, 3.14);
```
`b` and `c` become `true` and `3.14` respectively.

In lists and tuples:
```pie
both = (...xs) => {xs..., xs...};
wrap = (...xs) => (0, xs..., 9);
```
`both(2, 71)` is `{2, 71, 2, 71}`, and `wrap(3, 1, 4)` is `(0, 3, 1, 4, 9)`.

#### 4.8.2 Member Access
Accessing a member of a pack accesses that member of every element, and yields a pack of the results. Accesses chain:
```pie
Person = class { name = ""; boss = 0; };
bosses = (...people) => people.boss.name;
```

#### 4.8.3 Fold Expressions
Fold expressions are expressions that operate on packs (see section [4.7.4 Parameter Packs](#474-parameter-packs)).

A fold expression is a binary operator that operates on a pack and ellipsis. The expression must be surrounded by parentheses. Any infix operator may be used.

There are 8 kinds of fold expressions, which are the cartesian product of these types of folds:
- Unary vs Binary Fold
- Left vs Right Fold
- Normal vs Separated Fold


##### 4.8.3.1 Unary Fold Expression:
Unary fold expressions do **not** have an initial value. This means one **cannot** fold over an empty pack.

- Left Folds:
    ```pie
    func = (...pack) => (pack + ...);
    func(1, 2, 3, 4);
    ```
    The expression above unfolds to:
    `(((1 + 2) + 3) + 4)`.

- Right Folds:
    ```pie
    func = (...pack) => (... + pack);
    func(1, 2, 3, 4);
    ```
    The expression above unfolds to:
    `(1 + (2 + (3 + 4)))`.

The following program is ill-formed because the pack is empty:
```pie
func = (...pack) => (pack + ...);
func();
```


##### 4.8.3.2 Binary Fold Expression
Binary fold expressions have an initial value, which goes at the opposite side of the ellipsis.

- Left Folds:
    ```pie
    init = 10;
    func = (...pack) => (init + pack + ...);
    func(1, 2, 3, 4);
    ```
    The expression above unfolds to:
    `((((10 + 1) + 2) + 3) + 4)`.

- Right Folds:
    ```pie
    init = 10;
    func = (...pack) => (... + pack + init);
    func(1, 2, 3, 4);
    ```
    The expression above unfolds to:
    `(1 + (2 + (3 + (4 + 10))))`.

In the case of an empty pack, the expression yields the initial value:
```pie
init = 10;
func = (...pack) => (init + pack + ...);
x = func();
```
`x` is `10`.



##### 4.8.3.3 Separated Fold Expressions
Separated fold expressions add the ability to add separators between each operation. The separator goes on the opposite side of the pack.
Separated fold expressions, too, have a left-right, unary-binary counterpart.

- Unary Left Folds:
    ```pie
    separator = 5;
    func = (...pack) => (pack + ... + separator);
    func(1, 2, 3, 4);
    ```
    The expression above unfolds to:
    `((((((1 + 5) + 2) + 5) + 3) + 5) + 4)`.

- Unary Right Folds:
    ```pie
    separator = 5;
    func = (...pack) => (separator + ... + pack);
    func(1, 2, 3, 4);
    ```
    The expression above unfolds to:
    `(1 + (5 + (2 + (5 + (3 + (5 + 4))))))`.

Separated unary folds also don't support empty packs.

- Binary Left Folds:
    ```pie
    init = 10;
    separator = 5;
    func = (...pack) => (init + pack + ... + separator);
    func(1, 2, 3, 4);
    ```
    The expression above unfolds to:
    `((((((((10 + 5) + 1) + 5) + 2) + 5) + 3) + 5) + 4)`.

- Binary Right Folds:
    ```pie
    init = 10;
    separator = 5;
    func = (...pack) => (separator + ... + pack + init);
    func(1, 2, 3, 4);
    ```
    The expression above unfolds to:
    `(1 + (5 + (2 + (5 + (3 + (5 + (4 + (5 + 10))))))))`.

Just like normal binary fold expressions, if the pack is empty, the expression yields the initial value.

The operator next to the separator may differ from the operator next to the pack. `(xs + ... - 1)` adds the elements, and subtracts `1` between them:
```pie
odd = (...xs) => (xs + ... - 1);
odd(3, 1, 4, 1, 5);
```
The expression above unfolds to:
`((((((((3 - 1) + 1) - 1) + 4) - 1) + 1) - 1) + 5)`, which is `10`.


### 4.9 Classes
Classes are first class citizens in Pie:
```pie
Human = class {
    name: String = "";
    age = 0;

    setAge = (a: Int) => age = a;
};
```
The class must consist of assignment expressions only. Every member needs an initial value.

Members are accessed with `.`: `h.name`. A method may read and assign the object's members by name.

#### 4.9.1 Self
Data members that are assigned to functions, AKA methods, have access to a special variable with the name `self`. This variable is a reference to the object itself. Anything that can be done to an object, can also be done with a `self` reference.

#### 4.9.2 Constructors
Every class is provided with a constructor that initializes the data members in the order they appear in the class. Arguments may also be passed by member name, like named arguments to a function.

If a class member is initialized through the constructor, its initializer expression is never executed.

If no value is provided for a data member in the constructor call, its initializer value is used as a default. An initializer may refer to the members before it.

```pie
C = class {
    a = 0;
    b: String = "";
    c: Bool = false;
};

object1 = C();
object2 = C(10, "hi");
object3 = C(10, "hi", true);
object4 = C(c = true);
```
- In `object1`, `a` is `0`, `b` is `""`, and `c` is `false`
- In `object2`, `a` is `10`, `b` is `"hi"`, and `c` is `false`
- In `object3`, `a` is `10`, `b` is `"hi"`, and `c` is `true`
- In `object4`, `a` is `0`, `b` is `""`, and `c` is `true`

```pie
Box = class {
    w = 2;
    h = __builtin_mul(w, 3);
};
```
`Box().h` is `6`, `Box(7).h` is `21`, and `Box(7, 1).h` is `1`.

#### 4.9.3 Reference Semantics
Objects are shared, not copied. Assigning an object to another name, or passing it to a function, refers to the same object:
```pie
Box = class { v = 0; };
a = Box(1);
b = a;
b.v = 314; .: a.v is 314 too
```

#### 4.9.4 Hidden Members
Members whose names start with two underscores (`__`) are hidden. They are members like any other, but are left out when the object is printed, unless `__builtin_print` is called with `show_hidden = true`.

`__builtin_object_has(obj, "name")` yields whether `obj` has a member called `name`.

#### 4.9.5 Special Methods
A class may define methods with the following names to change how its objects behave:
- `toString`: a nullary method returning a `String`. Its result is used when the object is printed.
- `hasNext` and `next`: nullary methods that make the object iterable (see [4.14.3 Iteration](#4143-iteration)).
- `matched`: a nullary method whose result is matched in place of the object in a `match` expression (see [4.16.4 Custom Matching](#4164-custom-matching)).
- `call`: makes the object callable. Calling the object calls its `call` method with the same arguments, with `self` bound to the object:
    ```pie
    Counter = class {
        count = 0;
        call = (step) => count = __builtin_add(count, step);
    };

    c = Counter();
    c(3);
    c(14); .: c.count is 17
    ```

#### 4.9.6 Cascades
`object..method(args)` calls the method and yields the *object* instead of the method's result. Cascades chain:
```pie
Order = class {
    items = {};
    add = (item) => __builtin_push(items, item);
};

order = Order()..add("apple pie")..add("tea");
```

#### 4.9.7 Expression Members
An assignment to an improper name inside a class gives the class a member whose name is that expression. Inside the class, the expression refers to the member. Outside, the member is accessed with `.{expression}`:
```pie
Oven = class {
    1 + 1 = "a joke only this oven gets";
    tell = () => 1 + 1;
};

oven = Oven();
a = oven.tell();
b = oven.{1 + 1};
```
Both `a` and `b` are `"a joke only this oven gets"`, while `1 + 1` outside the class is unaffected.

Expression members are ordinary members in every other way: they take their turn in the constructor's argument order, they can be unpacked, and they can be assigned.

#### 4.9.8 Duplicate Member Names
Members may share a name. Positional construction and unpacking treat them as separate members in the order they are written, and named unpacking claims them in order.


### 4.10 Unions
Unions allow for a variable's data to have one of multiple possible types:

```pie
U: Type = union {
    Int;
    Double;
    String;
};

x: U = 1;
y: U = 3.14;
z: U = "Hello";
```
Unions also work with user-defined types.

A pack of types may be expanded inside a union:
```pie
makeUnion = (...types) => union { types...; };
Basic = makeUnion(Int, String, Bool);
```


### 4.11 Enums
An enum is a fixed set of _variants_, optionally followed by members:
```pie
Option = enum {
    None,
    Some { Any };

    unwrapOr = (fallback) => match self {
        {v}: Some => v;
        _ => fallback;
    };
};
```
Variants are separated by commas. A `;` after the last variant starts the members, which follow the same rules as the body of a class (see [4.9 Classes](#49-classes)). Without members, the `;` may be left out.

`enum` is an expression, so a function may build and return an enum. This is how generic enums are made:
```pie
OptionOf = (T: Type) => enum { None, Some { T } };
IntOption = OptionOf(Int);
```

#### 4.11.1 Variants
Every variant is a type. A variant may list the types of the data it carries in braces. A variant without braces carries no data, and is the same as a variant with empty braces: `None` and `None { }` are equivalent.

The data may be named, by writing a name and a colon before a type:
```pie
Point = enum { At { x: Int, y: Int } };
```

Accessing a variant through its enum (`Option.Some`) yields the variant's type.

#### 4.11.2 Construction
Calling a variant constructs a value of that variant. The arguments are the variant's data, in order, and must fit the types the variant lists:
```pie
a = Option.None();
b = Option.Some(5);
```
A variant without data must still be called: `Option.None` is the type, `Option.None()` is a value.

Named data may also be passed by name:
```pie
p = Point.At(y = 71, x = 2);
```

The program is ill-formed if the number of arguments differs from the number of types the variant lists, or if an argument does not fit its type.

A variant is a value, and may be stored and called later:
```pie
wrap = Option.Some;
o = wrap(3);
```

A variant may carry values of its own enum, which allows recursive enums.

#### 4.11.3 Members and Self
Every value of the enum, whatever its variant, has the enum's members. Methods have access to `self`, which refers to the variant value (see [4.9.1 Self](#491-self)).

Inside the enum's members, its variants may be named without the enum's name. A member may have the same name as a variant, in which case the bare name refers to the member inside the enum, and the variant remains reachable through the enum (`Option.Some`).

A variant's data is not a member: `.` only accesses the enum's members. The data is only reachable through unpacking.

#### 4.11.4 Matching and Unpacking
A variant value is matched with a type pattern on its variant. A list pattern before the type takes the variant's data apart by position:
```pie
describe = (o: Option) => match o {
    : Option.None    => "nothing";
    {v}: Option.Some => "something";
};
```
Named data may also be unpacked by name: `{.y, .x} = Point.At(3, 14);`.

A list that is not a variant value never matches a variant, even if it holds data of the right types. Variants that carry the same kinds of data are still different variants.

#### 4.11.5 Equality
Two variant values are equal if and only if they are the same variant, their data is equal element by element, and their members are equal.


For the typing rules of enums, see [5.3.3 Enums](#533-enums).


### 4.12 Types
See [Chapter 5: Types](#chapter-5-types).


### 4.13 Collections

#### 4.13.1 Lists
Lists in Pie are a comma-separated-expressions wrapped with opening and closing curly braces.

- `{}` is an empty list
- `{1}` is a list containing the integer `1`
- `{true, 5, "hi"}` is a list with 3 elements

Lists are mutable. Elements are indexed from `0`.


#### 4.13.2 Maps
Key-value pairs where the key and the value are separated by a colon (`:`) and the pairs are separated by commas (`,`). Keys may be any value.
- `{:}` is an empty map
- `{"one": 1}` map with key `"one"` mapped to value `1`
- `{1: 2, true: "yes"}` map containing 2 pairs

#### 4.13.3 Tuples
Tuples are comma-separated expressions wrapped with parentheses. A tuple with one element requires a trailing comma, since a single parenthesized expression is a grouping.
- `(2, 71)` is a tuple with 2 elements
- `(3,)` is a tuple with 1 element
- `(3)` is the integer `3`

Tuple elements are indexed from `0`.

#### 4.13.4 Unit
`()`, the empty tuple, is Pie's unit value. Its type is also written `()`.

#### 4.13.5 Comprehensions
A loop inside braces, with `=>` before a value, builds a list of the values of every round:
```pie
squares = { loop i : 6 => __builtin_mul(i, i) };
```
`squares` is `{0, 1, 4, 9, 16, 25}`.

A `,` and a condition after the iterated expression keep only the rounds where the condition is `true`. A value of the form `key : value` builds a map instead:
```pie
odds    = { loop i : 10, __builtin_eq(__builtin_mod(i, 2), 1) => i };
doubled = { loop i : 3 => i : __builtin_mul(i, 2) };
```

Without the `=>`, a loop inside braces is a list containing one element: the value of the loop.


### 4.14 Loops
There is one loop expression, `loop`. It has an optional loop variable, an optional iterated expression, and a body:
```
loop body
loop expr body
loop var : expr body
```

#### 4.14.1 Counting
If the iterated expression is an `Int`, the body runs that many times. The loop variable counts from `0`. Without a loop variable, the count is bound to `_`:
```pie
loop i : 3 __builtin_print(i);
loop 3 __builtin_print(_);
```
Both print `0`, `1` and `2`.

#### 4.14.2 Conditions
If the iterated expression is a `Bool`, the body runs as long as the expression is `true`. The expression is evaluated again before every round.

Without an iterated expression, the loop runs forever, until it is stopped by `break`.

#### 4.14.3 Iteration
If the iterated expression is a list, a tuple, a pack or a string, the body runs once per element, with the loop variable bound to the element. A string is iterated one character at a time.

An object with `hasNext` and `next` methods is also iterable: the loop calls `next()` for every round, as long as `hasNext()` yields `true`.

The loop variable may be an unpacking pattern (see [4.15 Unpacking](#415-unpacking)), in which case every element is unpacked into it.

#### 4.14.4 Break and Continue
`break expr` stops the innermost loop, which then yields the value of `expr`. `break` takes everything after it as its value, so it must be parenthesized inside a larger expression.

`continue` stops the current round and starts the next one.

`break` and `continue` are expressions, and like any expression, they may be assigned to.

#### 4.14.5 The Value of a Loop
A loop stopped by `break` yields the value given to `break`. Otherwise, a loop yields the value of its last round.
```pie
firstBig = loop x : {3, 1, 4, 15, 9} {
    __builtin_conditional(__builtin_gt(x, 10), (break x), 0);
};
```


### 4.15 Unpacking
A list of slots in braces, on the left of `=`, is an **unpackment**. It takes the value on the right apart and assigns each part to its slot:
```pie
{a, b, c} = {3, 1, 4};
{x, y} = (2, 71);
```

Lists, tuples, objects and variant values may be unpacked. Objects are unpacked member by member, in the order the members are written. Variant values are unpacked by their data.

An unpackment yields the value being unpacked, so unpackments chain: `{a, b} = pair = {2, 71};`.

#### 4.15.1 Slots
A slot is matched with the element at the same position. A slot consists of:
- An optional target: anything that may be assigned to, such as a name or a member access (`p.flavor`).
- An optional type annotation. The program is ill-formed if the element does not fit the type.
- An optional value, written `= value`. The program is ill-formed if the element is not equal to the value.

A slot with no target checks its element without keeping it:
```pie
{: Int, = 1, : Int = 4} = {3, 1, 4};
```

#### 4.15.2 Length
Without a rest slot, the pattern must account for every element. The program is ill-formed if a list or tuple with more or fewer elements than the pattern has slots is unpacked:
```pie
{a, b} = {3, 1, 4};      .: ill-formed
{a, b, ...} = {3, 1, 4}; .: well-formed
```

#### 4.15.3 Rest Slots
`...name` collects the remaining elements into a pack. A bare `...` skips the remaining elements. A rest slot may appear anywhere in the pattern:
```pie
{first, ...rest} = {3, 1, 4, 1};
{...init, last} = {3, 1, 4, 1};
{head, ..., tail} = {"a", "b", "c", "d"};
```

`...` followed by a pattern unpacks every remaining element with that pattern. Each name in the pattern collects into a pack:
```pie
Person = class { name = ""; age = 0; };
{...{names, ages}} = {Person("Ali", 30), Person("Pie", 3)};
```
`names` is the pack `"Ali", "Pie"`, and `ages` is the pack `30, 3`.

#### 4.15.4 Nested Patterns
A slot may itself be a pattern, optionally followed by a type annotation:
```pie
{x, {y, z}} = {3, {1, 4}};
```

#### 4.15.5 Named Slots
A slot written `.name` takes the member called `name`, wherever it is. Named slots may have a type annotation and a value, like positional slots. The program is ill-formed if the member does not exist.
```pie
Human = class { name = ""; age = 0; };
{.age, .name} = Human("Pie", 2);
```

Named slots claim their members first. Positional slots then take the remaining members in order, and a rest slot takes whatever remains after that:
```pie
C = class { a = 1; b = 2; c = 3; d = 4; };
{.c, x, y} = C();
```
`c` is `3`, `x` is `1`, and `y` is `2`.

#### 4.15.6 Inferred Types
An unpackment written with `:=` declares every target with the type of its element (see [4.5.6 Inferred Types](#456-inferred-types)).


### 4.16 Pattern Matching
`match` compares a value against a list of cases, and evaluates the body of the first case whose pattern matches. Each case is `pattern => body;`, and the `match` expression yields the value of that body.
```pie
say = (n) => match n {
    = 1 => "one";
    = 2 => "two";
    _   => "lots";
};
```
If no case matches, the program is ill-formed.

#### 4.16.1 Patterns
Every slot and pattern from [4.15 Unpacking](#415-unpacking) is a valid case pattern. In a case, a pattern that fails to fit does not make the program ill-formed: the case simply doesn't match, and the next case is tried. In addition:
- `_` matches anything.
- A plain name matches anything, and binds the value to that name.
- `= value` matches values equal to `value`.
- `: Type` matches values of that type.
- A pattern followed by `: Type` matches only if both match.
- A named slot whose member does not exist makes its case not match.
- A syntax literal matches code (see [7.4 Syntax Patterns](#74-syntax-patterns)).

```pie
area = (shape) => match shape {
    {r}: Circle  => __builtin_mul(3, __builtin_mul(r, r));
    {w, h}: Rect => __builtin_mul(w, h);
};
```

#### 4.16.2 Guards
A `,` and a condition after a pattern make a guard. The case only matches if the pattern matches and the condition, evaluated with the pattern's names bound, is `true`:
```pie
sign = (n) => match n {
    x, __builtin_lt(x, 0) => "negative";
    = 0                   => "zero";
    _                     => "positive";
};
```

#### 4.16.3 Class Types in Cases
In a case, `: C` for a class `C` only matches objects that were built from `C`. An object with all of `C`'s members, built from another class, does not match. This differs from type checking elsewhere (see [5.3.1.2 Subtyping](#5312-subtyping)).

#### 4.16.4 Custom Matching
If the value being matched is an object with a `matched` method, the result of calling `matched()` is matched in place of the object:
```pie
Pie = class {
    flavor = "apple";
    slices = 8;
    eaten = 0;
    matched = () => {flavor, __builtin_sub(slices, eaten)};
};

left = (p) => match p {
    {f, = 0} => "none left";
    {f, n}   => "some left";
};
```


### 4.17 Namespaces
A namespace groups names under one name. It is declared with `space`, and its members are accessed with `::`:
```pie
space bakery {
    owner = "Pie";
    open = (hour) => __builtin_geq(hour, 7);
};

o = bakery::owner;
```
The body of a namespace is evaluated once, when the namespace expression is evaluated, and may contain any expressions. A namespace expression yields the value of the last expression in its body. A namespace with an empty body is ill-formed.

Namespaces may be nested: `bakery::menu::special`.

A namespace declared inside a block only exists in that block.

#### 4.17.1 Reopening
Declaring a namespace that already exists adds to it. The body of the new declaration sees the members declared before:
```pie
space shop { a = 2; };
space shop { b = 71; };
```

Members may be assigned from outside the namespace: `shop::a = 314;`.

#### 4.17.2 Expression Members
An assignment to an improper name inside a namespace gives the namespace a member whose name is that expression. It is accessed by writing the expression in braces after the `::`:
```pie
space x {
    2 + 3 = 4;
};
a = x::{2 + 3};
```
The braces are required. `x::{2 + 3}` does not evaluate `2 + 3` inside `x`: it selects the member whose name is the expression `2 + 3`.

#### 4.17.3 Use
`use` brings names from a namespace into the current scope. A name brought in by `use` is a reference to the member in the namespace, so assignments to either are seen by both.

| Expression | Brings in |
| --- | --- |
| `use x::a;` | the member `a` of `x` |
| `use space x;` | every member of `x` |
| `use x::;` | every operator in `x` |
| `use infix x::+;` | only the infix `+` from `x` |
| `use prefix x::-;` | only the prefix `-` from `x` |
| `use infix x::;` | every infix operator in `x` |

Any operator kind may be used in place of `infix` and `prefix` above.

`use space` inside a namespace makes the brought-in names members of that namespace too:
```pie
space kitchen { space oven { heat = 180; }; };
space front { use space kitchen; };
h = front::oven::heat;
```


### 4.18 Imports
`import name` evaluates the file `name.pie` and makes its namespaces available. Names declared outside a namespace in the imported file stay private to it.

The `import` expression yields the value of the last expression in the imported file.

#### 4.18.1 The Zen of Pie
`import self` does not import a file. It prints the Zen of Pie:
```
The Zen of Pie, by Ali Almutawa Jr.

Express yourself.
Be unique, but still familiar.
Having the option is better than not.
More control to you.
You decide what operates.
null is void.
Break the rules.
Be whimzy, be quirky.
Code is art.
You're an artist..
not a good one,
but a great one.
Steal. Every. Idea.
Don't forget to have fun.
There are no mistakes with art.
```
preceded by the word "pie" drawn in ASCII art. The first `import self` in a program yields `""`. Every later one yields `314`.




## Chapter 5: Types

### 5.1 Where Can Types Appear?

#### 5.1.1 Variable Declarations
`name: type = expr`
#### 5.1.2 Function Parameters
`(x: type) => body`

#### 5.1.3 Function Return Type
`(): type => body`

#### 5.1.4 Unpacking Slots
`{x: type} = expr`

#### 5.1.5 Typing Context
A typing context is anywhere in the program that an expression is expected, but a type is needed. To enter a typing context, prefix the type with a colon (`:`). This tells the parser to expect a type rather than an expression.
For example, `(Int, Int)` on its own is a tuple holding two types, not the type of a pair:
```pie
Pair1 = (Int, Int);  .: a tuple of two types
Pair2 = :(Int, Int); .: the type of a pair of Ints

p: Pair2 = (2, 71);
```
Typing context can also be entered even if there isn't a need to. The following program is well-formed:
```pie
i1 = Int;
i2 = :Int;
```


### 5.2 Builtin Types
#### 5.2.1 Primitive Types:
- `Any`: can represent any value
- `Bool`: represents only `true` and `false`
- `Double`
- `Int`
- `String`
- `Syntax`: represents code (see [Chapter 7: Syntax and Macros](#chapter-7-syntax-and-macros))
- `Type`: represents types
- `()`: represents only the unit value `()`


#### 5.2.2 Collection Types
- `{type}`: list type
- `{type1: type2}`: map type
- `(type1, type2, ...)`: tuple type, with one type per position

#### 5.2.3 Function Types
A function type lists its parameter types in parentheses, then `->`, then the return type.

Examples:
- `(Int, Double) -> String`
    A function that takes an `Int` and a `Double` and returns a `String`.

- `() -> Any`
    A function that takes no arguments and returns `Any`.

Function types may contain walls. Keyword-only entries must be named, since they are passed by name:
- `(Int; color: String) -> Any`
    A function that takes an `Int` by position and a `String` named `color` by name.

Positional-only parameters and parameters that may be passed either way are written the same in a type, since a type has no names to pass them by. The type of `(a; b; c) => 0` is `(Any; Any; c: Any) -> Any`.

`=>` always makes a function, and `->` always makes a function type.

#### 5.2.4 Pack Types
Any type that is preceded with ellipsis:
- `...type`

Every value in a pack annotated with `...T` must fit `T`.

#### 5.2.5 Default Values
Calling a type with no arguments constructs its default value:

| Type | Default value |
| --- | --- |
| `Int` | `0` |
| `Double` | `0.0` |
| `Bool` | `false` |
| `String` | `""` |
| `{T}` | `{}` |
| `{K: V}` | `{:}` |
| `...T` | an empty pack |
| `union { T; ... }` | the default value of its first type |

A class is called to construct an object (see [4.9.2 Constructors](#492-constructors)), and an enum variant to construct a variant value (see [4.11.2 Construction](#4112-construction)).

The program is ill-formed if any other type is called, including `Any`, `Type`, `Syntax`, function types, enums, and the empty union. It is also ill-formed if arguments are passed to a type that is not a class or a variant.

### 5.3 Custom Types
#### 5.3.1 Classes
##### 5.3.1.1 Syntax & Semantics
See [4.9 Classes](#49-classes).

##### 5.3.1.2 Subtyping
Pie is **structurally typed**, which means it follows a structural hierarchy.

`ClassA` is considered a subtype of `ClassB` if and only if all the members of `ClassB` exist in `ClassA` with the same type.

Example:
```pie
Human: Type = class {
    name: String = "";
    age = 0;
};

Named: Type = class {
    name: String = "default";
};

h = Human("Pie", 2);
n: Named = h;

n.name = "Cake"; .: changes h.name too
```

The one exception is the type pattern in a `match` case (see [4.16.3 Class Types in Cases](#4163-class-types-in-cases)).

##### 5.3.1.3 Views
A value passed to a parameter or pack annotated with a class type is seen through that type: inside the function, only the members of the annotated class are accessible.
```pie
Named = class { name = ""; };
Person = class { name = ""; age = 0; };

f = (...ns: ...Named) => __builtin_get(ns, 0).age;
f(Person("Pie", 3)); .: ill-formed, Named has no member age
```

#### 5.3.2 Unions
See [4.10 Unions](#410-unions).

#### 5.3.3 Enums
##### 5.3.3.1 Syntax & Semantics
See [4.11 Enums](#411-enums).

##### 5.3.3.2 Subtyping
Enums are **structurally typed**, like classes. The name of a variant is part of its structure, the same way the names of a class's members are.

A variant value fits a variant type `E.V` if and only if the value's variant has the same name as `V`, its data fits the types `V` lists, and it has all the members of `E` with the same types.

A variant value fits an enum type `E` if and only if it fits one of `E`'s variant types.

Which enum created the value does not matter. The value keeps its own members, so its methods are the ones it was created with:
```pie
E1 = enum { A; f = () => 1; };
E2 = enum { A; f = () => 2; };

x: E1 = E2.A();
x.f(); .: yields 2
```


### 5.4 Values as Types
Values can be used as types in Pie. A variable with a given type that is a value will only be able to be assigned to that value itself. This can be used to imitate constants.
```pie
x: 1 = 1;
y: "hi" = "hi";
z: true = true;
```
This, on its own, is not useful. However, paired with unions, it can be very powerful:
```pie
OneToThree: Type = union { 1; 2; 3; };

x: OneToThree = 1;
x = 2;
x = 3;
```

### 5.5 Concepts
Concepts are unary predicate functions which are used as type constraints. A function that returns a `Bool` may be used as a type, and a value fits it if and only if the function returns `true` for it.

This program is ill-formed:
```pie
MoreThan10 = (x) => __builtin_gt(x, 10);
a: MoreThan10 = 5;
```
This program is well-formed:
```pie
MoreThan10 = (x) => __builtin_gt(x, 10);
a: MoreThan10 = 15;
```

Concepts also allow for what's known as "Design by Contract" where pre-conditions are the types of the arguments, and the post-condition is the return type.


### 5.6 Type Conversions

#### 5.6.1 Implicit Conversions
Implicit Conversion is the event of assigning a value of some type to a variable declared with some other type without explicit casting.

A type is said to be convertible to another type if it can be implicitly converted to the other type.


#### 5.6.2 Allowed Conversions
Only the following conversions are allowed to happen implicitly.
- Any type -> `Any`
- Any type `T` -> `union { ...; T; ...; }`
- A variant value -> an enum type it fits (see [5.3.3.2 Subtyping](#5332-subtyping))
- An object -> a class type it fits (see [5.3.1.2 Subtyping](#5312-subtyping))
- A tuple -> a tuple type with the same number of elements or fewer, if each kept element fits its type. Only the first elements are kept:
    ```pie
    full = (1, true, 3.14);
    short: (Int, Bool) = full; .: short is (1, true)
    ```

Explicit conversions are done with `__builtin_to_int`, `__builtin_to_double` and `__builtin_to_string`.


#### 5.6.3 Function Types Conversions
A function `f` fits a function type `F` if and only if it can handle every call `F` allows:
- Every parameter of `F` corresponds to a parameter of `f`. Positional entries correspond by position, and keyword-only entries correspond by name, in any order.
- The parameter types of `F` are convertible to the corresponding parameter types of `f`. That is, `f` may accept more than `F` asks for, but not less.
- Every parameter of `f` that has no corresponding entry in `F` has a default value.
- The return type of `f` is convertible to the return type of `F`.

```pie
loose: (Int) -> Any = (x: Any) => x;           .: well-formed
strict: (Any) -> Any = (x: Int) => x;          .: ill-formed
d: (Int) -> Any = (size: Int, color = "red") => size; .: well-formed
```

---
Note that the type of the value is used instead of the type of the variable when doing these conversion checks.

The following program is well-formed.
```pie
Number = union { Int; Double; };

x: Number = 5;
a: Int = x;
```
Even though the union type is not convertible to `Int`, the program is valid because the type of the value of `x` is `Int`.


### 5.7 Type Aliases
Since types are valid expressions, type aliases are as easy as declaring a new variable:
```pie
Integer = Int;
f64 = Double;

x: Integer = 42;
y: f64 = 3.14;
```


### 5.8 Types as Parameters
Types are values, so a function may take a type as an argument. A parameter's type annotation may refer to earlier parameters:
```pie
same = (T: Type, a: T, b: T) => T;
same(Int, 3, 14);        .: well-formed
same(Int, 3, "fourteen"); .: ill-formed
```

This also works with pattern parameters:
```pie
second = ({A, B}, x: B) => x;
second((String, Int), 7);
```



## Chapter 6: Operators


### 6.1 Syntax
There are 4 main parts to declaring a new operator.
`<kind> <(precedence)>? <operator_name> = <closure>`
- Operator Kind
- Precedence Level
- Operator Name
- Closure Literal

example:
`infix + = (a: Int, b: Int): Int => __builtin_add(a, b);`

None of the operators below exist until they are defined.

#### 6.1.1 Kind:
The kind of the operator based on how it should be parsed. There are 5 kinds:
- `prefix`:
    - `++ x`: `++` is the prefix operator
    - `! true`: `!` is the prefix operator
- `infix`:
    - `1 + 2`: `+` is the infix operator
    - `1 * 2`: `*` is the infix operator
- `suffix`:
    - `c ++`: `++` is the suffix operator
- `exfix`
    - `[ x ]`: The surrounding `[ ]` is the operator.
- `mixfix`
    - `if cond then x else y`: `if`, `then`, and `else` are the operator. `cond`, `x`, and `y` are the arguments.


#### 6.1.2 Precedence:
Precedence dictates the order the parser should parse the operator in a compound expression.

##### 6.1.2.1 Available Precedence Levels
Pie understands the precedence levels of these operators, which are ordered from the lowest to highest level:
- `=`
- `keyword`
- `||`
- `&&`
- `|`
- `^`
- `&`
- `==`, `!=`
- `<=`, `<`, `>`, `>=`
- `<=>`
- `<<`, `>>`
- `+`, `-`
- `*`, `/`, `%`
- `!`, `~`
- `[]`
- `()`
- `::`

`keyword` is meant for operators that read like keywords, such as `if : then : else :`.

In addition to those, there are 2 more special precedence levels: `HIGH`, and `LOW`, which sit above and below every other level. These 2 special values may not be used on their own. They may only be used as nudged precedences.

Note that any user-defined-operators may also be used as a precedence level.

##### 6.1.2.2 Nudging Precedence
Precedence levels may be used as-is, or nudged. Nudging can be used to allow for more precise control over the precedence of an operator.

To nudge a precedence level, use a single `+` or `-` sign:
```pie
infix(+     ) plus  = (a, b) => __builtin_add(a, b);
infix(plus +) times = (a, b) => __builtin_mul(a, b);


x = 1 plus 2 times 3;
```
`x` will be `7` since operator `times` has a precedence level that is higher than operator `plus`.


Note that a higher precedence level will always be higher than a lower precedence level no matter how many times it gets nudged down:

```pie
infix(*  -) L1 = (a, b) => 1;
infix(L1 -) L2 = (a, b) => 2;
infix(L2 -) L3 = (a, b) => 3;
...
infix(L9 -) L10 = (a, b) => 10;

infix(+) p = (a, b) => 0;

x = 1 L10 2 p 3;
```
`x` will be `0` because `p` has a lower precedence even though `L10` has been nudged down from `*` 10 times!



##### 6.1.2.3 Precedence Omission
In cases where the operator matches a precedence level, the precedence may be omitted:
```pie
infix + = (a, b) => __builtin_add(a, b);
infix * = (a, b) => __builtin_mul(a, b);

x = 1 + 2 * 3;
```
---
Note that `exfix` operators don't take any precedence level, and `mixfix` operators always require one.

#### 6.1.3 Operator Name
Any proper name is a valid name for an operator, including words. See [section 4.4.1 Proper Names](#441-proper-names)


##### 6.1.3.1 Exfix Operators
`exfix` operators are special because they have 2 names. To differentiate between the first name and the second name, a colon (`:`) is inserted between them:
```pie
exfix op1 : op2 = (a) => __builtin_print(a);

op1 "hello" op2;
```
The string `"hello"` should be printed.

##### 6.1.3.2 Mixfix Operators
`mixfix` operators are special since they could contain more than 1 name.
- A space is required between each name
- Insert a colon (`:`) where an argument would go.
```pie
mixfix(LOW +) please print : to the terminal = (a) => __builtin_print(a);
mixfix(LOW +) this operator takes no arguments = () => __builtin_print("wow");
mixfix(LOW +) add : and : and maybe : too = (a, b, c) => __builtin_add(a, __builtin_add(b, c));


please print "hi" to the terminal;
this operator takes no arguments;
x = add 1 and 2 and maybe 3 too;
__builtin_print(x);
```
The following should be printed:
```
hi
wow
6
```

A mixfix operator may start with an argument:
```pie
mixfix(keyword) : ? : else : = (cond, `yes`, `no`) =>
    __builtin_eval(__builtin_conditional(cond, yes, no));

s = __builtin_eq(1, 0) ? "none" else "some";
```

Two mixfix operators may share their first name, e.g. `- :` and `: -`.


#### 6.1.4 Closure Literal
The operators **MUST** be assigned to closure literals. The arity of the closure depends on the kind of the operator:

- `prefix`: Unary closure
- `infix`: Binary closure
- `suffix`: Unary closure
- `exfix`: Unary closure
- `mixfix`: n-ary closure when `n` equals the number of colons (`:`) within the operator name.

The body of an operator may use the operator itself, so operators may be recursive.


### 6.2 Operator Overloading
Operators with the same name may be overloaded based on the types of the parameters:
```pie
infix + = (a: Int, b: Int): Int => __builtin_add(a, b);
infix + = (a: String, b: String): String => __builtin_concat(a, b);


x = 1 + 2;
s = "Pie" + " is cool";
```
`x` will be `3`, and `s` will be `"Pie is cool"`.

Every definition of an operator with a name that is already visible adds an overload to that operator's **overload set**, rather than replacing it (see [6.3 Scope](#63-scope)).

All overloads of an operator must be of the same kind. The program is ill-formed if, for example, an operator is defined as `suffix +` where an `infix +` is visible.

Two overloads of an operator may not differ only in whether a parameter is a syntax parameter (see [6.4 Syntax Parameters in Operators](#64-syntax-parameters-in-operators)). The program is ill-formed if they do, since the arguments would have to be evaluated before an overload could be chosen.

#### 6.2.1 Overload Resolution
When an operator is applied, the overload to call is chosen as follows.

1. **A single overload.** If the overload set has exactly one overload, no resolution happens. Each argument is passed to its parameter as usual: a syntax parameter receives the argument's code, and any other argument is evaluated and checked against its parameter's type. The program is ill-formed if an argument does not fit.

2. **Several overloads.** Otherwise:
    1. The arguments are evaluated, from left to right. An argument for a syntax parameter is not evaluated: it is passed as code, and fits the parameter.
    2. The **candidates** are the overloads for which every argument fits the type of its parameter. Fitting is checked against the type of the argument's value, as in [5.6 Type Conversions](#56-type-conversions). A parameter whose type is a concept calls that concept, so concepts may run while overloads are being compared.
    3. If there is more than one candidate, every candidate whose parameters are *all* of type `Any` is removed. This lets a typed overload take priority over a catch-all one.
    4. If exactly one candidate remains, it is called. Otherwise the program is ill-formed: with no candidates, no overload fits the arguments, and with more than one, the application is ambiguous.

The order in which overloads were defined does not matter, and there is no ranking between candidates other than the rule in step 2.3. A parameter of type `Int` and a parameter of a union containing `Int` are equally good matches for an `Int` argument:
```pie
infix + = (a: Int, b: Int) => "ints";
infix + = (a: Int, b: union { Int; Double; }) => "numbers";

x = 1 + 2.5; .: "numbers", the only candidate
y = 1 + 2;   .: ill-formed, both overloads are candidates
```

A catch-all overload only gives way to an overload that types at least one of its parameters:
```pie
infix + = (a, b) => "anything";
infix + = (a: String, b) => "string first";

x = 1 + 2;     .: "anything", the only candidate
y = "a" + 2;   .: "string first": both are candidates, and the catch-all is removed
```

The value returned by the chosen overload is checked against that overload's return type.

##### 6.2.1.1 Folds
In a fold expression (see [4.8.3 Fold Expressions](#483-fold-expressions)), resolution happens separately for every step of the fold, using the accumulated value and the next element as the arguments, in the order the fold applies them. Different steps of the same fold may therefore call different overloads. In a separated fold, the operator next to the pack and the operator next to the separator are resolved independently.

##### 6.2.1.2 Operator References
A reference to an operator (see [6.5 Operator References](#65-operator-references)) resolves the overload each time it is called, with the arguments of that call.

### 6.3 Scope
An operator only exists in the scope where it was defined, like a variable. Operators defined in a namespace are brought into another scope with `use` (see [4.17.3 Use](#4173-use)).

Defining an operator whose name is already visible:
- in the same scope, adds the new overload to that scope's overload set;
- in an enclosing scope, creates a new overload set in the current scope, made of the enclosing set's overloads plus the new one. The enclosing scope's set is not changed, so the new overload disappears when the current scope ends:
```pie
infix + = (a: Int, b: Int) => __builtin_add(a, b);
{
    infix + = (a: String, b: String) => __builtin_concat(a, b);
    x = "Pie" + "!"; .: well-formed
    y = 3 + 14;      .: well-formed, the Int overload is still visible
};
z = "Pie" + "!";     .: ill-formed, the only overload left takes Ints
```

The overload set an inner scope gets is the one visible when the inner definition runs.


### 6.4 Syntax Parameters in Operators
An operator's closure may have syntax parameters (see [7.3 Syntax Parameters](#73-syntax-parameters)). Their arguments are passed as code, which the operator may evaluate any number of times, or not at all:
```pie
mixfix(keyword) if : then : else : =
    (cond, `yes`, `no`) => __builtin_eval(__builtin_conditional(cond, yes, no));
```
Only the chosen branch is evaluated.


### 6.5 Operator References
An operator's kind, `::` and its name yield the operator as a function:
```pie
infix + = (a, b) => __builtin_add(a, b);

plus = infix::+;
x = plus(2, 71);
```
`x` is `73`.

The name may be written in braces: `infix::{+}` and `infix::+` are equivalent. The braces are required when the name contains `:`, which is the case for every `exfix` and `mixfix` operator. The holes are part of the name:
```pie
exfix | : | = (x) => __builtin_abs(x);
abs = exfix::{| : |};

mixfix(+) - : = (_) => 2;
mixfix(+) : - = (_) => 71;
before = mixfix::{- :};
after  = mixfix::{: -};
```

A reference is equivalent to a closure that applies the operator to its arguments: `infix::+` is equivalent to `(__1, __2) => __1 + __2`. The operator is the one visible where the reference is written, and overloads are resolved when the reference is called. A syntax parameter of the operator still receives its argument as code.

To reference an operator in a namespace, write the reference inside the namespace, or after a `use`:
```pie
space math {
    infix + = (a, b) => __builtin_add(a, b);
};

a = space math { infix::+; };
b = { use infix math::; infix::+; };
```



## Chapter 7: Syntax and Macros

### 7.1 Syntax Literals
An expression in backticks is not evaluated. It yields a `Syntax` value: a handle to the code of the expression.
```pie
code = `3 + 1 * 4`;
```

Printing a `Syntax` value shows the code, with parentheses that show how it was parsed.

### 7.2 Evaluation
`__builtin_eval(s)` evaluates the `Syntax` value `s`, and yields its value.

Names in a `Syntax` value are looked up when it is evaluated, not when it is written. This includes expressions that were [assigned to](#452-generality-of-assignments):
```pie
later = `__builtin_mul(price, 2)`;
price = 3;
a = __builtin_eval(later); .: 6
price = 14;
b = __builtin_eval(later); .: 28
```

Calling a `Syntax` value with no arguments also evaluates it: `s()` yields the same value as `__builtin_eval(s)`. The difference is that `__builtin_eval`, like any built-in, may be reassigned (see [2.3 Literal Values](#23-literal-values)), while calling a `Syntax` value always evaluates it. Calling a `Syntax` value with arguments is ill-formed.

### 7.3 Syntax Parameters
A parameter written in backticks receives its argument as a `Syntax` value, without evaluating it. Syntax parameters work in any closure, including those of operators:
```pie
twice = (`action`) => {
    __builtin_eval(action);
    __builtin_eval(action);
};
twice(__builtin_print("pie!"));
```
`"pie!"` is printed twice.

### 7.4 Syntax Patterns
A syntax literal used as a `match` pattern matches code with exactly the same structure:
```pie
isOnePlusTwo = (`code`) => match code {
    `1 + 2` => "yes";
    _       => "no";
};
```

#### 7.4.1 Holes
Inside a syntax pattern, `$name` is a **hole**. It matches any expression, and binds that expression, as a `Syntax` value, to `name`. Everything outside the holes must match exactly. A hole that appears more than once must match the same code every time:
```pie
double = (`code`) => match code {
    `$a + $a` => "doubles it";
    _         => "doesn't";
};
```

#### 7.4.2 Pack Holes
`$...name` matches any number of consecutive expressions, such as a call's arguments, and binds them as a pack:
```pie
shape = (`code`) => match code {
    `f()`                        => "no arguments";
    `f($only)`                   => "one argument";
    `f($first, $...rest, $last)` => "more";
};
```

#### 7.4.3 Hole Names
A hole's name may be any name, including improper names. `$+` binds a variable called `+`, and `${expr}` uses the expression `expr` as the name.

`$$` is an escaped `$`: `$$x` is the name `$x`, not a hole.

### 7.5 Splicing
Holes may also appear in syntax literals outside of patterns. There, each hole is replaced with what its name holds:
- A `Syntax` value is spliced in as code.
- An `Int`, `Double`, `Bool` or `String` is spliced in as a literal of that value.
- Splicing any other value is ill-formed.

`$...name` splices every element of a pack, each by the same rules:
```pie
swap = (`code`) => match code {
    `$a + $b` => `$b + $a`;
};
call = (...args) => `f($...args)`;
```
`swap(3 + 1 * 4)` is the code `(1 * 4) + 3`, and `call(1, "two", true)` is the code `f(1, "two", true)`, since the values in the pack are spliced in as literals.

With `${expr}`, the value of `expr` is spliced in:
```pie
n = 10;
x = __builtin_eval(`${n * 2} + 1`); .: 21, given an infix +
```



## Chapter 8: Built-in Functions
The following functions are always available. Many of them accept named arguments. Like any literal value, each of them may be reassigned (see [2.3 Literal Values](#23-literal-values)).

### Input and Output
| Function | Description |
| --- | --- |
| `__builtin_print(...values, sep = " ", end = "\n", show_hidden = false)` | Prints `values`, separated by `sep` and followed by `end`, and yields the printed text as a `String`, exactly as printed, including every `sep` and the `end`. With `show_hidden`, hidden members are printed too (see [4.9.4 Hidden Members](#494-hidden-members)) |
| `__builtin_input_str()` | Reads a line as a `String` |
| `__builtin_input_int()` | Reads an `Int` |
| `__builtin_argv()` | The program's command-line arguments, as a list of `String`s |
| `__builtin_wait(ms)` | Pauses the program for `ms` milliseconds, and yields `ms`. A negative `ms` is ill-formed |
| `__builtin_panic(...values)` | Prints `values` and stops the program |

### Arithmetic
| Function | Description |
| --- | --- |
| `__builtin_add(a, b)`, `__builtin_sub`, `__builtin_mul`, `__builtin_div`, `__builtin_mod` | Arithmetic (see [4.1 Numbers](#41-numbers)) |
| `__builtin_pow(a, b)` | `a` to the power `b` |
| `__builtin_neg(a)`, `__builtin_abs(a)` | Negation, absolute value |
| `__builtin_bit_and(a, b)`, `__builtin_bit_or(a, b)`, `__builtin_xor(a, b)` | Bitwise and, or and exclusive or of two `Int`s |
| `__builtin_rand_int(lo, hi)` | A random `Int` from `lo` to `hi`, both included |

### Comparison and Logic
| Function | Description |
| --- | --- |
| `__builtin_eq(a, b)` | Equality, for every value |
| `__builtin_lt`, `__builtin_leq`, `__builtin_gt`, `__builtin_geq` | `<`, `<=`, `>`, `>=` |
| `__builtin_not(a)` | The negation of the `Bool` `a` |
| `__builtin_and(a, b)` | See [8.1 Logic](#81-logic) |
| `__builtin_or(a, b)` | See [8.1 Logic](#81-logic) |
| `__builtin_conditional(cond, then, else)` | See [8.1 Logic](#81-logic) |

### Collections and Strings
| Function | Description |
| --- | --- |
| `__builtin_len(x)` | Length of a string, list, tuple, map or pack |
| `__builtin_get(x, i)` | Element `i` of a list, tuple or pack, character `i` of a string, the value at key `i` of a map, or the member named `i` of an object |
| `__builtin_set(x, i, v)` | Sets element `i` of a list or tuple, the value at key `i` of a map, or the member named `i` of an object, to `v`, and yields `v` |
| `__builtin_contains(x, v)` | Whether the list or pack `x` has an element equal to `v`, the map `x` has the key `v`, or the string `x` contains the string `v` |
| `__builtin_push(list, v)` | Adds `v` to the end of `list` |
| `__builtin_pop(list)`, `__builtin_pop_front(list)` | Removes and yields the last or first element |
| `__builtin_insert_at(x, i, v)` | Inserts `v` before position `i` of a list, or the string `v` before position `i` of a string |
| `__builtin_remove_at(x, i)` | Removes and yields position `i` of a list or string, or the value at key `i` of a map |
| `__builtin_reverse(x)` | Reverses a list, pack or string and yields it |
| `__builtin_into_pack(x)` | Turns a list or tuple into a pack |
| `__builtin_as_pack(tuple)` | Turns a tuple into a pack |
| `__builtin_into_tuple(x)` | Turns a list or pack into a tuple |
| `__builtin_concat(...strings)` | Joins strings |
| `__builtin_str_slice(s, start, end, step)` | Part of a string |
| `__builtin_str_split(s, sep)` | Splits a string into a list |

### Types and Conversion
| Function | Description |
| --- | --- |
| `__builtin_type(x)` | The type of the value of `x` |
| `__builtin_decltype(x)` | The declared type of the variable `x` |
| `__builtin_to_int`, `__builtin_to_double`, `__builtin_to_string` | Conversions |
| `__builtin_object_has(obj, name)` | Whether `obj` has a member called `name` |

### Evaluation
| Function | Description |
| --- | --- |
| `__builtin_eval(syntax)` | Evaluates a `Syntax` value (see [7.2 Evaluation](#72-evaluation)) |
| `__builtin_run(text)` | Parses and evaluates the `String` `text` as code, with the operators currently in scope. Yields the tuple `(true, value)` if it succeeds, or `(false, message)` with the error message if it fails |
| `__builtin_parse(syntax)` | Turns the code of a `Syntax` value into a tree of objects. Each object has a `node` member naming the kind of expression, and members for its parts |
| `__builtin_parse_expr(expr)` | Like `__builtin_parse`, for the code of its argument as written. The argument is not evaluated |
| `__builtin_defer(expr, depth = 0)` | Defers `expr` (see [8.2 Deferring](#82-deferring)) |
| `__builtin_reset(x)` | Undoes an assignment to the expression `x` (see [4.5.2 Generality Of Assignments](#452-generality-of-assignments)) |

### Files
| Function | Description |
| --- | --- |
| `__builtin_open_file(path)` | Opens a file for reading and appending, and yields a handle to it. A relative `path` is relative to the directory of the program's main file |
| `__builtin_is_file_open(file)` | Whether `file` is open |
| `__builtin_close_file(file)` | Closes `file` |
| `__builtin_read_file(file)` | The rest of `file`, as a `String` |
| `__builtin_read_line(file)` | The next line of `file` |
| `__builtin_read_word(file)` | The next whitespace-separated word of `file` |
| `__builtin_read_char(file)` | The next character of `file`. |
| `__builtin_write_file(file, value)` | Writes `value`, converted to a string, to the end of `file` |

### Foreign Functions
| Function | Description |
| --- | --- |
| `__builtin_dlopen(path)` | Loads a C library, and yields a handle to it |
| `__builtin_dlsym(library, name)` | Yields a handle to the symbol `name` in `library` |
| `__builtin_ffi_call(symbol, cif, ...args)` | Calls a C function. `cif` is an object with the members `__param_types` and `__return_type` |
| `__builtin_ffi_type_void()`, `_int`, `_float`, `_double`, `_long_double`, `_uint8`, `_sint8`, `_uint16`, `_sint16`, `_uint32`, `_sint32`, `_uint64`, `_sint64`, `_struct`, `_pointer`, `_cstring`, `_complex` | The C type identifiers used in a `cif` |
| `__builtin_ptr_to_string(pointer)` | Reads a C string from `pointer` |

### Servers
| Function | Description |
| --- | --- |
| `__builtin_server()` | Creates an HTTP server, and yields a handle to it |
| `__builtin_mount(server, prefix, folder)` | Serves the files in `folder` under the URL `prefix`. Yields whether it succeeded |
| `__builtin_listen(server, host, port)` | Starts accepting requests on `host` and `port` in the background, and yields `server` |
| `__builtin_next(server)` | Waits for the next `GET`, `POST`, `PUT` or `DELETE` request, and yields the tuple `(method, path, body)` |
| `__builtin_reply(server, status, content, content_type)` | Answers the request `__builtin_next` last yielded. Yields `false` if there is no request waiting for an answer, and `true` otherwise |
| `__builtin_close_server(server)` | Stops the server, and yields `server`. A request still waiting for an answer gets the status `503` |

### Debugging
| Function | Description |
| --- | --- |
| `__builtin_id(expr)` | The identifier the interpreter gave the expression `expr` |
| `__builtin_print_env()` | Prints every variable in every scope |

The file, foreign function and server built-ins are not available in the playground.

### 8.1 Logic
`__builtin_and(a, b)` evaluates `a`, which must be a `Bool`. If `a` is `false`, it yields `false`, and `b` is not evaluated. Otherwise, it yields the value of `b`, whatever its type.

`__builtin_or(a, b)` evaluates `a`, which must be a `Bool`. If `a` is `true`, it yields `true`, and `b` is not evaluated. Otherwise, it yields the value of `b`, whatever its type.

`__builtin_conditional(cond, then, else)` evaluates `cond`, which must be a `Bool`. If it is `true`, it yields the value of `then`, otherwise the value of `else`. Only the chosen branch is evaluated.

In all three, the program is ill-formed if the first argument is not a `Bool`.

### 8.2 Deferring
`__builtin_defer(expr)` does not evaluate `expr` right away. It is evaluated when the enclosing function ends. Inside a loop, it is evaluated at the end of each round, and outside any function, when the program ends. Deferred expressions are evaluated in reverse order: the last one deferred runs first.

`depth` says how many scopes further out to wait. With `depth = 1`, the expression waits for the caller of the function that deferred it, which allows `__builtin_defer` to be wrapped in an operator:
```pie
prefix(!) defer = (`expr`) => __builtin_defer(__builtin_eval(expr), 1);
```

