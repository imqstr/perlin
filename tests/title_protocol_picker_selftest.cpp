#include "client/ui/TitleProtocolPicker.hpp"
#include <gtest/gtest.h>
#include <cstdlib>
using namespace perlin::ui;

namespace {
    SceneDoc Build(const TitleModel& m, const ProtocolFormLayout& l) {
        SceneDoc d;
        d.scene.theme = Theme::Title;
        SceneBuilder b(d.scene.nodes);
        BuildProtocolPicker(b, m, l);
        return d;
    }
    static const SceneNode* Find(const std::vector<SceneNode>& nodes, const std::string& id) {
        for (auto& n : nodes) {
            if (n.id == id)
                return &n;
            if (auto* child = Find(n.children, id))
                return child;
        }
        return nullptr;
    }
}
TEST(TitleProtocolPicker, OpensAndSelectsAProtocol) {
    using perlin::java::TargetProtocol;
    namespace j = perlin::java;
    TitleModel m;
    m.page = TitlePage::Edit;
    for (auto page : {TitlePage::Edit, TitlePage::Direct}) {
        m.page = page;
        for (int width : {240, 320, 426, 640, 1280})
            for (int height : {200, 240, 360, 720}) {
                auto a = ServerProtocolLayout(width, height, page == TitlePage::Edit);
                EXPECT_GE(a.x, 0);
                EXPECT_LE(a.x + a.width, width);
                EXPECT_LT(a.picker + 20, a.action);
                EXPECT_LE(a.cancel + 20, height);
                EXPECT_GE(a.popup, 0);
                EXPECT_LE(a.popup + kProtocolPopupHeight, height);
                for (const auto& choice : kServerProtocols) {
                    SelectProtocol(m, choice.protocol);
                    auto closed = Build(m, a);
                    EXPECT_TRUE(SceneHasId(closed, kProtocolDropdown));
                    EXPECT_TRUE(SceneHasText(closed, choice.name));
                    for (const auto& c : kServerProtocols)
                        EXPECT_FALSE(SceneHasId(closed, c.button));
                    OpenProtocolPicker(m);
                    auto open = Build(m, a);
                    EXPECT_TRUE(m.protocolOpen);
                    EXPECT_EQ(m.protocolHighlight, choice.protocol);
                    for (const auto& c : kServerProtocols) {
                        EXPECT_TRUE(SceneHasId(open, c.button));
                        EXPECT_TRUE(SceneHasText(open, c.name));
                    }
                    const auto* node = Find(open.scene.nodes, kProtocolDropdown);
                    ASSERT_TRUE(node);
                    EXPECT_EQ(node->y, a.picker);
                    EXPECT_EQ(node->h, 20);
                    ASSERT_EQ(open.scene.nodes.size(), 2);
                    EXPECT_EQ(open.scene.nodes.back().z, "30");
                    EXPECT_EQ(open.scene.nodes.back().y, a.popup);
                    MoveProtocolHighlight(m, 1);
                    EXPECT_TRUE(m.protocolOpen);
                    EXPECT_EQ(m.serverProtocol, choice.protocol);
                    SelectProtocol(m, m.protocolHighlight);
                    const int last = static_cast<int>(kServerProtocols.size()) - 1;
                    const int next = std::min(ProtocolIndex(choice.protocol) + 1, last);
                    EXPECT_FALSE(m.protocolOpen);
                    EXPECT_EQ(m.serverProtocol, kServerProtocols[next].protocol);
                }
                OpenProtocolPicker(m);
                for (size_t i = 1; i < kServerProtocols.size(); ++i)
                    MoveProtocolHighlight(m, -1);
                EXPECT_EQ(m.protocolHighlight, TargetProtocol::Bedrock);
                SelectProtocol(m, m.protocolHighlight);
            }
    }
}

TEST(TitleProtocolPicker, EveryChoiceRoundTrips) {
    using perlin::java::TargetProtocol;
    namespace j = perlin::java;
    std::string host;
    uint16_t port = 0;
    for (const auto& choice : kServerProtocols) {
        auto address = j::Target("[::1]:25566", choice.protocol);
        EXPECT_EQ(j::ProtocolForTarget(address), choice.protocol);
        EXPECT_EQ(j::Address(address), "[::1]:25566");
        EXPECT_EQ(j::Target(address, choice.protocol), address);
        if (choice.protocol != TargetProtocol::Bedrock) {
            EXPECT_TRUE(j::IsTarget(address));
            EXPECT_TRUE(j::ParseTarget(address, host, port));
            EXPECT_EQ(host, "::1");
            EXPECT_EQ(port, 25566);
            EXPECT_EQ(static_cast<uint32_t>(j::VersionForTarget(address)),
                      static_cast<uint32_t>(choice.protocol));
        }
    }
}

TEST(TitleProtocolPicker, TargetsKeepTheProtocol) {
    using perlin::java::TargetProtocol;
    namespace j = perlin::java;
    std::string host;
    uint16_t port = 0;
    EXPECT_EQ(j::Target("example.org", TargetProtocol::Java1122), "java+340://example.org");
    EXPECT_EQ(j::Target("java+340://example.org", TargetProtocol::Java189), "java://example.org");
    EXPECT_EQ(j::Target("java+340://example.org", TargetProtocol::Bedrock), "example.org");
    EXPECT_TRUE(j::ParseTarget("java+340://localhost", host, port));
    EXPECT_EQ(host, "localhost");
    EXPECT_EQ(port, 25565);
    EXPECT_FALSE(j::ParseTarget("java+340://localhost:0", host, port));
    EXPECT_FALSE(j::ParseTarget("java+340://localhost/path", host, port));
}

TEST(TitleProtocolPicker, RealmsHaveNoProtocol) {
    TitleModel m;
    const auto l = ServerProtocolLayout(426, 240, true);
    m.page = TitlePage::AddRealm;
    OpenProtocolPicker(m);
    EXPECT_FALSE(m.protocolOpen);
    EXPECT_TRUE(Build(m, l).scene.nodes.empty());
}
