#pragma once
#include "client/systems/actor/SpearTiming.hpp"
#include "client/systems/attachable/Animation.hpp"
#include "client/systems/entity/EntityHost.hpp"
#include "util/FileIo.hpp"
#include "util/JsonValue.hpp"

#include <array>
#include <map>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace perlin::test {
    // Poses a player in third person with the entity definition, controllers and clips of the vanilla pack.
    class VanillaPlayer {
    public:
        // Keeps clips running and controllers in their state from one frame to the next.
        struct History {
            std::vector<attachable::Playback> playing;
            attachable::Playback wings;
            double now = -1;
        };

        explicit VanillaPlayer(const std::string& pack) {
            for (const char* file : {"player", "humanoid", "elytra"}) {
                library.LoadAnimations(file::Read(pack + "/animations/" + file + ".animation.json"));
                library.LoadControllers(
                    file::Read(pack + "/animation_controllers/" + file + ".animation_controllers.json"));
            }
            json::Value entity;
            std::string error;
            json::Value::Parse(file::Read(pack + "/entity/player.entity.json"), entity, error);
            const json::Value& description = *entity.Find("minecraft:client_entity")->Find("description");
            for (const auto& [name, id] : description.Find("animations")->ObjectOrEmpty()) {
                names[name] = id.StringOrEmpty();
            }
            std::string script;
            for (const auto& line : description.Find("scripts")->Find("pre_animation")->ArrayOrEmpty()) {
                script += line.StringOrEmpty() + "\n";
            }
            preAnimation = molang::Expr::Parse(script);
        }

        // `variables` are the ones the game sets in code, such as attack_time.
        attachable::Pose pose(const entity::QueryContext& context,
                              const std::vector<std::pair<std::string_view, double>>& variables = {},
                              History* history = nullptr) const {
            Host host;
            static_cast<entity::QueryContext&>(host.actor) = context;
            molang::Scope scope;
            scope.host = &host;
            const auto set = [&](std::string_view name, double value) {
                scope.variables.SetNumber(molang::Intern(name), value);
            };
            set("gliding_speed_value", 1);
            set("swim_amount", context.swimAmount);
            set("is_holding_right", !context.e->mainHand.empty());
            set("is_holding_left", !context.e->offHand.empty());
            for (const auto& [name, value] : variables) {
                set(name, value);
            }
            preAnimation->Eval(scope);
            attachable::Pose pose;
            const std::string root = "controller.animation.player.root";
            if (!history) {
                settle(root, "third_person", scope, pose);
                return pose;
            }
            const auto& list = library.FindController(root)->states.at("third_person").animations;
            history->playing.resize(list.size());
            auto frame = nextFrame(host, scope, *history, "");
            for (size_t i = 0; i < list.size(); ++i) {
                const auto& [name, weight] = list[i];
                const float share = weight ? static_cast<float>(weight->Number(scope)) : 1.0f;
                history->playing[i].Play(frame.find(name), frame, share, pose);
            }
            return pose;
        }

        attachable::Pose wings(const entity::QueryContext& context, History& history) const {
            Host host;
            static_cast<entity::QueryContext&>(host.actor) = context;
            molang::Scope scope;
            scope.host = &host;
            attachable::Pose pose;
            auto frame = nextFrame(host, scope, history, "animation.elytra.");
            history.wings.Play({nullptr, library.FindController("controller.animation.elytra.default")},
                               frame, 1, pose);
            return pose;
        }

    private:
        // Answers too what the client's own queries leave out.
        struct Host final : molang::Host {
            entity::EntityHost actor;

            bool Query(const std::string& name, const molang::Args& args, molang::Value& out) override {
                const auto& e = *actor.e;
                const auto num = [&](double value) {
                    out = molang::Value::Num(value);
                    return true;
                };
                const auto axis = [&] {
                    return static_cast<int>(args.at(0).n);
                };
                if (name == "is_swimming") {
                    return num((e.flags & entity::flag::Swimming) != 0);
                }
                if (name == "sleep_rotation") {
                    constexpr std::array<double, 4> bedRotations = {90, 0, 270, 180};
                    return num(bedRotations[e.bedDirection & 3]);
                }
                if (name == "is_riding_any_entity_of_type") {
                    return num(e.riderRootYOffset != 0);
                }
                if (name == "position_delta") {
                    return num(e.vel[axis()]);
                }
                if (name == "movement_direction") {
                    return num(e.vel == glm::dvec3(0) ? 0 : glm::normalize(e.vel)[axis()]);
                }
                if (name == "item_is_charged") {
                    out = molang::Value::Num(actor.e->mainHandCrossbow.projectile !=
                                             CrossbowState::Projectile::None);
                    return true;
                }
                if (const auto* spear = bedrock::FindSpear(actor.e->mainHand)) {
                    const std::map<std::string_view, double> answers{
                        {"equipped_item_any_tag", 1},
                        {"base_swing_duration", spear->swingTicks / 20.0},
                        {"kinetic_weapon_delay", spear->raiseTicks},
                        {"kinetic_weapon_dismount_duration", spear->dismountTicks},
                        {"kinetic_weapon_knockback_duration", spear->knockbackTicks},
                        {"kinetic_weapon_damage_duration", spear->damageTicks},
                    };
                    if (const auto found = answers.find(name); found != answers.end()) {
                        out = molang::Value::Num(found->second);
                        return true;
                    }
                }
                return actor.Query(name, args, out);
            }
            bool Context(const std::string& name, molang::Value& out) override {
                return actor.Context(name, out);
            }
        };
        // `prefix` leads from a short name to its clip, or the entity definition when it is empty.
        attachable::PlaybackFrame nextFrame(Host& host, molang::Scope& scope, History& history,
                                            const std::string& prefix) const {
            auto& actor = host.actor;
            const double delta = history.now < 0 ? 0 : actor.now - history.now;
            history.now = actor.now;
            actor.dt = static_cast<float>(delta);
            return {scope,
                    delta,
                    actor.animTime,
                    actor.allFinished,
                    actor.anyFinished,
                    [this, prefix](const std::string& name) -> attachable::Playable {
                        const std::string id = prefix.empty() ? names.at(name) : prefix + name;
                        return {library.Find(id), library.FindController(id)};
                    },
                    {},
                    {},
                    {}};
        }

        // The state every controller goes to from its first one, without a fade and with all clips at their start.
        void settle(const std::string& controller, const std::string& state, molang::Scope& scope,
                    attachable::Pose& pose) const {
            for (const auto& [name, weight] :
                 library.FindController(controller)->states.at(state).animations) {
                if (weight && !weight->Eval(scope).Truthy()) {
                    continue;
                }
                const std::string& id = names.at(name);
                if (const auto* nested = library.FindController(id)) {
                    std::string next = nested->initial;
                    for (const auto& [target, condition] : nested->states.at(next).transitions) {
                        if (condition->Eval(scope).Truthy()) {
                            next = target;
                            break;
                        }
                    }
                    settle(id, next, scope, pose);
                } else {
                    attachable::Apply(*library.Find(id), scope, 0, 1, pose);
                }
            }
        }

        attachable::AnimationLibrary library;
        std::map<std::string, std::string> names;
        std::shared_ptr<molang::Expr> preAnimation;
    };
}
