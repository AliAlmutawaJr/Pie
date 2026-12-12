#include <variant>
#include <algorithm>
#include <ranges>

#include "Type.hxx"
#include "../Interp/Interpreter.hxx"
#include "Value/Value.hxx"


namespace pie {

namespace type {


    // * Any Expression * //
    std::string Expr::text(const size_t indent) const {
        return t->stringify(indent);
    }

    bool Expr::involvesT(const Type& T) const {
        // if (auto expr_type = dynamic_cast<const ExprType*>(&T)) {
        //     return t->
        // }

        return T == *this or t->involvesName(T.text());
    }

    bool Expr::operator>(const Type& other) const {
        if (shouldReassign(other)) return true;
        // if (not dynamic_cast<const ExprType   *>(&other)) return false;

        return false;
        // const auto& type = text();
        // return type == "Syntax" or (type == "Any" and other.text() != "Any");
    }

    bool Expr::operator>=(const Type& other) const {
        if (shouldReassign(other)) return true;
        if (const auto u = isUnion(other)) return acceptsEvery(*this, *u);

        return text() == other.text(); // only check for equality since ExprType is never greater than any other ExprType
        // const auto& type = text();
        // return type == "Syntax" or type == "Any" or type == other.text();
    }



    // * Builtins * //
    bool Builtin::operator>(const Type& other) const {
        if (shouldReassign(other)) return true;

        const auto type = text();
        return type == "Any" and other.text() != "Any";
    }

    bool Builtin::operator>=(const Type& other) const {
        if (shouldReassign(other)) return true;
        if (const auto u = isUnion(other)) return acceptsEvery(*this, *u);

        const auto& type = text();
        if (type == "Any") return true;

        // a value used as a type: `String >= "large"` because "large" is a String.
        // (comparing text would make the string "Int" equal to the type Int)
        if (const auto v = isValue(other)) {
            if (std::holds_alternative<BigInt       >(*v->val)) return type == "Int";
            if (std::holds_alternative<double       >(*v->val)) return type == "Double";
            if (std::holds_alternative<bool         >(*v->val)) return type == "Bool";
            if (std::holds_alternative<std::string  >(*v->val)) return type == "String";
            if (std::holds_alternative<type::TypePtr>(*v->val)) return type == "Type";
        }


        return type == other.text();
        // // util::error();
        // return false;
    }


    // * BuiltinFunction * //
    bool BuiltinFunc::operator>(const Type& other) const {
        if (shouldReassign(other)) return true;
        return false;
    }

    bool BuiltinFunc::operator>=(const Type& other) const {
        if (shouldReassign(other)) return true;
        if (const auto u = isUnion(other)) return acceptsEvery(*this, *u);
        return dynamic_cast<const BuiltinFunc*>(&other);
    }


    // * Address * //
    bool Pointer::operator>(const Type& other) const {
        if (shouldReassign(other)) return true;
        return false;
    }

    bool Pointer::operator>=(const Type& other) const {
        if (shouldReassign(other)) return true;
        if (const auto u = isUnion(other)) return acceptsEvery(*this, *u);
        return dynamic_cast<const Pointer*>(&other);
    }



    // * Value Type * //
    std::string ValueType::text(const size_t indent) const { return stringify(*val, indent); }

    bool ValueType::typeCheck(interp::Visitor*, const value::Value& v, const TypePtr& other) const {
        if (std::holds_alternative<expr::Closure>(*val)) // concepts are ConceptType, so this shouldn't happen
            util::error("A function was used as a value type: " + stringify(*val));

        if (*val == v) return true;

        return *this >= *other;
    }

    bool ValueType::operator>=(const Type& other) const {
        if (shouldReassign(other)) return true;
        if (const auto u = isUnion(other)) return acceptsEvery(*this, *u);

        // the same value, compared as values: the string "42" is not the number 42
        if (const auto v = isValue(other)) return *val == *v->val;

        return false;
    }



    // * Concept Type * //
    std::string Concept::text(const size_t indent) const { return stringify(*func, indent); }

    bool Concept::typeCheck(interp::Visitor* visitor, const value::Value& v, const TypePtr& other) const {
        const auto& f = get<expr::Closure>(*func);
        // interp::Visitor::ScopeGuard sg{visitor, interp::Visitor::EnvTag::FUNC, f.args_env, f.env};
        interp::Visitor::ScopeGuard sg{visitor, value::EnvTag::FUNC, f.envs.env.env};


        if (not f.type.params[0]->typeCheck(visitor, v, other)) return false;


        // concepts are unary functions, meaning 1 parameter only!
        {
            value::Environment env;
            visitor->bindParam(f.params[0], {v, other}, env);
            sg.addEnv(std::move(env));
        }

        auto ret = visitor->checkReturnType(std::visit(*visitor, f.body->variant()).value, f.type.ret);
        if (std::holds_alternative<bool>(ret)) return get<bool>(ret);

        throw except::TypeMismatch{"Concept didn't return a boolean: " + stringify(*func)};
    }


    bool Concept::operator>=(const Type& other) const {
        if (shouldReassign(other)) return true;
        if (const auto u = isUnion(other)) return acceptsEvery(*this, *u);

        return *this == other;
    }


    // * Class Type * //
    std::string Class::text(const size_t indent) const {
        std::string s;

        if (cls->blueprint->fields.empty())
            s = "class { }";
        else {
            s = "class {\n";

            const std::string space(indent + 4, ' ');
            for (const auto& [name, type, field] : cls->blueprint->fields) {
                s += space + name.stringify() + ": ";

                if (shouldReassign(type)) s += "Any";
                else                      s += type->text(indent + 4);

                s += " = " + field->stringify(indent + 4)+ ";\n";
            }

            s += std::string(indent, ' ') + '}';
        }

        return s;
    }


    bool Class::operator>(const Type& other) const {
        if (shouldReassign(other)) return true;
        return strictlyGreater(*this, other);
    }


    bool Class::operator>=(const Type& other) const {
        if (shouldReassign(other)) return true;
        if (const auto u = isUnion(other)) return acceptsEvery(*this, *u);
        // if (not dynamic_cast<const LiteralType*>(&other)) return false;

        if (const auto other_cls = dynamic_cast<const Class*>(&other)) {
            if (text() == other.text()) return true;

            for (const auto& [name, type, _] : cls->blueprint->fields) {
                const auto& iter = std::ranges::find_if(other_cls->cls->blueprint->fields, [&name] (const auto& member) {
                    const auto& [n, _, __] = member;
                    return n.name == name.name;
                });

                if (iter == other_cls->cls->blueprint->fields.cend()) return false;

                const auto& [__, t, ___] = *iter;
                if (not (*type >= *t)) return false;
            }

            return true;
        }

        const auto type = text();
        return type == "Any"; // or type == other.text();
    }



    // * Union Type * //
    std::string Union::text(const size_t indent) const {
        std::string s = "union {\n";

        const std::string space(indent + 4, ' ');
        for (const auto& t : types) {
            s += space + t->text(indent + 4) + ";\n";
        }

        return s + std::string(indent, ' ') + '}';
    }

    bool Union::involvesT(const Type& T) const {
        for (const auto& type : types)
            if (type->involvesT(T)) return true;

        return false;
    }

    bool Union::typeCheck(interp::Visitor* visitor, const value::Value& v, const TypePtr& other) const {
        return std::ranges::any_of(types, [visitor, &v, &other](const auto& type) { return type->typeCheck(visitor, v, other); });
    }

    bool Union::operator> (const Type& other) const {
        if (shouldReassign(other)) return true;
        return strictlyGreater(*this, other);
    }

    bool Union::operator>=(const Type& other) const {
        if (shouldReassign(other)) return true;

        // union vs union: every member of the other union must be accepted by this one.
        // Order doesn't matter, and it works for unions written separately
        // (comparing shared_ptrs only matched when both sides were the very same object).
        if (const auto u = isUnion(other)) return acceptsEvery(*this, *u);

        // anything else: a union accepts a type if *any* of its members does
        return std::ranges::any_of(types, [&other](const TypePtr& type) { return *type >= other; });
    }



    // // * Enum Value * //
    // bool EnumValue::involvesT(const Type& T) const {
    //     return false;
    //     // return T.text() == name;
    // }

    // bool EnumValue::typeCheck(interp::Visitor*, const value::Value& v, const TypePtr&) const {
    //     if (not std::holds_alternative<type::TypePtr>(v)) return false;

    //     const auto *type = dynamic_cast<const EnumValue*>(get<type::TypePtr>(v).get());
    //     return type and type->name == name;
    // }

    // bool EnumValue::operator> (const Type& other) const {
    //     if (shouldReassign(other)) return true;
    //     return strictlyGreater(*this, other);
    // }

    // bool EnumValue::operator>=(const Type& other) const {
    //     if (shouldReassign(other)) return true;
    //     return false;
    // }



    // * Enum Variant * //
    std::string EnumVariant::text(const size_t indent) const {
        if (members.empty()) return name + " { }";

        std::string s = name + " {\n";

        const std::string space(indent + 4, ' ');
        for (std::string comma = "\n"; const auto& [name, type] : members) {
            s += space;

            if (not name.empty()) s += name + ": ";

            s += type->text(indent + 4);

            s += comma;
            comma = ",\n";
        }

        return s + std::string(indent, ' ') + '}';
    }

    bool EnumVariant::involvesT(const Type& T) const {
        return std::ranges::any_of(members, [&T] (const auto& t) { return t.type->involvesT(T); });
    }

    bool EnumVariant::typeCheck(interp::Visitor *visitor, const value::Value& v, const TypePtr&) const {
        if (not std::holds_alternative<value::EnumObject>(v)) return false;

        const auto& obj = get<value::EnumObject>(v);
        const auto& obj_type = isEnumVariant(obj.type);

        return name == obj_type->name
            and members.size() == obj.values->values.size()
            and std::ranges::all_of(
                std::views::zip(members, obj.values->values),
                [visitor] (const auto& pair) {
                    const auto& [member, value] = pair;
                    return member.type->typeCheck(visitor, value, visitor->typeOf(value));
                }
            );
            // todo: check the members structurally!
    }

    bool EnumVariant::operator> (const Type& other) const {
        if (shouldReassign(other)) return true;
        return strictlyGreater(*this, other);
    }

    bool EnumVariant::operator>=(const Type& other) const {
        if (shouldReassign(other)) return true;
        return false;
    }



    // * Enum Type * //
    std::string Enum::text(const size_t indent) const {
        std::string s = "enum {\n";

        const std::string space(indent + 4, ' ');
        for (const auto& variant : variants) {
            // s += space + stringifyVariant(variant, indent + 4) + ",\n";
            s += space + variant.text(indent + 4) + ",\n";
        }

        if (variants.size() and fields->fields.size()) {
            s.pop_back(); s.pop_back(); s.push_back('\n');
        }


        if (fields->fields.size()) {
            s.pop_back();
            s.push_back(';');
            s.push_back('\n');

            for (const auto& [name, type, expr] : fields->fields) {
                s += space + name.stringify(indent + 4) + ": ";
                s += type::shouldReassign(type) ? "Any" : type->text(indent + 4);
                s += " = " + expr->stringify(indent + 4) + ";\n";
            }
        }

        return s + std::string(indent, ' ') + '}';
    }

    bool Enum::involvesT(const Type& T) const {
        const auto check = [&T] (const auto& var) { return var.involvesT(T); };
        return std::ranges::any_of(variants, check);


        // for (const auto& variant : variants)
        //     if (variant.involvesT(T)) return true;

        // return false;
    }

    bool Enum::typeCheck(interp::Visitor* v, const value::Value& value, const TypePtr& other) const {
        const auto enum_type = isEnumVariant(other);
        if (not enum_type) return false;


        const auto& enum_value = get<value::EnumObject>(value);

        const auto found = std::ranges::find(variants, enum_type->name, &EnumVariant::name);
        if (found == variants.end()) return false;

        if (enum_value.values->values.size() != found->members.size()) return false;

        for (const auto& [value, member] : std::views::zip(enum_value.values->values, found->members)) {
            if (not member.type->typeCheck(v, value, v->typeOf(value))) return false;
        }

        return true;
    }

    bool Enum::operator> (const Type& other) const {
        if (shouldReassign(other)) return true;
        return strictlyGreater(*this, other);
    }

    bool Enum::operator>=(const Type& other) const {
        if (shouldReassign(other)) return true;

        return false;
    }



    // * Tuple Type * //
    std::string Tuple::text(const size_t indent) const {
        if (types.empty()) return "()";

        if (types.size() == 1) return "(" + types.front()->text() + ",)";

        std::string s = "(";

        for (std::string comma{}; const auto& t : types) {
            s += comma + t->text(indent + 4);
            comma = ", ";
        }

        return s + ')';
    }

    bool Tuple::involvesT(const Type& T) const {
        return std::ranges::any_of(types, [&T] (const auto& type) { return type->involvesT(T); });
    }


    bool Tuple::typeCheck(interp::Visitor* v, const value::Value& val, [[maybe_unused]] const TypePtr& other) const {
        if (not std::holds_alternative<value::Tuple>(val)) return false;

        const auto& vec = get<value::Tuple>(val).elts->values;

        if (vec.size() < types.size()) return false;

        for (const auto& [value, type] : std::views::zip(vec, types)) {
            if (not type->typeCheck(v, value, v->typeOf(value))) return false;
        }

        return true;
        // return *this >= *other;
    }

    bool Tuple::operator>(const Type& other) const {
        if (shouldReassign(other)) return true;
        if (const auto u = isUnion(other)) return acceptsEvery(*this, *u);
        const auto* other_tuple = dynamic_cast<const Tuple*>(&other);
        if (not other_tuple) return false;

        if (other_tuple->types.size() < types.size()) return false;

        for (const auto& [t1, t2] : std::views::zip(types, other_tuple->types))
            if (not (*t1 > *t2)) return false;

        return true;
    }

    bool Tuple::operator>=(const Type& other) const {
        if (shouldReassign(other)) return true;
        if (const auto u = isUnion(other)) return acceptsEvery(*this, *u);

        const auto* other_tuple = dynamic_cast<const Tuple*>(&other);
        if (not other_tuple) return false;

        if (other_tuple->types.size() < types.size()) return false;

        for (const auto& [t1, t2] : std::views::zip(types, other_tuple->types))
            if (not (*t1 >= *t2)) return false;

        return true;
    }



    // * Function Type * //
    std::string Func::text(const size_t indent) const {
        const size_t walls = pos_params.empty() and kw_params.empty() ? 0 : params.empty() ? 1 : 2;

        std::string t;
        std::string comma;

        for (const auto& type : pos_params) t += comma + type->text(indent), comma = ", ";

        if (walls >= 1) t += "; ", comma = "";

        for (const auto& type : params    ) t += comma + type->text(indent), comma = ", ";

        if (walls >= 2) t += "; ", comma = "";


        for (const auto& [name, type] : std::views::zip(kw_names, kw_params))
            t += comma + name + ": " + type->text(indent), comma = ", ";


        if (t.ends_with(' ')) t.pop_back();


        return '(' + t + ") -> " + ret->text(indent);
    }


    bool Func::involvesT(const Type& T) const {
        for (const auto& type : pos_params) if (type->involvesT(T)) return true;
        for (const auto& type : params    ) if (type->involvesT(T)) return true;
        for (const auto& type : kw_params ) if (type->involvesT(T)) return true;

        return ret->involvesT(T);
    }


    bool Func::typeCheck(interp::Visitor*, const value::Value& value, const TypePtr& other) const {
        const auto* closure = std::get_if<expr::Closure>(&value);
        if (not closure) return *this >= *other;

        // positional-only and either: one zone
        std::vector<TypePtr> mine = pos_params;
        mine.insert(mine.end(), params.begin(), params.end());

        std::vector<TypePtr> theirs = closure->type.pos_params;
        theirs.insert(theirs.end(), closure->type.params.begin(), closure->type.params.end());

        const bool has_pack =
            std::ranges::any_of(mine,   [](const TypePtr& t) { return isVariadic(t) != nullptr; }) or
            std::ranges::any_of(theirs, [](const TypePtr& t) { return isVariadic(t) != nullptr; });

        if (has_pack) {
            if (mine.size() != theirs.size()) return false; // packs: same shape, for now
        }
        else {
            size_t defaulted {};
            for (const auto& def : closure->pos_defaults) defaulted += def != nullptr;
            for (const auto& def : closure->defaults)     defaulted += def != nullptr;

            // T passes exactly mine.size() args. the closure must take that many: not more than it has, not fewer than it requires
            if (theirs.size() < mine.size() or theirs.size() - defaulted > mine.size()) return false;
        }

        for (const auto& [type1, type2] : std::views::zip(mine, theirs))
            if (not (*type2 >= *type1)) return false;


        // keyword-only, by name. every one T passes: the closure has it, and takes what T gives
        for (const auto& [name, type] : std::views::zip(kw_names, kw_params)) {
            const auto it = std::ranges::find(closure->type.kw_names, name);
            if (it == closure->type.kw_names.end()) return false;

            if (not (*closure->type.kw_params[it - closure->type.kw_names.begin()] >= *type)) return false;
        }

        // every one only the closure has: T never passes it, so it needs a default
        for (const auto& [name, def] : std::views::zip(closure->type.kw_names, closure->kw_defaults))
            if (not def and std::ranges::find(kw_names, name) == kw_names.end()) return false;

        return *ret >= *closure->type.ret;
    }


    bool Func::operator>(const Type& other) const {
        if (shouldReassign(other)) return true;
        return strictlyGreater(*this, other);
    }

    bool Func::operator>=(const Type& other) const {
        if (shouldReassign(other)) return true;
        if (const auto u = isUnion(other)) return acceptsEvery(*this, *u);

        const auto* that = dynamic_cast<const Func*>(&other);
        if (not that) return false;


        std::vector<TypePtr> mine = pos_params;
        mine.insert(mine.end(), params.begin(), params.end());

        std::vector<TypePtr> theirs = that->pos_params;
        theirs.insert(theirs.end(), that->params.begin(), that->params.end());

        if (mine.size() != theirs.size()) return false;

        for (const auto& [type1, type2] : std::views::zip(mine, theirs))
            if (not (*type2 >= *type1)) return false; // args have an inverse relationship


        if (kw_names.size() != that->kw_names.size()) return false;

        // match by name only
        for (const auto& [name, type] : std::views::zip(kw_names, kw_params)) {
            const auto it = std::ranges::find(that->kw_names, name);
            if (it == that->kw_names.end()) return false;

            if (not (*that->kw_params[it - that->kw_names.begin()] >= *type)) return false;
        }

        return *ret >= *that->ret;
    }



    // * Variadic Type * //
    std::string Variadic::text(const size_t indent) const { return "..." + type->text(indent); }

    bool Variadic::operator>(const Type& other) const {
        if (auto that = dynamic_cast<const Variadic*>(&other)) return *type > *that->type;

        // variadic type of a type is a superset of that type
        return *type == other or *type > other;
    }

    bool Variadic::operator>=(const Type& other) const {
        if (const auto u = isUnion(other)) return acceptsEvery(*this, *u);
        if (auto that = dynamic_cast<const Variadic*>(&other)) return *type >= *that->type;

        return *type >= other;
    }



    // * List Type * //
    std::string List::text(const size_t indent) const { return '{' + type->text(indent) + '}'; }


    bool List::typeCheck(interp::Visitor *v, const value::Value& value, const TypePtr&) const {
        if (not std::holds_alternative<value::List>(value)) return false;

        const auto& map = get<value::List>(value);

        for (const auto& val : map.elts->values)
            if (not type->typeCheck(v, val, v->typeOf(val))) return false;

        return true;
    }

    bool List::operator>(const Type& other) const {
        if (auto that = dynamic_cast<const List*>(&other)) return *type > *that->type;

        return false;
    }

    bool List::operator>=(const Type& other) const {
        if (const auto u = isUnion(other)) return acceptsEvery(*this, *u);
        if (auto that = dynamic_cast<const List*>(&other)) return *type >= *that->type;

        return false;
    }



    // * Map Type * //
    std::string Map::text(const size_t indent) const {
        return '{' + key_type->text(indent + 4) + ": " + val_type->text(indent + 4) + '}';
    }


    bool Map::typeCheck(interp::Visitor *v, const value::Value& value, const TypePtr&) const {
        if (not std::holds_alternative<value::Map>(value)) return false;

        const auto& map = get<value::Map>(value);

        for (const auto& [key, val] : map.items->map) {
            if (
                not key_type->typeCheck(v, key, v->typeOf(key)) or
                not val_type->typeCheck(v, val, v->typeOf(val))
            )
            return false;
        }

        return true;
    }

    bool Map::operator>(const Type& other) const {
        if (auto that = dynamic_cast<const Map*>(&other))
            return *key_type > *that->key_type and *val_type > *that->val_type;

        return false;
    }

    bool Map::operator>=(const Type& other) const {
        if (const auto u = isUnion(other)) return acceptsEvery(*this, *u);
        if (auto that = dynamic_cast<const Map*>(&other))
            return *key_type >= *that->key_type and *val_type >= *that->val_type;

        return false;
    }


} // namespace type
} // namespace pie
