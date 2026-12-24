#include "WardrobePanel.hpp"
#include "network/http/Http.hpp"
#include "network/java/JavaTextures.hpp"
#include "client/systems/resources/SkinLoader.hpp"

namespace perlin::screen::wardrobe_ui {
    namespace {
        std::string Fetch(const std::string& username, Lookup& result) {
            if (!ValidName(username))
                return "Invalid username";
            json::Value user, profile;
            auto read = [](const std::string& url, json::Value& obj) -> std::string {
                auto response = http::GetUrlSystemFirst(url, {}, 10);
                if (response.status == 404 || response.status == 204)
                    return "Player not found";
                if (response.status == 429)
                    return "Too many requests. Try again later.";
                std::string error;
                if (response.status != 200 || response.body.size() > 262144 ||
                    !json::Value::Parse(response.body, obj, error))
                    return "Profile service unavailable";
                return {};
            };
            auto error =
                read("https://api.minecraftservices.com/minecraft/profile/lookup/name/" + username, user);
            if (!error.empty())
                return error;
            const auto* id = user.Find("id");
            const auto uuid = id ? id->StringOr("") : std::string();
            if (uuid.size() != 32 || uuid.find_first_not_of("abcdef0123456789ABCDEF") != std::string::npos)
                return "Invalid player profile";
            error = read("https://sessionserver.mojang.com/session/minecraft/profile/" + uuid, profile);
            if (!error.empty())
                return error;
            const auto* properties = profile.Find("properties");
            if (!properties)
                return "No skin found";
            for (const auto& prop : properties->ArrayOrEmpty()) {
                auto* name = prop.Find("name");
                auto* value = prop.Find("value");
                if (!name || name->StringOr("") != "textures" || !value)
                    continue;
                auto textures = java::ParseTextures(value->StringOrEmpty(), uuid);
                if (textures.skin.empty())
                    break;
                auto response =
                    http::GetUrlSystemFirst("https://textures.minecraft.net" + textures.skin, {}, 20);
                if (response.status != 200 || response.body.empty())
                    return "Could not download skin";
                result.png = std::move(response.body);
                if (!java::ValidTexturePng(result.png, false) ||
                    !LoadTextureMemory(reinterpret_cast<const unsigned char*>(result.png.data()),
                                       result.png.size(), result.image))
                    return "Invalid skin image";
                result.slim = textures.slim;
                return {};
            }
            return "No custom skin found";
        }
    }
    void FetchSkin(const std::string& username, Lookup& result) {
        result.error = Fetch(username, result);
        result.finished.store(true);
    }
}
