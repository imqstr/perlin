#include "client/systems/mods/ModTargets.hpp"

#include <gtest/gtest.h>

using namespace perlin;
TEST(ModTarget, ManifestChoosesTheTarget) {
    const struct Case {
        const char* manifest;
        bool client, server;
    } cases[] = {{"{}", true, false},
                 {R"({"target":"client"})", true, false},
                 {R"({"target":"server"})", false, true},
                 {R"({"target":["client","server"]})", true, true},
                 {R"({"target":[]})", false, false},
                 {R"({"target":true})", false, false},
                 {R"({"target":"unknown"})", false, false},
                 {R"({"target":[null,"server"]})", false, true},
                 {R"({"target":"SERVER"})", false, false}};
    for (const auto& c : cases) {
        json::Value v;
        std::string e;
        ASSERT_TRUE(json::Value::Parse(c.manifest, v, e));
        const auto t = mods::ParseModTargets(v);
        ASSERT_EQ(t.client, c.client);
        ASSERT_EQ(t.server, c.server);
    }
}
