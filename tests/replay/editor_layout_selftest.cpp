#include <gtest/gtest.h>
#include <cstdio>
#include "client/ui/ReplayControls.hpp"
using namespace perlin::ui;
TEST(EditorLayout, FitsEveryWindow) {
    for (int gw : {320, 427, 640, 960}) {
        const int gh = gw * 9 / 16;
        EditorModel m;
        m.durationMs = 80000;
        m.viewSpanMs = 80000;
        m.timeMs = 4810;
        m.cameraLabel = "Cam: Free";
        m.keyMs[0] = {1000, 5000, 20000};
        m.keyMs[1] = {3000};
        m.markerMs = {2000};
        m.selTrack = 0;
        m.selIndex = 1;
        for (int i = 0; i < 20; i++) {
            EditorRow r;
            r.kind = i % 3 == 0 ? EditorRow::Kind::Cycle : EditorRow::Kind::Toggle;
            r.id = "r" + std::to_string(i);
            r.label = "Row";
            r.value = "1";
            m.rows.push_back(r);
        }
        const EditorBuilt b = BuildEditor(m, gw, gh);
        const EditorLayout l = ComputeEditorLayout(gw, gh, {}, kAllEditorTracks);
        EXPECT_FALSE(b.doc.scene.nodes.empty());
        bool play = false, key = false, ruler = false;
        for (const EditorHit& h : b.hits) {
            play = play || h.id == "t_play";
            key = key || h.id == "key:0:1";
            ruler = ruler || h.id == "ruler";
            EXPECT_GT(h.w, 0);
            EXPECT_GT(h.h, 0);
            EXPECT_LE(h.x + h.w, l.guiW + 1) << h.id << " at width " << gw;
        }
        EXPECT_TRUE(play);
        EXPECT_TRUE(key);
        EXPECT_TRUE(ruler);
        EXPECT_TRUE(l.sideW == 0 || l.sideVisibleRows >= 1);
        EXPECT_GT(l.tlX1, l.tlX0 + 50);
        const double t = EditorTimeAtX(l, m, EditorXAtTime(l, m, 12345));
        EXPECT_GT(t, 12344);
        EXPECT_LT(t, 12346);
    }
}
