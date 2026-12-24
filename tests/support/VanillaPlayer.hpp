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
            std::map<std::string, attachable::ControllerPlayback> controllers;
            std::map<std::string, std::pair<attachable::AnimationClock, int>> clips;
            int frame = 0;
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
            play("controller.animation.player.root", "third_person", scope, pose, history);
            if (history) {
                std::erase_if(history->clips, [&](const auto& clip) {
                    return clip.second.second != history->frame;
                });
                ++history->frame;
            }
            return pose;
        }

        attachable::Pose wings(const entity::QueryContext& context, History& history) const {
            Host host;
            static_cast<entity::QueryContext&>(host.actor) = context;
            molang::Scope scope;
            scope.host = &host;
            attachable::Pose pose;
            const std::string id = "controller.animation.elytra.default";
            auto& playback = history.controllers[id];
            advance(playback, id, scope, context.now);
            const auto& state = library.FindController(id)->states.at(playback.state);
            playback.BeginPose(state, pose);
            for (const auto& [name, weight] : state.animations) {
                attachable::Apply(*library.Find("animation.elytra." + name), scope, 0, 1, pose);
            }
            playback.FinishPose(state, pose);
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
        void advance(attachable::ControllerPlayback& playback, const std::string& id, molang::Scope& scope,
                     double now) const {
            const auto& controller = *library.FindController(id);
            attachable::StartController(controller, scope, playback.state, playback.entered, playback.started,
                                        now);
            playback.Advance(controller, scope, now);
        }

        void play(const std::string& controller, const std::string& state, molang::Scope& scope,
                  attachable::Pose& pose, History* history) const {
            const double now = static_cast<const Host*>(scope.host)->actor.now;
            for (const auto& [name, weight] :
                 library.FindController(controller)->states.at(state).animations) {
                if (weight && !weight->Eval(scope).Truthy()) {
                    continue;
                }
                const std::string& id = names.at(name);
                if (library.FindController(id)) {
                    attachable::ControllerPlayback once;
                    auto& playback = history ? history->controllers[id] : once;
                    advance(playback, id, scope, now);
                    play(id, playback.state, scope, pose, history);
                    continue;
                }
                const auto& clip = *library.Find(id);
                double time = 0;
                if (history) {
                    auto [found, fresh] = history->clips.try_emplace(id);
                    auto& [clock, frame] = found->second;
                    if (fresh) {
                        clock.start = now;
                    }
                    frame = history->frame;
                    double animTime = 0;
                    time = clock.Update(clip, scope, now, animTime);
                }
                attachable::Apply(clip, scope, static_cast<float>(time), 1, pose);
            }
        }

        attachable::AnimationLibrary library;
        std::map<std::string, std::string> names;
        std::shared_ptr<molang::Expr> preAnimation;
    };
}
