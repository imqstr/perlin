#include "client/platform/sdl/AndroidSurfaceState.hpp"

#include <gtest/gtest.h>

using perlin::platform::AndroidSurfaceState;

TEST(AndroidSurface, WaitsForItsWindow) {
    AndroidSurfaceState state;
    int firstWindow = 1, prepared = 0;
    auto prepare = [&] {
        if (!state.Ready())
            ++prepared;
    };
    EXPECT_FALSE(state.Ready());
    AndroidSurfaceState delayed;
    delayed.Initialize(nullptr);
    for (int i = 0; i < 250; ++i) {
        EXPECT_FALSE(delayed.Publish(nullptr, prepare));
        EXPECT_FALSE(delayed.Ready());
    }
    EXPECT_TRUE(delayed.Publish(&firstWindow, [] {}));
    EXPECT_TRUE(delayed.Ready());
    EXPECT_EQ(delayed.Window(), &firstWindow);
    EXPECT_TRUE(delayed.TakeChanged());
}

TEST(AndroidSurface, PreparesOncePerWindow) {
    AndroidSurfaceState state;
    int firstWindow = 1, secondWindow = 2, prepared = 0;
    auto prepare = [&] {
        if (!state.Ready())
            ++prepared;
    };
    state.Initialize(&firstWindow);
    EXPECT_TRUE(state.Ready());
    EXPECT_EQ(state.Window(), &firstWindow);
    EXPECT_FALSE(state.TakeChanged());
    EXPECT_FALSE(state.Publish(&firstWindow, prepare));
    state.OnBackground();
    EXPECT_FALSE(state.Ready());
    EXPECT_FALSE(state.Publish(&firstWindow, prepare));
    EXPECT_FALSE(state.Publish(nullptr, prepare));
    EXPECT_FALSE(state.Ready());
    EXPECT_FALSE(state.TakeChanged());
    state.OnForeground();
    EXPECT_FALSE(state.Ready());
    EXPECT_FALSE(state.Publish(nullptr, prepare));
    EXPECT_TRUE(state.Publish(&firstWindow, prepare));
    EXPECT_TRUE(state.Ready());
    EXPECT_EQ(state.Window(), &firstWindow);
    EXPECT_TRUE(state.TakeChanged());
    EXPECT_FALSE(state.TakeChanged());
    EXPECT_EQ(prepared, 1);
    EXPECT_TRUE(state.Publish(&secondWindow, prepare));
    EXPECT_TRUE(state.Ready());
    EXPECT_EQ(state.Window(), &secondWindow);
    EXPECT_TRUE(state.TakeChanged());
    EXPECT_EQ(prepared, 2);
    EXPECT_FALSE(state.Publish(nullptr, prepare));
    EXPECT_FALSE(state.Ready());
    EXPECT_TRUE(state.Publish(&secondWindow, prepare));
    EXPECT_TRUE(state.Ready());
    EXPECT_TRUE(state.TakeChanged());
    constexpr int resumeCycles = 10000;
    const int preparedBeforeCycles = prepared;
    EXPECT_EQ(preparedBeforeCycles, 3);
    for (int i = 0; i < resumeCycles; ++i) {
        state.OnBackground();
        EXPECT_FALSE(state.Publish(&secondWindow, prepare));
        EXPECT_FALSE(state.Ready());
        state.OnForeground();
        EXPECT_FALSE(state.Publish(nullptr, prepare));
        EXPECT_FALSE(state.Ready());
        EXPECT_TRUE(state.Publish(&secondWindow, prepare));
        EXPECT_TRUE(state.Ready());
        EXPECT_TRUE(state.TakeChanged());
        EXPECT_FALSE(state.TakeChanged());
    }
    EXPECT_EQ(prepared, preparedBeforeCycles + resumeCycles);
}
