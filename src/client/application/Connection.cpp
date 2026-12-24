#include "client/application/ClientApplication.hpp"
#include "client/systems/multiplayer/bedrock/GameSession.hpp"
#include "client/systems/multiplayer/java/GameSession.hpp"
#include "client/application/ConnectionTarget.hpp"
#include "client/platform/AppPlatform.hpp"
#include "client/services/account/JavaLogin.hpp"
#include "client/systems/i18n/Lang.hpp"
#include "client/systems/renderer/JavaBiomeNames.hpp"
#include "client/systems/renderer/LevelRenderer.hpp"
#include "client/systems/replay/JavaSessionCache.hpp"
#include "client/systems/resources/BedrockSamples.hpp"
#include "client/systems/resources/ServerPacks.hpp"
#include "client/systems/resources/SkinLoader.hpp"
#include "network/nethernet/NetherNet.hpp"
#include "network/xbox/Auth.hpp"
#include "util/Log.hpp"
#include "util/Paths.hpp"

#include <algorithm>
#include <functional>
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

    std::optional<ConnectionTarget> ClientApplication::nextConnection() const {
        if (const auto& lease = serverBrowser.FriendLease()) {
            return ConnectionTarget::friendWorld(lease->worldName);
        }
        if (pendingSingleplayer) {
            return ConnectionTarget::singleplayer();
        }
        return ConnectionTarget::server(options.server, args.secure);
    }

    void ClientApplication::createSession(const ConnectionTarget& target) {
        playedEdition = target.javaVersion ? "Java" : "Bedrock";
        if (target.javaVersion) {
            const auto version = *target.javaVersion;
            auto joined = std::make_unique<java::GameSession>(version);
            if (version == java::Version::Release1201)
                NameJavaBiomes(*joined, levelRenderer.get());
            joined->Observers().SetRecordTap(
                replayCtl.NewSessionTap(std::make_unique<replay::JavaSessionCache>(version)));
            session = std::move(joined);
        } else {
            auto joined = std::make_unique<bedrock::GameSession>();
            if (target.route == ConnectionTarget::Route::Singleplayer)
                joined->SetInjectedTransport(std::move(pendingSingleplayer));
            else if (target.route == ConnectionTarget::Route::Server && versionOverride.protocol > 0 &&
                     versionOverride.server == options.server)
                joined->Connection().SetProtocolOverride(versionOverride.protocol, versionOverride.version);
            joined->Observers().SetRecordTap(replayCtl.NewSessionTap());
            joined->SetNetherNetSignaling(target.signaling);
            joined->SetPackDirectory(paths::DataDir() + "/server_packs");
            session = std::move(joined);
        }
        session->Observers().onPacket = [this](uint32_t id, const std::vector<uint8_t>& body) {
            if (!modHost.modWantPackets.load() || body.size() > 65536)
                return;
            std::lock_guard lock(modHost.modMutex);
            if (modHost.modPackets.size() < 2000)
                modHost.modPackets.emplace_back(id, body);
        };
        session->Connection().SetPlayerName(options.playerName);
        session->Connection().friendLease = serverBrowser.FriendLease();
        session->Loading().SetChunkRadius(options.renderDistance);
        session->Loading().maxViewDistance = std::max(32, options.renderDistance);
        session->Connection().joinOlderServers = options.joinOlderServers;
        session->Connection().inputDevice = input.ActiveDevice();
        ServerPacks::Instance().SetRoot(paths::DataDir() + "/server_packs_extracted");
    }

    LoadedSkin ClientApplication::loadAccountSkin(const services::AccountEntry* account) {
        auto skin = options.skin, cape = options.cape;
        const auto* active = Accounts().Active();
        if (account && active && account->id != active->id) {
            // A linked profile stores the same local appearance on both editions.
            skin = account->skinKnown ? account->skin : std::string();
            cape = account->skinKnown ? account->cape : std::string();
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
        loadedSkin.perlinBadge = options.showPerlinBadge;
        return loadedSkin;
    }

    void ClientApplication::useAccountName(const services::AccountEntry* account) {
        if (account && !account->name.empty() && (account->microsoft || args.playerName.empty()))
            session->Connection().SetPlayerName(account->name);
    }

    ClientApplication::SessionSignIn ClientApplication::prepareJavaSignIn(java::Version version) {
        const auto* account = Accounts().ForEdition(services::AccountEdition::Java);
        auto skin = loadAccountSkin(account);
        if (account && !account->linkedId.empty() && (skin.hasSkin() || skin.hasCape()))
            java::Of(*session).javaPlayer.SetLocalAppearance(true);
        session->Connection().skin = std::move(skin);
        useAccountName(account);

        onlineThisRun = account && account->microsoft && !args.offline;
        if (!onlineThisRun)
            return {};
        auto connect = Accounts().OpenConnectLogin(account);
        auto useProfile = [login = std::static_pointer_cast<services::JavaLogin>(connect.login),
                           version](GameSession& joining) {
            auto profile = login->Profile();
            if (!profile.Valid()) {
                joining.Connection().Fail("No verified Java profile");
                return false;
            }
            auto& joined = java::Of(joining);
            joined.Connection().SetPlayerName(profile.name);
            joined.javaPlayer.SetProfileId(profile.uuid);
            joined.javaPlayer.SetProfileTextures(profile.textures);
            joined.javaPlayer.SetAuthorization([&joined, version, profile = std::move(profile)](
                                                   const std::string& hash, std::string& error) {
                if (!java::JoinServer(profile, hash, error))
                    return false;
                if (version == java::Version::Release1201)
                    joined.javaPlayer.PrepareChat(profile.accessToken);
                return true;
            });
            return true;
        };
        return {std::move(connect), std::move(useProfile)};
    }

    ClientApplication::SessionSignIn ClientApplication::prepareBedrockSignIn() {
        const auto* account = Accounts().ForEdition(services::AccountEdition::Bedrock);
        auto skin = loadAccountSkin(account);
        ApplyDefaultSkin(skin, uiAssets.VanillaRoot());
        session->Connection().skin = std::move(skin);
        useAccountName(account);

        const auto* active = Accounts().Active();
        // A linked Java selection signs in with its Bedrock counterpart, whatever the startup options say.
        onlineThisRun = !args.offline && (active && active->signsInTo(services::AccountEdition::Java)
                                              ? (account && account->microsoft)
                                              : (options.onlineLogin || args.login));
        if (!onlineThisRun)
            return {};
        if (inSingleplayer) {
            // A local join can reuse a cached Bedrock identity without starting a sign-in flow.
            bedrock::Of(*session).SetEmbeddedAccountCacheKey(
                account && account->microsoft ? Accounts().AuthPath(*account) : Accounts().ActiveAuthPath());
            return {};
        }
        auto connect = Accounts().OpenConnectLogin(account);
        session->Connection().SetAccount(connect.login->Native(), connect.authPath);
        return {std::move(connect), {}};
    }

    void ClientApplication::startConnectWorker(const ConnectionTarget& target, SessionSignIn signIn,
                                               uint64_t gen) {
        std::vector<GameSession*> retired;
        retired.reserve(retiredSessions.size());
        for (auto& old : retiredSessions)
            retired.push_back(old.get());
        connectsInFlight++;
        const bool accepted =
            connectionWorker &&
            connectionWorker->TrySubmit([this, host = target.host, port = target.port, gen, s = session.get(),
                                         signIn = std::move(signIn), retired = std::move(retired)] {
                struct InFlight {
                    std::atomic<int>& n;
                    ~InFlight() {
                        n--;
                    }
                } inFlight{connectsInFlight};
                std::lock_guard serial(connectWorkMutex);
                const auto current = [&] {
                    return connectGeneration.load() == gen && !s->Connection().Cancelled();
                };
                if (!current())
                    return;
                // The objects remain owned by retiredSessions while connectsInFlight is nonzero.
                // Stop transfer threads and their chunk workers before shared registries can be reused.
                for (auto* old : retired)
                    old->Retire();
                if (!current())
                    return;
                if (signIn.connect.login) {
                    const auto outcome = Accounts().SignInForConnect(
                        signIn.connect, [this, &current](const std::string& url, const std::string& code) {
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
                        s->Connection().Fail("sign-in failed: " + outcome.error);
                        return;
                    }
                    setStatusHint({});
                    if (signIn.useProfile && !signIn.useProfile(*s))
                        return;
                }
                const bool connected = s->Connect(host, port);
                if (!current()) {
                    s->Retire();
                    return;
                }
                if (connected)
                    sessionReady = true;
                else if (!s->Connection().Failed())
                    s->Connection().Fail(s->Connection().report.Error());
            });
        if (!accepted) {
            --connectsInFlight;
            session->Connection().Fail("connection work queue is unavailable");
        }
    }

    void ClientApplication::connect() {
        BedrockSamples::CancelRefresh();
        resetLoadingForConnect();
        setStatusHint({});
        sessionReady = false;
        if (!args.stun.empty())
            NetherNet::SetIceServers(args.stun);
        const auto target = nextConnection();
        inSingleplayer = target && target->route == ConnectionTarget::Route::Singleplayer;
        if (!target) {
            Log("perlin", "invalid server address '{}'", options.server);
            return;
        }
        particleLevel = nullptr;
        const uint64_t gen = ++connectGeneration;
        // Needs the session it recorded.
        replayStudio.FinishRecording("the connection was reset");
        if (session) {
            session->Connection().Cancel();
            retiredSessions.push_back(std::move(session));
        }
        chat.Clear();
        createSession(*target);
        // Covers direct CLI joins and retries as well as the server browser.
        if (!inSingleplayer) {
            auto error = Accounts().EditionError(target->accountEdition());
            if (!error.empty()) {
                Log("accounts", "{}", error);
                session->Connection().Fail(error);
                return;
            }
        }
        startConnectWorker(
            *target, target->javaVersion ? prepareJavaSignIn(*target->javaVersion) : prepareBedrockSignIn(),
            gen);
    }
}
