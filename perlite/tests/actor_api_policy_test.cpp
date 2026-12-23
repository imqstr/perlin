#include "plugin/ActorApiPolicy.hpp"
#include "test_util.hpp"
#include <limits>
#include <string>
int main() {
    using namespace perlin::server::actorapi;
    const double nan = std::numeric_limits<double>::quiet_NaN();
    CHECK(Position(0, -64, 0, -64, 319));
    CHECK(!Position(0, -65, 0, -64, 319));
    CHECK(!Position(30000000, 1, 0, -64, 319));
    CHECK(!Position(nan, 1, 0, -64, 319));
    CHECK(Rotation(720, 90, -360));
    CHECK(!Rotation(0, 91, 0));
    CHECK(!Rotation(nan, 0, 0));
    CHECK(Angle(720) == 0);
    CHECK(Velocity(16, -16, 0));
    CHECK(!Velocity(17, 0, 0));
    CHECK(!Velocity(0, nan, 0));
    CHECK(Name("test"));
    CHECK(!Name(std::string_view("a\0b", 3)));
    CHECK(!Name(std::string(257, 'a')));
    CHECK(Projectile(0) && Projectile(11));
    CHECK(!Projectile(6) && !Projectile(9) && !Projectile(255));
    CHECK(Vitals(0, 20) && Vitals(20, 20));
    CHECK(!Vitals(21, 20) && !Vitals(nan, 20) && !Vitals(1, 2049));
    return g_failed ? 1 : 0;
}
