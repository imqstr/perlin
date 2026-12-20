#include "network/Featured.hpp"

#include "network/Http.hpp"
#include "network/Transport.hpp"
#include "util/Json.hpp"
#include "util/Log.hpp"
#include "util/Strings.hpp"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <set>

namespace perlin::featured {
    namespace {
        constexpr const char* kDiscoveryHost = "client.discovery.minecraft-services.net";
        constexpr const char* kFallbackHost = "gatherings-secondary.franchise.minecraft-services.net";
        constexpr auto kPlayerCountsTtl = std::chrono::minutes(5);

        bool IsHttpSuccess(int status) {
            return status >= 200 && status < 300;
        }

        std::string JsonQuote(std::string_view s) {
            std::string out;
            out.reserve(s.size() + 2);
            out.push_back('"');
            for (const unsigned char c : s) {
                if (c == '"' || c == '\\') {
                    out.push_back('\\');
                    out.push_back(static_cast<char>(c));
                } else if (c >= 0x20) {
                    out.push_back(static_cast<char>(c));
                }
            }
            out.push_back('"');
            return out;
        }

        std::string Localized(const json::View dict) {
            for (const char* key : {"en-US", "en_US", "NEUTRAL", "neutral"})
                if (dict[key].isString())
                    if (std::string v = str::Trim(dict[key].str()); !v.empty())
                        return v;
            return {};
        }

        bool ValidUrl(const std::string& u) {
            return u.starts_with("https://") || u.starts_with("http://");
        }

        std::string Image(const json::View images, std::initializer_list<const char*> tags) {
            for (const char* tag : tags)
                for (const json::View image : images.items()) {
                    if (!image["Tag"].isString() || !image["Url"].isString())
                        continue;
                    if (str::Lower(image["Tag"].str()) == str::Lower(tag) && ValidUrl(image["Url"].str()))
                        return image["Url"].str();
                }
            return {};
        }

        std::string NormalizeProtocol(std::string_view raw) {
            std::string trimmed = str::Trim(std::string(raw));
            if (trimmed.empty())
                return "DEFAULT";
            std::string upper;
            upper.reserve(trimmed.size());
            for (const unsigned char c : trimmed)
                upper.push_back(static_cast<char>(std::toupper(c)));
            return upper;
        }

        std::string GatheringsHost() {
            const http::Response r =
                http::Request(kDiscoveryHost, 443, true, "GET",
                              std::string("/api/v1.0/discovery/MinecraftPE/builds/") + kBedrockVersion, {},
                              {}, {{"Accept", "application/json"}}, 10);
            if (IsHttpSuccess(r.status))
                if (auto doc = json::Document::Parse(r.body)) {
                    const json::View uri =
                        doc->root()["result"]["serviceEnvironments"]["gatherings"]["prod"]["serviceUri"];
                    std::string s = uri.isString() ? uri.str() : std::string();
                    if (s.starts_with("https://")) {
                        s.erase(0, 8);
                        while (!s.empty() && s.back() == '/')
                            s.pop_back();
                        if (!s.empty() && !s.contains('/'))
                            return s;
                    }
                }
            return kFallbackHost;
        }
    }

    bool IsValidExperienceId(std::string_view id) {
        if (id.size() != 36)
            return false;
        bool anyNonZero = false;
        for (size_t i = 0; i < 36; ++i) {
            const char c = id[i];
            if (i == 8 || i == 13 || i == 18 || i == 23) {
                if (c != '-')
                    return false;
                continue;
            }
            if (!std::isxdigit(static_cast<unsigned char>(c)))
                return false;
            if (c != '0')
                anyNonZero = true;
        }
        return anyNonZero;
    }

    std::string NormalizeExperienceId(std::string_view id) {
        std::string trimmed = str::Trim(std::string(id));
        if (!IsValidExperienceId(trimmed))
            return {};
        return str::Lower(trimmed);
    }

    std::string NormalizeNetherNetId(std::string_view id) {
        std::string trimmed = str::Trim(std::string(id));
        if (trimmed.empty())
            return {};
        if (trimmed.size() == 32) {
            const bool allHex = std::ranges::all_of(trimmed, [](unsigned char c) {
                return std::isxdigit(c) != 0;
            });
            if (allHex) {
                const std::string lower = str::Lower(trimmed);
                return lower.substr(0, 8) + "-" + lower.substr(8, 4) + "-" + lower.substr(12, 4) + "-" +
                       lower.substr(16, 4) + "-" + lower.substr(20, 12);
            }
        }
        if (IsValidExperienceId(trimmed))
            return str::Lower(trimmed);
        return trimmed;
    }

    std::string BuildJoinRequestBody(std::string_view experienceId,
                                     const std::map<std::string, int>& pingRegions) {
        const std::string id = NormalizeExperienceId(experienceId);
        if (id.empty())
            return {};
        std::string body = "{\"experienceId\":\"" + id + "\"";
        if (!pingRegions.empty()) {
            body += ",\"pingRegions\":{";
            bool first = true;
            for (const auto& [region, ms] : pingRegions) {
                if (region.empty() || ms < 0)
                    continue;
                if (!first)
                    body.push_back(',');
                first = false;
                body += JsonQuote(region) + ":" + std::to_string(ms);
            }
            if (first) {
                body.erase(body.size() - 16);
            } else {
                body.push_back('}');
            }
        }
        body.push_back('}');
        return body;
    }

    std::string ParseExperienceTarget(std::string_view target) {
        const std::string trimmed = str::Trim(std::string(target));
        const std::string lower = str::Lower(trimmed);
        if (lower.starts_with("experience:"))
            return NormalizeExperienceId(std::string_view(trimmed).substr(11));
        if (lower.starts_with("gathering/"))
            return NormalizeExperienceId(std::string_view(trimmed).substr(10));
        if (lower.starts_with("minecraft://joinexperience")) {
            const size_t q = trimmed.find('?');
            if (q == std::string::npos)
                return {};
            size_t pos = q + 1;
            while (pos < trimmed.size()) {
                size_t amp = trimmed.find('&', pos);
                if (amp == std::string::npos)
                    amp = trimmed.size();
                const std::string_view pair(trimmed.data() + pos, amp - pos);
                const size_t eq = pair.find('=');
                if (eq != std::string_view::npos &&
                    str::Lower(std::string(pair.substr(0, eq))) == "experienceid")
                    return NormalizeExperienceId(pair.substr(eq + 1));
                pos = amp + 1;
            }
        }
        return {};
    }

    bool ParseDiscoveryBlob(const std::string& body, std::vector<Server>& out) {
        out.clear();
        auto doc = json::Document::Parse(body);
        if (!doc)
            return false;
        const json::View items = doc->root()["data"]["Items"];
        if (!items.isArray())
            return false;
        struct Ranked {
            Server server;
            bool hasRank = false;
        };
        std::vector<Ranked> found;
        std::set<std::string> seen;
        for (const json::View item : items.items()) {
            if (item["IsHidden"].boolean() || !item["ContentType"].isString() ||
                item["ContentType"].str() != "3PP_V2.0")
                continue;
            json::View props = item["DisplayProperties"];
            std::optional<json::Document> inner;
            if (props.isString()) {
                inner = json::Document::Parse(props.str());
                if (!inner)
                    continue;
                props = inner->root();
            }
            if (!props.isObject())
                continue;
            Server s;
            if (props["experienceId"].isString())
                s.experienceId = NormalizeExperienceId(props["experienceId"].str());
            if (s.experienceId.empty() && props["ExperienceId"].isString())
                s.experienceId = NormalizeExperienceId(props["ExperienceId"].str());
            s.host = str::Trim(props["url"].isString() ? props["url"].str() : std::string());
            const int port = props["port"].isNumber() ? static_cast<int>(props["port"].number()) : 0;
            const bool hasHost = !s.host.empty() && port > 0 && port <= 65535;
            if (hasHost) {
                s.port = static_cast<uint16_t>(port);
            } else {
                s.host.clear();
                s.port = 0;
            }
            if (!hasHost && s.experienceId.empty())
                continue;
            s.name = Localized(item["Title"]);
            if (s.name.empty())
                continue;
            const std::string key = !s.experienceId.empty()
                                        ? "exp:" + s.experienceId
                                        : str::Lower(s.host) + ":" + std::to_string(s.port);
            if (!seen.insert(key).second)
                continue;
            s.description = Localized(item["Description"]);
            s.logoUrl = Image(item["Images"], {"Icon", "Thumbnail"});
            Ranked r2;
            if (props["rank"].isNumber()) {
                r2.hasRank = true;
                s.rank = static_cast<int>(props["rank"].number());
                s.ranked = true;
            }
            r2.server = std::move(s);
            found.push_back(std::move(r2));
        }
        std::ranges::stable_sort(found, [](const Ranked& a, const Ranked& b) {
            if (a.hasRank != b.hasRank)
                return a.hasRank;
            return a.hasRank && a.server.rank > b.server.rank;
        });
        for (Ranked& r2 : found)
            out.push_back(std::move(r2.server));
        return true;
    }

    bool ParsePlayerCounts(const std::string& body, std::map<std::string, int>& out) {
        out.clear();
        auto doc = json::Document::Parse(body);
        if (!doc)
            return false;
        json::View rows = doc->root()["result"];
        if (!rows.isArray())
            rows = doc->root()["data"];
        if (!rows.isArray())
            return false;
        for (const json::View row : rows.items()) {
            if (!row["experienceId"].isString() || !row["playerCount"].isNumber())
                continue;
            const std::string id = NormalizeExperienceId(row["experienceId"].str());
            const int count = static_cast<int>(row["playerCount"].number());
            if (!id.empty() && count >= 0)
                out[id] = count;
        }
        return true;
    }

    bool ParseJoinResponse(const std::string& body, JoinAddress& out) {
        out = {};
        auto doc = json::Document::Parse(body);
        if (!doc)
            return false;
        json::View res = doc->root()["result"];
        if (!res.isObject())
            res = doc->root()["data"];
        if (!res.isObject())
            return false;
        out.protocol = NormalizeProtocol(res["networkProtocol"].isString() ? res["networkProtocol"].str()
                                                                           : std::string());
        out.host = str::Trim(res["ipV4Address"].isString() ? res["ipV4Address"].str() : std::string());
        const int port = res["port"].isNumber() ? static_cast<int>(res["port"].number()) : 0;
        out.port = (port > 0 && port <= 65535) ? static_cast<uint16_t>(port) : 0;
        out.netherNetId =
            NormalizeNetherNetId(res["netherNetId"].isString() ? res["netherNetId"].str() : std::string());
        const json::View dest = res["destinationInfo"];
        if (dest.isObject()) {
            if (dest["worldName"].isString() && !dest["worldName"].str().empty())
                out.worldName = str::Trim(dest["worldName"].str());
            else if (dest["experienceName"].isString() && !dest["experienceName"].str().empty())
                out.worldName = str::Trim(dest["experienceName"].str());
        }
        if (out.protocol == "NETHERNET_JSONRPC")
            return !out.netherNetId.empty();
        if (out.protocol == "NETHERNET")
            return (!out.host.empty() && out.port > 0) || !out.netherNetId.empty();
        if (out.protocol == "DEFAULT")
            return !out.host.empty() && out.port > 0;
        return false;
    }

    bool List(xbox::Account& account, std::vector<Server>& out, std::string& error,
              PlayerCountsCache* countsCache) {
        out.clear();
        xbox::ServiceInfo info;
        if (!account.ServiceSession(kBedrockVersion, info, error))
            return false;
        const std::string host = GatheringsHost();
        const http::Response r = http::Request(host, 443, true, "POST", "/api/v2.0/discovery/blob/client",
                                               "{}", "application/json",
                                               {{"Authorization", info.authorization},
                                                {"Accept", "application/json"},
                                                {"Accept-Language", "en-US"},
                                                {"Client-Version", kBedrockVersion},
                                                {"X-Client-Version", kBedrockVersion},
                                                {"User-Agent", "libhttpclient/1.0.0.0"}},
                                               20);
        if (!IsHttpSuccess(r.status) || !ParseDiscoveryBlob(r.body, out)) {
            error = r.status == 0 ? "could not reach the featured servers service"
                                  : "the featured servers service answered HTTP " + std::to_string(r.status);
            return false;
        }
        bool anyExperience = false;
        for (const Server& s : out)
            anyExperience |= !s.experienceId.empty();
        if (anyExperience) {
            const auto now = std::chrono::steady_clock::now();
            std::map<std::string, int> byId;
            bool haveCounts = false;
            if (countsCache && countsCache->valid && now - countsCache->fetchedAt < kPlayerCountsTtl) {
                byId = countsCache->counts;
                haveCounts = true;
            } else {
                const http::Response counts =
                    http::Request(host, 443, true, "GET", "/api/v2.0/dataquery/playercounts", {}, {},
                                  {{"Authorization", info.authorization},
                                   {"Accept", "application/json"},
                                   {"Accept-Language", "en-US"},
                                   {"Client-Version", kBedrockVersion},
                                   {"X-Client-Version", kBedrockVersion},
                                   {"User-Agent", "libhttpclient/1.0.0.0"}},
                                  10);
                if (IsHttpSuccess(counts.status) && ParsePlayerCounts(counts.body, byId)) {
                    haveCounts = true;
                    if (countsCache) {
                        countsCache->fetchedAt = now;
                        countsCache->valid = true;
                        countsCache->counts = byId;
                    }
                }
            }
            if (haveCounts) {
                for (Server& s : out) {
                    if (const auto it = byId.find(s.experienceId); it != byId.end())
                        s.playerCount = it->second;
                }
            }
        }
        Log("featured", "{} featured/creator servers", out.size());
        return true;
    }

    bool JoinExperience(xbox::Account& account, const std::string& experienceId, JoinAddress& out,
                        std::string& error, const std::map<std::string, int>& pingRegions) {
        out = {};
        const std::string id = NormalizeExperienceId(experienceId);
        if (id.empty()) {
            error = "invalid experience ID";
            return false;
        }
        xbox::ServiceInfo info;
        if (!account.ServiceSession(kBedrockVersion, info, error))
            return false;
        const std::string host = GatheringsHost();
        const std::string body = BuildJoinRequestBody(id, pingRegions);
        const http::Response r =
            http::Request(host, 443, true, "POST", "/api/v2.0/join/experience", body, "application/json",
                          {{"Authorization", info.authorization},
                           {"Accept", "application/json"},
                           {"Accept-Language", "en-US"},
                           {"Client-Version", kBedrockVersion},
                           {"X-Client-Version", kBedrockVersion},
                           {"User-Agent", "libhttpclient/1.0.0.0"}},
                          20);
        if (!IsHttpSuccess(r.status)) {
            error = r.status == 0 ? "could not reach the gatherings join service"
                                  : "could not join the experience (HTTP " + std::to_string(r.status) + ")";
            return false;
        }
        if (!ParseJoinResponse(r.body, out)) {
            error = "the experience returned an unsupported connection address";
            return false;
        }
        Log("featured", "joined experience {} via protocol={}", id, out.protocol);
        return true;
    }

}
