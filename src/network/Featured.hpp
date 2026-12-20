#pragma once
#include "network/XboxAuth.hpp"

#include <cstdint>
#include <map>
#include <string>
#include <string_view>
#include <vector>

namespace perlin::featured {

    struct Server {
        std::string name;
        std::string description;
        std::string host;
        uint16_t port = 19132;
        std::string experienceId;
        std::string logoUrl;
        bool ranked = false;
        int rank = 0;
        int playerCount = -1;
    };

    struct JoinAddress {
        std::string protocol;
        std::string host;
        uint16_t port = 19132;
        std::string netherNetId;
        std::string worldName;
    };

    bool IsValidExperienceId(std::string_view id);
    std::string NormalizeExperienceId(std::string_view id);
    std::string ParseExperienceTarget(std::string_view target);

    bool ParseDiscoveryBlob(const std::string& body, std::vector<Server>& out);
    bool ParsePlayerCounts(const std::string& body, std::map<std::string, int>& out);
    bool ParseJoinResponse(const std::string& body, JoinAddress& out);

    bool List(xbox::Account& account, std::vector<Server>& out, std::string& error);
    bool JoinExperience(xbox::Account& account, const std::string& experienceId, JoinAddress& out,
                        std::string& error);

}
