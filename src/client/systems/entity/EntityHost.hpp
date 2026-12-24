#pragma once
#include "client/systems/entity/EntityQuery.hpp"

namespace perlin::entity {
    struct EntityHost final : molang::Host, QueryContext {
        bool Query(const std::string& name, const molang::Args& args, molang::Value& out) override;
        bool QueryById(molang::Symbol id, molang::QueryCode code, const molang::Args& args,
                       molang::Value& out) override;
        Status QueryNumber(molang::Symbol id, molang::QueryCode code, std::span<const double> args,
                           double& out) override;
        bool Context(const std::string& name, molang::Value& out) override;
    };

}
