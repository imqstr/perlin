// Compare this program's stdout between the previous and current Molang evaluators.
#include "client/systems/actor/Molang.hpp"
#include <iostream>
#include <iomanip>
#include <string>
#include <vector>
using namespace perlin::molang;
struct TestHost : Host {
    bool Query(const std::string& name, const Args& args, Value& out) override {
        if (name != "test")
            return false;
        out = Value::Num(17 + (args.empty() ? 0 : args[0].n));
        return true;
    }
};
int main() {
    TestHost host;
    Scope s;
    s.host = &host;
    s.keyFrameLerpTime = .37;
    const std::vector<std::string> expressions = {"math.sin(v.x)",
                                                  "math.cos(v.x)",
                                                  "math.asin(.5)",
                                                  "math.acos(.5)",
                                                  "math.atan(.5)",
                                                  "math.atan2(v.x,3)",
                                                  "math.abs(v.x)",
                                                  "math.sqrt(math.abs(v.x))",
                                                  "math.exp(.1)",
                                                  "math.ln(2)",
                                                  "math.pow(v.x,2)",
                                                  "math.floor(v.x)",
                                                  "math.ceil(v.x)",
                                                  "math.round(v.x)",
                                                  "math.trunc(v.x)",
                                                  "math.min(v.x,2)",
                                                  "math.max(v.x,2)",
                                                  "math.mod(v.x,2)",
                                                  "math.clamp(v.x,-3,3)",
                                                  "math.lerp(1,3,.25)",
                                                  "math.lerprotate(10,350,.5)",
                                                  "math.min_angle(v.x)",
                                                  "math.pi",
                                                  "math.random(1,5)",
                                                  "math.random_integer(1,5)",
                                                  "math.die_roll(3,1,5)",
                                                  "math.die_roll_integer(3,1,5)",
                                                  "math.sign(v.x)",
                                                  "math.copy_sign(4,v.x)",
                                                  "math.inverse_lerp(1,4,v.x)",
                                                  "math.sinh(.2)",
                                                  "math.cosh(.2)",
                                                  "math.tanh(.2)",
                                                  "math.hermite_blend(.5)",
                                                  "math.ease_in_quad(0,1,.5)",
                                                  "math.unknown(1)",
                                                  "q.test(v.x)",
                                                  "q.key_frame_lerp_time()",
                                                  "q.unknown()",
                                                  "t.a=v.x+2;v.b=t.a*2;return v.b;",
                                                  "v.x>0?math.sin(v.x):math.cos(v.x)"};
    std::vector<std::shared_ptr<Expr>> compiled;
    for (auto& e : expressions)
        compiled.push_back(Expr::Parse(e));
    for (int i = 0; i < 1000; ++i) {
        s.variables["x"] = Value::Num((i - 500) / 17.0);
        s.queryCache.clear();
        for (auto& e : compiled)
            std::cout << e->Ok() << ':' << std::hexfloat << e->Number(s) << '\n';
    }
}
