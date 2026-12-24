#include "client/systems/renderer/FogDefs.hpp"

#include <algorithm>
#include <filesystem>

#include "util/JsonValue.hpp"
#include "util/Strings.hpp"
#include "util/FileIo.hpp"

namespace perlin {
    namespace fs = std::filesystem;
    using Json = json::Value;

    namespace {
        bool ParseColor(const Json* j, glm::vec3& out) {
            if (!j)
                return false;
            if (j->IsArray() && j->ArrayOrEmpty().size() >= 3) {
                out = {static_cast<float>(j->ArrayOrEmpty()[0].NumberOr(0)),
                       static_cast<float>(j->ArrayOrEmpty()[1].NumberOr(0)),
                       static_cast<float>(j->ArrayOrEmpty()[2].NumberOr(0))};
                return true;
            }
            if (j->IsString() && j->StringOrEmpty().size() >= 7 && j->StringOrEmpty()[0] == '#') {
                int rgb[3];
                for (size_t i = 0; i < 3; i++)
                    if (!str::Parse(std::string_view(j->StringOrEmpty()).substr(1 + i * 2, 2), rgb[i], 16))
                        return false;
                out = {rgb[0] / 255.0f, rgb[1] / 255.0f, rgb[2] / 255.0f};
                return true;
            }
            return false;
        }

        FogMedium ParseMedium(const Json* j) {
            FogMedium m;
            if (!j || !j->IsObject())
                return m;
            if (const Json* s = j->Find("fog_start"); s && s->IsNumber())
                m.start = static_cast<float>(s->NumberOr());
            if (const Json* e = j->Find("fog_end"); e && e->IsNumber())
                m.end = static_cast<float>(e->NumberOr());
            glm::vec3 c;
            if (ParseColor(j->Find("fog_color"), c))
                m.color = c;
            if (const Json* t = j->Find("render_distance_type"))
                m.relative = t->StringOr("fixed") == "render";
            return m;
        }
    }

    void FogDefs::Configure(const std::vector<std::string>& dirs) {
        std::string k;
        for (const std::string& d : dirs) {
            std::error_code ec;
            size_t count = 0;
            for (const auto& e : fs::directory_iterator(fs::path(d) / "fogs", ec))
                if (e.is_regular_file())
                    count++;
            k += d + "|" + std::to_string(count) + ";";
        }
        if (k == key)
            return;
        key = k;
        defs.clear();
        for (const std::string& d : dirs) {
            std::error_code ec;
            for (const auto& e : fs::recursive_directory_iterator(
                     fs::path(d) / "fogs", fs::directory_options::skip_permission_denied, ec)) {
                if (!e.is_regular_file() || e.path().extension() != ".json")
                    continue;
                const std::string contents = file::Read(e.path());
                Json doc;
                std::string error;
                if (!Json::Parse(contents, doc, error))
                    continue;
                const Json* settings = doc.Find("minecraft:fog_settings");
                if (!settings)
                    continue;
                const Json* desc = settings->Find("description");
                const Json* id = desc ? desc->Find("identifier") : nullptr;
                if (!id || !id->IsString())
                    continue;
                FogSettings f;
                if (const Json* dist = settings->Find("distance")) {
                    f.air = ParseMedium(dist->Find("air"));
                    f.water = ParseMedium(dist->Find("water"));
                    f.lava = ParseMedium(dist->Find("lava"));
                    f.lavaResistance = ParseMedium(dist->Find("lava_resistance"));
                    f.weather = ParseMedium(dist->Find("weather"));
                    f.powderSnow = ParseMedium(dist->Find("powder_snow"));
                }
                defs[id->StringOrEmpty()] = f;
            }
        }
    }

    FogMedium FogDefs::Resolve(const std::vector<std::string>& stack, FogType medium, FogMedium out) const {
        const auto apply = [&](const FogMedium& m) {
            if (m.start)
                out.start = m.start;
            if (m.end)
                out.end = m.end;
            if (m.color)
                out.color = m.color;
            if (m.start || m.end)
                out.relative = m.relative;
        };
        for (const std::string& id : stack) {
            const auto it = defs.find(id);
            if (it == defs.end())
                continue;
            const FogSettings& f = it->second;
            switch (medium) {
            case FogType::Air:
                apply(f.air);
                break;
            case FogType::Water:
                apply(f.water);
                break;
            case FogType::Lava:
                apply(f.lava);
                break;
            case FogType::LavaResistance:
                apply(f.lava);
                apply(f.lavaResistance);
                break;
            case FogType::Weather:
                apply(f.air);
                apply(f.weather);
                break;
            case FogType::PowderSnow:
                apply(f.powderSnow);
                break;
            }
        }
        return out;
    }
}
