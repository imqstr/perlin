#include "client/systems/blocks/BlockEntities.hpp"
#include "network/java/JavaTextures.hpp"

#include <algorithm>

namespace perlin {
    namespace {
        void ReadFace(const json::Value* node, SignFace& face) {
            if (!node || !node->IsObject())
                return;
            if (const json::Value* t = node->Find("Text"))
                face.text = t->StringOr("");
            if (const json::Value* c = node->Find("SignTextColor"))
                face.color =
                    static_cast<uint32_t>(static_cast<int64_t>(c->NumberOr(-16777216.0))) | 0xFF000000u;
            if (const json::Value* g = node->Find("IgnoreLighting"))
                face.glow = g->NumberOr(0) != 0 || g->BoolOr(false);
        }

        void ReadSherds(const json::Value* list, BlockEntity& be) {
            if (!list || !list->IsArray())
                return;
            // Java lists them from the north, by way of the west and the east, to the south.
            constexpr std::array<size_t, 4> kBedrock{0, 1, 2, 3}, kJava{2, 0, 3, 1};
            const auto& sides = be.id.starts_with("minecraft:") ? kJava : kBedrock;
            size_t side = 0;
            for (const json::Value& sherd : list->ArrayOrEmpty())
                if (side < sides.size())
                    be.sherds[sides[side++]] = sherd.StringOr("");
        }
    }

    void BlockEntityStore::Set(int x, int y, int z, const json::Value& nbt) {
        if (!nbt.IsObject())
            return;
        BlockEntity be;
        be.headTexture = java::HeadProfileTexture(nbt);
        if (const auto* type = nbt.Find("SkullType"))
            be.skullType = static_cast<int>(type->NumberOr(-1));
        if (const auto* facing = nbt.Find("facing"))
            be.facing = static_cast<int>(facing->NumberOr(-1));
        if (const auto* rotation = nbt.Find("Rot"))
            be.rotation = static_cast<float>(static_cast<int>(rotation->NumberOr(0)) & 15) * 22.5f;
        if (const json::Value* id = nbt.Find("id"))
            be.id = id->StringOr("");
        if (const auto* name = nbt.Find("CustomName"))
            be.customName = name->StringOr("");
        if (const json::Value* c = nbt.Find("color"))
            be.color = static_cast<int>(c->NumberOr(-1));
        const json::Value* front = nbt.Find("FrontText");
        if (front)
            ReadFace(front, be.front);
        else if (const json::Value* t = nbt.Find("Text")) {
            be.front.text = t->StringOr("");
            if (const json::Value* c = nbt.Find("SignTextColor"))
                be.front.color =
                    static_cast<uint32_t>(static_cast<int64_t>(c->NumberOr(-16777216.0))) | 0xFF000000u;
            if (const json::Value* g = nbt.Find("IgnoreLighting"))
                be.front.glow = g->NumberOr(0) != 0 || g->BoolOr(false);
        }
        ReadFace(nbt.Find("BackText"), be.back);
        if (const json::Value* r = nbt.Find("Rotation"))
            be.rotation = static_cast<float>(r->NumberOr(0.0));
        if (const json::Value* b = nbt.Find("Base"))
            be.base = static_cast<int>(b->NumberOr(-1));
        if (const json::Value* t = nbt.Find("Type"))
            be.bannerType = static_cast<int>(t->NumberOr(0));
        if (const json::Value* list = nbt.Find("Patterns"); list && list->IsArray())
            for (const json::Value& p : list->ArrayOrEmpty()) {
                if (!p.IsObject())
                    continue;
                const json::Value* code = p.Find("Pattern");
                const json::Value* col = p.Find("Color");
                if (code && be.patterns.size() < 16)
                    be.patterns.emplace_back(code->StringOr(""),
                                             col ? static_cast<int>(col->NumberOr(0)) : 0);
            }
        ReadSherds(nbt.Find("sherds"), be);
        const json::Value* px = nbt.Find("pairx");
        const json::Value* pz = nbt.Find("pairz");
        if (px && pz) {
            be.paired = true;
            be.pairX = static_cast<int>(px->NumberOr(0));
            be.pairZ = static_cast<int>(pz->NumberOr(0));
        }
        if (const json::Value* w = nbt.Find("IsWaxed"))
            be.waxed = w->NumberOr(0) != 0 || w->BoolOr(false);
        be.nbt = nbt.Dump();
        if (be.nbt.size() > 65536)
            be.nbt.clear();
        std::lock_guard lock(mutex);
        const uint64_t key = Key(x, y, z);
        chunks[ChunkOf(key)][key] = std::move(be);
    }

    const BlockEntity* BlockEntityStore::Find(uint64_t key) const {
        const auto chunk = chunks.find(ChunkOf(key));
        if (chunk == chunks.end())
            return nullptr;
        const auto it = chunk->second.find(key);
        return it == chunk->second.end() ? nullptr : &it->second;
    }

    bool BlockEntityStore::ReadChangedNbt(int x, int y, int z, std::string& snapshot) const {
        std::lock_guard lock(mutex);
        const BlockEntity* entity = Find(Key(x, y, z));
        const std::string_view nbt = entity ? std::string_view(entity->nbt) : std::string_view{};
        if (nbt == snapshot)
            return false;
        snapshot = nbt;
        return true;
    }

    bool BlockEntityStore::Get(int x, int y, int z, BlockEntity& out) const {
        std::lock_guard lock(mutex);
        const BlockEntity* entity = Find(Key(x, y, z));
        if (!entity)
            return false;
        out = *entity;
        return true;
    }

    void BlockEntityStore::Remove(int x, int y, int z) {
        std::lock_guard lock(mutex);
        const uint64_t key = Key(x, y, z);
        if (const auto chunk = chunks.find(ChunkOf(key)); chunk != chunks.end())
            chunk->second.erase(key);
        lids.erase(key);
    }

    void BlockEntityStore::RemoveChunk(int cx, int cz) {
        std::lock_guard lock(mutex);
        const ChunkPos chunk{cx, cz};
        chunks.erase(chunk);
        std::erase_if(lids, [&](const auto& e) {
            return ChunkOf(e.first) == chunk;
        });
    }

    void BlockEntityStore::Clear() {
        std::lock_guard lock(mutex);
        chunks.clear();
        lids.clear();
    }

    void BlockEntityStore::SetLidOpen(int x, int y, int z, bool open) {
        std::lock_guard lock(mutex);
        if (open)
            lids[Key(x, y, z)].open = true;
        else if (const auto it = lids.find(Key(x, y, z)); it != lids.end())
            it->second.open = false;
    }

    std::vector<BlockEntityStore::LidPlace> BlockEntityStore::OpenLids() const {
        std::vector<LidPlace> places;
        std::lock_guard lock(mutex);
        places.reserve(lids.size());
        for (const auto& [key, lid] : lids) {
            const BlockEntity* entity = Find(key);
            places.push_back({Cell(key), entity ? entity->facing : -1});
        }
        return places;
    }

    physics::Lid BlockEntityStore::TickLid(const std::array<int, 3>& cell, float step) {
        const auto [x, y, z] = cell;
        std::lock_guard lock(mutex);
        const auto it = lids.find(Key(x, y, z));
        if (it == lids.end())
            return {};
        it->second.tick(step);
        const physics::Lid lid = it->second;
        if (!lid.open && lid.closed())
            lids.erase(it);
        return lid;
    }

    void BlockEntityStore::ForgetLid(const std::array<int, 3>& cell) {
        std::lock_guard lock(mutex);
        lids.erase(Key(cell[0], cell[1], cell[2]));
    }

    float BlockEntityStore::LidProgress(int x, int y, int z, float partialTick) const {
        std::lock_guard lock(mutex);
        const auto it = lids.find(Key(x, y, z));
        return it == lids.end() ? 0.0f : it->second.at(partialTick);
    }

    void BlockEntityStore::TakeFrom(BlockEntityStore& other) {
        if (&other == this)
            return;
        std::scoped_lock lock(mutex, other.mutex);
        chunks = std::move(other.chunks);
        other.chunks.clear();
        lids = std::move(other.lids);
        other.lids.clear();
    }

    size_t BlockEntityStore::Size() const {
        std::lock_guard lock(mutex);
        size_t count = 0;
        for (const auto& [pos, entities] : chunks)
            count += entities.size();
        return count;
    }
}
