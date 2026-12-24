#include <vector>
#include "client/systems/javashaders/ProgramSet.hpp"
#include "client/systems/javashaders/Lines.hpp"
#include "util/Strings.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <iomanip>
#include <locale>
#include <sstream>
#include <string_view>
#include <iterator>

namespace perlin::jshader {
    namespace {
        const std::vector<ProgramInfo> kPrograms = {
            {"shadow", ""},
            {"shadow_solid", "shadow"},
            {"shadow_cutout", "shadow"},
            {"shadow_water", "shadow"},
            {"shadow_entities", "shadow"},
            {"shadow_lightning", "shadow_entities"},
            {"shadow_block", "shadow"},
            {"gbuffers_basic", ""},
            {"gbuffers_line", "gbuffers_basic"},
            {"gbuffers_textured", "gbuffers_basic"},
            {"gbuffers_textured_lit", "gbuffers_textured"},
            {"gbuffers_skybasic", "gbuffers_basic"},
            {"gbuffers_skytextured", "gbuffers_textured"},
            {"gbuffers_clouds", "gbuffers_textured"},
            {"gbuffers_terrain", "gbuffers_textured_lit"},
            {"gbuffers_terrain_solid", "gbuffers_terrain"},
            {"gbuffers_terrain_cutout", "gbuffers_terrain"},
            {"gbuffers_damagedblock", "gbuffers_terrain"},
            {"gbuffers_water", "gbuffers_terrain"},
            {"gbuffers_block", "gbuffers_terrain"},
            {"gbuffers_block_translucent", "gbuffers_block"},
            {"gbuffers_beaconbeam", "gbuffers_textured"},
            {"gbuffers_item", "gbuffers_textured_lit"},
            {"gbuffers_entities", "gbuffers_textured_lit"},
            {"gbuffers_entities_translucent", "gbuffers_entities"},
            {"gbuffers_entities_glowing", "gbuffers_entities"},
            {"gbuffers_armor_glint", "gbuffers_textured"},
            {"gbuffers_spidereyes", "gbuffers_textured"},
            {"gbuffers_hand", "gbuffers_textured_lit"},
            {"gbuffers_hand_water", "gbuffers_hand"},
            {"gbuffers_weather", "gbuffers_textured_lit"},
            {"gbuffers_particles", "gbuffers_textured_lit"},
            {"gbuffers_particles_translucent", "gbuffers_particles"},
            {"gbuffers_lightning", "gbuffers_entities"},
            {"dh_terrain", ""},
            {"dh_water", ""},
            {"dh_shadow", ""},
            {"final", ""},
        };

        struct NumParser {
            const std::string& s;
            size_t i = 0;
            bool ok = true;
            explicit NumParser(const std::string& s) : s(s) {}
            void Skip() {
                while (i < s.size() && std::isspace(static_cast<unsigned char>(s[i])))
                    i++;
            }
            double Expr() {
                double v = Term();
                for (;;) {
                    Skip();
                    if (i < s.size() && s[i] == '+') {
                        i++;
                        v += Term();
                    } else if (i < s.size() && s[i] == '-') {
                        i++;
                        v -= Term();
                    } else
                        break;
                }
                return v;
            }
            double Term() {
                double v = Unary();
                for (;;) {
                    Skip();
                    if (i < s.size() && s[i] == '*') {
                        i++;
                        v *= Unary();
                    } else if (i < s.size() && s[i] == '/') {
                        i++;
                        const double d = Unary();
                        v = d != 0 ? v / d : 0;
                    } else
                        break;
                }
                return v;
            }
            double Unary() {
                Skip();
                if (i < s.size() && s[i] == '-') {
                    i++;
                    return -Unary();
                }
                if (i < s.size() && s[i] == '+') {
                    i++;
                    return Unary();
                }
                if (i < s.size() && s[i] == '(') {
                    i++;
                    double v = Expr();
                    Skip();
                    if (i < s.size() && s[i] == ')')
                        i++;
                    return v;
                }
                char* end = nullptr;
                const double v = std::strtod(s.c_str() + i, &end);
                if (end == s.c_str() + i) {
                    ok = false;
                    return 0;
                }
                i = static_cast<size_t>(end - s.c_str());
                if (i < s.size() && (s[i] == 'f' || s[i] == 'F'))
                    i++;
                return v;
            }
        };

        std::string SubstituteMacros(std::string text, const MacroMap& macros) {
            for (int pass = 0; pass < 8; pass++) {
                std::string out;
                bool changed = false;
                for (size_t i = 0; i < text.size();) {
                    if (std::isalpha(static_cast<unsigned char>(text[i])) || text[i] == '_') {
                        size_t j = i;
                        while (j < text.size() &&
                               (std::isalnum(static_cast<unsigned char>(text[j])) || text[j] == '_'))
                            j++;
                        const std::string word = text.substr(i, j - i);
                        const auto it = macros.find(word);
                        if (it != macros.end() && !it->second.empty()) {
                            out += "(" + it->second + ")";
                            changed = true;
                        } else {
                            out += word;
                        }
                        i = j;
                    } else {
                        out += text[i++];
                    }
                }
                text = std::move(out);
                if (!changed)
                    break;
            }
            return text;
        }

        bool IsDirectiveName(const std::string& n) {
            static const char* const kNames[] = {"shadowMapResolution",
                                                 "shadowDistance",
                                                 "shadowDistanceRenderMul",
                                                 "shadowIntervalSize",
                                                 "sunPathRotation",
                                                 "noiseTextureResolution",
                                                 "wetnessHalflife",
                                                 "drynessHalflife",
                                                 "eyeBrightnessHalflife",
                                                 "centerDepthHalflife",
                                                 "ambientOcclusionLevel",
                                                 "generateShadowMipmap",
                                                 "generateShadowColorMipmap",
                                                 "shadowHardwareFiltering",
                                                 "shadowHardwareFiltering0",
                                                 "shadowHardwareFiltering1",
                                                 "shadowtexMipmap",
                                                 "shadowtexNearest",
                                                 "shadowtex0Mipmap",
                                                 "shadowtex1Mipmap",
                                                 "shadowtex0Nearest",
                                                 "shadowtex1Nearest",
                                                 "shadowcolor0Mipmap",
                                                 "shadowcolor1Mipmap",
                                                 "shadowcolor0Nearest",
                                                 "shadowcolor1Nearest",
                                                 "shadowcolor0Format",
                                                 "shadowcolor1Format",
                                                 "shadowcolor0Clear",
                                                 "shadowcolor1Clear",
                                                 "shadowcolor0ClearColor",
                                                 "shadowcolor1ClearColor",
                                                 "superSamplingLevel",
                                                 "gaux1Format",
                                                 "gaux2Format",
                                                 "gaux3Format",
                                                 "gaux4Format",
                                                 "gcolorFormat",
                                                 "gdepthFormat",
                                                 "gnormalFormat",
                                                 "compositeFormat",
                                                 "gcolorMipmapEnabled",
                                                 "gdepthMipmapEnabled",
                                                 "gnormalMipmapEnabled",
                                                 "compositeMipmapEnabled",
                                                 "gaux1MipmapEnabled",
                                                 "gaux2MipmapEnabled",
                                                 "gaux3MipmapEnabled",
                                                 "gaux4MipmapEnabled",
                                                 "gcolorClear",
                                                 "gdepthClear",
                                                 "gnormalClear",
                                                 "compositeClear",
                                                 "gaux1Clear",
                                                 "gaux2Clear",
                                                 "gaux3Clear",
                                                 "gaux4Clear",
                                                 "gcolorClearColor",
                                                 "gdepthClearColor",
                                                 "gnormalClearColor",
                                                 "compositeClearColor",
                                                 "gaux1ClearColor",
                                                 "gaux2ClearColor",
                                                 "gaux3ClearColor",
                                                 "gaux4ClearColor",
                                                 "shadowtex0Format",
                                                 "voxelDistance",
                                                 "shadowNearPlane",
                                                 "shadowFarPlane",
                                                 "shadowMapFov",
                                                 "entityShadowDistanceMul",
                                                 "shadowtex1Nearest",
                                                 "shadowtexNearest",
                                                 "shadowtexMipmap"};
            for (const char* k : kNames)
                if (n == k)
                    return true;
            if (n.starts_with("colortex") || n.starts_with("depthtex"))
                return true;
            return false;
        }
    }

    double Directives::Number(const std::string& name, double fallback) const {
        const auto it = constants.find(name);
        if (it == constants.end())
            return fallback;
        NumParser p(it->second);
        const double v = p.Expr();
        return p.ok ? v : fallback;
    }

    bool Directives::Bool(const std::string& name, bool fallback) const {
        const auto it = constants.find(name);
        if (it == constants.end())
            return fallback;
        std::string v = str::Trim(it->second);
        while (!v.empty() && v.front() == '(' && v.back() == ')')
            v = str::Trim(v.substr(1, v.size() - 2));
        if (v == "true" || v == "1")
            return true;
        if (v == "false" || v == "0")
            return false;
        return fallback;
    }

    std::string Directives::Text(const std::string& name, const std::string& fallback) const {
        const auto it = constants.find(name);
        if (it == constants.end())
            return fallback;
        std::string v = str::Trim(it->second);
        while (!v.empty() && v.front() == '(' && v.back() == ')')
            v = str::Trim(v.substr(1, v.size() - 2));
        return v;
    }

    const std::vector<ProgramInfo>& StandardPrograms() {
        return kPrograms;
    }

    std::string FallbackFor(const std::string& name) {
        for (const ProgramInfo& p : kPrograms)
            if (name == p.name)
                return p.fallback;
        return {};
    }

    ShaderPackInstance::ShaderPackInstance(std::shared_ptr<PackSource> source, OptionValues values,
                                           MacroMap engine)
        : pack(std::move(source)), overrides(std::move(values)), engineAll(std::move(engine)) {
        engineMacros = engineAll;
        packName = pack->Name();
        Reload(overrides);
    }

    void ShaderPackInstance::Reload(OptionValues values) {
        overrides = std::move(values);
        cache.clear();
        enabledCache.clear();
        chainCache.clear();
        directivesLoaded = false;
        directives = {};
        firstError.clear();
        ScanOptions();
        ListPrograms();
        LoadProperties();
        LoadIdTables();
        LoadLang();
    }

    std::string ShaderPackInstance::ResolveDimensionFolder(const std::string& token) const {
        if (dimensionProps.entries.empty())
            return token;
        const std::string name = token == "world-1"  ? "the_nether"
                                 : token == "world1" ? "the_end"
                                                     : "overworld";
        std::string wildcard;
        for (const auto& [key, value] : dimensionProps.entries) {
            if (!key.starts_with("dimension."))
                continue;
            const std::string folder = key.substr(10);
            for (const std::string& word : SplitWords(value)) {
                if (word == "*") {
                    if (wildcard.empty())
                        wildcard = folder;
                    continue;
                }
                const size_t colon = word.find(':');
                const std::string space = colon == std::string::npos ? "minecraft" : word.substr(0, colon);
                std::string id = colon == std::string::npos ? word : word.substr(colon + 1);
                if (id == "overworld" || id == "the_overworld")
                    id = "overworld";
                if (space == "minecraft" && (id == name || (name == "overworld" && id == "the_overworld")))
                    return folder;
            }
        }
        return wildcard;
    }

    void ShaderPackInstance::SetDimension(const std::string& token) {
        const std::string folder = ResolveDimensionFolder(token);
        if (token == dimensionToken && folder == dimension)
            return;
        dimensionToken = token;
        dimension = folder;
        cache.clear();
        enabledCache.clear();
        chainCache.clear();
        directivesLoaded = false;
        ListPrograms();
    }

    namespace {
        bool EngineOnlyCondition(const std::string& expr, const MacroMap& engine) {
            size_t i = 0;
            while (i < expr.size()) {
                if (std::isalpha(static_cast<unsigned char>(expr[i])) || expr[i] == '_') {
                    size_t j = i;
                    while (j < expr.size() &&
                           (std::isalnum(static_cast<unsigned char>(expr[j])) || expr[j] == '_'))
                        j++;
                    const std::string id = expr.substr(i, j - i);
                    if (id != "defined" && !engine.contains(id) && !id.starts_with("MC_") &&
                        !id.starts_with("IS_"))
                        return false;
                    i = j;
                } else {
                    i++;
                }
            }
            return true;
        }

        void CollectEngineGuardedDefines(const std::string& text, const MacroMap& engine, MacroMap& out) {
            struct Frame {
                bool evaluable;
                bool value;
            };
            std::vector<Frame> stack;
            ForEachLine(text, [&](std::string_view raw) {
                const std::string_view line = str::TrimView(raw);
                if (!line.starts_with('#'))
                    return;
                const std::string_view body = str::TrimView(line.substr(1));
                size_t k = 0;
                while (k < body.size() && std::isalpha(static_cast<unsigned char>(body[k])))
                    k++;
                const std::string_view dir = body.substr(0, k);
                const std::string_view rest =
                    str::TrimView(body.substr(k, std::min(body.find("//", k), body.size()) - k));
                if (dir == "if" || dir == "ifdef" || dir == "ifndef") {
                    std::string expr(rest);
                    if (dir == "ifdef")
                        expr.insert(0, "defined ");
                    else if (dir == "ifndef")
                        expr.insert(0, "!defined ");
                    const bool ok = EngineOnlyCondition(expr, engine);
                    stack.push_back({ok, ok && EvalCondition(expr, engine) != 0});
                } else if (dir == "elif") {
                    if (!stack.empty()) {
                        const std::string expr(rest);
                        const bool ok = EngineOnlyCondition(expr, engine);
                        stack.back() = {ok, ok && EvalCondition(expr, engine) != 0};
                    }
                } else if (dir == "else") {
                    if (!stack.empty())
                        stack.back().value = !stack.back().value;
                } else if (dir == "endif") {
                    if (!stack.empty())
                        stack.pop_back();
                } else if (dir == "define" && !stack.empty()) {
                    bool all = true;
                    for (const Frame& f : stack)
                        all = all && f.evaluable && f.value;
                    size_t e = 0;
                    while (e < rest.size() &&
                           (std::isalnum(static_cast<unsigned char>(rest[e])) || rest[e] == '_'))
                        e++;
                    if (all && e > 0 && str::TrimView(rest.substr(e)).empty())
                        out[std::string(rest.substr(0, e))] = "";
                }
            });
        }
    }

    void ShaderPackInstance::ScanOptions() {
        options.clear();
        declaredValues.clear();
        std::string properties;
        if (pack->Read("shaders.properties", properties)) {
            const auto settings = ParseProperties(properties, {}, false);
            const auto optionName = [](std::string_view name) {
                return !name.empty() && std::ranges::all_of(name, [](unsigned char c) {
                    return std::isalnum(c) || c == '_';
                });
            };
            for (const auto& [key, value] : settings.entries) {
                if (!key.ends_with(".values"))
                    continue;
                const std::string name = key.substr(0, key.size() - 7);
                if (!optionName(name))
                    continue;
                auto words = SplitWords(value);
                if (!words.empty())
                    declaredValues[name] = std::move(words);
            }
            for (const std::string& name : SplitWords(settings.Get("sliders"))) {
                if (declaredValues.contains(name) || !optionName(name))
                    continue;
                const std::string defaultText = settings.Get(name);
                const std::string minText = settings.Get(name + ".min");
                const std::string maxText = settings.Get(name + ".max");
                const std::string literals = defaultText + minText + maxText;
                if (literals.find_first_not_of("0123456789.+-eE") != std::string::npos)
                    continue;
                const auto initial = str::ParseDouble(defaultText);
                const auto lower = str::ParseDouble(minText);
                const auto upper = str::ParseDouble(maxText);
                if (!initial || !lower || !upper || !std::isfinite(*initial) || !std::isfinite(*lower) ||
                    !std::isfinite(*upper) || *lower >= *upper || *initial < *lower || *initial > *upper)
                    continue;
                const bool integer = literals.find_first_of(".eE") == std::string::npos;
                std::map<double, std::string> ticks{{*initial, defaultText}};
                constexpr int kIntervals = 20;
                for (int i = 0; i <= kIntervals; ++i) {
                    const double number = std::lerp(*lower, *upper, static_cast<double>(i) / kIntervals);
                    std::ostringstream value;
                    value.imbue(std::locale::classic());
                    const double tick = integer ? std::round(number) : number;
                    if (integer) {
                        value << std::fixed << std::setprecision(0) << tick;
                    } else {
                        value << std::setprecision(7) << tick;
                    }
                    std::string literal = value.str();
                    if (!integer && literal.find_first_of(".eE") == std::string::npos)
                        literal += ".0";
                    ticks.try_emplace(tick, std::move(literal));
                }
                auto& values = declaredValues[name];
                for (const auto& [number, literal] : ticks)
                    if (std::ranges::find(values, literal) == values.end())
                        values.push_back(literal);
            }
        }
        MacroMap guardedDefines;
        IncludeContext ctx;
        ctx.pack = pack.get();
        ctx.options = &options;
        ctx.declaredValues = &declaredValues;
        std::vector<std::pair<std::string, std::string>> sources;
        shaderFiles.clear();
        const auto files = pack->List("");
        shaderFiles.insert(files.begin(), files.end());
        for (const std::string& file : files) {
            const size_t dot = file.find_last_of('.');
            if (dot == std::string::npos)
                continue;
            const std::string ext = file.substr(dot);
            if (ext != ".fsh" && ext != ".vsh" && ext != ".gsh" && ext != ".csh" && ext != ".glsl" &&
                ext != ".settings" && ext != ".h" && ext != ".inc" && ext != ".sh" && ext != ".tcs" &&
                ext != ".tes")
                continue;
            std::string text;
            if (pack->Read(file, text)) {
                ScanOptionsInText(ctx, file, text);
                CollectEngineGuardedDefines(text, engineAll, guardedDefines);
                sources.emplace_back(file, std::move(text));
            }
        }
        for (const auto& [file, text] : sources)
            ScanOptionsInText(ctx, file, text, true);
        engineMacros = engineAll;
        macros = engineAll;
        for (const auto& [name, value] : guardedDefines)
            macros.emplace(name, value);
        for (const ShaderOption& o : options) {
            const auto ov = overrides.find(o.name);
            switch (o.kind) {
            case ShaderOption::Kind::Toggle: {
                bool on = o.defaultOn;
                if (ov != overrides.end())
                    on = ov->second == "true" || ov->second == "1" || ov->second == "on";
                if (on)
                    macros[o.name] = "";
                break;
            }
            default:
                macros[o.name] =
                    ov != overrides.end() && (!declaredValues.contains(o.name) ||
                                              std::ranges::find(o.values, ov->second) != o.values.end())
                        ? ov->second
                        : o.defaultValue;
                break;
            }
        }
    }

    void ShaderPackInstance::LoadProperties() {
        std::string text;
        props = {};
        rawProps = {};
        activeFeatures.clear();
        missingFeatures.clear();
        dimensionProps = {};
        {
            std::string dimText;
            if (pack->Read("dimension.properties", dimText))
                dimensionProps = ParseProperties(dimText, {}, false);
        }
        if (pack->Read("shaders.properties", text)) {
            props = ParseProperties(text, macros);
            rawProps = ParseProperties(text, {}, false);
        }

        const auto expand = [&](std::string value) {
            for (int pass = 0; pass < 4; pass++) {
                std::string out;
                bool changed = false;
                for (size_t i = 0; i < value.size();) {
                    if (std::isalpha(static_cast<unsigned char>(value[i])) || value[i] == '_') {
                        size_t j = i;
                        while (j < value.size() &&
                               (std::isalnum(static_cast<unsigned char>(value[j])) || value[j] == '_'))
                            j++;
                        const std::string word = value.substr(i, j - i);
                        const auto it = macros.find(word);

                        const bool glued = (i > 0 && (value[i - 1] == '.' || value[i - 1] == '/')) ||
                                           (j < value.size() && (value[j] == '.' || value[j] == '/'));
                        if (it != macros.end() && !it->second.empty() && !glued) {
                            out += it->second;
                            changed = true;
                        } else {
                            out += word;
                        }
                        i = j;
                    } else {
                        out += value[i++];
                    }
                }
                value = std::move(out);
                if (!changed)
                    break;
            }
            return value;
        };
        for (auto& [key, value] : props.entries) {
            if (key.starts_with("screen") || key.starts_with("profile.") || key == "sliders" ||
                key.starts_with("iris."))
                continue;
            value = expand(value);
            props.map[key] = value;
        }

        const auto upper = [](std::string s) {
            for (char& c : s)
                c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
            return s;
        };
        std::set<std::string> optional;
        for (const std::string& f : SplitWords(props.Get("iris.features.optional")))
            optional.insert(upper(f));
        for (const std::string& f : SplitWords(props.Get("iris.features.required"))) {
            const std::string u = upper(f);
            if (!engineAll.contains("IRIS_FEATURE_" + u)) {
                if (std::ranges::find(missingFeatures, u) == missingFeatures.end())
                    missingFeatures.push_back(u);
            } else {
                // Required supported features must also be advertised to GLSL.
                optional.insert(u);
            }
        }
        for (auto it = engineMacros.begin(); it != engineMacros.end();) {
            if (it->first.starts_with("IRIS_FEATURE_")) {
                const std::string flag = it->first.substr(13);
                if (optional.contains(flag)) {
                    activeFeatures.insert(flag);
                    ++it;
                    continue;
                }
                macros.erase(it->first);
                it = engineMacros.erase(it);
                continue;
            }
            ++it;
        }
        if (props.Bool("supportsColorCorrection", false)) {
            const char* spaces[] = {"SRGB", "DCI_P3", "DISPLAY_P3", "REC2020", "ADOBE_RGB"};
            for (int i = 0; i < 5; i++) {
                engineMacros[std::string("COLOR_SPACE_") + spaces[i]] = std::to_string(i);
                macros[std::string("COLOR_SPACE_") + spaces[i]] = std::to_string(i);
            }
        }
        if (!missingFeatures.empty() && firstError.empty()) {
            firstError = "the pack needs features this renderer lacks:";
            for (const std::string& f : missingFeatures)
                firstError += " " + f;
            if (std::find(missingFeatures.begin(), missingFeatures.end(), "TESSELLATION_SHADERS") !=
                missingFeatures.end())
                firstError += " (requires a supported native tessellation backend)";
        }
    }

    void ShaderPackInstance::LoadIdTables() {
        blockIds.clear();
        entityIds.clear();
        itemIds.clear();
        blockIdsOrdered.clear();
        entityIdsOrdered.clear();
        itemIdsOrdered.clear();
        auto load = [&](const char* file, const char* prefix, std::map<int, std::vector<std::string>>& out,
                        IdLines& ordered) {
            std::string text;
            if (!pack->Read(file, text))
                return;
            const Properties p = ParseProperties(text, macros);

            std::map<std::string, size_t> at;
            std::vector<std::pair<std::string, std::string>> lines;
            for (const auto& e : p.entries) {
                if (e.first.compare(0, std::char_traits<char>::length(prefix), prefix) != 0)
                    continue;
                if (auto it = at.find(e.first); it != at.end()) {
                    lines[it->second].second = e.second;
                    continue;
                }
                at[e.first] = lines.size();
                lines.push_back(e);
            }
            for (const auto& e : lines) {
                const std::string idText = e.first.substr(std::char_traits<char>::length(prefix));
                char* end = nullptr;
                const long id = std::strtol(idText.c_str(), &end, 10);
                if (end == idText.c_str() || *end != '\0')
                    continue;
                auto& list = out[static_cast<int>(id)];
                std::vector<std::string> words = SplitWords(e.second);
                for (const std::string& w : words)
                    list.push_back(w);
                ordered.emplace_back(static_cast<int>(id), std::move(words));
            }
        };
        load("block.properties", "block.", blockIds, blockIdsOrdered);
        load("entity.properties", "entity.", entityIds, entityIdsOrdered);
        load("item.properties", "item.", itemIds, itemIdsOrdered);
    }

    void ShaderPackInstance::LoadLang() {
        lang.clear();
        for (const std::string& file : pack->List("lang")) {
            if (file.size() < 6 || file.compare(file.size() - 5, 5, ".lang") != 0)
                continue;
            std::string text;
            if (!pack->Read(file, text))
                continue;
            std::string locale = file.substr(file.find_last_of('/') + 1);
            locale.resize(locale.size() - 5);
            const Properties p = ParseProperties(text, {}, false);
            lang[locale] = p.map;
        }
    }

    std::string ShaderPackInstance::Lang(const std::string& key, const std::string& locale) const {
        static const std::string fallbacks[] = {"en_US", "en_us"};
        for (const std::string* l : {&locale, &fallbacks[0], &fallbacks[1]}) {
            if (l != &locale && *l == locale)
                continue;
            const auto it = lang.find(*l);
            if (it == lang.end())
                continue;
            const auto v = it->second.find(key);
            if (v != it->second.end())
                return v->second;
        }
        return {};
    }

    std::string ShaderPackInstance::FindFile(const std::string& base, const char* ext) const {
        if (!dimension.empty()) {
            const std::string inDim = dimension + "/" + base + ext;
            if (shaderFiles.contains(inDim))
                return inDim;
        }
        const std::string root = base + ext;
        return shaderFiles.contains(root) ? root : std::string();
    }

    void ShaderPackInstance::ListPrograms() {
        programNames.clear();
        const std::string inDimension = dimension + "/";
        const auto add = [&](std::string_view file) {
            const size_t dot = file.find_last_of('.');
            if (dot == std::string_view::npos)
                return;
            const std::string_view ext = file.substr(dot);
            const std::string_view base = file.substr(0, dot);
            if (ext != ".fsh" && ext != ".vsh" && ext != ".csh" && ext != ".tcs" && ext != ".tes")
                return;
            programNames.emplace(base);
            // Iris permits compute-only numbered/lettered passes without a base stage.
            if (ext == ".csh" && base.size() >= 2 && base[base.size() - 2] == '_' && base.back() >= 'a' &&
                base.back() <= 'z')
                programNames.emplace(base.substr(0, base.size() - 2));
        };
        for (const std::string& file : shaderFiles) {
            add(file);
            if (!dimension.empty() && file.starts_with(inDimension))
                add(std::string_view(file).substr(inDimension.size()));
        }
    }

    bool ShaderPackInstance::ProgramExists(const std::string& name) const {
        return programNames.contains(name);
    }

    bool ShaderPackInstance::ProgramEnabled(const std::string& name) const {
        if (const auto it = enabledCache.find(name); it != enabledCache.end())
            return it->second;
        const bool enabled = ProgramEnabledUncached(name);
        enabledCache[name] = enabled;
        return enabled;
    }

    bool ShaderPackInstance::ProgramEnabledUncached(const std::string& name) const {

        auto it = dimension.empty() ? props.map.end()
                                    : props.map.find("program." + dimension + "/" + name + ".enabled");
        if (it == props.map.end())
            it = props.map.find("program." + name + ".enabled");
        if (it == props.map.end())
            return true;
        const std::string& v = it->second;
        if (v == "true")
            return true;
        if (v == "false")
            return false;
        return EvalCondition(v, macros) != 0;
    }

    const std::vector<std::string>& ShaderPackInstance::PassChain(const std::string& base) const {
        if (const auto it = chainCache.find(base); it != chainCache.end())
            return it->second;
        std::vector<std::string>& out = chainCache[base];
        for (int i = 0; i < 100; i++) {
            const std::string name = i == 0 ? base : base + std::to_string(i);
            if (ProgramExists(name))
                out.push_back(name);
        }
        return out;
    }

    // The files read for one or more programs and the active fragment code of the last one.
    struct ShaderPackInstance::Loading {
        IncludeContext includes;
        std::string activeFragment;
        MacroMap fragmentMacros;
    };

    std::shared_ptr<ProgramSource> ShaderPackInstance::Program(const std::string& name) {
        Loading loading;
        return Program(name, loading);
    }

    std::shared_ptr<ProgramSource> ShaderPackInstance::Program(const std::string& name, Loading& loading) {
        const auto it = cache.find(name);
        if (it != cache.end())
            return it->second;
        auto program = Load(name, loading);
        cache[name] = program;
        return program;
    }

    static void ParseDrawBuffers(const std::string& active, ProgramSource& out) {
        size_t pos = 0;
        std::vector<int> result;
        bool found = false;
        while (pos < active.size()) {
            const size_t d = active.find("DRAWBUFFERS", pos);
            const size_t r = active.find("RENDERTARGETS", pos);
            const size_t at = std::min(d, r);
            if (at == std::string::npos)
                break;
            const bool isDraw = at == d;
            size_t i = at + (isDraw ? 11 : 13);
            while (i < active.size() && (active[i] == ' ' || active[i] == '\t'))
                i++;
            if (i >= active.size() || active[i] != ':') {
                pos = i;
                continue;
            }
            i++;
            std::vector<int> list;
            if (isDraw) {
                while (i < active.size() && active[i] == ' ')
                    i++;
                while (i < active.size() && active[i] >= '0' && active[i] <= '9')
                    list.push_back(active[i++] - '0');
            } else {
                while (i < active.size() && active[i] != '*' && active[i] != '\n') {
                    if (active[i] >= '0' && active[i] <= '9') {
                        int v = 0;
                        while (i < active.size() && active[i] >= '0' && active[i] <= '9')
                            v = v * 10 + (active[i++] - '0');
                        list.push_back(v);
                    } else {
                        i++;
                    }
                }
            }
            result = list;
            found = true;
            pos = i;
        }
        if (found) {
            out.drawBuffers = result;
            out.hasDrawBuffersTag = true;
        }
    }

    std::shared_ptr<ProgramSource> ShaderPackInstance::Load(const std::string& name, Loading& loading) {
        auto program = std::make_shared<ProgramSource>();
        program->name = name;
        std::string use = name;
        for (int guard = 0; guard < 12; guard++) {
            if (ProgramExists(use))
                break;
            const std::string fb = FallbackFor(use);
            if (fb.empty()) {
                // A pack can define only selected g-buffer stages. Minecraft's
                // default draw still takes place if its entire fallback chain is absent.
                // Do not replace a present-but-invalid shader or invent post-process passes.
                if (!name.starts_with("gbuffers_"))
                    return program;
                const bool untextured =
                    name == "gbuffers_basic" || name == "gbuffers_line" || name == "gbuffers_skybasic";
                program->sourceName = "builtin_fixed_function";
                program->found = true;
                program->vertex.text = R"(#version 330 compatibility
varying vec4 perlinFallbackColor;
varying vec2 perlinFallbackUv;
void main() {
    gl_Position = ftransform();
    perlinFallbackColor = gl_Color;
    perlinFallbackUv = gl_MultiTexCoord0.xy;
}
)";
                program->fragment.text = untextured ? R"(#version 330 compatibility
varying vec4 perlinFallbackColor;
void main() { gl_FragData[0] = perlinFallbackColor; }
)"
                                                    : R"(#version 330 compatibility
uniform sampler2D gtexture;
varying vec4 perlinFallbackColor;
varying vec2 perlinFallbackUv;
void main() { gl_FragData[0] = texture2D(gtexture, perlinFallbackUv) * perlinFallbackColor; }
)";
                program->drawBuffers = {0};
                program->hasDrawBuffersTag = true;
                return program;
            }
            use = fb;
        }
        if (!ProgramExists(use))
            return program;
        if (use != name) {
            *program = *Program(use, loading);
            program->name = name;
            program->colorMips = {};
            return program;
        }
        program->sourceName = use;
        program->found = true;

        IncludeContext& ctx = loading.includes;
        ctx.pack = pack.get();
        ctx.overrides = &overrides;
        ctx.declaredValues = &declaredValues;
        auto expand = [&](const char* ext, ExpandedSource& out) {
            const std::string file = FindFile(use, ext);
            if (file.empty())
                return;
            out = ExpandIncludes(ctx, file);
            if (!out.ok && firstError.empty())
                firstError = out.error;
        };
        expand(".vsh", program->vertex);
        expand(".gsh", program->geometry);
        program->hasTessControlFile = !FindFile(use, ".tcs").empty();
        program->hasTessEvaluationFile = !FindFile(use, ".tes").empty();
        expand(".tcs", program->tessControl);
        expand(".tes", program->tessEvaluation);
        expand(".fsh", program->fragment);
        if (str::ContainsAny(program->fragment.text, {"DRAWBUFFERS", "RENDERTARGETS"})) {
            loading.fragmentMacros = engineMacros;
            loading.activeFragment = ResolveConditionals(program->fragment.text, loading.fragmentMacros);
            ParseDrawBuffers(loading.activeFragment, *program);
        }
        const std::string csh = FindFile(use, ".csh");
        if (!csh.empty()) {
            program->compute.emplace_back();
            program->compute.back() = ExpandIncludes(ctx, csh);
        }
        for (char letter = 'a'; letter <= 'z'; letter++) {
            const std::string file = FindFile(use + "_" + std::string(1, letter), ".csh");
            if (file.empty())
                continue;
            program->compute.push_back(ExpandIncludes(ctx, file));
        }
        for (const auto& compute : program->compute)
            if (!compute.ok && firstError.empty())
                firstError = compute.error;
        return program;
    }

    const Directives& ShaderPackInstance::GetDirectives() {
        if (directivesLoaded)
            return directives;
        directivesLoaded = true;
        directives = {};
        std::vector<std::string> names;
        names.reserve(kPrograms.size());
        for (const ProgramInfo& p : kPrograms)
            names.push_back(p.name);
        for (const char* base : {"setup", "begin", "prepare", "deferred", "composite", "shadowcomp"})
            for (const std::string& n : PassChain(base))
                names.push_back(n);
        names.push_back("final");
        Loading loading;
        for (const std::string& n : names) {
            if (!ProgramExists(n))
                continue;
            loading.activeFragment.clear();
            auto src = Program(n, loading);
            std::vector<const ExpandedSource*> parts{&src->fragment, &src->vertex, &src->geometry,
                                                     &src->tessControl, &src->tessEvaluation};
            for (const auto& c : src->compute)
                parts.push_back(&c);
            for (const ExpandedSource* part : parts) {
                if (part->text.empty())
                    continue;
                const bool resolved = part == &src->fragment && !loading.activeFragment.empty();
                MacroMap local = resolved ? std::move(loading.fragmentMacros) : engineMacros;
                const std::string active =
                    resolved ? std::move(loading.activeFragment) : ResolveConditionals(part->text, local);
                const bool tagged = str::ContainsAny(active, {"SHADOWRES:", "SHADOWHPL:", "SHADOWFOV:"});
                ForEachLine(active, [&](std::string_view line) {
                    const std::string_view view = str::TrimView(line);
                    const bool constant = view.starts_with("const ");
                    if (!constant && !tagged)
                        return;
                    const std::string t(view);
                    for (const auto& [tag, name] :
                         {std::pair{"SHADOWRES:", "shadowMapResolution"},
                          std::pair{"SHADOWHPL:", "shadowDistance"}, std::pair{"SHADOWFOV:", "shadowMapFov"}})
                        if (const size_t at = t.find(tag); at != std::string::npos && t.find("/*") < at) {
                            const size_t from = at + std::char_traits<char>::length(tag);
                            const size_t end = t.find_first_of(" */", from);
                            directives.constants[name] = str::Trim(t.substr(from, end - from));
                        }
                    if (!constant)
                        return;
                    const size_t eq = t.find('=');
                    const size_t semi = t.find(';', eq == std::string::npos ? 0 : eq);
                    if (eq == std::string::npos || semi == std::string::npos)
                        return;
                    const std::string left = str::Trim(t.substr(6, eq - 6));
                    const size_t sp = left.find_last_of(" \t");
                    if (sp == std::string::npos)
                        return;
                    const std::string var = str::Trim(left.substr(sp + 1));
                    if (!IsDirectiveName(var))
                        return;
                    const std::string value =
                        SubstituteMacros(str::Trim(t.substr(eq + 1, semi - eq - 1)), local);
                    if (var.ends_with("MipmapEnabled")) {
                        static constexpr const char* aliases[] = {"gcolor", "gdepth", "gnormal", "composite",
                                                                  "gaux1",  "gaux2",  "gaux3",   "gaux4"};
                        const std::string prefix =
                            var.substr(0, var.size() - std::string_view("MipmapEnabled").size());
                        for (size_t i = 0; i < src->colorMips.size(); ++i) {
                            if (prefix != "colortex" + std::to_string(i) &&
                                (i >= std::size(aliases) || prefix != aliases[i]))
                                continue;
                            if (value == "true" || value == "1") {
                                src->colorMips[i] = true;
                                directives.constants["colortex" + std::to_string(i) + "MipmapEnabled"] =
                                    "true";
                            }
                            break;
                        }
                        // False in a different pass must not cancel the allocation.
                        return;
                    }
                    directives.constants[var] = value;
                });
            }
        }
        return directives;
    }
}
