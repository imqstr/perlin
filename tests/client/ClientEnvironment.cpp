#include "../support/TempDirectory.hpp"
#include "client/platform/EmbeddedProvider.hpp"
#include "util/EnvVar.hpp"

#include <gtest/gtest.h>
#include <optional>

namespace {
    class ClientEnvironment : public testing::Environment {
        void SetUp() override {
            perlin::RegisterEmbeddedResources();
            data.emplace();
            perlin::env::Set("PERLIN_DATA_DIR", data->Path().string());
        }
        void TearDown() override {
            data.reset();
        }

        std::optional<perlin::test::TempDirectory> data;
    };

    const auto* environment = testing::AddGlobalTestEnvironment(new ClientEnvironment);
}
