#include "client/systems/attachable/Attachable.hpp"
#include "client/systems/attachable/BonePattern.hpp"
#include "client/systems/actor/EntityTracker.hpp"
#include "client/systems/actor/PropertyQuery.hpp"
#include "client/systems/actor/PackSettingQuery.hpp"
#include "client/systems/resources/ServerPacks.hpp"
#include "util/Strings.hpp"
#include "util/FileIo.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <iterator>
#include <span>
#include <sstream>
#include <string_view>
#include <utility>

namespace perlin::attachable {
    namespace {
        using molang::Expr;
        using molang::Value;

        std::string Shorten(const std::string& id) {
            const size_t c = id.find(':');
            return c == std::string::npos ? id : id.substr(c + 1);
        }
    }

    struct Host final : molang::Host {
        const ItemState* state = nullptr;
        // Answers what the item does not know, only for the items of packs.
        molang::Host* owner = nullptr;
        double animTime = 0, delta = 0;
        bool allFinished = false, anyFinished = false;

        void SetItem(const ItemState& item, molang::Scope& scope) {
            state = &item;
            scope.host = this;
            static const molang::Symbol kFirstPerson = molang::Intern("is_first_person"),
                                        kEnchanted = molang::Intern("is_enchanted"),
                                        kPatterned = molang::Intern("is_patterned");
            scope.variables.SetNumber(kFirstPerson, item.firstPerson);
            scope.variables.SetNumber(kEnchanted, item.enchanted);
            scope.variables.SetNumber(kPatterned, 0);
        }

        bool QueryById(molang::Symbol id, molang::QueryCode, const molang::Args& args, Value& out) override;
        Status QueryNumber(molang::Symbol id, molang::QueryCode code, std::span<const double> args,
                           double& out) override;

        bool Context(const std::string& name, Value& out) override {
            if (!state)
                return false;
            if (name == "is_first_person") {
                out = Value::Num(state->firstPerson ? 1.0 : 0.0);
                return true;
            }
            if (name == "item_slot") {
                out = Value::Str(state->mainHand ? "main_hand" : "off_hand");
                return true;
            }
            if (name == "owning_entity" && state->ownerVariables) {
                out = Value::Entity({owner ? owner : this, state->ownerVariables, 1});
                return true;
            }
            return owner && owner->Context(name, out);
        }
    };

    namespace {
        // Exactly one of the readers is set.
        struct ItemQuery {
            std::string_view name;
            double (*number)(const Host&, const molang::Args&) = nullptr;
            Value (*value)(const Host&, const molang::Args&) = nullptr;
        };

        double zero(const Host&, const molang::Args&) {
            return 0;
        }

        double itemUse(std::string_view name, const ItemState& s, const molang::Args& args) {
            Value out;
            molang::ItemUseQuery(name, args, out, s.using_, !s.mainHand, s.usedTicks, s.maxUseTicks);
            return out.n;
        }

        Value property(std::string_view name, const ItemState& s, const molang::Args& args) {
            return s.owner ? entity::QueryProperty(*s.owner, name, args) : Value::Num(0);
        }

        Value packSetting(std::string_view name, const ItemState& s, const molang::Args& args) {
            return entity::QueryPackSetting(s.resources ? s.resources->settings : nullptr, name, args);
        }

        double itemNameAny(const Host& host, const molang::Args& args) {
            if (args.empty())
                return 0;
            const ItemState& s = *host.state;
            const std::string& slot = args[0].s;
            const std::string& item =
                (slot.contains("offhand") || slot == "off_hand") ? s.offHandItem : s.mainHandItem;
            for (size_t i = 1; i < args.size(); i++)
                if (args[i].isString && (args[i].s == item || args[i].s == Shorten(item)))
                    return 1;
            return 0;
        }

        Value equippedItemName(const Host& host, const molang::Args& args) {
            const bool off = !args.empty() && (args[0].isString ? args[0].s == "off_hand" : args[0].n == 1);
            return Value::Str(Shorten(off ? host.state->offHandItem : host.state->mainHandItem));
        }

        constexpr ItemQuery kQueries[]{
            {"property", nullptr,
             [](const Host& h, const molang::Args& args) {
                 return property("property", *h.state, args);
             }},
            {"has_property", nullptr,
             [](const Host& h, const molang::Args& args) {
                 return property("has_property", *h.state, args);
             }},
            {"get_pack_setting", nullptr,
             [](const Host& h, const molang::Args& args) {
                 return packSetting("get_pack_setting", *h.state, args);
             }},
            {"is_pack_setting_enabled", nullptr,
             [](const Host& h, const molang::Args& args) {
                 return packSetting("is_pack_setting_enabled", *h.state, args);
             }},
            {"is_pack_setting_selected", nullptr,
             [](const Host& h, const molang::Args& args) {
                 return packSetting("is_pack_setting_selected", *h.state, args);
             }},
            {"frame_alpha",
             [](const Host& h, const molang::Args&) -> double {
                 return h.state->partial;
             }},
            {"is_using_item",
             [](const Host& h, const molang::Args& args) {
                 return itemUse("is_using_item", *h.state, args);
             }},
            {"main_hand_item_max_duration",
             [](const Host& h, const molang::Args& args) {
                 return itemUse("main_hand_item_max_duration", *h.state, args);
             }},
            {"item_max_use_duration",
             [](const Host& h, const molang::Args& args) {
                 return itemUse("item_max_use_duration", *h.state, args);
             }},
            {"item_in_use_duration",
             [](const Host& h, const molang::Args& args) {
                 return itemUse("item_in_use_duration", *h.state, args);
             }},
            {"main_hand_item_use_duration",
             [](const Host& h, const molang::Args& args) {
                 return itemUse("main_hand_item_use_duration", *h.state, args);
             }},
            {"item_remaining_use_duration",
             [](const Host& h, const molang::Args& args) {
                 return itemUse("item_remaining_use_duration", *h.state, args);
             }},
            {"delta_time",
             [](const Host& h, const molang::Args&) {
                 return h.delta;
             }},
            {"get_animation_frame",
             [](const Host& h, const molang::Args&) -> double {
                 return h.state->animationFrame;
             }},
            {"life_time",
             [](const Host& h, const molang::Args&) {
                 return h.state->lifeSeconds;
             }},
            {"anim_time",
             [](const Host& h, const molang::Args&) {
                 return h.animTime;
             }},
            {"all_animations_finished",
             [](const Host& h, const molang::Args&) -> double {
                 return h.allFinished;
             }},
            {"any_animation_finished",
             [](const Host& h, const molang::Args&) -> double {
                 return h.anyFinished;
             }},
            {"blocking",
             [](const Host& h, const molang::Args&) -> double {
                 return h.state->blocking;
             }},
            {"can_damage_nearby_mobs", zero},
            {"has_target", zero},
            {"is_moving", zero},
            {"get_equipped_item_name", nullptr, equippedItemName},
            {"item_slot_to_bone_name", nullptr,
             [](const Host& h, const molang::Args&) {
                 return Value::Str(h.state->mainHand ? "rightitem" : "leftitem");
             }},
            {"is_item_name_any", itemNameAny},
            {"owner_identifier", nullptr,
             [](const Host& h, const molang::Args&) {
                 return Value::Str(h.state->owner ? h.state->owner->type : "");
             }},
        };

        constexpr uint8_t kNoQuery = std::size(kQueries);

        const ItemQuery* queryOf(molang::Symbol symbol) {
            static const auto bySymbol = [] {
                std::vector<uint8_t> out;
                for (const ItemQuery& query : kQueries) {
                    const molang::Symbol id = molang::Intern(query.name);
                    out.resize(std::max<size_t>(out.size(), id + 1), kNoQuery);
                    out[id] = static_cast<uint8_t>(&query - kQueries);
                }
                return out;
            }();
            return symbol < bySymbol.size() && bySymbol[symbol] != kNoQuery ? &kQueries[bySymbol[symbol]]
                                                                            : nullptr;
        }
    }

    bool Host::QueryById(molang::Symbol id, molang::QueryCode code, const molang::Args& args, Value& out) {
        if (!state)
            return false;
        if (const ItemQuery* query = queryOf(id)) {
            out = query->value ? query->value(*this, args) : Value::Num(query->number(*this, args));
            return true;
        }
        const std::string& name = molang::SymbolName(id);
        if (!name.contains("_pack_setting"))
            return owner && owner->QueryById(id, code, args, out);
        out = packSetting(name, *state, args);
        return true;
    }

    molang::Host::Status Host::QueryNumber(molang::Symbol id, molang::QueryCode code,
                                           std::span<const double> args, double& out) {
        const ItemQuery* query = state && args.empty() ? queryOf(id) : nullptr;
        if (state && owner && !queryOf(id))
            return owner->QueryNumber(id, code, args, out);
        if (!query || !query->number)
            return molang::Host::QueryNumber(id, code, args, out);
        out = query->number(*this, {});
        return Status::Number;
    }

    struct Attachables::Instance {
        uint64_t generation = 0;
        std::string identifier;
        bool firstPerson = false;
        ItemPose pose = ItemPose::Pack;
        molang::Scope scope;
        Host host;
        bool initialised = false;
        std::vector<Playback> playing;
        // What the names in the animate list stand for in one state of the libraries.
        std::vector<Playable> clips;
        uint64_t clipSource = 0;
        double now = 0;
    };

    Attachables::Attachables(std::function<bool(const std::string&, Texture&)> loadTexture)
        : loadTexture(std::move(loadTexture)) {}
    Attachables::~Attachables() = default;

    void Attachables::Configure(const std::string& vanillaRoot) {
        if (root == vanillaRoot)
            return;
        root = vanillaRoot;
        Clear();
    }

    bool Attachables::ArmorInfo(const std::string& identifier, std::string& geometry, std::string& texture,
                                entity::ExprPtr& parentSetup, bool vanillaOnly) {
        Entry* e = Load(identifier, vanillaOnly);
        if (!e)
            return false;
        const auto g = e->geometries.find("default");
        const auto t = e->textures.find("default");
        if (g == e->geometries.end() || t == e->textures.end())
            return false;
        geometry = g->second;
        texture = t->second;
        parentSetup = e->parentSetup;
        return true;
    }

    void Attachables::Clear() {
        entries.clear();
        vanillaEntries.clear();
        animations = AnimationLibrary();
        geometries = GeometryLibrary();
        controllers.clear();
        loadedFiles.clear();
        ++generation;
        instances.clear();
        textureCache.clear();
    }

    bool Attachables::ReadFile(const std::string& rel, std::string& out) const {
        if (root.empty())
            return false;
        std::string contents;
        if (!file::Read(root + "/" + rel, contents))
            return false;
        out = contents;
        return true;
    }

    Attachables::ServerIndex Attachables::IndexServerPacks(const std::vector<std::string>& dirs) {
        ServerIndex files;
        namespace fs = std::filesystem;
        for (const std::string& dir : dirs) {
            std::error_code ec;
            for (fs::recursive_directory_iterator it(fs::path(dir) / "attachables", ec), end;
                 !ec && it != end; it.increment(ec)) {
                if (!it->is_regular_file(ec) || it->path().extension() != ".json")
                    continue;
                const std::string contents = file::Read(it->path());
                Json doc;
                std::string error;
                if (!Json::Parse(contents, doc, error))
                    continue;
                const Json* att = doc.Find("minecraft:attachable");
                const Json* desc = att ? att->Find("description") : nullptr;
                const Json* id = desc ? desc->Find("identifier") : nullptr;
                if (id && id->IsString())
                    files.insert_or_assign(id->StringOrEmpty(), it->path().string());
            }
        }
        return files;
    }

    bool Attachables::PrepareServerIndex() {
        auto& packs = ServerPacks::Instance();
        const uint32_t current = packs.OverlayGeneration();
        if (packs.Mounting() || serverGeneration == current)
            return true;
        // Replacing a scan that still runs would wait for it here.
        const bool running =
            serverScan.valid() && serverScan.wait_for(std::chrono::seconds(0)) != std::future_status::ready;
        if (!running && (!serverScan.valid() || scanGeneration != current)) {
            scanGeneration = current;
            serverScan = std::async(std::launch::async, &Attachables::IndexServerPacks, packs.Overlays());
        }
        return false;
    }

    void Attachables::RefreshServerIndex() {
        // The first scan can be one that was started before the packs changed again.
        while (!PrepareServerIndex()) {
            serverFiles = serverScan.get();
            serverGeneration = scanGeneration;
            ++generation;
            entries.clear();
            textureCache.clear();
        }
    }

    Attachables::Entry* Attachables::Load(const std::string& identifier, bool vanilla) {
        if (!vanilla)
            RefreshServerIndex();
        auto& table = vanilla ? vanillaEntries : entries;
        auto [it, inserted] = table.try_emplace(identifier);
        Entry& e = it->second;
        if (!inserted)
            return e.ok ? &e : nullptr;
        const std::string name = Shorten(identifier);
        std::string text;
        if (!vanilla)
            if (const auto server = serverFiles.find(identifier); server != serverFiles.end())
                text = file::Read(server->second);
        e.mounted = !text.empty();
        if (text.empty() && !ReadFile("attachables/" + name + ".json", text) &&
            !ReadFile("attachables/" + name + ".entity.json", text))
            return nullptr;
        Json doc;
        std::string error;
        if (!Json::Parse(text, doc, error))
            return nullptr;
        const Json* att = doc.Find("minecraft:attachable");
        const Json* desc = att ? att->Find("description") : nullptr;
        if (!desc)
            return nullptr;
        e.identifier = identifier;
        e.name = name;
        const auto readMap = [&](const char* key, std::map<std::string, std::string>& dest) {
            if (const Json* m = desc->Find(key); m && m->IsObject())
                for (const auto& [k, v] : m->ObjectOrEmpty())
                    if (v.IsString())
                        dest[str::Lower(k)] = v.StringOrEmpty();
        };
        readMap("textures", e.textures);
        readMap("geometry", e.geometries);
        // Worn pieces hide the player's own layer below them.
        const Json* scripts = desc->Find("scripts");
        if (const Json* setup = scripts ? scripts->Find("parent_setup") : nullptr) {
            e.worn = !text.contains("main_hand");
            e.parentSetup = entity::ParseExpression(*setup);
        }
        if (vanilla) {
            e.ok = true;
            return &e;
        }
        readMap("animations", e.animations);
        if (scripts) {
            e.initialize = entity::ParseScript(scripts->Find("initialize"), identifier);
            e.preAnimation = entity::ParseScript(scripts->Find("pre_animation"), identifier);
            if (const Json* l = scripts->Find("animate"); l && l->IsArray())
                for (const Json& a : l->ArrayOrEmpty()) {
                    if (a.IsString())
                        e.animate.emplace_back(str::Lower(a.StringOrEmpty()), nullptr);
                    else if (a.IsObject())
                        for (const auto& [target, cond] : a.ObjectOrEmpty())
                            e.animate.emplace_back(str::Lower(target), entity::ParseExpression(cond));
                }
        }
        if (const Json* rcs = desc->Find("render_controllers"); rcs && rcs->IsArray())
            for (const Json& r : rcs->ArrayOrEmpty()) {
                if (r.IsString())
                    e.renderControllers.emplace_back(r.StringOrEmpty(), nullptr);
                else if (r.IsObject())
                    for (const auto& [id, cond] : r.ObjectOrEmpty())
                        e.renderControllers.emplace_back(id, entity::ParseExpression(cond));
            }
        if (!e.mounted)
            LoadSupport(e);
        e.ok = true;
        return &e;
    }

    void Attachables::LoadSupport(Entry& e) {
        const auto once = [&](const std::string& rel, const auto& apply) {
            if (loadedFiles.contains(rel))
                return;
            loadedFiles[rel] = true;
            std::string text;
            if (ReadFile(rel, text))
                apply(text);
        };
        for (const auto& [shortName, id] : e.animations) {
            (void)shortName;
            std::vector<std::string> parts;
            std::stringstream ss(id);
            for (std::string p; std::getline(ss, p, '.');)
                parts.push_back(p);
            if (id.starts_with("controller.animation.") && parts.size() > 2)
                once("animation_controllers/" + parts[2] + ".animation_controllers.json",
                     [&](const std::string& t) {
                         animations.LoadControllers(t);
                     });
            else if (id.starts_with("animation.") && parts.size() > 1)
                once("animations/" + parts[1] + ".animation.json", [&](const std::string& t) {
                    animations.LoadAnimations(t);
                });
        }
        for (const auto& [rc, condition] : e.renderControllers) {
            const std::string tail = rc.substr(rc.rfind('.') + 1);
            once("render_controllers/" + tail + ".render_controllers.json", [&](const std::string& t) {
                Json doc;
                std::string error;
                if (Json::Parse(t, doc, error))
                    entity::ParseRenderControllers(doc, controllers);
            });
        }
        for (const auto& [shortName, id] : e.geometries) {
            (void)shortName;
            std::string stem = id.substr(id.find('.') + 1);
            const size_t cut = stem.find_first_of("_.");
            if (cut != std::string::npos)
                stem.resize(cut);
            for (const std::string& candidate : {e.name, stem})
                once("models/entity/" + candidate + ".geo.json", [&](const std::string& t) {
                    geometries.Load(t);
                });
        }
    }

    bool Attachables::Has(const std::string& identifier) {
        return Load(identifier) != nullptr;
    }

    bool Attachables::HasMounted(const std::string& identifier) {
        RefreshServerIndex();
        return serverFiles.contains(identifier);
    }

    bool Attachables::IsWorn(const std::string& identifier) {
        const Entry* entry = Load(identifier);
        return entry && entry->worn;
    }

    bool Attachables::HasHeldModel(const std::string& identifier) {
        return HasMounted(identifier) && !IsWorn(identifier);
    }

    bool Attachables::HasOwnModel(const std::string& identifier) {
        const Entry* pack = HasHeldModel(identifier) ? Load(identifier) : nullptr;
        if (!pack || !pack->mounted)
            return false;
        const Entry* game = Load(identifier, true);
        return !game || game->geometries != pack->geometries;
    }

    const Texture* Attachables::TextureFor(const std::string& path) {
        auto it = textureCache.find(path);
        if (it != textureCache.end())
            return it->second.get();
        auto tex = std::make_unique<Texture>();
        if (!loadTexture(path, *tex))
            tex.reset();
        return textureCache.emplace(path, std::move(tex)).first->second.get();
    }

    Frame Attachables::Evaluate(const ItemState& state, int slot) {
        return Evaluate(state, instances[slot]);
    }

    Frame Attachables::Evaluate(const ItemState& state, std::shared_ptr<Instance>& inst) {
        Entry* e = Load(state.identifier);
        if (!e)
            return {};
        const entity::RenderResources local{geometries, animations, controllers,
                                            generation << 32 | loadedFiles.size()};
        const auto& resources = e->mounted && state.resources ? *state.resources : local;
        if (state.pose == ItemPose::Native && !e->mounted) {
            inst.reset();
            Host host;
            molang::Scope scope;
            host.SetItem(state, scope);
            return BuildFrame(*e, scope, {}, state.enchanted, resources);
        }
        if (!inst || inst->generation != generation || inst->identifier != state.identifier ||
            inst->firstPerson != state.firstPerson || inst->pose != state.pose ||
            state.lifeSeconds < inst->now) {
            inst = std::make_shared<Instance>();
            inst->generation = generation;
            inst->identifier = state.identifier;
            inst->firstPerson = state.firstPerson;
            inst->pose = state.pose;
        }
        Instance& in = *inst;
        in.host.SetItem(state, in.scope);
        in.host.owner = e->mounted ? state.ownerHost : nullptr;
        in.host.delta = in.initialised ? std::clamp(state.lifeSeconds - in.now, 0.0, 0.25) : 0;
        in.now = state.lifeSeconds;
        if (!in.initialised) {
            in.initialised = true;
            for (const auto& s : e->initialize)
                s->Eval(in.scope);
        }
        for (const auto& s : e->preAnimation)
            s->Eval(in.scope);

        Pose pose;
        if (state.pose != ItemPose::BindPose) {
            PlaybackFrame playback{in.scope,
                                   in.host.delta,
                                   in.host.animTime,
                                   in.host.allFinished,
                                   in.host.anyFinished,
                                   [&](const std::string& shortName) -> Playable {
                                       const auto found = e->animations.find(shortName);
                                       if (found == e->animations.end())
                                           return {};
                                       return {resources.animations.Find(found->second),
                                               resources.animations.FindController(found->second)};
                                   },
                                   {},
                                   resources.revision * 2 + (&resources == &local ? 1 : 2)};
            in.playing.resize(e->animate.size());
            if (in.clipSource != playback.source) {
                in.clipSource = playback.source;
                in.clips.clear();
                for (const auto& [shortName, cond] : e->animate)
                    in.clips.push_back(playback.find(shortName));
            }
            for (size_t i = 0; i < e->animate.size(); ++i) {
                const auto& cond = e->animate[i].second;
                const float weight = cond ? static_cast<float>(cond->Number(in.scope)) : 1.0f;
                in.playing[i].Play(in.clips[i], playback, weight, pose);
            }
        }

        Frame frame = BuildFrame(*e, in.scope, pose, state.enchanted, resources);
        in.host.state = nullptr;
        in.host.owner = nullptr;
        return frame;
    }

    Frame Attachables::BuildFrame(const Entry& entry, molang::Scope& scope, const Pose& pose, bool enchanted,
                                  const entity::RenderResources& resources) {
        Frame frame;
        frame.glint = enchanted;
        bool resolved = false;
        bool enabled = false;
        for (const auto& [id, condition] : entry.renderControllers) {
            const auto rc = resources.controllers.find(id);
            if (rc == resources.controllers.end())
                continue;
            resolved = true;
            if (condition && !condition->Eval(scope).Truthy())
                continue;
            enabled = true;
            const double previous = scope.thisValue;
            AppendLayer(frame, entry, scope, pose, resources.geometries, rc->second);
            scope.UseArrays(nullptr);
            scope.thisValue = previous;
        }
        if (!resolved)
            AppendLayer(frame, entry, scope, pose, resources.geometries, {});
        else if (!enabled)
            frame.valid = true;
        return frame;
    }

    void Attachables::AppendLayer(Frame& frame, const Entry& entry, molang::Scope& scope, const Pose& pose,
                                  const GeometryLibrary& models,
                                  const entity::RenderControllerDef& controller) {
        scope.UseArrays(controller.arrays);
        std::string buffer;
        const auto geoId = entry.geometries.find(controller.geometry.read(scope, buffer));
        if (geoId == entry.geometries.end())
            return;
        const Geometry* geometry = models.Find(geoId->second);
        if (!geometry)
            return;
        const auto texture = entry.textures.find(
            controller.textures.empty() ? "default" : controller.textures.front().read(scope, buffer));

        std::unordered_map<std::string_view, bool> visibility;
        visibility.reserve(controller.parts.size());
        for (const auto& [pattern, expr] : controller.parts) {
            if (!expr)
                continue;
            const bool show = expr->Eval(scope).Truthy();
            if (!pattern.contains('*')) {
                visibility[pattern] = show;
                continue;
            }
            for (const auto& bone : geometry->bones)
                if (entity::policy::BoneMatches(pattern, bone.name))
                    visibility[bone.name] = show;
        }
        glm::vec4 tint(1.0f);
        if (controller.hasColor) {
            for (int i = 0; i < 4; ++i) {
                scope.thisValue = 1.0;
                if (controller.color[i])
                    tint[i] = static_cast<float>(controller.color[i]->Number(scope));
            }
        }
        const bool bound = std::ranges::any_of(geometry->bones, [](const Bone& bone) {
            return bone.parent < 0 && !bone.binding.empty();
        });
        BuiltMesh mesh;
        BuildMesh(
            *geometry, pose,
            [&](const std::string& shortName) -> const Texture* {
                const auto p = entry.textures.find(shortName);
                return p == entry.textures.end() ? nullptr : TextureFor(p->second);
            },
            mesh,
            visibility.empty() ? BoneFilter() : [&](const std::string& bone) {
                const auto it = visibility.find(bone);
                return it == visibility.end() || it->second;
            },
            // Packs are drawn for the Bedrock client, where a texture starts at the low X side of a box.
            nullptr, entry.mounted, nullptr, entry.mounted ? BoxLayout::Bedrock : BoxLayout::Java);
        if (texture != entry.textures.end() && !texture->second.empty()) {
            frame.valid = true;
            if (!mesh.body.empty())
                frame.parts.push_back({texture->second, std::move(mesh.body), bound, tint});
        }
        for (auto& extra : mesh.extras) {
            const auto p = entry.textures.find(extra.texture);
            if (p == entry.textures.end())
                continue;
            frame.parts.push_back({p->second, std::move(extra.quads), bound, tint});
            frame.valid = true;
        }
    }
}
