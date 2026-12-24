#pragma once
#include "client/systems/actor/SpearTiming.hpp"
#include "client/systems/attachable/Animation.hpp"
#include "client/systems/entity/EntityHost.hpp"
#include "util/FileIo.hpp"
#include "util/JsonValue.hpp"

#include <map>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace perlin::test {
    // Poses a player in third person with the entity definition, controllers and clips of the vanilla pack.
    class VanillaPlayer {
    public:
        explicit VanillaPlayer(const std::string& pack) {
            for (const char* file : {"player", "humanoid"}) {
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
                              const std::vector<std::pair<std::string_view, double>>& variables = {}) const {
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
            play("controller.animation.player.root", "third_person", scope, pose);
            return pose;
        }

    private:
        // Answers for the crossbow and the spear too, which the client's own queries leave out.
        struct Host final : molang::Host {
            entity::EntityHost actor;

            bool Query(const std::string& name, const molang::Args& args, molang::Value& out) override {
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

        void play(const std::string& controller, const std::string& state, molang::Scope& scope,
                  attachable::Pose& pose) const {
            for (const auto& [name, weight] :
                 library.FindController(controller)->states.at(state).animations) {
                if (weight && !weight->Eval(scope).Truthy()) {
                    continue;
                }
                const std::string& id = names.at(name);
                if (const auto* nested = library.FindController(id)) {
                    std::string next = nested->initial;
                    double entered = 0;
                    attachable::AdvanceController(*nested, scope, next, entered, 0);
                    play(id, next, scope, pose);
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
