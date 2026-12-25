#pragma once
#include "client/services/account/AccountService.hpp"
#include "network/java/JavaTextures.hpp"
#include <atomic>
#include <mutex>
#include <vector>

namespace perlin::auth {
    struct Token;
}
namespace perlin::java {
    struct Profile {
        std::string name, uuid, accessToken;
        Textures textures;
        bool Valid() const {
            return !name.empty() && uuid.size() == 32 && !accessToken.empty();
        }
    };
    bool JoinServer(const Profile& profile, const std::string& hash, std::string& error);
    // Minecraft services profile API: the account's real skin and cape, as every Java client
    // and server sees them.
    struct OwnedCape {
        std::string id, alias, texture;
        bool active = false;
    };
    // Keep inactive entitlements too. The public session profile only includes the worn cape.
    inline std::vector<OwnedCape> ProfileCapes(const json::Value& profile) {
        std::vector<OwnedCape> result;
        auto* capes = profile.Find("capes");
        if (!capes || !capes->IsArray())
            return result;
        for (const auto& entry : capes->ArrayOrEmpty()) {
            auto field = [&](const char* key) {
                auto* v = entry.Find(key);
                return v ? v->StringOr("") : std::string{};
            };
            auto id = field("id");
            if (id.empty() || id.size() > 128 ||
                id.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-_") !=
                    std::string::npos)
                continue;
            result.push_back({id, field("alias"), TexturePath(field("url")), field("state") == "ACTIVE"});
        }
        return result;
    }
    bool UploadSkin(const Profile& profile, const std::vector<uint8_t>& png, bool slim, std::string& error);
    bool ResetSkin(const Profile& profile, std::string& error);
    // An empty id hides the cape.
    bool SetActiveCape(const Profile& profile, const std::string& capeId, std::string& error);
}
namespace perlin::services {
    class JavaLogin final : public AccountService::Login {
    public:
        explicit JavaLogin(std::string path) : path(std::move(path)) {}
        bool HasSavedLogin() const override;
        void Cancel() override {
            cancelled = true;
        }
        bool SignIn(const AccountService::Prompt& prompt, std::string& error) override;
        bool SignInSaved(std::string& error) override;
        bool FetchGamertag(std::string& name, std::string& error) override;
        std::shared_ptr<xbox::Account> Native() const override {
            return {};
        }
        java::Profile Profile() const {
            std::lock_guard lock(mutex);
            return profile;
        }
        std::vector<java::OwnedCape> Capes() const {
            std::lock_guard lock(mutex);
            return capes;
        }

    private:
        bool Exchange(const std::string& msa, std::string& error);
        enum class ProfileResult { Loaded, SignInAgain, Failed };
        ProfileResult LoadProfile(const auth::Token& session, std::string& error);
        bool DeviceLogin(const AccountService::Prompt& prompt, std::string& error);
        bool UseTokenResponse(const std::string& body, std::string& error);
        std::string path;
        std::atomic<bool> cancelled{false};
        mutable std::mutex mutex;
        java::Profile profile;
        std::vector<java::OwnedCape> capes;
    };
}
