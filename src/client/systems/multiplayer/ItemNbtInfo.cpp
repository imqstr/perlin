#include "client/systems/multiplayer/ItemNbtInfo.hpp"
#include "client/systems/multiplayer/ItemDamage.hpp"

#include "util/NbtLE.hpp"

#include <cstring>

namespace perlin {
    namespace {
        constexpr int kMaxPayloadDepth = 32;
        constexpr int kMaxEnchantments = 64;
        constexpr int kMaxActiveEnchantmentId = 41;
        constexpr int kMaxLoreLines = 64;
        constexpr int kMaxStoredPages = 1024;
        constexpr int kMaxStoredItems = 64;
        constexpr uint8_t kLockInSlot = 1;

        struct Reader {
            const std::vector<uint8_t>& bytes;
            size_t offset = 0;
            bool network = false;
            bool fail = false;

            void Fail() {
                fail = true;
            }

            uint8_t U8() {
                if (offset >= bytes.size()) {
                    fail = true;
                    return 0;
                }
                return bytes[offset++];
            }
            uint64_t Var(int maxBytes) {
                uint64_t value = 0;
                for (int i = 0; i < maxBytes; i++) {
                    const uint8_t byte = U8();
                    value |= static_cast<uint64_t>(byte & 0x7f) << (7 * i);
                    if (!(byte & 0x80))
                        return value;
                    if (fail)
                        return 0;
                }
                fail = true;
                return 0;
            }
            int16_t I16() {
                if (offset + 2 > bytes.size()) {
                    fail = true;
                    return 0;
                }
                int16_t value;
                std::memcpy(&value, &bytes[offset], 2);
                offset += 2;
                return value;
            }
            int32_t I32() {
                if (network) {
                    const uint32_t encoded = static_cast<uint32_t>(Var(5));
                    return static_cast<int32_t>((encoded >> 1) ^ (~(encoded & 1) + 1));
                }
                if (offset + 4 > bytes.size()) {
                    fail = true;
                    return 0;
                }
                int32_t value;
                std::memcpy(&value, &bytes[offset], 4);
                offset += 4;
                return value;
            }
            int64_t I64() {
                if (network) {
                    const uint64_t value = Var(10);
                    return static_cast<int64_t>((value >> 1) ^ (uint64_t{0} - (value & 1)));
                }
                if (offset + 8 > bytes.size()) {
                    fail = true;
                    return 0;
                }
                int64_t value;
                std::memcpy(&value, &bytes[offset], 8);
                offset += 8;
                return value;
            }
            void Skip(size_t length) {
                if (offset + length > bytes.size()) {
                    fail = true;
                    return;
                }
                offset += length;
            }
            void SkipLong() {
                if (network)
                    Var(10);
                else
                    Skip(8);
            }

            std::string Str() {
                const size_t length = network ? static_cast<size_t>(Var(5)) : static_cast<uint16_t>(I16());
                if (fail || offset + length > bytes.size()) {
                    fail = true;
                    return {};
                }
                std::string text(reinterpret_cast<const char*>(bytes.data() + offset), length);
                offset += length;
                return text;
            }
        };

        struct ItemNbtWalker {
            Reader reader;
            ItemNbtInfo info;
            int depth = 0;
            bool readBook = false;

            void SkipPayload(uint8_t type) {
                if (reader.fail || depth > kMaxPayloadDepth)
                    return reader.Fail();
                switch (type) {
                case nbtle::Byte:
                    reader.Skip(1);
                    break;
                case nbtle::Short:
                    reader.Skip(2);
                    break;
                case nbtle::Int:
                    reader.I32();
                    break;
                case nbtle::Long:
                    reader.SkipLong();
                    break;
                case nbtle::Float:
                    reader.Skip(4);
                    break;
                case nbtle::Double:
                    reader.Skip(8);
                    break;
                case nbtle::ByteArray: {
                    const int32_t count = reader.I32();
                    if (count < 0)
                        return reader.Fail();
                    reader.Skip(static_cast<size_t>(count));
                    break;
                }
                case nbtle::String:
                    reader.Str();
                    break;
                case nbtle::List: {
                    const uint8_t elementType = reader.U8();
                    const int32_t count = reader.I32();
                    if (count < 0)
                        return reader.Fail();
                    depth++;
                    for (int32_t i = 0; i < count && !reader.fail; i++)
                        SkipPayload(elementType);
                    depth--;
                    break;
                }
                case nbtle::Compound: {
                    depth++;
                    while (!reader.fail) {
                        const uint8_t type = reader.U8();
                        if (type == nbtle::End)
                            break;
                        reader.Str();
                        SkipPayload(type);
                    }
                    depth--;
                    break;
                }
                case nbtle::IntArray: {
                    const int32_t count = reader.I32();
                    if (count < 0)
                        return reader.Fail();
                    for (int32_t i = 0; i < count && !reader.fail; i++)
                        reader.I32();
                    break;
                }
                case nbtle::LongArray: {
                    const int32_t count = reader.I32();
                    if (count < 0)
                        return reader.Fail();
                    for (int32_t i = 0; i < count && !reader.fail; i++)
                        reader.SkipLong();
                    break;
                }
                default:
                    reader.fail = true;
                    break;
                }
            }

            void Enchants(bool active) {
                const uint8_t type = reader.U8();
                const int32_t count = reader.I32();
                if (type != nbtle::Compound || count < 0 || count > kMaxEnchantments)
                    return reader.Fail();
                for (int32_t i = 0; i < count && !reader.fail; i++) {
                    int id = -1;
                    int level = 0;
                    bool hasId = false;
                    while (!reader.fail) {
                        const uint8_t fieldType = reader.U8();
                        if (fieldType == nbtle::End)
                            break;
                        const std::string name = reader.Str();
                        if (fieldType == nbtle::Short && name == "id") {
                            id = reader.I16();
                            hasId = true;
                        } else if (fieldType == nbtle::Short && name == "lvl")
                            level = reader.I16();
                        else
                            SkipPayload(fieldType);
                    }
                    if (id >= 0)
                        info.enchants.emplace_back(id, level);
                    if (active) {
                        // ItemEnchants::_fromList narrows its ShortTag id to
                        // an unsigned byte and ignores ids outside its table.
                        const int nativeId = hasId ? static_cast<uint8_t>(id) : 0;
                        if (nativeId <= kMaxActiveEnchantmentId)
                            info.activeEnchants.emplace_back(nativeId, level);
                    }
                }
            }

            void Display() {
                while (!reader.fail) {
                    const uint8_t type = reader.U8();
                    if (type == nbtle::End)
                        break;
                    const std::string name = reader.Str();
                    if (type == nbtle::String && name == "Name")
                        info.customName = reader.Str();
                    else if (type == nbtle::List && name == "Lore") {
                        const uint8_t elementType = reader.U8();
                        const int32_t count = reader.I32();
                        if (count < 0 || count > kMaxLoreLines)
                            return reader.Fail();
                        for (int32_t i = 0; i < count && !reader.fail; i++) {
                            if (elementType == nbtle::String)
                                info.lore.push_back(reader.Str());
                            else
                                SkipPayload(elementType);
                        }
                    } else
                        SkipPayload(type);
                }
            }

            void ChargedItem() {
                info.chargedItemName.clear();
                info.chargedItemCount = 0;
                ++depth;
                while (!reader.fail) {
                    const uint8_t type = reader.U8();
                    if (type == nbtle::End)
                        break;
                    const std::string name = reader.Str();
                    if (name == "Name") {
                        info.chargedItemName.clear();
                        if (type == nbtle::String)
                            info.chargedItemName = reader.Str();
                        else
                            SkipPayload(type);
                    } else if (name == "Count") {
                        info.chargedItemCount = 0;
                        if (type == nbtle::Byte)
                            info.chargedItemCount = reader.U8();
                        else
                            SkipPayload(type);
                    } else {
                        SkipPayload(type);
                    }
                }
                --depth;
            }

            // Calls field(type, name) for each tag. It reads the tag or returns false to skip it.
            template <class Field> void Tags(Field field) {
                ++depth;
                while (!reader.fail) {
                    const uint8_t type = reader.U8();
                    if (type == nbtle::End)
                        break;
                    const std::string name = reader.Str();
                    if (!field(type, name))
                        SkipPayload(type);
                }
                --depth;
            }

            void StoredItems() {
                const uint8_t type = reader.U8();
                const int32_t count = reader.I32();
                if (count < 0 || count > kMaxStoredItems || (type != nbtle::Compound && count > 0))
                    return reader.Fail();
                for (int32_t i = 0; i < count && !reader.fail; ++i) {
                    StoredItem item;
                    const auto display = [&](uint8_t type, const std::string& name) {
                        if (type != nbtle::String || name != "Name")
                            return false;
                        item.customName = reader.Str();
                        return true;
                    };
                    const auto extra = [&](uint8_t type, const std::string& name) {
                        if (type != nbtle::Compound || name != "display")
                            return false;
                        Tags(display);
                        return true;
                    };
                    Tags([&](uint8_t type, const std::string& name) {
                        if (type == nbtle::String && name == "Name")
                            item.name = reader.Str();
                        else if (type == nbtle::Byte && name == "Count")
                            item.count = reader.U8();
                        else if (type == nbtle::Short && name == "Damage")
                            item.aux = reader.I16();
                        else if (type == nbtle::Compound && name == "tag")
                            Tags(extra);
                        else
                            return false;
                        return true;
                    });
                    if (!item.name.empty() && item.count > 0)
                        info.contents.push_back(std::move(item));
                }
            }

            void BookPages() {
                const uint8_t type = reader.U8();
                const int32_t count = reader.I32();
                if (count < 0 || count > kMaxStoredPages ||
                    (type != nbtle::Compound && type != nbtle::String &&
                     !(type == nbtle::End && count == 0))) {
                    reader.fail = true;
                    return;
                }
                for (int32_t i = 0; i < count && !reader.fail; ++i) {
                    book::Page page;
                    if (type == nbtle::String)
                        page.text = reader.Str();
                    else {
                        while (!reader.fail) {
                            const auto tag = reader.U8();
                            if (tag == nbtle::End)
                                break;
                            const auto name = reader.Str();
                            if (tag == nbtle::String && name == "text")
                                page.text = reader.Str();
                            else if (tag == nbtle::String && name == "photoName")
                                page.photo = reader.Str();
                            else
                                SkipPayload(tag);
                        }
                    }
                    info.bookPages.push_back(std::move(page));
                }
            }

            bool Run() {
                if (reader.U8() != nbtle::Compound)
                    return false;
                reader.Str();
                while (!reader.fail) {
                    const uint8_t type = reader.U8();
                    if (type == nbtle::End)
                        break;
                    const std::string name = reader.Str();
                    info.tagCount++;
                    if (type == nbtle::Short && name == "Damage") {
                        info.hasDamage = true;
                        info.damageTagType = type;
                        info.damage = reader.I16();
                    } else if (type == nbtle::Int && name == "Damage") {
                        info.hasDamage = true;
                        info.damageTagType = type;
                        info.damage = reader.I32();
                    } else if (type == nbtle::Byte && name == "minecraft:item_lock") {
                        info.lockedInSlot = reader.U8() == kLockInSlot;
                    } else if (type == nbtle::Int && name == "customColor") {
                        info.color = reader.I32();
                        info.hasColor = true;
                    } else if (type == nbtle::Long && name == "map_uuid") {
                        info.mapId = reader.I64();
                    } else if (type == nbtle::List && (name == "ench" || name == "StoredEnchantments"))
                        Enchants(name == "ench");
                    else if (type == nbtle::List && name == "Items")
                        StoredItems();
                    else if (readBook && type == nbtle::List && name == "pages")
                        BookPages();
                    else if (readBook && type == nbtle::String && name == "title")
                        info.bookTitle = reader.Str();
                    else if (readBook && type == nbtle::String && name == "author")
                        info.bookAuthor = reader.Str();
                    else if (type == nbtle::Compound && name == "display")
                        Display();
                    else if (type == nbtle::Compound && name == "chargedItem")
                        ChargedItem();
                    else
                        SkipPayload(type);
                }
                // The item codec supplies exactly one NBT root. Requiring its
                // full extent also prevents a malformed little-endian root
                // from looking like an empty network-NBT root on fallback.
                return !reader.fail && reader.offset == reader.bytes.size();
            }
        };

        bool Attempt(const std::vector<uint8_t>& bytes, bool network, ItemNbtInfo& out, bool readBook) {
            ItemNbtWalker walk{Reader{bytes, 0, network, false}, {}, 0, readBook};
            if (!walk.Run())
                return false;
            walk.info.ok = true;
            out = std::move(walk.info);
            return true;
        }
    }

    ItemNbtInfo ParseItemNbt(const std::vector<uint8_t>& bytes, bool readBook) {
        ItemNbtInfo out;
        if (!Attempt(bytes, false, out, readBook))
            Attempt(bytes, true, out, readBook);
        return out;
    }

    CrossbowState ItemNbtInfo::Crossbow(bool registeredProjectile) const {
        CrossbowState state;
        constexpr int kQuickCharge = 35;
        for (const auto& [id, level] : activeEnchants) {
            if (id == kQuickCharge) {
                state.quickCharge = level;
                break;
            }
        }
        if (registeredProjectile && chargedItemCount > 0 && !chargedItemName.empty() &&
            chargedItemName != "minecraft:air")
            state.projectile = chargedItemName == "minecraft:firework_rocket"
                                   ? CrossbowState::Projectile::Rocket
                                   : CrossbowState::Projectile::Arrow;
        return state;
    }

    bool SetItemNbtDamage(std::vector<uint8_t>& bytes, int16_t damage) {
        static const std::vector<uint8_t> emptyCompound{nbtle::Compound, 0, 0, nbtle::End};
        const auto& source = bytes.empty() ? emptyCompound : bytes;
        ItemNbtWalker walk{Reader{source, 0, false, false}, {}, 0};
        if (walk.reader.U8() != nbtle::Compound)
            return false;
        walk.reader.Str();
        if (walk.reader.fail)
            return false;

        std::vector<uint8_t> result(source.begin(), source.begin() + walk.reader.offset);
        const auto appendDamage = [&] {
            static constexpr uint8_t name[]{nbtle::Int, 6, 0, 'D', 'a', 'm', 'a', 'g', 'e'};
            result.insert(result.end(), std::begin(name), std::end(name));
            const uint32_t value = static_cast<uint32_t>(static_cast<int32_t>(damage));
            for (unsigned shift = 0; shift < 32; shift += 8)
                result.push_back(static_cast<uint8_t>(value >> shift));
        };
        bool replaced = false;
        while (!walk.reader.fail) {
            const size_t start = walk.reader.offset;
            const uint8_t type = walk.reader.U8();
            if (walk.reader.fail)
                return false;
            if (type == nbtle::End) {
                if (walk.reader.offset != source.size())
                    return false;
                if (!replaced)
                    appendDamage();
                result.push_back(nbtle::End);
                bytes = std::move(result);
                return true;
            }
            const std::string name = walk.reader.Str();
            walk.SkipPayload(type);
            if (walk.reader.fail)
                return false;
            if (name == "Damage") {
                if (!replaced)
                    appendDamage();
                replaced = true;
            } else {
                result.insert(result.end(), source.begin() + start, source.begin() + walk.reader.offset);
            }
        }
        return false;
    }

    bool SetItemDamage(proto::ItemV4& item, int16_t damage) {
        if (item.networkId == 0 || item.count == 0)
            return false;
        const auto update = [&](auto& extra) {
            std::vector<uint8_t> bytes = extra.nbt ? extra.nbt->nbt.bytes : std::vector<uint8_t>{};
            if (!SetItemNbtDamage(bytes, damage))
                return false;
            if (!extra.nbt) {
                extra.nbt.emplace();
                extra.nbt->version = 1;
            }
            extra.nbt->nbt.bytes = std::move(bytes);
            extra.hasNbt = decltype(extra.hasNbt)::True;
            return true;
        };
        if (auto* extra = std::get_if<proto::ItemExtraDataWithBlockingTick>(&item.extra))
            return update(*extra);
        if (auto* extra = std::get_if<proto::ItemExtraDataWithoutBlockingTick>(&item.extra))
            return update(*extra);
        if (item.networkId == net::context::ShieldItemID()) {
            proto::ItemExtraDataWithBlockingTick extra;
            if (!update(extra))
                return false;
            item.extra = std::move(extra);
        } else {
            proto::ItemExtraDataWithoutBlockingTick extra;
            if (!update(extra))
                return false;
            item.extra = std::move(extra);
        }
        return true;
    }
}
