#pragma once
#include <cstdint>
#include <functional>
#include <string>
#include <string_view>
#include <vector>

namespace perlin::services {
    enum class AccountEdition : uint8_t { Bedrock, Java };

    // The name of the saved sign-in is where an account's edition is stored.
    AccountEdition authFileEdition(std::string_view authPath);

    struct AccountEntry {
        std::string id;
        bool microsoft = false;
        std::string name;
        std::string authFile;
        bool skinKnown = false;
        std::string skin{}, cape{};
        // A local association, never a shared credential or proof of common ownership.
        std::string linkedId{};
        bool signsInTo(AccountEdition edition) const {
            return microsoft && authFileEdition(authFile) == edition;
        }
    };

    class AccountStore {
    public:
        using Forget = std::function<void(const std::string& authPath)>;
        void Load(const std::string& dataDir, bool onlineLogin, const std::string& playerName,
                  Forget forget = {});
        void Save() const;

        std::vector<AccountEntry> Entries() const;
        const AccountEntry* Active() const;
        std::string ActiveId() const {
            const auto* e = Active();
            return e ? e->id : std::string();
        }
        bool SetActive(const std::string& id);
        const AccountEntry* Linked(const AccountEntry& entry) const;
        const AccountEntry* ForEdition(AccountEdition edition) const;
        std::string EditionError(AccountEdition edition) const;
        bool Link(const std::string& first, const std::string& second);
        bool Unlink(const std::string& id);

        const AccountEntry& AddOffline(const std::string& name);
        const AccountEntry& AddMicrosoft(const std::string& gamertag, const std::string& authFile);
        void Rename(const std::string& id, const std::string& name);
        void SetSkin(const std::string& id, const std::string& skin, const std::string& cape);
        void Remove(const std::string& id);

        std::string NewAuthFile(AccountEdition edition) const;
        std::string AuthPath(const AccountEntry& entry) const {
            return dataDir + "/" + entry.authFile;
        }

    private:
        std::string NewId(const char* prefix) const;
        void ForgetAuth(const std::string& authFile) const;
        std::string dataDir;
        Forget forgetAuth;
        std::vector<AccountEntry> entries;
        std::string activeId;
    };
}
