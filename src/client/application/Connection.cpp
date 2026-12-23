#include "client/application/ClientApplication.hpp"
#include "client/platform/AppPlatform.hpp"
#include "client/services/account/JavaLogin.hpp"
#include "client/systems/i18n/Lang.hpp"
#include "client/systems/renderer/LevelRenderer.hpp"
#include "client/systems/resources/BedrockSamples.hpp"
#include "client/systems/resources/ServerPacks.hpp"
#include "client/systems/resources/SkinLoader.hpp"
#include "network/NetherNet.hpp"
#include "network/XboxAuth.hpp"
#include "network/java/JavaTarget.hpp"
#include "util/Log.hpp"
#include "util/Paths.hpp"
#include "util/Platform.hpp"
#include "util/ServerAddress.hpp"

#include <algorithm>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace perlin {
    void ClientApplication::resetLoadingForConnect() {
        loading.done = false;
        loading.startAt = {};
        loading.chunkBase = 0;
        loading.transition.End();
        view.ResetForConnect();
    }

    bool ClientApplication::resolveConnectTarget(std::string& host, uint16_t& port,
                                                 SignalingRoute& signaling) {
        if (!args.stun.empty())
            NetherNet::SetIceServers(args.stun);
        const std::shared_ptr<friendworld::Lease>& friendLease = serverBrowser.FriendLease();
        inSingleplayer = !friendLease && pendingSingleplayer != nullptr;
        if (friendLease) {
            host = friendLease->worldName.empty() ? "friend" : friendLease->worldName;
            port = 0;
        } else if (pendingSingleplayer) {
            host = "singleplayer";
            port = 1;
        } else if (java::IsTarget(options.server)) {
            if (!java::ParseTarget(options.server, host, port)) {
                Log("java", "invalid Java server address");
                return false;
            }
        } else {
            const auto target = ParseServerTarget(options.server, args.secure);
            if (!target) {
                Log("perlin", "invalid server address '{}'", options.server);
                return false;
            }
            host = target->host;
            port = target->gamePort;
            signaling = target->signaling;
        }
        return true;
    }

    void ClientApplication::configureSession(SignalingRoute signaling) {
        const std::shared_ptr<friendworld::Lease>& friendLease = serverBrowser.FriendLease();
        session = std::make_unique<GameSession>();
        if (!pendingSingleplayer && !friendLease && java::IsTarget(options.server)) {
            const auto version = java::VersionForTarget(options.server);
            session->SelectJavaVersion(version);
            const bool modern = version == java::Version::Release1201;

            if (modern && levelRenderer && levelRenderer->Tints().Ready()) {
                const auto& tints = levelRenderer->Tints();
                for (int id = 0; id <= UINT8_MAX; ++id) {
                    const auto name = tints.NameForId(id);
                    if (tints.IdForName(name) == id)
                        session->javaWorld.SetBiomeName(id, name);
                }
            }
        }

        if (pendingSingleplayer)
            session->SetInjectedTransport(std::move(pendingSingleplayer));
        else if (!friendLease && versionOverride.protocol > 0 && versionOverride.server == options.server)
            session->SetProtocolOverride(versionOverride.protocol, versionOverride.version);
        if (session->gameEdition() == SessionEdition::Bedrock)
            session->SetRecordTap(replayCtl.NewSessionTap());
        session->SetPacketHandler([this](uint32_t id, const std::vector<uint8_t>& body) {
            if (!modHost.modWantPackets.load() || body.size() > 65536)
                return;
            std::lock_guard lock(modHost.modMutex);
            if (modHost.modPackets.size() < 2000)
                modHost.modPackets.emplace_back(id, body);
        });
        session->SetPlayerName(options.playerName);
        session->SetNetherNetSignaling(signaling);
        session->SetFriendLease(friendLease);
        session->SetChunkRadius(options.renderDistance);
        session->SetMaxViewDistance(std::max(32, options.renderDistance));
        session->SetJoinOlderServers(options.joinOlderServers);
        session->SetInputDevice(input.ActiveDevice());
    }

    void ClientApplication::loadSessionSkin() {
        auto skin = options.skin, cape = options.cape;
        const auto* active = Accounts().Active();
        const auto* edition = Accounts().ForEdition(session->gameEdition() == SessionEdition::Java);
        if (edition && active && edition->id != active->id) {
            // A linked profile stores the same local appearance on both editions.
            skin = edition->skinKnown ? edition->skin : std::string();
            cape = edition->skinKnown ? edition->cape : std::string();
        }
        SkinConfig skinConfig = MakeSkinConfig(args.skin.empty() ? skin : args.skin,
                                               args.cape.empty() ? cape : args.cape, options.skinSlim);
        if (args.slimArms) {
            skinConfig.slimArms = true;
            skinConfig.autoSlim = false;
        }
        LoadedSkin loadedSkin;
        std::string skinError;
        if (!LoadSkinConfig(skinConfig, loadedSkin, skinError)) {
            Log("perlin", "skin: {} - using the default skin", skinError);
            setStatusHint(i18n::Tr("perlin.status.skin_failed", {skinError}));
            skinConfig.skinPath.clear();
            skinConfig.capePath.clear();
            LoadSkinConfig(skinConfig, loadedSkin, skinError);
        } else if (loadedSkin.hasSkin() || loadedSkin.hasCape()) {
            Log("perlin", "skin {}{}{}",
                (loadedSkin.hasSkin() ? skinConfig.skinPath : std::string("(default)")),
                (loadedSkin.hasCape() ? ", cape " + skinConfig.capePath : std::string()),
                (loadedSkin.slimArms ? ", slim arms" : ""));
        }
        if (session->gameEdition() == SessionEdition::Java && edition && !edition->linkedId.empty() &&
            (loadedSkin.hasSkin() || loadedSkin.hasCape()))
            session->javaPlayer.SetLocalAppearance(true);
        if (session->gameEdition() == SessionEdition::Bedrock)
            ApplyDefaultSkin(loadedSkin, uiAssets.VanillaRoot());
        session->SetSkin(std::move(loadedSkin));
    }

    void ClientApplication::attachSessionAccount() {
        session->SetPackDirectory(paths::DataDir() + "/server_packs");
        ServerPacks::Instance().SetRoot(paths::DataDir() + "/server_packs_extracted");

        connectLogin = {};
        const auto* account = Accounts().ForEdition(session->gameEdition() == SessionEdition::Java);
        if (account && !account->name.empty() && (account->microsoft || args.playerName.empty()))
            session->SetPlayerName(account->name);
        if (session->gameEdition() == SessionEdition::Java) {
            onlineThisRun = account && account->IsJava() && !args.offline;
            if (onlineThisRun)
                connectLogin = Accounts().OpenConnectLogin(account);
            return;
        }
        const auto* active = Accounts().Active();
        // Preserve ordinary Bedrock startup/CLI overrides; a linked Java selection uses
        // its independently authenticated Bedrock counterpart instead.
        onlineThisRun = !args.offline && (active && active->IsJava() ? (account && account->microsoft)
                                                                     : (options.onlineLogin || args.login));
        if (!onlineThisRun)
            return;
        if (inSingleplayer) {
            // A local join can reuse a cached Bedrock identity without starting a sign-in flow.
            session->SetEmbeddedAccountCacheKey(account && account->microsoft ? Accounts().AuthPath(*account)
                                                                              : Accounts().ActiveAuthPath());
            return;
        }
        connectLogin = Accounts().OpenConnectLogin(account);
        session->SetAccount(connectLogin.login->Native(), connectLogin.authPath);
    }

    void ClientApplication::startConnectWorker(const std::string& host, uint16_t port, uint64_t gen) {
        std::vector<GameSession*> retired;
        retired.reserve(retiredSessions.size());
        for (auto& old : retiredSessions)
            retired.push_back(old.get());
        connectsInFlight++;
        const bool accepted =
            connectionWorker &&
            connectionWorker->TrySubmit([this, host, port, gen, s = session.get(), connect = connectLogin,
                                         retired = std::move(retired)] {
                struct InFlight {
                    std::atomic<int>& n;
                    ~InFlight() {
                        n--;
                    }
                } inFlight{connectsInFlight};
                std::lock_guard serial(connectWorkMutex);
                const auto current = [&] {
                    return connectGeneration.load() == gen && !s->Cancelled();
                };
                if (!current())
                    return;
                // The objects remain owned by retiredSessions while connectsInFlight is nonzero.
                // Stop transfer threads and their chunk workers before shared registries can be reused.
                for (auto* old : retired)
                    old->Retire();
                if (!current())
                    return;
                if (connect.login) {
                    const auto outcome = Accounts().SignInForConnect(
                        connect, [this, &current](const std::string& url, const std::string& code) {
                            if (!current())
                                return;
                            Log("auth", "To sign in, open {} and enter the code {}", url, code);
                            platform->ShowSignInCode(url, code);
                            setStatusHint(i18n::Tr("perlin.status.sign_in", {url, code}));
                        });
                    if (!current())
                        return;
                    if (!outcome.signedIn) {
                        Log("auth", "sign-in failed: {}", outcome.error);
                        setStatusHint({});
                        s->FailConnect("sign-in failed: " + outcome.error);
                        return;
                    }
                    setStatusHint({});
                    if (s->gameEdition() == SessionEdition::Java) {
                        auto javaLogin = std::dynamic_pointer_cast<services::JavaLogin>(connect.login);
                        if (!javaLogin || !javaLogin->Profile().Valid()) {
                            s->FailConnect("No verified Java profile");
                            return;
                        }
                        auto profile = javaLogin->Profile();
                        s->SetPlayerName(profile.name);
                        s->javaPlayer.SetProfileId(profile.uuid);
                        s->javaPlayer.SetProfileTextures(profile.textures);
                        s->javaPlayer.SetAuthorization(
                            [s, profile = std::move(profile)](const std::string& hash, std::string& error) {
                                if (!java::JoinServer(profile, hash, error))
                                    return false;

                                if (s->ServerProtocol() == 763)
                                    s->javaPlayer.PrepareChat(profile.accessToken);

                                return true;
                            });
                    }
                }
                const bool connected = s->Connect(host, port);
                if (!current()) {
                    s->Retire();
                    return;
                }
                if (connected)
                    sessionReady = true;
                else if (s->GetState() != GameSession::State::Failed)
                    s->FailConnect(s->LastError());
            });
        if (!accepted) {
            --connectsInFlight;
            session->FailConnect("connection work queue is unavailable");
        }
    }

    void ClientApplication::connect() {
        BedrockSamples::CancelRefresh();
        resetLoadingForConnect();
        setStatusHint({});
        sessionReady = false;
        std::string host;
        uint16_t port = 0;
        SignalingRoute signaling;
        if (!resolveConnectTarget(host, port, signaling))
            return;
        particleLevel = nullptr;
        const uint64_t gen = ++connectGeneration;
        if (session) {
            session->CancelConnect();
            retiredSessions.push_back(std::move(session));
        }
        replayStudio.FinishRecording("the connection was reset");
        chat.Clear();
        configureSession(signaling);
        // Covers direct CLI joins and retries as well as the server browser.
        if (!inSingleplayer) {
            auto error = Accounts().EditionError(session->gameEdition() == SessionEdition::Java);
            if (!error.empty()) {
                Log("accounts", "{}", error);
                session->FailConnect(error);
                return;
            }
        }
        loadSessionSkin();
        attachSessionAccount();
        startConnectWorker(host, port, gen);
    }
}
