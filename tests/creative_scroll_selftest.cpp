#ifdef NDEBUG
#undef NDEBUG
#endif
#include "client/screen/screens/inventory/CreativeScroll.hpp"
#include <cassert>
#include <cmath>
#include <iostream>
int main() {
    namespace sc = perlin::screen::creative_scroll;
    static_assert(sc::RowCount(0) == 0);
    static_assert(sc::RowCount(1) == 1);
    static_assert(sc::RowCount(9) == 1);
    static_assert(sc::RowCount(45) == 5);
    static_assert(sc::RowCount(46) == 6);
    static_assert(sc::HitTrack(174, 18, 0, 0));
    static_assert(sc::HitTrack(199.5f, 124.5f, 10, -5));
    static_assert(!sc::HitTrack(173.5f, 18, 0, 0));
    static_assert(!sc::HitTrack(190, 18, 0, 0));
    static_assert(!sc::HitTrack(174, 17.5f, 0, 0));
    static_assert(!sc::HitTrack(174, 130, 0, 0));
    assert(sc::FirstRow(0.0f, 25) == 0);
    assert(sc::FirstRow(1.0f, 25) == 20);
    assert(sc::Wheel(0.0f, -1, 25) == 0.05f);
    assert(sc::FirstRow(sc::Wheel(0.0f, -1, 25), 25) == 1);
    assert(sc::Wheel(0.0f, 1, 25) == 0.0f);
    assert(sc::Wheel(1.0f, -1, 25) == 1.0f);
    assert(sc::Wheel(0.5f, -1, 3) == 0.0f);
    assert(sc::Track(20, 20, 100) == 0.0f);
    assert(sc::Track(120, 20, 100) == 1.0f);
    assert(sc::Track(70, 20, 100) == 0.5f);
    std::cout << "creative scrollbar mapping passed\n";
}
