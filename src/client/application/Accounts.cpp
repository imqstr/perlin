#include "client/application/ClientApplication.hpp"
#include "client/application/LaunchOverrides.hpp"
#include "client/platform/AppPlatform.hpp"
#include "client/services/account/JavaLogin.hpp"
#include "client/services/account/XboxLogin.hpp"
#include "client/systems/multiplayer/bedrock/Session.hpp"
#include "client/systems/resources/SkinLoader.hpp"
#include "client/systems/resources/TextureLoader.hpp"
#include "network/xbox/Auth.hpp"
#include "network/java/JavaTarget.hpp"
#include "network/java/JavaTextures.hpp"
#include "util/Env.hpp"
#include "util/FileIo.hpp"
#include "util/Log.hpp"
#include "util/Paths.hpp"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iterator>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace perlin {
    void ClientApplication::loadJavaWardrobe(std::shared_ptr<screen::JavaWardrobe> java, std::string path,
                                             std::string dir) {
        const bool accepted = tasks.Run([java, path, dir] {
            services::JavaLogin login(path);
            std::string error;
            if (!login.SignInSaved(error)) {
                Log("wardrobe", "Java sign-in: {}", error);
                std::lock_guard lock(java->mutex);
                java->error = "Java sign-in failed. Sign in again.";
                java->ready = true;
                return;
            }
            auto owned = login.Capes();
            std::stable_sort(owned.begin(), owned.end(), [](const auto& l, const auto& r) {
                return l.active && !r.active;
            });
            std::error_code ec;
            std::filesystem::create_directories(dir, ec);
            bool failed = false;
            for (const auto& c : owned) {
                const auto file = dir + "/" + c.id + ".png";
                auto valid = [](std::string_view data) {
                    Texture tex;
                    return perlin::java::ValidTexturePng(data, true) &&
                           LoadTextureMemory(reinterpret_cast<const unsigned char*>(data.data()), data.size(),
                                             tex);
                };
                if (!valid(file::Read(file))) {
                    std::vector<uint8_t> png;
                    if (!perlin::java::DownloadTexture(c.texture, png) || png.empty()) {
                        failed = true;
                        continue;
                    }
                    std::string_view bytes(reinterpret_cast<const char*>(png.data()), png.size());
                    if (!valid(bytes) || !file::Write(file, bytes)) {
                        failed = true;
                        continue;
                    }
                }
                std::lock_guard lock(java->mutex);
                java->capes.push_back({file, c.id, c.alias.empty() ? "Cape" : c.alias});
                if (c.active)
                    java->activeId = c.id;
            }
            std::lock_guard lock(java->mutex);
            if (failed)
                java->error = "Some Java capes could not load";
            java->ready = true;
        });
        if (!accepted) {
            std::lock_guard lock(java->mutex);
            java->ready = true;
            java->error = "Unable to load Java wardrobe";
        }
    }

    void ClientApplication::applyJavaWardrobe(std::shared_ptr<screen::JavaWardrobe> java,
                                              std::string authPath, screen::JavaWardrobeChange change) {
        const bool accepted = tasks.Run([java, authPath, change = std::move(change)] {
            services::JavaLogin login(authPath);
            std::string error;
            if (!login.SignInSaved(error)) {
                Log("wardrobe", "Java profile: {}", error);
                return;
            }
            const auto profile = login.Profile();
            if (change.uploadSkin && change.skinPath.empty()) {
                if (!perlin::java::ResetSkin(profile, error))
                    Log("wardrobe", "{}", error);
            } else if (change.uploadSkin) {
                std::ifstream file(change.skinPath, std::ios::binary);
                std::vector<uint8_t> png((std::istreambuf_iterator<char>(file)), {});
                if (png.empty() || !perlin::java::UploadSkin(profile, png, change.slim, error))
                    Log("wardrobe", "{}", error);
                else
                    Log("wardrobe", "Java skin uploaded; servers show it from your next join");
            }
            if (change.capeChanged && (change.javaCape || change.hideCape)) {
                if (!perlin::java::SetActiveCape(profile, change.capeId, error))
                    Log("wardrobe", "{}", error);
                else {
                    std::lock_guard lock(java->mutex);
                    java->activeId = change.capeId;
                }
            }
        });
        if (!accepted)
            Log("wardrobe", "Unable to start Java wardrobe update");
    }

    void ClientApplication::loadAccounts() {
        if (ApplyLaunchOverrides(options, args).signOut) {
            xbox::Account::SignOut(paths::DataDir() + "/auth.json");
            Log("auth", "saved Microsoft login removed");
        }
        services::AccountService::Config config;
        config.dataDir = paths::DataDir();
        config.onlineLogin = options.onlineLogin;
        config.playerName = options.playerName;
        config.openLogin = [](const std::string& path) -> std::shared_ptr<services::AccountService::Login> {
            if (services::authFileEdition(path) == services::AccountEdition::Java)
                return std::make_shared<services::JavaLogin>(path);
            return std::make_shared<services::XboxLogin>(path);
        };
        config.forgetLogin = [](const std::string& path) {
            xbox::Account::SignOut(path);
        };
        config.submit = [this](std::function<void()> job) {
            return tasks.Run(std::move(job));
        };
        services::AccountService::Hooks hooks;
        hooks.showSignInCode = [this](const std::string& url, const std::string& code) {
            platform->ShowSignInCode(url, code);
        };
        hooks.log = [](const std::string& message) {
            Log("auth", "{}", message);
        };
        hooks.signInEnded = [this] {
            platform->CloseSignIn();
        };
        appServices.accounts =
            std::make_unique<services::AccountService>(std::move(config), std::move(hooks));
        if (args.playerName.empty() && !args.login && !args.logout)
            applyActiveAccount();
        onlineThisRun = options.onlineLogin && !args.offline;
    }

    void ClientApplication::applyActiveAccount() {
        const services::AccountEntry* a = Accounts().Active();
        if (!a)
            return;
        options.onlineLogin = a->signsInTo(services::AccountEdition::Bedrock);
        if (!options.onlineLogin)
            options.playerName = a->name;
        onlineThisRun = options.onlineLogin && !args.offline;
        if (a->skinKnown && (a->skin != options.skin || a->cape != options.cape)) {
            options.skin = a->skin;
            options.cape = a->cape;
            SkinConfig cfg = MakeSkinConfig(options.skin, options.cape, options.skinSlim);
            LoadedSkin loaded;
            std::string err;
            if (LoadSkinConfig(cfg, loaded, err))
                options.slimArms = loaded.slimArms;
            else
                Log("accounts", "skin: {}", err);
            pause.wardrobe.init = false;
        } else if (!a->skinKnown) {
            Accounts().SetSkin(a->id, options.skin, options.cape);
        }
        options.Save();
        prewarmSignIn();
    }

    void ClientApplication::prewarmSignIn() {
        if (!onlineThisRun || PERLIN_ENV("PERLIN_PREVIEW"))
            return;
        const auto* active = Accounts().Active();
        if (active && active->signsInTo(services::AccountEdition::Java) && !Accounts().HasBedrockAccount())
            return;
        const std::string path =
            Accounts().HasBedrockAccount() ? Accounts().BedrockAuthPath() : Accounts().ActiveAuthPath();
        const std::shared_ptr<services::AccountService::Login> login = Accounts().OpenLogin(path);
        if (login->HasSavedLogin())
            bedrock::Session::PrewarmLogin(login->Native(), path);
    }
}
