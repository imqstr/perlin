#include "client/ui/ReplayControls.hpp"
#include "client/systems/replay/EditorHistory.hpp"
#include <gtest/gtest.h>
#include <cmath>
#include <ranges>

using namespace perlin;
TEST(ReplayEditorWorkspace, LayoutFitsEveryWindow) {
    for (auto [w, h] : {std::pair{640, 360},
                        {1280, 720},
                        {1920, 1080},
                        {3840, 2160},
                        {320, 240},
                        {1024, 768},
                        {1440, 900}}) {
        const int scale = ui::ReplayEditorScale(w, h);
        EXPECT_GE(scale, 1);
        for (bool advanced : {false, true})
            for (bool inspector : {false, true})
                for (float dock : {.25f, .36f, .75f}) {
                    ui::EditorLayoutPrefs prefs;
                    prefs.advancedTracks = advanced;
                    prefs.inspector = inspector;
                    prefs.dockFraction = dock;
                    auto basic = ui::ComputeEditorLayout(w / scale, h / scale, prefs);
                    EXPECT_EQ(basic.trackCount, (advanced ? 7 : 2));
                    auto l = ui::ComputeEditorLayout(w / scale, h / scale, prefs,
                                                     ui::kBasicEditorTracks | ui::kMediaEditorTracks);
                    EXPECT_GE(basic.previewAreaH + .01f, l.previewAreaH);
                    EXPECT_EQ(l.trackCount, (advanced ? 7 : 5));
                    EXPECT_EQ(l.trackRows[0], 0);
                    EXPECT_GE(l.trackRows[4], 0);
                    EXPECT_GE(l.dockY, l.menuH);
                    EXPECT_LE(l.TracksEnd(), l.scrollY + .01f);
                    EXPECT_GE(l.previewX, 0);
                    EXPECT_GE(l.previewY, l.menuH);
                    EXPECT_GE(l.previewW, 0);
                    EXPECT_GE(l.previewH, 0);
                    EXPECT_LE(l.previewX + l.previewW, l.sideX + .01f);
                    EXPECT_LE(l.previewY + l.previewH, l.dockY + .01f);
                    if (l.previewH > 0)
                        EXPECT_NEAR(l.previewW / l.previewH, l.guiW / l.guiH, .001f);
                    if (!inspector)
                        EXPECT_EQ(l.sideW, 0);
                    ui::EditorModel m;
                    m.durationMs = 90000;
                    m.viewSpanMs = 90000;
                    m.timeMs = 45000;
                    m.title = "A project with a long name";
                    m.dirty = true;
                    m.canUndo = true;
                    m.inMs = 5000;
                    m.outMs = 80000;
                    m.hasRange = true;
                    m.mediaSelection = 0;
                    m.keyMs[0] = {1000, 50000};
                    m.markerMs = {17000};
                    m.clips.push_back({0, 15000, 45000, "Title image"});
                    auto built = ui::BuildEditor(m, l);
                    EXPECT_FALSE(built.doc.scene.nodes.empty());
                    EXPECT_EQ(m.inspectorTab, static_cast<int>(ui::ReplayInspector::Help));
                    EXPECT_EQ(m.dragKind, static_cast<int>(ui::ReplayDrag::Idle));
                    auto has = [&](const char* id) {
                        return std::ranges::any_of(built.hits, [&](const auto& hit) {
                            return hit.id == id;
                        });
                    };
                    EXPECT_TRUE(has("m_export"));
                    EXPECT_TRUE(has("m_preview"));
                    EXPECT_TRUE(has("m_save"));
                    EXPECT_TRUE(has("m_undo"));
                    EXPECT_TRUE(has("t_play"));
                    EXPECT_TRUE(has("ruler"));
                    EXPECT_TRUE(has("key:0:0"));
                    EXPECT_TRUE(has("clip:0"));
                    EXPECT_TRUE(has("range_in"));
                    for (auto& n : built.doc.scene.nodes)
                        EXPECT_EQ(n.layer, "top");
                    for (const auto& hit : built.hits) {
                        EXPECT_GE(hit.x, -.01f);
                        EXPECT_GE(hit.y, -.01f);
                        EXPECT_LE(hit.x + hit.w, l.guiW + .01f);
                        EXPECT_LE(hit.y + hit.h, l.guiH + .01f);
                    }
                    EXPECT_NEAR(ui::EditorTimeAtX(l, m, ui::EditorXAtTime(l, m, 12345)), 12345, .1);
                }
    }
}

TEST(ReplayEditorWorkspace, HistoryUndoesAndRedoes) {
    replay::Timeline initial, modified, loaded;
    modified.inMs = 4000;
    modified.outMs = 12000;
    modified.scene.fog = 2;
    modified.SetCamera({.tMs = 5000, .x = 2});
    modified.media.push_back({.kind = replay::MediaKind::Image, .file = "image.png", .label = "Image"});
    replay::EditorHistory history;
    EXPECT_FALSE(history.Record(initial, initial));
    EXPECT_TRUE(history.Record(initial, modified));
    EXPECT_TRUE(history.CanUndo());
    EXPECT_FALSE(history.CanRedo());
    auto undone = history.Undo(modified);
    ASSERT_TRUE(undone);
    EXPECT_EQ(*undone, initial);
    auto redone = history.Redo(*undone);
    ASSERT_TRUE(redone);
    EXPECT_EQ(*redone, modified);
    undone = history.Undo(*redone);
    ASSERT_TRUE(undone);
    auto branch = initial;
    branch.inMs = 1000;
    EXPECT_TRUE(history.Record(*undone, branch));
    EXPECT_FALSE(history.CanRedo());
    EXPECT_TRUE(replay::Timeline::FromJson(modified.ToJson(), loaded));
    EXPECT_EQ(loaded, modified);
    EXPECT_TRUE(replay::Timeline::FromJson("{}", loaded));
    EXPECT_LT(loaded.inMs, 0);
    EXPECT_LT(loaded.outMs, 0);
    for (int i = 0; i < 64; i++) {
        auto next = branch;
        next.inMs += 1;
        EXPECT_TRUE(history.Record(branch, next));
        branch = next;
    }
    int n = 0;
    while (auto p = history.Undo(branch)) {
        branch = std::move(*p);
        ++n;
    }
    EXPECT_EQ(n, 32);
}
