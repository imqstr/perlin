#include "client/systems/javashaders/UniformMath.hpp"
#include "client/systems/javashaders/UniformTable.hpp"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <ctime>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <span>
#include <string_view>

namespace perlin::jshader {
    double Fract(double v) {
        return v - std::floor(v);
    }

    namespace {
        // iris_TextureMat and perlinDynamicLights hold this many floats.
        constexpr int kMaxComponents = 32;

        struct Value {
            double v[4] = {0, 0, 0, 0};
            int n = 1;
        };

        enum class Op : uint8_t {
            None,
            Add,
            Sub,
            Mul,
            Div,
            Mod,
            Equal,
            NotEqual,
            Less,
            Greater,
            LessEqual,
            GreaterEqual,
            And,
            Or,
            Not,
            If,
            In,
            Vec2,
            Vec3,
            Vec4,
            Smooth,
            Min,
            Max,
            Sin,
            Cos,
            Tan,
            Asin,
            Acos,
            Atan,
            Atan2,
            Sinh,
            Cosh,
            Tanh,
            Sqrt,
            Exp,
            Log,
            Log10,
            Pow,
            Abs,
            Floor,
            Ceil,
            Round,
            Trunc,
            Frac,
            Signum,
            Fmod,
            Clamp,
            Lerp,
            ToRad,
            ToDeg,
            Random,
            Equals,
            Between,
            Float,
            Int
        };

        Op OpNamed(std::string_view name) {
            static constexpr std::pair<std::string_view, Op> names[] = {
                {"+", Op::Add},           {"-", Op::Sub},           {"*", Op::Mul},
                {"/", Op::Div},           {"%", Op::Mod},           {"==", Op::Equal},
                {"!=", Op::NotEqual},     {"<", Op::Less},          {">", Op::Greater},
                {"<=", Op::LessEqual},    {">=", Op::GreaterEqual}, {"&&", Op::And},
                {"||", Op::Or},           {"!", Op::Not},           {"if", Op::If},
                {"in", Op::In},           {"vec2", Op::Vec2},       {"vec3", Op::Vec3},
                {"vec4", Op::Vec4},       {"smooth", Op::Smooth},   {"min", Op::Min},
                {"max", Op::Max},         {"sin", Op::Sin},         {"cos", Op::Cos},
                {"tan", Op::Tan},         {"asin", Op::Asin},       {"acos", Op::Acos},
                {"atan", Op::Atan},       {"atan2", Op::Atan2},     {"sinh", Op::Sinh},
                {"cosh", Op::Cosh},       {"tanh", Op::Tanh},       {"sqrt", Op::Sqrt},
                {"exp", Op::Exp},         {"log", Op::Log},         {"log10", Op::Log10},
                {"pow", Op::Pow},         {"abs", Op::Abs},         {"floor", Op::Floor},
                {"ceil", Op::Ceil},       {"round", Op::Round},     {"trunc", Op::Trunc},
                {"frac", Op::Frac},       {"signum", Op::Signum},   {"fmod", Op::Fmod},
                {"clamp", Op::Clamp},     {"lerp", Op::Lerp},       {"toRad", Op::ToRad},
                {"toDeg", Op::ToDeg},     {"random", Op::Random},   {"equals", Op::Equals},
                {"between", Op::Between}, {"float", Op::Float},     {"int", Op::Int}};
            for (const auto& [text, op] : names)
                if (text == name)
                    return op;
            return Op::None;
        }

        int ComponentIndex(char c) {
            return (c == 'x' || c == 'r' || c == 's')   ? 0
                   : (c == 'y' || c == 'g' || c == 't') ? 1
                   : (c == 'z' || c == 'b' || c == 'p') ? 2
                                                        : 3;
        }

        struct Node {
            enum class Kind { Number, Variable, Unary, Binary, Call } kind = Kind::Number;
            enum class Source { Custom, CustomPart, Table, TablePart, TableElement } source = Source::Table;
            Op op = Op::None;
            double number = 0;
            std::string text, base;
            std::vector<int> children;
            size_t item = 0;
            const void* entry = nullptr;
            int part = 0, column = 0, row = 0;
        };

        struct Lexer {
            enum class T { End, Number, Ident, Op } type = T::End;
            std::string text;
            double number = 0;
        };

        class Parser {
        public:
            explicit Parser(const std::string& s) : src(s) {
                Next();
            }
            std::vector<Node> pool;
            int Parse() {
                const int root = Expr();
                if (cur.type != Lexer::T::End)
                    error = "unexpected '" + cur.text + "'";
                return root;
            }
            std::string error;

        private:
            const std::string& src;
            size_t pos = 0;
            Lexer cur;

            int Make(Node::Kind k, std::string text = {}, std::vector<int> kids = {}, double number = 0) {
                Node n;
                n.kind = k;
                if (k != Node::Kind::Variable)
                    n.op = OpNamed(text);
                n.text = std::move(text);
                n.children = std::move(kids);
                n.number = number;
                pool.push_back(std::move(n));
                return static_cast<int>(pool.size()) - 1;
            }

            void Next() {
                while (pos < src.size() && std::isspace(static_cast<unsigned char>(src[pos])))
                    pos++;
                cur = {};
                if (pos >= src.size())
                    return;
                const char c = src[pos];
                if (std::isdigit(static_cast<unsigned char>(c)) ||
                    (c == '.' && pos + 1 < src.size() &&
                     std::isdigit(static_cast<unsigned char>(src[pos + 1])))) {
                    size_t e = pos;
                    while (e < src.size() &&
                           (std::isdigit(static_cast<unsigned char>(src[e])) || src[e] == '.'))
                        e++;
                    if (e < src.size() && (src[e] == 'e' || src[e] == 'E')) {
                        size_t f = e + 1;
                        if (f < src.size() && (src[f] == '+' || src[f] == '-'))
                            f++;
                        if (f < src.size() && std::isdigit(static_cast<unsigned char>(src[f]))) {
                            while (f < src.size() && std::isdigit(static_cast<unsigned char>(src[f])))
                                f++;
                            e = f;
                        }
                    }
                    cur.type = Lexer::T::Number;
                    cur.text = src.substr(pos, e - pos);
                    cur.number = std::atof(cur.text.c_str());
                    if (e < src.size() && (src[e] == 'f' || src[e] == 'F'))
                        e++;
                    pos = e;
                    return;
                }
                if (std::isalpha(static_cast<unsigned char>(c)) || c == '_') {
                    size_t e = pos;
                    while (e < src.size() && (std::isalnum(static_cast<unsigned char>(src[e])) ||
                                              src[e] == '_' || src[e] == '.'))
                        e++;
                    cur.type = Lexer::T::Ident;
                    cur.text = src.substr(pos, e - pos);
                    pos = e;
                    return;
                }
                cur.type = Lexer::T::Op;
                static const char* two[] = {"&&", "||", "==", "!=", "<=", ">="};
                for (const char* t : two)
                    if (src.compare(pos, 2, t) == 0) {
                        cur.text = t;
                        pos += 2;
                        return;
                    }
                cur.text = std::string(1, c);
                pos++;
            }

            bool IsOp(const char* o) const {
                return cur.type == Lexer::T::Op && cur.text == o;
            }

            int Expr() {
                return Or();
            }
            int Or() {
                int l = And();
                while (IsOp("||")) {
                    Next();
                    int r = And();
                    l = Make(Node::Kind::Binary, "||", {l, r});
                }
                return l;
            }
            int And() {
                int l = Cmp();
                while (IsOp("&&")) {
                    Next();
                    int r = Cmp();
                    l = Make(Node::Kind::Binary, "&&", {l, r});
                }
                return l;
            }
            int Cmp() {
                int l = Add();
                while (IsOp("==") || IsOp("!=") || IsOp("<") || IsOp(">") || IsOp("<=") || IsOp(">=")) {
                    std::string op = cur.text;
                    Next();
                    int r = Add();
                    l = Make(Node::Kind::Binary, op, {l, r});
                }
                return l;
            }
            int Add() {
                int l = Mul();
                while (IsOp("+") || IsOp("-")) {
                    std::string op = cur.text;
                    Next();
                    int r = Mul();
                    l = Make(Node::Kind::Binary, op, {l, r});
                }
                return l;
            }
            int Mul() {
                int l = Unary();
                while (IsOp("*") || IsOp("/") || IsOp("%")) {
                    std::string op = cur.text;
                    Next();
                    int r = Unary();
                    l = Make(Node::Kind::Binary, op, {l, r});
                }
                return l;
            }
            int Unary() {
                if (IsOp("-")) {
                    Next();
                    int c = Unary();
                    return Make(Node::Kind::Unary, "-", {c});
                }
                if (IsOp("+")) {
                    Next();
                    return Unary();
                }
                if (IsOp("!")) {
                    Next();
                    int c = Unary();
                    return Make(Node::Kind::Unary, "!", {c});
                }
                return Primary();
            }
            int Primary() {
                if (cur.type == Lexer::T::Number) {
                    const double n = cur.number;
                    Next();
                    return Make(Node::Kind::Number, {}, {}, n);
                }
                if (cur.type == Lexer::T::Ident) {
                    std::string name = cur.text;
                    Next();
                    if (IsOp("(")) {
                        Next();
                        std::vector<int> args;
                        if (!IsOp(")")) {
                            for (;;) {
                                args.push_back(Expr());
                                if (IsOp(",")) {
                                    Next();
                                    continue;
                                }
                                break;
                            }
                        }
                        if (!IsOp(")")) {
                            error = "missing ')'";
                            return Make(Node::Kind::Number);
                        }
                        Next();
                        return Make(Node::Kind::Call, name, args);
                    }
                    return Make(Node::Kind::Variable, name);
                }
                if (IsOp("(")) {
                    Next();
                    int e = Expr();
                    if (!IsOp(")")) {
                        error = "missing ')'";
                        return e;
                    }
                    Next();
                    return e;
                }
                error = "unexpected '" + cur.text + "'";
                if (cur.type != Lexer::T::End)
                    Next();
                return Make(Node::Kind::Number);
            }
        };
    }

    struct CustomUniforms::Impl {
        struct Compiled {
            Def def;
            std::vector<Node> pool;
            int root = 0;
            Value value;
            int stamp = -1;
        };
        std::vector<Compiled> items;
        std::unordered_map<std::string, size_t> byName;
        struct Smooth {
            double current = 0;
            bool init = false;
        };
        std::map<int, Smooth> smooth;
        const FrameState* frame = nullptr;
        const UniformTable* table = nullptr;
        const UniformTable* bound = nullptr;
        std::vector<double> arguments;
        int stamp = 0;
        int depth = 0;

        void Bind(Node& node) const;
        Value Eval(Compiled& unit, int idx);
        double Call(const Compiled& unit, int idx, std::span<const double> a);
        Value Resolve(const Node& node);
        Value Custom(size_t item);
        void Run(Compiled& c);
    };

    CustomUniforms::CustomUniforms() : impl(std::make_unique<Impl>()) {}
    CustomUniforms::~CustomUniforms() = default;
    size_t CustomUniforms::Count() const {
        return impl->items.size();
    }
    bool CustomUniforms::Has(const std::string& name) const {
        return impl->byName.contains(name);
    }

    std::string CustomUniforms::TypeOf(const std::string& name) const {
        const auto it = impl->byName.find(name);
        return it == impl->byName.end() ? std::string() : impl->items[it->second].def.type;
    }

    std::vector<std::string>
    CustomUniforms::Load(const std::vector<std::pair<std::string, std::string>>& props) {
        std::vector<std::string> problems;
        impl->bound = nullptr;
        impl->items.clear();
        impl->byName.clear();
        for (const auto& kv : props) {
            const std::string& key = kv.first;
            bool variable = false;
            std::string rest;
            if (key.starts_with("uniform."))
                rest = key.substr(8);
            else if (key.starts_with("variable.")) {
                rest = key.substr(9);
                variable = true;
            } else
                continue;
            const size_t dot = rest.find('.');
            if (dot == std::string::npos) {
                problems.push_back("bad custom uniform key " + key);
                continue;
            }
            Impl::Compiled c;
            c.def.type = rest.substr(0, dot);
            c.def.name = rest.substr(dot + 1);
            c.def.source = kv.second;
            c.def.variable = variable;
            Parser parser(kv.second);
            c.root = parser.Parse();
            if (!parser.error.empty()) {
                problems.push_back(key + ": " + parser.error);
                continue;
            }
            c.pool = std::move(parser.pool);
            impl->byName[c.def.name] = impl->items.size();
            impl->items.push_back(std::move(c));
        }
        return problems;
    }

    void CustomUniforms::Impl::Bind(Node& node) const {
        using Source = Node::Source;
        const std::string& name = node.text;
        if (const auto it = byName.find(name); it != byName.end()) {
            node.source = Source::Custom;
            node.item = it->second;
            return;
        }
        const size_t dot = name.find('.');
        node.base = name.substr(0, dot);
        const std::string swizzle = dot == std::string::npos ? std::string() : name.substr(dot + 1);
        if (swizzle.size() == 1) {
            if (const auto it = byName.find(node.base); it != byName.end()) {
                node.source = Source::CustomPart;
                node.item = it->second;
                node.part = ComponentIndex(swizzle[0]);
                return;
            }
        }
        if (name == "true" || name == "false" || name == "pi") {
            node.kind = Node::Kind::Number;
            node.number = name == "pi" ? 3.14159265358979323846 : name == "true" ? 1 : 0;
            return;
        }
        node.entry = table->Lookup(node.base);
        if (swizzle.empty()) {
            node.source = Source::Table;
        } else if (swizzle.size() == 3 && std::isdigit(static_cast<unsigned char>(swizzle[0])) &&
                   swizzle[1] == '.' && std::isdigit(static_cast<unsigned char>(swizzle[2]))) {
            node.source = Source::TableElement;
            node.column = swizzle[0] - '0';
            node.row = swizzle[2] - '0';
        } else {
            node.source = Source::TablePart;
            node.part = ComponentIndex(swizzle[0]);
        }
    }

    Value CustomUniforms::Impl::Custom(size_t item) {
        Compiled& c = items[item];
        if (c.stamp != stamp) {
            if (depth > 32)
                return {};
            c.stamp = stamp;
            depth++;
            Run(c);
            depth--;
        }
        return c.value;
    }

    Value CustomUniforms::Impl::Resolve(const Node& node) {
        using Source = Node::Source;
        static const PackDrawState draw{};
        Value out;
        switch (node.source) {
        case Source::Custom:
            return Custom(node.item);
        case Source::CustomPart: {
            const Value whole = Custom(node.item);
            out.v[0] = node.part < whole.n ? whole.v[node.part] : 0.0;
            return out;
        }
        default:
            break;
        }
        const UniformTable::Context ctx{frame, &draw};
        float tmp[kMaxComponents] = {};
        int comps = 0;
        if (node.entry)
            comps = UniformTable::EvaluateLookup(node.entry, ctx, tmp);
        else if (!table->Evaluate(node.base, ctx, tmp, comps))
            return out;
        if (node.source == Source::Table) {
            out.n = std::min(comps, 4);
            for (int i = 0; i < out.n; i++)
                out.v[i] = tmp[i];
        } else if (node.source == Source::TablePart) {
            out.v[0] = node.part < comps ? tmp[node.part] : 0.0;
        } else {
            const int dim = comps >= 16 ? 4 : comps >= 9 ? 3 : 2;
            const int idx = node.column * dim + node.row;
            out.v[0] = node.column < dim && node.row < dim && idx < comps ? tmp[idx] : 0.0;
        }
        return out;
    }

    void CustomUniforms::Impl::Run(Compiled& c) {
        c.value = Eval(c, c.root);
    }

    Value CustomUniforms::Impl::Eval(Compiled& unit, int idx) {
        const Node& n = unit.pool[static_cast<size_t>(idx)];
        Value r;
        const auto num = [&](int child) {
            return Eval(unit, child).v[0];
        };
        switch (n.kind) {
        case Node::Kind::Number:
            r.v[0] = n.number;
            return r;
        case Node::Kind::Variable:
            return Resolve(n);
        case Node::Kind::Unary: {
            const double a = num(n.children[0]);
            r.v[0] = n.op == Op::Sub ? -a : (a == 0.0 ? 1.0 : 0.0);
            return r;
        }
        case Node::Kind::Binary: {
            const double a = num(n.children[0]);
            if (n.op == Op::And) {
                r.v[0] = (a != 0.0 && num(n.children[1]) != 0.0) ? 1.0 : 0.0;
                return r;
            }
            if (n.op == Op::Or) {
                r.v[0] = (a != 0.0 || num(n.children[1]) != 0.0) ? 1.0 : 0.0;
                return r;
            }
            const double b = num(n.children[1]);
            switch (n.op) {
            case Op::Add:
                r.v[0] = a + b;
                break;
            case Op::Sub:
                r.v[0] = a - b;
                break;
            case Op::Mul:
                r.v[0] = a * b;
                break;
            case Op::Div:
                r.v[0] = b == 0.0 ? 0.0 : a / b;
                break;
            case Op::Mod:
                r.v[0] = b == 0.0 ? 0.0 : std::fmod(a, b);
                break;
            case Op::Equal:
                r.v[0] = a == b;
                break;
            case Op::NotEqual:
                r.v[0] = a != b;
                break;
            case Op::Less:
                r.v[0] = a < b;
                break;
            case Op::Greater:
                r.v[0] = a > b;
                break;
            case Op::LessEqual:
                r.v[0] = a <= b;
                break;
            case Op::GreaterEqual:
                r.v[0] = a >= b;
                break;
            default:
                break;
            }
            return r;
        }
        case Node::Kind::Call: {
            const size_t argc = n.children.size();
            if (n.op == Op::If) {
                size_t i = 0;
                for (; i + 1 < argc; i += 2)
                    if (num(n.children[i]) != 0.0)
                        return Eval(unit, n.children[i + 1]);
                if (i < argc)
                    return Eval(unit, n.children[i]);
                return r;
            }
            if (n.op == Op::Vec2 || n.op == Op::Vec3 || n.op == Op::Vec4) {
                r.n = n.op == Op::Vec2 ? 2 : n.op == Op::Vec3 ? 3 : 4;
                for (int i = 0; i < r.n; i++)
                    r.v[i] = i < static_cast<int>(argc) ? num(n.children[static_cast<size_t>(i)]) : 0.0;
                return r;
            }
            const size_t first = arguments.size();
            for (const int c : n.children) {
                const double value = num(c);
                arguments.push_back(value);
            }
            r.v[0] = Call(unit, idx, std::span<const double>(arguments).subspan(first));
            arguments.resize(first);
            return r;
        }
        }
        return r;
    }

    double CustomUniforms::Impl::Call(const Compiled& unit, int idx, std::span<const double> a) {
        const auto arg = [&](size_t i) {
            return i < a.size() ? a[i] : 0.0;
        };
        switch (unit.pool[static_cast<size_t>(idx)].op) {
        case Op::In:
            for (size_t i = 1; i < a.size(); i++)
                if (a[0] == a[i])
                    return 1;
            return 0;
        case Op::Smooth: {
            int id = 0;
            size_t base = 0;
            if (a.size() >= 4) {
                id = static_cast<int>(a[0]);
                base = 1;
            } else
                id = idx * 131 + static_cast<int>(reinterpret_cast<std::uintptr_t>(&unit) & 0xffff);
            const double target = arg(base);
            const double up = arg(base + 1), down = a.size() > base + 2 ? arg(base + 2) : arg(base + 1);
            Smooth& s = smooth[id];
            if (!s.init) {
                s.init = true;
                s.current = target;
            }
            const double time = target > s.current ? up : down;
            const double dt = frame ? frame->frameTime : 0.016;
            const double k = time <= 0.0 ? 1.0 : 1.0 - std::exp(-dt / time);
            s.current += (target - s.current) * k;
            return s.current;
        }
        case Op::Min: {
            double m = arg(0);
            for (size_t i = 1; i < a.size(); i++)
                m = std::min(m, a[i]);
            return m;
        }
        case Op::Max: {
            double m = arg(0);
            for (size_t i = 1; i < a.size(); i++)
                m = std::max(m, a[i]);
            return m;
        }
        case Op::Sin:
            return std::sin(arg(0));
        case Op::Cos:
            return std::cos(arg(0));
        case Op::Tan:
            return std::tan(arg(0));
        case Op::Asin:
            return std::asin(arg(0));
        case Op::Acos:
            return std::acos(arg(0));
        case Op::Atan:
            return std::atan(arg(0));
        case Op::Atan2:
            return std::atan2(arg(0), arg(1));
        case Op::Sinh:
            return std::sinh(arg(0));
        case Op::Cosh:
            return std::cosh(arg(0));
        case Op::Tanh:
            return std::tanh(arg(0));
        case Op::Sqrt:
            return std::sqrt(std::max(0.0, arg(0)));
        case Op::Exp:
            return std::exp(arg(0));
        case Op::Log:
            return std::log(arg(0));
        case Op::Log10:
            return std::log10(arg(0));
        case Op::Pow:
            return std::pow(arg(0), arg(1));
        case Op::Abs:
            return std::fabs(arg(0));
        case Op::Floor:
            return std::floor(arg(0));
        case Op::Ceil:
            return std::ceil(arg(0));
        case Op::Round:
            return std::floor(arg(0) + 0.5);
        case Op::Trunc:
            return std::trunc(arg(0));
        case Op::Frac:
            return Fract(arg(0));
        case Op::Signum:
            return arg(0) > 0 ? 1.0 : (arg(0) < 0 ? -1.0 : 0.0);
        case Op::Fmod:
            return arg(1) == 0.0 ? 0.0 : arg(0) - arg(1) * std::floor(arg(0) / arg(1));
        case Op::Clamp:
            return std::min(std::max(arg(0), arg(1)), arg(2));
        case Op::Lerp:
            return arg(0) + (arg(1) - arg(0)) * arg(2);
        case Op::ToRad:
            return arg(0) * 3.14159265358979323846 / 180.0;
        case Op::ToDeg:
            return arg(0) * 180.0 / 3.14159265358979323846;
        case Op::Random:
            return static_cast<double>(std::rand()) / RAND_MAX;
        case Op::Equals:
            return std::fabs(arg(0) - arg(1)) <= arg(2);
        case Op::Between:
            return arg(0) >= arg(1) && arg(0) <= arg(2);
        case Op::Float:
            return arg(0);
        case Op::Int:
            return std::trunc(arg(0));
        default:
            return 0;
        }
    }

    void CustomUniforms::Evaluate(const FrameState& state, const UniformTable& table) {
        impl->frame = &state;
        impl->table = &table;
        impl->stamp++;
        impl->depth = 0;
        if (impl->bound != &table) {
            impl->bound = &table;
            for (Impl::Compiled& c : impl->items)
                for (Node& node : c.pool)
                    if (node.kind == Node::Kind::Variable)
                        impl->Bind(node);
        }
        for (Impl::Compiled& c : impl->items) {
            if (c.stamp == impl->stamp)
                continue;
            c.stamp = impl->stamp;
            impl->depth = 1;
            impl->Run(c);
        }
    }

    bool CustomUniforms::Get(const std::string& name, float* out, int& components) const {
        const auto it = impl->byName.find(name);
        if (it == impl->byName.end())
            return false;
        const Impl::Compiled& c = impl->items[it->second];
        const std::string& t = c.def.type;
        int n = 1;
        if (t == "vec2")
            n = 2;
        else if (t == "vec3")
            n = 3;
        else if (t == "vec4")
            n = 4;
        components = n;
        for (int i = 0; i < n; i++)
            out[i] = static_cast<float>(c.value.v[i]);
        if (t == "int")
            out[0] = std::trunc(out[0]);
        if (t == "bool")
            out[0] = out[0] != 0.0f ? 1.0f : 0.0f;
        return true;
    }

}
