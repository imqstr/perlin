#include "client/systems/actor/Molang.hpp"
#include <vector>
// Builds Perlin's MoLang facade against the standalone library and checks the
// structure-of-arrays batch path used by particles and animation.
int main() {
    namespace m = perlin::molang;
    auto expr = m::Expr::Parse("v.particle_age / v.particle_lifetime * 2");
    const auto* signature = expr->Batch();
    if (!expr->Ok() || !expr->HasBytecode() || !signature || signature->inputs.size() != 2)
        return 1;
    const size_t n = 1025;
    std::vector<double> age(n), life(n, 2048), out(n);
    for (size_t i = 0; i < n; ++i)
        age[i] = double(i);
    const double* inputs[2];
    for (size_t i = 0; i < 2; ++i)
        inputs[i] = m::SymbolName(signature->inputs[i].id) == "particle_age" ? age.data() : life.data();
    m::BatchColumns columns;
    columns.count = n;
    columns.inputs = inputs;
    if (!expr->EvaluateColumns(columns, out))
        return 2;
    for (size_t i = 0; i < n; ++i) {
        m::Scope s;
        s.variables["particle_age"] = m::Value::Num(age[i]);
        s.variables["particle_lifetime"] = m::Value::Num(life[i]);
        if (out[i] != double(i) / 1024 || out[i] != expr->NumberInterpreted(s))
            return 3;
    }
    for (const char* text : {"t.x = v.a; return t.x;", "v.x = 2", "math.random(0, 1)"})
        if (m::Expr::Parse(text)->Batch() && m::Expr::Parse(text)->Batch()->outputs.empty() &&
            m::Expr::Parse(text)->GetTraits().random)
            return 4;
    return 0;
}
