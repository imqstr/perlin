#pragma once
#include "network/session/ClientLink.hpp"

#include <unordered_set>

namespace perlin::server {
    struct ItemEntity;
    struct Mob;
    struct WorldClock;

    // What the server shows to one client: texts, sounds, blocks, mobs and items.
    class ClientView : public ClientLink {
    public:
        int DimensionId() const {
            return dimension;
        }

        void SendText(uint8_t type, const std::string& source, const std::string& message);
        void SendRaw(const std::string& message);
        void SendTitle(int type, const std::string& text, int fadeIn = 10, int stay = 70, int fadeOut = 20);
        void SendActionBar(const std::string& text);
        uint32_t ShowForm(const std::string& json);
        // False for a form that was not shown, or was answered before.
        bool TakeForm(uint32_t id) {
            return openForms.erase(id) > 0;
        }
        void Transfer(const std::string& host, uint16_t port);
        void ShowCredits();

        void SendTime(int32_t ticks);
        void SendWeather(bool rain, bool thunder);
        void SendGameRule(const std::string& lowerName, bool boolean, int value);
        void SendSpawnPosition(int x, int y, int z, bool world);
        void SendDifficulty(int difficulty);
        void SendBlockUpdate(int x, int y, int z, int32_t networkId, uint32_t layer = 0);
        void SendBlockEvent(int x, int y, int z, int type, int data);
        void SendLevelEvent(int event, double x, double y, double z, int data = 0);
        void PlaySound(const std::string& sound, double x, double y, double z, int extra = -1);
        void PlaySoundTo(const std::string& sound, double x, double y, double z, float volume, float pitch);
        void StopSound(const std::string& sound);
        void SpawnParticle(const std::string& particle, double x, double y, double z);

        void ShowItem(const ItemEntity& item);
        void HideItem(uint64_t id);
        void MoveItem(const ItemEntity& item);
        void TakeItem(uint64_t itemId, uint64_t takerRuntimeId);
        void ShowMob(const Mob& mob);
        static Encoded EncodeMoveMob(const Mob& mob);
        static Encoded EncodeMobMotion(const Mob& mob, uint64_t tick);
        void MoveMob(const Mob& mob);
        void MobData(const Mob& mob);
        void MobHeldItem(const Mob& mob);
        void MobHealth(const Mob& mob);
        void MobMotion(const Mob& mob);
        void MobEvent(uint64_t id, int event, int data);
        void CritAnimation(uint64_t id);
        // The boss bar of an entity: type 0 show, 2 hide, 4 health (progress 0..1).
        void BossBar(uint64_t entity, int type, const std::string& title, float progress);

        // A message to this player's client mods on a mod channel (rides on a script message).
        void SendModChannel(const std::string& channel, const std::string& body);
        uint32_t contentClientRevision = 0;
        bool contentClient = false; // a client mod for content said hello

    protected:
        ClientView(const ServerConfig& config, const WorldClock& clock,
                   std::shared_ptr<Connection> connection, uint64_t runtimeId)
            : ClientLink(config, std::move(connection), runtimeId), clock(clock) {}

        const WorldClock& clock;
        int dimension = 0;

    private:
        uint32_t nextFormId = 1;
        std::unordered_set<uint32_t> openForms;
    };
}
