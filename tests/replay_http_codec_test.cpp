#include "client/systems/replay/ReplayHttpCodec.hpp"
#include "util/JsonValue.hpp"

#include <gtest/gtest.h>

namespace perlin {
    TEST(ReplayHttpCodec, ReadsActions) {
        using namespace replay::http;
        abi::ReplayActionData a;
        EXPECT_TRUE(ReadAction(R"({"action":0})", a));
        EXPECT_EQ(a.action, abi::ReplayAction::RecordStart);
        EXPECT_TRUE(ReadAction(R"({"action":10,"marker":"last"})", a));
        EXPECT_EQ(a.action, abi::ReplayAction::MarkerAdd);
        EXPECT_FALSE(ReadAction(R"({"action":11})", a));
        EXPECT_FALSE(ReadAction(R"({"action":1.5})", a));
        EXPECT_FALSE(ReadAction(R"({"action":8,"exportSettings":{"width":1280,"screenshot":1}})", a));
        EXPECT_EQ(a.action, abi::ReplayAction::MarkerAdd);
        EXPECT_EQ(a.marker, "last");
        std::string request = R"({"action":4})";
        request.resize(65536, ' ');
        EXPECT_TRUE(ReadAction(request, a));
        EXPECT_FALSE(ReadAction(request + " ", a));
        EXPECT_FALSE(ReadAction("{}", a));
        EXPECT_FALSE(ReadAction(R"({"action":-1})", a));
        EXPECT_FALSE(ReadAction(R"({"action":2,"path":3})", a));
        EXPECT_FALSE(ReadAction(R"({"action":8,"exportSettings":{"width":1e100}})", a));
        EXPECT_FALSE(ReadAction(R"({"action":6,"timeline":{"camera":[false]}})", a));
        EXPECT_TRUE(ReadAction(
            R"({"action":8,"exportSettings":{"container":"png","width":1280,"height":720,"fps":30}})", a));
        EXPECT_EQ(a.action, abi::ReplayAction::ExportStart);
        EXPECT_EQ(a.exportSettings.container, "png");
        EXPECT_EQ(a.exportSettings.width, 1280);
        EXPECT_EQ(a.exportSettings.fps, 30);
        EXPECT_TRUE(ReadAction(
            R"({"action":6,"timeline":{"camera":[{"timeMs":2000,"x":3.5,"fov":75}],"speed":[{"value":2}],"freezeTimeOfDay":true}})",
            a));
        ASSERT_EQ(a.timeline.camera.size(), 1);
        EXPECT_EQ(a.timeline.camera[0].fov, 75);
        EXPECT_TRUE(a.timeline.freezeTimeOfDay);
        abi::ReplayActionData b;
        EXPECT_TRUE(ReadAction("{\"action\":6,\"timeline\":" + WriteTimeline(a.timeline) + "}", b));
        EXPECT_EQ(b.timeline.camera[0].x, 3.5);
        EXPECT_EQ(b.timeline.speed[0].value, 2);
        EXPECT_TRUE(b.timeline.freezeTimeOfDay);
    }

    TEST(ReplayHttpCodec, WritesResultsAndState) {
        using namespace replay::http;
        json::Value j;
        std::string error;
        abi::ReplayCommandInfo result{1, true, true, "", "example.perlinreplay"};
        EXPECT_TRUE(json::Value::Parse(WriteResult(result), j, error));
        EXPECT_TRUE(j.Find("done")->BoolOr(false));
        abi::ReplayStateInfo state;
        state.exportState = abi::ReplayExportState::Succeeded;
        state.framesWritten = 100;
        EXPECT_TRUE(json::Value::Parse(WriteState(state), j, error));
        EXPECT_EQ(j.Find("framesWritten")->NumberOr(0), 100);
        EXPECT_EQ(j.Find("exportState")->NumberOr(0), 2);
    }
}
