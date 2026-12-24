#include "client/systems/replay/MediaFilters.hpp"
#include "client/systems/replay/Timeline.hpp"
#include <gmock/gmock.h>
#include <gtest/gtest.h>
#include <cmath>
#include <iostream>
using namespace perlin::replay;
TEST(ReplayMedia, TimelineRoundTrip) {
    Timeline t;
    t.scene.fog = 2;
    t.scene.fogDistance = 40;
    t.scene.showEntities = false;
    t.media.push_back({MediaKind::Image, "clip_1.png", "Image", 500, 1500, 0});
    t.media.push_back({MediaKind::Audio, "clip_2.wav", "Music", 1000, 2500, 250});
    t.SetSpeed({0, 2.0f, Interp::Hold});
    Timeline u;
    EXPECT_TRUE(Timeline::FromJson(t.ToJson(), u));
    EXPECT_EQ(u.scene, t.scene);
    ASSERT_EQ(u.media.size(), 2);
    EXPECT_EQ(u.media[1].offsetMs, 250);
    EXPECT_FALSE(SafeMediaName("../escape.png"));
    EXPECT_FALSE(SafeMediaName(".."));
    EXPECT_TRUE(SafeMediaName("clip_2.wav"));
    EXPECT_EQ(CountExportFrames(u, 0, 3000, 10), 15);
    auto times = ExportTimes(u, 0, 3000, 10, {2000, 0, 3000, 1000});
    ASSERT_EQ(times.size(), 4);
    EXPECT_EQ(times[0], 1);
    EXPECT_EQ(times[1], 0);
    EXPECT_EQ(times[2], 1.5);
    EXPECT_EQ(times[3], 0.5);
}

TEST(ReplayMedia, MediaGraph) {
    ffmpeg::Settings s;
    s.width = 64;
    s.height = 48;
    s.fps = 10;
    s.duration = 3;
    ffmpeg::MediaInput image;
    image.start = .5;
    image.end = 1.5;
    image.width = .5;
    image.height = .5;
    image.x = 0;
    image.y = 0;
    ffmpeg::MediaInput video;
    video.kind = ffmpeg::MediaInput::Kind::Video;
    video.hasAudio = true;
    video.start = 1.5;
    video.end = 2.5;
    video.offset = .25;
    video.width = .5;
    video.height = .5;
    video.x = .5;
    video.y = .5;
    ffmpeg::MediaInput audio;
    audio.kind = ffmpeg::MediaInput::Kind::Audio;
    audio.start = 1;
    audio.end = 2;
    audio.offset = .25;
    s.media = {image, video, audio};
    bool hasAudio = false;
    auto graph = ffmpeg::MediaGraph(s, "setsar=1", "format=yuv420p", hasAudio);
    EXPECT_TRUE(hasAudio);
    EXPECT_THAT(graph, testing::HasSubstr("[1:v]"));
    EXPECT_THAT(graph, testing::HasSubstr("[2:a]"));
    EXPECT_THAT(graph, testing::HasSubstr("[3:a]"));
    EXPECT_THAT(graph, testing::HasSubstr("adelay=1000"));
}
