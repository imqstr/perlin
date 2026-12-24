#include "client/systems/attachable/Attachable.hpp"
#include "client/systems/attachable/BonePattern.hpp"
#include "client/systems/actor/PropertyQuery.hpp"
#include "client/systems/resources/ServerPacks.hpp"
#include "util/Strings.hpp"
#include "util/FileIo.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <sstream>
#include <utility>

namespace perlin::attachable {
    namespace {
        using molang::Expr;
        using molang::Value;

        std::string Shorten(const std::string& id) {
            const size_t c = id.find(':');
            return c == std::string::npos ? id : id.substr(c + 1);
        }

        std::string AfterDot(const std::string& ref) {
            const size_t d = ref.find('.');
            return d == std::string::npos ? ref : ref.substr(d + 1);
        }
    }

    struct Host final : molang::Host {
        const ItemState* state = nullptr;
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

        bool Query(const std::string& name, const molang::Args& args, Value& out) override {
            if (!state)
                return false;
            const ItemState& s = *state;
            const auto num = [&](double v) {
                out = Value::Num(v);
                return true;
            };
            if (name == "property" || name == "has_property") {
                out = s.owner ? entity::QueryProperty(*s.owner, name, args) : Value::Num(0);
                return true;
            }
            if (name == "frame_alpha")
                return num(s.partial);
            if (molang::ItemUseQuery(name, args, out, s.using_, !s.mainHand, s.usedTicks, s.maxUseTicks))
                return true;
            if (name == "delta_time")
                return num(delta);
            if (name == "get_animation_frame")
                return num(s.animationFrame);
            if (name == "life_time")
                return num(s.lifeSeconds);
            if (name == "anim_time")
                return num(animTime);
            if (name == "all_animations_finished")
                return num(allFinished);
            if (name == "any_animation_finished")
                return num(anyFinished);
            if (name == "blocking")
                return num(s.blocking ? 1.0 : 0.0);
            if (name == "can_damage_nearby_mobs" || name == "has_target" || name == "is_moving")
                return num(0);
            if (name == "get_equipped_item_name") {
                const bool off =
                    !args.empty() && (args[0].isString ? args[0].s == "off_hand" : args[0].n == 1);
                out = Value::Str(Shorten(off ? s.offHandItem : s.mainHandItem));
                return true;
            }
            if (name == "item_slot_to_bone_name") {
                out = Value::Str(s.mainHand ? "rightitem" : "leftitem");
                return true;
            }
            if (name == "is_item_name_any") {
                if (args.empty())
                    return num(0);
                const std::string slot = args[0].s;
                const std::string& item =
                    (slot.contains("offhand") || slot == "off_hand") ? s.offHandItem : s.mainHandItem;
                for (size_t i = 1; i < args.size(); i++)
                    if (args[i].isString && (args[i].s == item || args[i].s == Shorten(item)))
                        return num(1);
                return num(0);
            }
            return false;
        }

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
            if (name == "owning_entity")
                return false;
            return false;
        }
    };

    struct Attachables::Instance {
        uint64_t generation = 0;
        std::string identifier;
        bool firstPerson = false;
        ItemPose pose = ItemPose::Pack;
        molang::Scope scope;
        Host host;
        bool initialised = false;
        std::map<std::string, AnimationClock> animStart;
        std::map<std::string, ControllerPlayback> controllerStates;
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
                                bool vanillaOnly) {
        Entry* e = Load(identifier, vanillaOnly);
        if (!e)
            return false;
        const auto g = e->geometries.find("default");
        const auto t = e->textures.find("default");
        if (g == e->geometries.end() || t == e->textures.end())
            return false;
        geometry = g->second;
        texture = t->second;
        return true;
    }

    void Attachables::Clear() {
        entries.clear();
        vanillaArmorEntries.clear();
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
        const uint32_t current = packs.Generation();
        if (packs.Mounting() || serverGeneration == current)
            return true;
        // Replacing a scan that still runs would wait for it here.
        const bool running =
            serverScan.valid() && serverScan.wait_for(std::chrono::seconds(0)) != std::future_status::ready;
        if (!running && (!serverScan.valid() || scanGeneration != current)) {
            scanGeneration = current;
            serverScan = std::async(std::launch::async, &Attachables::IndexServerPacks, packs.Directories());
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

    Attachables::Entry* Attachables::Load(const std::string& identifier, bool vanillaArmor) {
        if (!vanillaArmor)
            RefreshServerIndex();
        auto& table = vanillaArmor ? vanillaArmorEntries : entries;
        auto [it, inserted] = table.try_emplace(identifier);
        Entry& e = it->second;
        if (!inserted)
            return e.ok ? &e : nullptr;
        const std::string name = Shorten(identifier);
        std::string text;
        if (!vanillaArmor)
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
        if (vanillaArmor) {
            e.ok = true;
            return &e;
        }
        readMap("animations", e.animations);
        if (const Json* scripts = desc->Find("scripts")) {
            const auto readScripts = [&](const char* key, std::vector<std::shared_ptr<Expr>>& dest) {
                if (const Json* l = scripts->Find(key); l && l->IsArray())
                    for (const Json& s : l->ArrayOrEmpty())
                        if (s.IsString())
                            dest.push_back(Expr::Parse(s.StringOrEmpty()));
            };
            readScripts("initialize", e.initialize);
            readScripts("pre_animation", e.preAnimation);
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
        const entity::RenderResources local{geometries, animations, controllers};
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
        std::map<std::string, bool> active;
        const auto play = [&](const std::string& id, const std::string& key, float weight) {
            const Animation* a = resources.animations.Find(id);
            if (!a)
                return;
            active[key] = true;
            auto& clock = in.animStart.try_emplace(key, AnimationClock{in.now}).first->second;
            const double time = clock.Update(*a, in.scope, in.now, in.host.animTime);
            Apply(*a, in.scope, static_cast<float>(time), weight, pose);
        };

        for (const auto& [shortName, cond] : e->animate) {
            if (state.pose == ItemPose::BindPose)
                break;
            const float rootWeight = cond ? static_cast<float>(cond->Number(in.scope)) : 1.0f;
            if (rootWeight == 0.0f)
                continue;
            const auto found = e->animations.find(shortName);
            if (found == e->animations.end())
                continue;
            const std::string& id = found->second;
            if (const auto* controller = resources.animations.FindController(id)) {
                StateTimeGuard restore{in.scope};
                auto& cs = in.controllerStates[id];
                StartController(*controller, in.scope, cs.state, cs.entered, cs.started, in.now);
                in.host.animTime = in.now - cs.entered;
                in.host.allFinished = false;
                in.host.anyFinished = false;
                if (const auto current = controller->states.find(cs.state);
                    current != controller->states.end()) {
                    bool all = !current->second.animations.empty();
                    for (const auto& [name, blend] : current->second.animations) {
                        (void)blend;
                        const auto child = e->animations.find(name);
                        const auto* animation =
                            child != e->animations.end() ? resources.animations.Find(child->second) : nullptr;
                        bool done = false;
                        if (animation) {
                            const std::string key = id + "/" + cs.state + "/" + child->second;
                            const auto start = in.animStart.find(key);
                            done = start != in.animStart.end() && start->second.Finished(*animation, in.now);
                        }
                        all = all && done;
                        in.host.anyFinished = in.host.anyFinished || done;
                    }
                    in.host.allFinished = all;
                }
                cs.Advance(*controller, in.scope, in.now);
                const auto st = controller->states.find(cs.state);
                if (st == controller->states.end())
                    continue;
                cs.BeginPose(st->second, pose);
                for (const auto& [animShort, animCond] : st->second.animations) {
                    const float weight =
                        rootWeight * (animCond ? static_cast<float>(animCond->Number(in.scope)) : 1.0f);
                    if (weight == 0.0f)
                        continue;
                    const auto aid = e->animations.find(animShort);
                    if (aid == e->animations.end())
                        continue;
                    const std::string stateKey = id + "/" + cs.state + "/" + aid->second;
                    play(aid->second, stateKey, weight);
                }
                cs.FinishPose(st->second, pose);
            } else {
                play(id, id, rootWeight);
            }
        }
        for (auto it = in.animStart.begin(); it != in.animStart.end();)
            it = active.contains(it->first) ? std::next(it) : in.animStart.erase(it);

        Frame frame = BuildFrame(*e, in.scope, pose, state.enchanted, resources);
        in.host.state = nullptr;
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
        const auto resolve = [&](const entity::ExprPtr& expr) {
            const Value ref = expr ? expr->Eval(scope) : Value{};
            return ref.isString ? str::Lower(AfterDot(ref.s)) : std::string("default");
        };
        const auto geoId = entry.geometries.find(resolve(controller.geometry));
        if (geoId == entry.geometries.end())
            return;
        const Geometry* geometry = models.Find(geoId->second);
        if (!geometry)
            return;
        const auto texture = entry.textures.find(
            controller.textures.empty() ? "default" : resolve(controller.textures.front()));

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
            [&](const std::string& bone) {
                const auto it = visibility.find(bone);
                return it == visibility.end() || it->second;
            });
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
