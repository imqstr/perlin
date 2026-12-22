#include "client/systems/renderer/WeatherRenderer.hpp"
#include "client/systems/renderer/WeatherVisuals.hpp"
#include "client/systems/renderer/WeatherClimate.hpp"
#include "client/systems/resources/TexturePack.hpp"
#include "client/systems/resources/ServerPacks.hpp"
#include "client/systems/resources/AssetJobs.hpp"
#include "client/systems/resources/ClientAssets.hpp"
#include "util/Paths.hpp"
#include "util/Log.hpp"

#include <algorithm>
#include <array>
#include <limits>
#include "client/systems/gfx/Frustum.hpp"
#include <cmath>
#include <cstring>
#include <mutex>
#include <optional>
#include <string>
#include <vector>

#include "client/systems/gfx/RenderContext.hpp"
#include "client/systems/gfx/Lightmap.hpp"
#include "client/systems/blocks/BiomeTints.hpp"
#include "client/systems/sprites/UiAssets.hpp"
#include "world/level/Level.hpp"
#include "world/level/block/BlockPalette.hpp"

namespace perlin {
    namespace {
        // Numeric values returned by BiomeWeatherKind and stored in the column cache.
        constexpr int8_t kDry = 0, kRain = 1, kSnow = 2;
        constexpr double kRefreshSeconds = 1.2;
        constexpr double kMissingChunkAgeSeconds = 0.8;
        constexpr int kColumnsPerFrame = 48;

        glm::vec2 SheetAxis(int dx, int dz) {
            constexpr int radius = weather_visuals::MaxRadius;
            constexpr int side = radius * 2 + 1;
            static const auto axes = [] {
                std::array<glm::vec2, side * side> table{};
                for (int z = -radius; z <= radius; ++z)
                    for (int x = -radius; x <= radius; ++x) {
                        if (!x && !z)
                            continue;
                        const float len = std::sqrt(static_cast<float>(x * x + z * z));
                        table[(z + radius) * side + x + radius] = glm::vec2(-z, x) / len * .5f;
                    }
                return table;
            }();
            return axes[(dz + radius) * side + dx + radius];
        }

        uint32_t PackRGB(glm::vec3 rgb) {
            const auto q = [](float v) {
                return static_cast<uint32_t>(std::clamp(v, 0.0f, 1.0f) * 255.0f + 0.5f);
            };
            return (q(rgb.z) << 16) | (q(rgb.y) << 8) | q(rgb.x);
        }
    }

    void WeatherRenderer::Reset() {
        columns.clear();
        blocking.clear();
    }

    bool WeatherRenderer::Blocks(Level&, uint16_t id) {
        if (id == 0)
            return false;
        const auto found = blocking.find(id);
        if (found != blocking.end())
            return found->second;
        const std::string name = BlockPalette::Instance().Name(id);

        auto hasToken = [&](const char* word) {
            const size_t len = std::strlen(word);
            for (size_t p = name.find(word); p != std::string::npos; p = name.find(word, p + 1)) {
                const bool left = p == 0 || name[p - 1] == ':' || name[p - 1] == '_';
                const bool right = p + len >= name.size() || name[p + len] == '_' || name[p + len] == '.';
                if (left && right)
                    return true;
            }
            return false;
        };
        static const char* const kThrough[] = {
            "air",       "short_grass", "tallgrass", "tall_grass", "fern",          "flower",   "poppy",
            "dandelion", "torch",       "sapling",   "vine",       "sugar_cane",    "wheat",    "rail",
            "button",    "lever",       "tripwire",  "web",        "fire",          "mushroom", "sweet_berry",
            "carpet",    "snow_layer",  "sign",      "painting",   "pressure_plate"};
        bool blocks = true;
        for (const char* word : kThrough)
            if (hasToken(word)) {
                blocks = false;
                break;
            }
        blocking[id] = blocks;
        return blocks;
    }

    void WeatherRenderer::LoadTextures(RenderContext& renderer) {
        texturesTried = true;
        auto& uiAssets = ui::UiAssets::Instance();
        const auto valid = [](const Texture& t) {
            return t.width > 0 && t.height > 0 && t.width <= 4096 && t.height <= 4096 &&
                   t.pixels.size() == static_cast<size_t>(t.width) * t.height * 4;
        };
        const std::string dir = clientassets::Directory(paths::DataDir());
        const auto load = [&](bool snow) -> uint32_t {
            const char* name = snow ? "snow" : "rain";
            Texture t;
            const char* source = "resource pack";
            if (!uiAssets.PackImage(std::string("textures/environment/") + name + ".png", t) || !valid(t)) {
                source = "Java assets";
                // The existing download worker publishes Done only after extraction.
                if (!clientAssetsReady || !LoadTexture(dir + "/weather_" + name + ".png", t) || !valid(t)) {
                    source = "procedural fallback";
                    t.width = weather_visuals::TileWidth;
                    t.height = weather_visuals::TileHeight;
                    t.pixels = weather_visuals::FallbackTile(snow);
                }
            }
            Log("weather", "{}: {} ({}x{})", name, source, t.width, t.height);
            return renderer.UiCreateTexture(t.width, t.height, t.pixels.data(), false, true);
        };
        rainTexture = load(false);
        snowTexture = load(true);
    }

    void WeatherRenderer::RefreshColumn(const In& in, int x, int z, int cameraY, bool java, Column& column) {
        Level& level = *in.level;
        uint8_t biome = Chunk::DEFAULT_BIOME;
        int top = Chunk::MIN_Y;
        std::optional<BiomeWeather> serverClimate;
        {
            // Never wait behind chunk decoding/commits just to draw rain.
            std::unique_lock lock(level.mutex, std::try_to_lock);
            if (!lock.owns_lock())
                return;
            const auto found = level.chunks.find({x >> 4, z >> 4});
            if (found == level.chunks.end()) {
                column.kind = kDry;
                column.stamp = in.seconds - kMissingChunkAgeSeconds;
                return;
            }
            const Chunk& chunk = found->second;
            // The precipitation height is a whole-column heightmap. A roof
            // more than 40 blocks above the player still blocks rain.
            top = 1 + chunk.FindBlockBelowPure(
                          x & 15, z & 15, Chunk::MIN_Y + Chunk::HEIGHT - 1,
                          [&](uint16_t id) {
                              return Blocks(level, id);
                          },
                          true);
            biome = chunk.GetBiome(
                x & 15, std::clamp(std::max(top, cameraY), Chunk::MIN_Y, Chunk::MIN_Y + Chunk::HEIGHT - 1),
                z & 15);
            serverClimate = level.WeatherForBiomeLocked(biome);
        }
        column.top = top;
        const auto climate = ResolveWeatherClimate(serverClimate, in.tints, biome, java);
        const auto kind = static_cast<int8_t>(BiomeWeatherKind(climate, std::max(top, cameraY), java));
        if (kind && kind != column.kind)
            column.motion = weather_visuals::SampleMotion(x, z, kind == kSnow);
        column.kind = kind;
        column.stamp = in.seconds;
    }

    void WeatherRenderer::Draw(const In& in) {
        if (!in.enabled || !in.renderer || !in.level || in.rain < 0.01f)
            return;
        const uint64_t generation = (static_cast<uint64_t>(ServerPacks::Instance().Generation()) << 32) ^
                                    TexturePack::Instance().Generation();
        const bool javaReady = assets::Client().stage.load() == assets::Stage::Done;
        if (textureRenderer != in.renderer || generation != packGeneration ||
            javaReady != clientAssetsReady) {
            if (textureRenderer == in.renderer) {
                if (rainTexture)
                    in.renderer->UiDestroyTexture(rainTexture);
                if (snowTexture)
                    in.renderer->UiDestroyTexture(snowTexture);
            }
            textureRenderer = in.renderer;
            packGeneration = generation;
            clientAssetsReady = javaReady;
            rainTexture = snowTexture = 0;
            texturesTried = false;
            columns.clear();
        }
        if (!texturesTried)
            LoadTextures(*in.renderer);
        if (!rainTexture && !snowTexture)
            return;
        Level& level = *in.level;
        if (cachedLevel != &level || levelGeneration != level.IngestGeneration()) {
            Reset();
            cachedLevel = &level;
            levelGeneration = level.IngestGeneration();
        }
        const int radius = std::clamp(in.radius, 3, weather_visuals::MaxRadius);
        const int cx = static_cast<int>(std::floor(in.camera.x)),
                  cz = static_cast<int>(std::floor(in.camera.z));
        const int camY = static_cast<int>(std::floor(in.camera.y));
        const bool java = level.JavaProtocol() != 0;
        const uint64_t revision = level.BiomeWeatherRevision();
        const bool tintsReady = in.tints && in.tints->Ready();
        if (revision != climateRevision || tintsReady != climateReady) {
            columns.clear();
            climateRevision = revision;
            climateReady = tintsReady;
        }

        int budget = kColumnsPerFrame;
        if (columns.empty() || in.seconds < lastDraw) {
            columns.assign(weather_visuals::CacheSide * weather_visuals::CacheSide, {});
            refreshRadius = 0;
        }
        lastDraw = in.seconds;
        static thread_local std::vector<UiVertex> rainVertices, snowVertices;
        static thread_local std::vector<uint32_t> indices;
        rainVertices.clear();
        snowVertices.clear();
        if (refreshX != cx || refreshZ != cz || refreshRadius != radius || in.seconds >= nextRefresh) {
            refreshX = cx;
            refreshZ = cz;
            refreshRadius = radius;
            nextRefresh = std::numeric_limits<double>::max();
            // Refresh the nearest columns first; the fixed work budget keeps
            // precipitation from causing a main-thread stall after teleportation.
            const auto refreshIfDue = [&](int dx, int dz) {
                const int x = cx + dx, z = cz + dz;
                auto& column = columns[weather_visuals::ColumnIndex(x, z)];
                if (!column.assigned || column.x != x || column.z != z) {
                    column = {};
                    column.assigned = true;
                    column.x = x;
                    column.z = z;
                }
                if (in.seconds >= column.stamp + kRefreshSeconds) {
                    --budget;
                    RefreshColumn(in, x, z, camY, java, column);
                }
                nextRefresh = std::min(nextRefresh, column.stamp + kRefreshSeconds);
            };
            // Traverse only the perimeter of each ring, in the original row order.
            for (int ring = 1; ring <= radius && budget > 0; ++ring) {
                for (int dz = -ring; dz <= ring && budget > 0; ++dz) {
                    if (dz == -ring || dz == ring) {
                        for (int dx = -ring; dx <= ring && budget > 0; ++dx)
                            refreshIfDue(dx, dz);
                    } else {
                        refreshIfDue(-ring, dz);
                        if (budget > 0)
                            refreshIfDue(ring, dz);
                    }
                }
            }
            if (budget <= 0)
                nextRefresh = in.seconds;
        }
        const double ticks = in.ticks;
        const int64_t gameTime = static_cast<int64_t>(std::floor(ticks));
        const float partial = static_cast<float>(ticks - static_cast<double>(gameTime));
        const auto light = [&](bool snow) {
            if (in.lightmap) {
                constexpr int skyLight = 15;
                const int blockLight = snow ? 3 : 0;
                const auto* p = in.lightmap + (skyLight * kLightmapSize + blockLight) * 4;
                return glm::vec3(p[0], p[1], p[2]) / 255.0f;
            }
            return glm::vec3(std::clamp(in.light, 0.0f, 1.0f));
        };
        const auto rainRGB = PackRGB(light(false)), snowRGB = PackRGB(light(true));
        const float time = static_cast<float>(gameTime & weather_visuals::ScrollTickMask) + partial;
        unsigned planes = 0;
        for (int dz = -radius; dz <= radius; dz++) {
            const int z = cz + dz;
            if (in.frustum && (dz + radius) % weather_visuals::RowsPerGroup == 0)
                planes = weather_visuals::RowGroupMask(in.frustum->planes, cx, camY, cz, radius, dz);
            if (planes == kFrustumOutside)
                continue;
            for (int dx = -radius; dx <= radius; dx++) {
                if (dx == 0 && dz == 0)
                    continue;
                const int x = cx + dx;
                const Column& column = columns[weather_visuals::ColumnIndex(x, z)];
                if (!column.assigned || column.x != x || column.z != z)
                    continue;
                if (!column.kind || (column.kind == kRain ? !rainTexture : !snowTexture))
                    continue;
                const int yTop = std::max(camY + radius, column.top),
                          yBottom = std::max(camY - radius, column.top);
                if (yTop - yBottom == 0)
                    continue;
                const float px = static_cast<float>(x + 0.5 - in.camera.x),
                            pz = static_cast<float>(z + 0.5 - in.camera.z);
                const float distSq = px * px + pz * pz;
                const float alpha = weather_visuals::Opacity(column.kind == kSnow, distSq, radius, in.rain);
                if (alpha < 0.01f)
                    continue;
                if (planes &&
                    !FrustumVisibleMasked(in.frustum->planes, planes, x - .25f, static_cast<float>(yBottom),
                                          z - .25f, x + 1.25f, static_cast<float>(yTop), z + 1.25f))
                    continue;
                const auto axis = SheetAxis(dx, dz);
                const float ax = axis.x, az = axis.y;
                const uint32_t color = (column.kind == kSnow ? snowRGB : rainRGB) |
                                       (static_cast<uint32_t>(alpha * 255.0f + 0.5f) << 24);
                const float x0 = static_cast<float>(x + 0.5) - ax, x1 = static_cast<float>(x + 0.5) + ax;
                const float z0 = static_cast<float>(z + 0.5) - az, z1 = static_cast<float>(z + 0.5) + az;
                const float y0 = static_cast<float>(yBottom), y1 = static_cast<float>(yTop);
                float uOffset = 0.0f, vOffset = 0.0f;
                if (column.kind == kRain) {
                    vOffset = weather_visuals::RainScroll(gameTime, partial, x, z, column.motion.rainSpeed);
                } else {
                    uOffset = static_cast<float>(column.motion.u + time * 0.01 * column.motion.uDrift);
                    vOffset = -(static_cast<float>(gameTime & 511) + partial) / 512.0f +
                              static_cast<float>(column.motion.v + time * 0.001 * column.motion.vDrift);
                }
                const float vTop = static_cast<float>(yBottom) * 0.25f + vOffset;
                const float vBottom = static_cast<float>(yTop) * 0.25f + vOffset;
                const float u0 = uOffset, u1 = uOffset + 1.0f;
                std::vector<UiVertex>& vertices = column.kind == kRain ? rainVertices : snowVertices;
                vertices.push_back({x0, y1, z0, color, u0, vTop});
                vertices.push_back({x1, y1, z1, color, u1, vTop});
                vertices.push_back({x1, y0, z1, color, u1, vBottom});
                vertices.push_back({x0, y0, z0, color, u0, vBottom});
            }
        }
        const auto submit = [&](const std::vector<UiVertex>& vertices, uint32_t texture) {
            if (vertices.empty())
                return;
            const auto count = static_cast<uint32_t>(vertices.size() / 4 * 6);
            while (indices.size() < count) {
                const auto first = static_cast<uint32_t>(indices.size() / 6 * 4);
                for (uint32_t k : {0u, 1u, 2u, 0u, 2u, 3u})
                    indices.push_back(first + k);
            }
            const uint32_t mesh = in.renderer->UiCreateFrameMesh(
                vertices.data(), static_cast<uint32_t>(vertices.size()), indices.data(), count);
            if (!mesh)
                return;
            UiDraw draw;
            draw.material = DrawMaterial::Weather;
            draw.mesh = mesh;
            draw.texture = texture;
            draw.premultiplied = false;
            draw.alphaCutoff = weather_visuals::AlphaCutoff;
            constexpr uint8_t alphaBlend = 1;
            draw.blend = alphaBlend;
            draw.depth = true;
            draw.depthWrite = false;
            constexpr uint8_t fullbright = 2;
            draw.emissive = fullbright;
            in.renderer->UiSubmit(UiLayer::WorldLate, draw);
        };
        submit(rainVertices, rainTexture);
        submit(snowVertices, snowTexture);
    }
}
