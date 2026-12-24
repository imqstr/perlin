#include "world/level/lighting/LightStore.hpp"

#include "world/level/lighting/LightRegistry.hpp"

#include <algorithm>
#include <bit>
#include <cstring>
#include <span>
#include <utility>

namespace perlin {
    namespace {
        constexpr int kTopY = kMinY + kHeight - 1;
        constexpr int kColumns = 9 * 16 * 16;
        constexpr int kSectionsPer = Chunk::SECTION_COUNT;
        constexpr int kCentre = 4; // of the 3x3 chunks

        constexpr uint16_t kResolved = 0x8000, kShaped = 0x1000;
        constexpr int16_t kUnknown = -1;
        constexpr size_t kMaxEdits = 256;
        constexpr std::array<uint8_t, kCells> kOneBlock{};

        inline int CellOf(int lx, int y, int lz) {
            return (((y & 15) << 4) + (lz & 15)) * 16 + (lx & 15);
        }
        inline int SectionOf(int y) {
            return (y - kMinY) >> 4;
        }

        // A cell of the 3x3 chunks around the one being lit.
        struct Node {
            int slot, section, cell;

            int Row() const {
                return section * 16 + (cell >> 8);
            }
            static constexpr int kStride[6] = {-256, 256, -16, 16, -1, 1};
            static constexpr int kMask[6] = {0xF00, 0xF00, 0x0F0, 0x0F0, 0x00F, 0x00F};
            static constexpr int kLast[6] = {0, 0xF00, 0, 0x0F0, 0, 0x00F};
            bool LeavesSection(int dir) const {
                return (cell & kMask[dir]) == kLast[dir];
            }
            // One block on; false at the edge. ChunkLighting's face codes: 0 down, 1 up, 2 -z, 3 +z, 4 -x, 5 +x.
            bool Step(int dir) {
                const int mask = kMask[dir];
                const bool up = dir & 1;
                if (!LeavesSection(dir)) {
                    cell += kStride[dir];
                    return true;
                }
                cell ^= mask;
                if (dir < 2) {
                    section += up ? 1 : -1;
                    return section >= 0 && section < kSectionsPer;
                }
                if (dir < 4) {
                    slot += up ? 3 : -3;
                    return slot >= 0 && slot < 9;
                }
                const bool edge = slot % 3 == (up ? 2 : 0);
                slot += up ? 1 : -1;
                return !edge;
            }
        };
        constexpr int kNodeBits = 21;
        inline uint32_t Pack(const Node& node) {
            return static_cast<uint32_t>(node.slot << 17 | node.section << 12 | node.cell);
        }
        inline Node Unpack(uint32_t packed) {
            return {static_cast<int>(packed >> 17) & 15, static_cast<int>(packed >> 12) & 31,
                    static_cast<int>(packed & 0xFFF)};
        }
        constexpr std::array<int, 6> kSteps{4, 5, 2, 3, 0, 1};

        // The chunks next to the centre at -x, +x, -z and +z. In a layer, cell i of the border on that
        // side is at inside, and the one it touches at outside.
        struct Side {
            int slot, inside, outside, stride;
        };
        constexpr std::array<Side, 4> kSides{
            {{3, 0, 15, 16}, {5, 15, 0, 16}, {1, 0, 240, 1}, {7, 240, 0, 1}}};

        // Light kept as one byte per cell: sky in the high nibble, block light in the low one.
        inline int Channel(uint8_t packed, int channel) {
            return channel == 0 ? packed >> 4 : packed & 15;
        }
        inline uint8_t WithChannel(uint8_t packed, int channel, int value) {
            return channel == 0 ? static_cast<uint8_t>((packed & 0x0F) | (value << 4))
                                : static_cast<uint8_t>((packed & 0xF0) | value);
        }
    }

    void LightStore::Column::Set(int section, int cell, uint8_t value) {
        auto& slot = cells[static_cast<size_t>(section)];
        if (!slot) {
            if (value == uniform[static_cast<size_t>(section)])
                return;
            slot.reset(new Cells);
            slot->fill(uniform[static_cast<size_t>(section)]);
        }
        if ((*slot)[static_cast<size_t>(cell)] == value)
            return;
        if (slot.use_count() != 1)
            slot.reset(new Cells(*slot));
        (*slot)[static_cast<size_t>(cell)] = value;
        dirtySections |= uint32_t(1) << section;
    }

    void LightStore::Column::Compact(SharedSections& latest) {
        const uint32_t dirty = dirtySections;
        dirtySections = 0;
        for (int s = 0; s < kSections; s++) {
            if (!(dirty & (uint32_t(1) << s)))
                continue;
            auto& slot = cells[static_cast<size_t>(s)];
            if (!slot)
                continue;
            if (std::memcmp(slot->data(), slot->data() + 1, kCells - 1) == 0) {
                uniform[static_cast<size_t>(s)] = slot->front();
                slot.reset();
                continue;
            }
            auto& last = latest[static_cast<size_t>(s)];
            const auto other = last.lock();
            if (other && *other == *slot)
                slot = other;
            else
                last = slot;
        }
    }

    bool LightStore::Column::SameBorder(const Column& other) const {
        for (int s = 0; s < kSections; s++) {
            const auto section = static_cast<size_t>(s);
            if (cells[section] == other.cells[section] &&
                (cells[section] || uniform[section] == other.uniform[section]))
                continue;
            for (int y = 0; y < 16; y++)
                for (int i = 0; i < 16; i++)
                    for (const int cell :
                         {CellOf(0, y, i), CellOf(15, y, i), CellOf(i, y, 0), CellOf(i, y, 15)})
                        if (Get(s, cell) != other.Get(s, cell))
                            return false;
        }
        return true;
    }

    // Scratch for one update: the 3x3 chunks around the one being lit, what light meets in their sections
    // (looked up on first use), and the sky that falls straight down each column (worked out on first use).
    struct LightStore::Work {
        const Chunk* chunk[9] = {};
        Column* col[9] = {};
        bool present[9] = {};

        struct Section {
            // The palette of the section, or the cells themselves where it has none.
            const uint16_t* blocks = nullptr;
            const uint8_t* indices = nullptr;
            std::array<uint8_t, 256> opacities;
            uint16_t uniform = 0;
            int palette = 0;
            bool clear = false; // nothing in it stops or bends light
            bool shaped = false;
            bool emits = false;
        };
        std::vector<Section> sections = std::vector<Section>(9 * kSectionsPer);
        std::array<uint8_t, 9 * kSectionsPer> built{};
        std::array<int16_t, 9> clearFrom{}; // every row from this one up is clear

        std::unique_ptr<uint8_t[]> columnSky =
            std::make_unique_for_overwrite<uint8_t[]>(static_cast<size_t>(kColumns) * kHeight);
        std::array<int16_t, kColumns> columnTop{}; // highest row where the falling sky is below 15
        std::array<int16_t, kColumns> columnLit{}; // lowest row where it is above 1
        std::array<uint8_t, kColumns> columnKnown{};

        std::vector<uint32_t> edits; // see EditAt
        std::vector<uint32_t> increase, decrease;
        std::array<std::vector<uint32_t>, kMaxLight + 1> byLevel;
    };

    LightStore::LightStore(const LightRegistry& registry)
        : props(65536, 0), registry(registry), work(std::make_unique<Work>()) {}
    LightStore::~LightStore() = default;

    LightStore& LightStore::For(Level& level, const LightRegistry& registry) {
        // Readers holding the level lock shared can get here together: create the store once.
        std::lock_guard lock(creation);
        if (!level.lightCache)
            level.lightCache = std::make_shared<LightStore>(registry);
        return *static_cast<LightStore*>(level.lightCache.get());
    }

    LightStore* LightStore::TryExisting(const Level& level) {
        std::unique_lock lock(creation, std::try_to_lock);
        return lock.owns_lock() ? static_cast<LightStore*>(level.lightCache.get()) : nullptr;
    }

    size_t LightStore::Bytes() const {
        size_t bytes = columns.size() * sizeof(Column);
        for (const auto& [pos, c] : columns)
            for (const auto& s : c.cells)
                if (s)
                    bytes += 4096;
        return bytes;
    }

    bool LightStore::Prepare(const ChunkMap& chunks, const ChunkPos& pos, bool selfPresent,
                             const Chunk* self) {
        Work& w = *work;
        bool complete = true;
        for (int dz = 0; dz < 3; dz++)
            for (int dx = 0; dx < 3; dx++) {
                const int i = dz * 3 + dx;
                const ChunkPos p{pos.x + dx - 1, pos.z + dz - 1};
                w.chunk[i] = nullptr;
                w.col[i] = nullptr;
                w.present[i] = false;
                if (i == 4) {
                    if (selfPresent) {
                        w.chunk[i] = self;
                        w.col[i] = &columns[p];
                        w.present[i] = true;
                    }
                    continue;
                }
                // A neighbour takes part once it is lit itself. Until then it is as if it were not there (as a
                // missing chunk is in the window), and it pulls this chunk's light in when it is lit.
                const auto lit = columns.find(p);
                const auto it = chunks.find(p);
                if (lit == columns.end())
                    continue;
                if (it == chunks.end() || lit->second.version != it->second.version) {
                    lit->second.missedUpdate = true;
                    complete = false;
                    continue;
                }
                w.chunk[i] = &it->second;
                w.col[i] = &lit->second;
                w.present[i] = true;
            }
        w.built.fill(0);
        w.clearFrom.fill(kUnknown);
        w.columnKnown.fill(0);
        w.increase.clear();
        w.decrease.clear();
        return complete;
    }

    bool LightStore::MissedUpdateNear(const ChunkPos& pos) const {
        for (int dz = -2; dz <= 2; dz++)
            for (int dx = -2; dx <= 2; dx++) {
                const auto lit = columns.find({pos.x + dx, pos.z + dz});
                if (lit != columns.end() && lit->second.missedUpdate)
                    return true;
            }
        return false;
    }

    namespace {
        // An edited cell of the chunk. In order, column after column and each from the top.
        constexpr uint32_t EditAt(int xz, int row) {
            return static_cast<uint32_t>(xz << 9 | (kHeight - 1 - row));
        }
        constexpr int ColumnOf(uint32_t edit) {
            return static_cast<int>(edit >> 9);
        }
        constexpr int RowOf(uint32_t edit) {
            return kHeight - 1 - static_cast<int>(edit & 511);
        }

        // visit(cell, old block, new block) for the cells that differ, until it returns false.
        template <class Visit>
        bool VisitChanges(const ChunkSection* from, const ChunkSection* to, Visit&& visit) {
            static const ChunkSection air;
            const SectionBlocks& before = from ? *from : air;
            const SectionBlocks& after = to ? *to : air;
            if (from == to || (before.Uniform() && after.Uniform() && before.uniform == after.uniform))
                return true;
            const uint8_t* was = before.blocks.Indices();
            const uint8_t* is = after.blocks.Indices();
            const auto &one = before.blocks.Palette(), &other = after.blocks.Palette();
            const bool sameIndices =
                was && is &&
                std::equal(one.begin(), one.begin() + std::min(one.size(), other.size()), other.begin());
            for (int row = 0; row < kCells; row += 16) {
                if (sameIndices && std::memcmp(was + row, is + row, 16) == 0)
                    continue;
                for (int cell = row; cell < row + 16; cell++)
                    if (before.Block(cell) != after.Block(cell) &&
                        !visit(cell, before.Block(cell), after.Block(cell)))
                        return false;
            }
            return true;
        }

        // Everything the propagation reads and writes, over the prepared scratch.
        template <class Work> class Access {
        public:
            using Section = typename Work::Section;
            Access(Work& w, std::vector<uint16_t>& props, std::vector<uint16_t>& seen,
                   const LightRegistry& registry)
                : w(w), props(props), seen(seen), registry(registry) {}

            uint16_t Resolve(uint16_t id) {
                uint16_t& p = props[id];
                if (p & kResolved)
                    return p;
                seen.push_back(id);
                p = kResolved;
                if (id != 0) {
                    const BlockLightProps lp = registry.Resolve(id);
                    p |= static_cast<uint16_t>(lp.opacity | (lp.emission << 8));
                    if (lp.opacity < kMaxLight && registry.Occlusion(id))
                        p |= kShaped;
                }
                return p;
            }

            Section& SectionAt(int slot, int s) {
                const size_t si = static_cast<size_t>(slot) * kSectionsPer + static_cast<size_t>(s);
                Section& sec = w.sections[si];
                if (!w.built[si]) {
                    w.built[si] = 1;
                    Build(sec, *w.chunk[slot], s);
                }
                return sec;
            }

            void Build(Section& sec, const Chunk& chunk, int s) {
                uint16_t all = 0;
                const ChunkSection* stored = chunk.Section(s);
                const bool mixed = stored && !stored->Uniform();
                if (!mixed || stored->blocks.Indices()) {
                    sec.uniform = stored ? stored->uniform : 0;
                    sec.indices = mixed ? stored->blocks.Indices() : kOneBlock.data();
                    sec.blocks = mixed ? stored->blocks.Palette().data() : &sec.uniform;
                    sec.palette = mixed ? static_cast<int>(stored->blocks.Palette().size()) : 1;
                    for (int i = 0; i < sec.palette; i++) {
                        const uint16_t p = Resolve(sec.blocks[i]);
                        sec.opacities[static_cast<size_t>(i)] = static_cast<uint8_t>(p);
                        all |= p;
                    }
                } else {
                    sec.indices = nullptr;
                    sec.blocks = stored->blocks.Plain();
                    uint16_t last = sec.blocks[0];
                    all = Resolve(last);
                    for (int i = 1; i < kCells; i++)
                        if (sec.blocks[i] != last) {
                            last = sec.blocks[i];
                            all |= Resolve(last);
                        }
                }
                sec.clear = (all & (0xFF | kShaped)) == 0;
                sec.shaped = (all & kShaped) != 0;
                sec.emits = ((all >> 8) & 15) != 0;
            }

            static uint16_t Id(const Section& sec, int cell) {
                return sec.blocks[sec.indices ? sec.indices[cell] : cell];
            }
            int Opacity(const Section& sec, int cell) const {
                return sec.indices ? sec.opacities[sec.indices[cell]]
                                   : static_cast<uint8_t>(props[sec.blocks[cell]]);
            }
            int Emission(const Section& sec, int cell) const {
                return (props[Id(sec, cell)] >> 8) & 15;
            }
            const FaceOcclusion* ShapeOf(uint16_t id) const {
                return props[id] & kShaped ? registry.Occlusion(id) : nullptr;
            }
            const FaceOcclusion* Shape(const Section& sec, int cell) const {
                return ShapeOf(Id(sec, cell));
            }

            // As ChunkLighting's Occluded: light passing from one cell into the next through a face both shapes cover.
            bool Occluded(const Section& from, int fromCell, const Section& to, int toCell, int dir) const {
                if (!from.shaped && !to.shaped)
                    return false;
                const FaceOcclusion* a = Shape(from, fromCell);
                const FaceOcclusion* b = Shape(to, toCell);
                return (a || b) && FaceOcclusion::Occludes(a, dir, b);
            }

            uint8_t Get(const Node& n) const {
                return w.col[n.slot]->Get(n.section, n.cell);
            }
            void Set(const Node& n, uint8_t value) {
                w.col[n.slot]->Set(n.section, n.cell, value);
            }

            int ClearFrom(int slot) {
                int16_t& from = w.clearFrom[slot];
                if (from != kUnknown)
                    return from;
                from = kHeight;
                while (from > 0 && SectionAt(slot, from / 16 - 1).clear)
                    from -= 16;
                if (from == 0)
                    return from;
                const Section& sec = SectionAt(slot, from / 16 - 1);
                for (int layer = 15; sec.indices && layer >= 0; layer--, from--) {
                    const uint8_t* cells = sec.indices + layer * 256;
                    if ((props[sec.blocks[*cells]] & (0xFF | kShaped)) != 0 ||
                        std::memcmp(cells, cells + 1, 255) != 0)
                        break;
                }
                return from;
            }

            // The sky falling straight down a column, as ChunkLighting's first pass: 15 from the top, less each
            // cell's opacity, gone at an opaque cell or a shape that closes the face below. xz is z * 16 + x.
            const uint8_t* ColumnSky(int slot, int xz) {
                const int c = slot * 256 + xz;
                uint8_t* sky = &w.columnSky[static_cast<size_t>(c) * kHeight];
                if (w.columnKnown[c])
                    return sky;
                w.columnKnown[c] = 1;
                const int below = ClearFrom(slot);
                std::memset(sky, 0, static_cast<size_t>(below));
                std::memset(sky + below, kMaxLight, static_cast<size_t>(kHeight - below));
                int top = -1, lit = below;
                int level = kMaxLight;
                int start = (below - 1) & 15;
                for (int s = (below + 15) / 16 - 1; s >= 0 && level > 0; s--) {
                    const Section& sec = SectionAt(slot, s);
                    if (sec.clear && level == kMaxLight) {
                        // A section that changes nothing: the sky passes through at full strength.
                        std::memset(sky + s * 16, kMaxLight, 16);
                        lit = s * 16;
                        continue;
                    }
                    for (int yy = std::exchange(start, 15); yy >= 0; yy--) {
                        const int row = s * 16 + yy, cell = yy * 256 + xz;
                        const int cost = Opacity(sec, cell);
                        const bool shut =
                            yy < 15 ? Occluded(sec, cell + 256, sec, cell, 0)
                                    : row < kHeight - 1 && Occluded(SectionAt(slot, s + 1), xz, sec, cell, 0);
                        level = cost >= kMaxLight || shut ? 0 : std::max(0, level - cost);
                        if (level < kMaxLight && top < row)
                            top = row;
                        if (level == 0)
                            break;
                        sky[row] = static_cast<uint8_t>(level);
                        if (level > 1)
                            lit = row;
                    }
                }
                w.columnTop[c] = static_cast<int16_t>(top);
                w.columnLit[c] = static_cast<int16_t>(lit);
                return sky;
            }

            // What is left of the falling sky in a cell with this block under another.
            int FallenSky(int level, uint16_t above, uint16_t id) {
                const int cost = Resolve(id) & 0xFF;
                const bool shaped = (Resolve(above) | Resolve(id)) & kShaped;
                if (cost >= kMaxLight || (shaped && FaceOcclusion::Occludes(ShapeOf(above), 0, ShapeOf(id))))
                    return 0;
                return std::max(0, level - cost);
            }

            // The highest row of a column that a chunk holds below full sky.
            int StoredSkyTop(int slot, int xz) const {
                const auto& col = *w.col[slot];
                for (int s = kSectionsPer - 1; s >= 0; s--) {
                    const auto& cells = col.cells[static_cast<size_t>(s)];
                    if (!cells) {
                        if ((col.uniform[static_cast<size_t>(s)] >> 4) < kMaxLight)
                            return s * 16 + 15;
                        continue;
                    }
                    for (int yy = 15; yy >= 0; yy--)
                        if (((*cells)[static_cast<size_t>(yy * 256 + xz)] >> 4) < kMaxLight)
                            return s * 16 + yy;
                }
                return -1;
            }

            // Every queued cell lights its neighbours, as ChunkLighting's Flood. The brightest go first, so
            // that each cell gets its final light at once.
            template <int channel> void Flood() {
                for (int level = kMaxLight; level > 1; level--) {
                    auto& queue = w.byLevel[static_cast<size_t>(level)];
                    for (const uint32_t entry : queue) {
                        const Node node = Unpack(entry);
                        auto& column = *w.col[node.slot];
                        const uint8_t* cells = column.Data(node.section);
                        const uint8_t uniform = column.uniform[static_cast<size_t>(node.section)];
                        if (Channel(cells ? cells[node.cell] : uniform, channel) != level)
                            continue;
                        const auto open = [&](int dir) -> unsigned {
                            const bool dark = node.LeavesSection(dir) ||
                                              (cells && Channel(cells[node.cell + Node::kStride[dir]],
                                                                channel) < level - 1);
                            return dark ? 1u << dir : 0u;
                        };
                        unsigned dirs = open(0) | open(1) | open(2) | open(3) | open(4) | open(5);
                        if (dirs == 0)
                            continue;
                        const Section& section = SectionAt(node.slot, node.section);
                        const uint16_t from = Id(section, node.cell);
                        for (; dirs != 0; dirs &= dirs - 1) {
                            const int dir = std::countr_zero(dirs);
                            Node next = node;
                            const Section* to = &section;
                            if (!node.LeavesSection(dir)) {
                                next.cell += Node::kStride[dir];
                            } else {
                                if (!next.Step(dir) || !w.present[next.slot] ||
                                    Channel(Get(next), channel) >= level - 1)
                                    continue;
                                to = &SectionAt(next.slot, next.section);
                            }
                            const uint16_t id = Id(*to, next.cell);
                            const uint16_t meets = props[id];
                            const int cost = meets & 0xFF;
                            if (cost >= kMaxLight)
                                continue;
                            const uint8_t packed = Get(next);
                            const int lit = level - std::max(1, cost);
                            if (lit <= Channel(packed, channel) ||
                                (((meets | props[from]) & kShaped) &&
                                 FaceOcclusion::Occludes(ShapeOf(from), dir, ShapeOf(id))))
                                continue;
                            Set(next, WithChannel(packed, channel, lit));
                            if (lit > 1)
                                w.byLevel[static_cast<size_t>(lit)].push_back(Pack(next));
                        }
                    }
                    queue.clear();
                }
            }

            int Source(const Node& n, int channel) {
                return channel == 0 ? ColumnSky(n.slot, n.cell & 255)[n.Row()]
                                    : Emission(SectionAt(n.slot, n.section), n.cell);
            }

            Work& w;
            std::vector<uint16_t>& props;
            std::vector<uint16_t>& seen;
            const LightRegistry& registry;
        };
    }

    void LightStore::SyncAll(const Level& level) {
        std::lock_guard storeLock(storeMutex);
        std::vector<ChunkPos> gone;
        for (const auto& [pos, c] : columns)
            if (!level.chunks.contains(pos))
                gone.push_back(pos);
        for (const ChunkPos& pos : gone)
            Update(level.chunks, pos, nullptr);
        for (const auto& [pos, chunk] : level.chunks)
            Sync(level, pos);
    }

    void LightStore::Sync(const Level& level, const ChunkPos& pos) {
        const auto it = level.chunks.find(pos);
        const auto lit = columns.find(pos);
        if (it == level.chunks.end()) {
            if (lit != columns.end())
                Update(level.chunks, pos, nullptr);
            return;
        }
        if (lit != columns.end() && lit->second.version == it->second.version)
            return;
        Update(level.chunks, pos, &it->second);
    }

    void LightStore::CheckGeneration() {
        const uint64_t generation = registry.Generation();
        if (generation != registryGeneration) {
            // Opacity, emission or shapes changed (rules loaded, a pack's blocks): every chunk is lit again.
            columns.clear();
            std::fill(props.begin(), props.end(), uint16_t(0));
            registryGeneration = generation;
        }
    }

    void LightStore::Update(const ChunkMap& chunks, const ChunkPos& pos, const Chunk* now) {
        Column old;
        const auto lit = columns.find(pos);
        const bool relit = lit != columns.end();
        // With light that a chunk nearby still has to take back, only a fresh start is certain.
        bool edit = now && relit && registry.Settled() && !MissedUpdateNear(pos);
        if (relit) {
            old = std::move(lit->second);
            columns.erase(lit);
        }
        edit &= Prepare(chunks, pos, now != nullptr, now);
        Work& w = *work;
        // Opacity and emission are asked of the registry afresh for each update, as ChunkLighting does
        // for each window (its answers can change while names and packs load).
        for (const uint16_t id : seenIds)
            props[id] = 0;
        seenIds.clear();
        Access a(w, props, seenIds, registry);
        std::vector<uint32_t>& edits = w.edits;
        edits.clear();
        for (int s = 0; edit && s < kSections; s++)
            edit =
                VisitChanges(old.blocks[static_cast<size_t>(s)].get(), now->Section(s),
                             [&](int cell, uint16_t before, uint16_t after) {
                                 const uint16_t was = a.Resolve(before), is = a.Resolve(after);
                                 if (was != is || ((is & kShaped) && a.ShapeOf(before) != a.ShapeOf(after)))
                                     edits.push_back(EditAt(cell & 255, s * 16 + (cell >> 8)));
                                 return edits.size() <= kMaxEdits;
                             });
        std::ranges::sort(edits);
        if (edit) {
            w.col[kCentre]->cells = old.cells;
            w.col[kCentre]->uniform = old.uniform;
            w.col[kCentre]->dirtySections = old.dirtySections;
        }
        const bool light = !edit || !edits.empty();
        for (int channel = 0; light && channel < 2; channel++) {
            std::vector<uint32_t>& inc = w.increase;
            std::vector<uint32_t>& dec = w.decrease;
            inc.clear();
            dec.clear();

            // 1. What this chunk lit before leaves its neighbours: each border cell's old light is taken out
            //    of the cells next to it, and of everything those lit in turn. After an edit only the cells
            //    that it changed, or that the sky reaches differently, start this.
            const auto restart = [&](int xz, int row, int source) {
                const Node node{kCentre, row >> 4, (row & 15) * 256 + xz};
                const uint8_t packed = a.Get(node);
                dec.push_back(Pack(node) | static_cast<uint32_t>(Channel(packed, channel)) << kNodeBits);
                a.Set(node, WithChannel(packed, channel, source));
                if (source > 1)
                    inc.push_back(Pack(node));
            };
            if (edit && channel == 1) {
                for (const uint32_t at : edits) {
                    const int xz = ColumnOf(at), row = RowOf(at);
                    restart(xz, row, a.Emission(a.SectionAt(kCentre, row >> 4), (row & 15) * 256 + xz));
                }
            } else if (edit) {
                const auto blockBefore = [&](int xz, int row) {
                    const ChunkSection* section = old.blocks[static_cast<size_t>(row >> 4)].get();
                    return section ? section->Block((row & 15) * 256 + xz) : uint16_t(0);
                };
                for (auto next = edits.begin(); next != edits.end();) {
                    const int xz = ColumnOf(*next);
                    const uint8_t* sky = a.ColumnSky(kCentre, xz);
                    int row = RowOf(*next);
                    int before = row < kHeight - 1 ? sky[row + 1] : kMaxLight;
                    for (; row >= 0; row--) {
                        const uint16_t id = blockBefore(xz, row);
                        before = row < kHeight - 1 ? a.FallenSky(before, blockBefore(xz, row + 1), id)
                                                   : std::max(0, before - (a.Resolve(id) & 0xFF));
                        const bool edited = next != edits.end() && *next == EditAt(xz, row);
                        next += edited;
                        if (edited || before != sky[row])
                            restart(xz, row, sky[row]);
                        else if (next == edits.end() || ColumnOf(*next) != xz)
                            break;
                    }
                }
            }
            for (int s = 0; !edit && s < kSections; s++) {
                const auto section = static_cast<size_t>(s);
                // Only a neighbour that is darker than the border, and not dark, can have its light from here.
                const auto feeds = [&](const Side& side, int cell, int from) {
                    if (!w.present[side.slot])
                        return false;
                    const int level = Channel(w.col[side.slot]->Get(s, cell), channel);
                    return level > 0 && level < from;
                };
                if (!old.cells[section]) {
                    const int from = Channel(old.uniform[section], channel);
                    if (from == 0 || std::ranges::none_of(kSides, [&](const Side& side) {
                            return w.present[side.slot] &&
                                   (w.col[side.slot]->cells[section] || feeds(side, 0, from));
                        }))
                        continue;
                }
                for (int layer = 0; layer < kCells; layer += 256)
                    for (int i = 0; i < 16; i++)
                        for (const Side& side : kSides) {
                            const int xz = side.inside + i * side.stride;
                            const int from = Channel(old.Get(s, layer + xz), channel);
                            const int x = xz & 15, z = xz >> 4;
                            if ((x == 0 && feeds(kSides[0], layer + xz + 15, from)) ||
                                (x == 15 && feeds(kSides[1], layer + xz - 15, from)) ||
                                (z == 0 && feeds(kSides[2], layer + xz + 240, from)) ||
                                (z == 15 && feeds(kSides[3], layer + xz - 240, from)))
                                dec.push_back(Pack({kCentre, s, layer + xz}) | static_cast<uint32_t>(from)
                                                                                   << kNodeBits);
                        }
            }
            for (size_t head = 0; head < dec.size(); head++) {
                const int from = static_cast<int>(dec[head] >> kNodeBits);
                const Node node = Unpack(dec[head]);
                for (const int dir : kSteps) {
                    Node next = node;
                    if (!next.Step(dir) || (next.slot == kCentre && !edit) || !w.present[next.slot])
                        continue;
                    const uint8_t packed = a.Get(next);
                    const int level = Channel(packed, channel);
                    if (level == 0)
                        continue;
                    if (level < from) {
                        // It may have been lit from here: back to its own source, and on outwards.
                        const int source = a.Source(next, channel);
                        if (source < level) {
                            a.Set(next, WithChannel(packed, channel, source));
                            dec.push_back(Pack(next) | static_cast<uint32_t>(level) << kNodeBits);
                        }
                        if (source > 1)
                            inc.push_back(Pack(next));
                    } else if (edit || node.slot != kCentre) {
                        // Lit from elsewhere: it lights the darkened cells again. (Next to the chunk itself
                        // this is not needed: the chunk is lit afresh and takes in its border below.)
                        inc.push_back(Pack(next));
                    }
                }
            }

            // 2. The chunk's own light, from its sources, and what flows in from the neighbours' borders.
            if (now && !edit) {
                Column& self = *w.col[kCentre];
                if (channel == 0) {
                    // Sky: the falling column, stored section by section (uniform where it can be).
                    std::array<const uint8_t*, 256> sky;
                    for (int xz = 0; xz < 256; xz++)
                        sky[static_cast<size_t>(xz)] = a.ColumnSky(kCentre, xz);
                    // It never gets brighter on its way down.
                    const auto tops = std::span(w.columnTop).subspan(kCentre * 256, 256);
                    const int fullFrom = std::ranges::max(tops) + 1;
                    for (int s = 0; s < kSections; s++) {
                        const int low = s * 16, high = low + 15;
                        const auto section = static_cast<size_t>(s);
                        if (low >= fullFrom) {
                            self.uniform[section] = static_cast<uint8_t>(kMaxLight << 4);
                            continue;
                        }
                        if (std::ranges::all_of(sky, [&](const uint8_t* column) {
                                return column[high] == 0;
                            }))
                            continue;
                        auto& cells = self.cells[section];
                        cells.reset(new Cells);
                        self.dirtySections |= uint32_t(1) << s;
                        for (int yy = 0; yy < 16; yy++) {
                            uint8_t* layer = cells->data() + yy * 256;
                            if (low + yy >= fullFrom)
                                std::memset(layer, kMaxLight << 4, 256);
                            else
                                for (const uint8_t* column : sky)
                                    *layer++ = static_cast<uint8_t>(column[low + yy] << 4);
                        }
                    }
                    // Only cells next to a darker one can light anything: as ChunkLighting, look from each
                    // column's lowest lit row up to just above the highest attenuation around it.
                    for (int xz = 0; xz < 256; xz++) {
                        const int c = kCentre * 256 + xz;
                        int top = w.columnTop[c];
                        for (const int dir : {4, 5, 2, 3}) {
                            Node next{kCentre, 0, xz};
                            next.Step(dir);
                            // A neighbour's column: from the light it already has (no need to read its blocks).
                            if (next.slot == kCentre)
                                top = std::max<int>(top, w.columnTop[kCentre * 256 + next.cell]);
                            else if (w.present[next.slot])
                                top = std::max(top, a.StoredSkyTop(next.slot, next.cell));
                        }
                        const int scanTop = std::min(kHeight - 1, top + 1);
                        for (int row = w.columnLit[c]; row <= scanTop; row++)
                            if (sky[static_cast<size_t>(xz)][row] > 1)
                                inc.push_back(Pack({kCentre, row >> 4, (row & 15) * 256 + xz}));
                    }
                } else {
                    for (int s = 0; s < kSections; s++) {
                        const auto& sec = a.SectionAt(kCentre, s);
                        if (!sec.emits)
                            continue;
                        const auto shine = [&](int i, int e) {
                            self.Set(s, i, WithChannel(self.Get(s, i), 1, e));
                            inc.push_back(Pack({kCentre, s, i}));
                        };
                        if (!sec.indices) {
                            for (int i = 0; i < kCells; i++)
                                if (const int e = a.Emission(sec, i))
                                    shine(i, e);
                            continue;
                        }
                        const uint8_t* end = sec.indices + kCells;
                        for (int index = 0; index < sec.palette; index++) {
                            const int e = props[sec.blocks[index]] >> 8 & 15;
                            if (e == 0)
                                continue;
                            const auto next = [&](const uint8_t* from) {
                                return std::find(from, end, static_cast<uint8_t>(index));
                            };
                            for (const uint8_t* at = next(sec.indices); at != end; at = next(at + 1))
                                shine(static_cast<int>(at - sec.indices), e);
                        }
                    }
                }
                // Light already in the neighbours flows in across the border.
                for (int s = 0; s < kSections; s++) {
                    const uint8_t* own = self.Data(s);
                    const int even = Channel(self.uniform[static_cast<size_t>(s)], channel);
                    for (const Side& side : kSides) {
                        if (!w.present[side.slot])
                            continue;
                        const Column& other = *w.col[side.slot];
                        const uint8_t* cells = other.Data(s);
                        const uint8_t uniform = other.uniform[static_cast<size_t>(s)];
                        if (!cells && Channel(uniform, channel) <= (own ? 1 : even + 1))
                            continue;
                        const auto& sec = a.SectionAt(kCentre, s);
                        for (int layer = 0; layer < kCells; layer += 256)
                            for (int i = 0; i < 16; i++) {
                                const int outside = layer + side.outside + i * side.stride;
                                const int inside = layer + side.inside + i * side.stride;
                                const int level = Channel(cells ? cells[outside] : uniform, channel);
                                const int current = own ? Channel(own[inside], channel) : even;
                                if (level - 1 <= current)
                                    continue;
                                const int cost = a.Opacity(sec, inside);
                                if (cost < kMaxLight && level - std::max(1, cost) > current)
                                    inc.push_back(Pack({side.slot, s, outside}));
                            }
                    }
                }
            }

            // 3. Flood.
            for (const uint32_t packed : inc)
                if (const int level = Channel(a.Get(Unpack(packed)), channel); level > 1)
                    w.byLevel[static_cast<size_t>(level)].push_back(packed);
            if (channel == 0)
                a.Flood<0>();
            else
                a.Flood<1>();
        }

        if (now) {
            Column& self = *w.col[kCentre];
            self.Compact(latestSections);
            self.version = now->version;
            self.borderVersion = now->borderVersion;
            for (int s = 0; s < kSections; s++)
                self.blocks[static_cast<size_t>(s)] = now->SharedSection(kMinY + s * 16);
            // Light outside depends on this chunk only through its border. A block changed on the border
            // already makes the neighbours draw again.
            if (relit && old.borderVersion == now->borderVersion && !self.SameBorder(old))
                borderChanges.push_back(pos);
        }
    }

    bool LightStore::ReadCurrentHeld(const Level& level, const ChunkPos& pos, int yLo, int yHi,
                                     ChunkLighting::Result& out) const {
        if (registryGeneration != registry.Generation())
            return false;
        for (int dz = -1; dz <= 1; ++dz)
            for (int dx = -1; dx <= 1; ++dx) {
                const ChunkPos p{pos.x + dx, pos.z + dz};
                const auto chunk = level.chunks.find(p);
                const auto lit = columns.find(p);
                if (chunk == level.chunks.end()
                        ? lit != columns.end()
                        : lit == columns.end() || lit->second.version != chunk->second.version)
                    return false;
            }
        ExtractRows(pos, yLo, yHi, out);
        return true;
    }

    void LightStore::ExtractMesh(Level& level, const LightRegistry& registry, const ChunkPos& pos, int yLo,
                                 int yHi, ChunkLighting::Result& out) {
        for (;;) {
            std::shared_ptr<void> held;
            {
                std::shared_lock lock(level.mutex);
                For(level, registry);
                held = level.lightCache;
            }
            auto& store = *static_cast<LightStore*>(held.get());
            std::unique_lock gate(store.storeMutex);
            store.CheckGeneration();
            ChunkMap snapshot;
            std::vector<ChunkPos> removed, changed;
            {
                std::shared_lock lock(level.mutex);
                if (level.lightCache != held)
                    continue;
                // Preserve ExtractHeld's ordering, including distant unloads.
                const bool sweep = store.columns.size() > level.chunks.size() + 32;
                if (sweep)
                    for (const auto& entry : store.columns)
                        if (!level.chunks.contains(entry.first))
                            removed.push_back(entry.first);
                for (int dz = -1; dz <= 1; ++dz)
                    for (int dx = -1; dx <= 1; ++dx) {
                        const ChunkPos p{pos.x + dx, pos.z + dz};
                        const auto chunk = level.chunks.find(p);
                        const auto lit = store.columns.find(p);
                        if (chunk == level.chunks.end()) {
                            if (!sweep && lit != store.columns.end())
                                removed.push_back(p);
                        } else if (lit == store.columns.end() ||
                                   lit->second.version != chunk->second.version) {
                            changed.push_back(p);
                        }
                    }
                // Each update reads one more ring. Clone shares immutable
                // section storage until a writer edits that section.
                const auto capture = [&](const ChunkPos& center) {
                    for (int dz = -1; dz <= 1; ++dz)
                        for (int dx = -1; dx <= 1; ++dx) {
                            const ChunkPos p{center.x + dx, center.z + dz};
                            if (snapshot.contains(p))
                                continue;
                            const auto it = level.chunks.find(p);
                            if (it != level.chunks.end())
                                snapshot.emplace(p, it->second.Clone());
                        }
                };
                for (const auto& p : removed)
                    capture(p);
                for (const auto& p : changed)
                    capture(p);
            }
            for (const auto& p : removed)
                store.Update(snapshot, p, nullptr);
            for (const auto& p : changed)
                store.Update(snapshot, p, &snapshot.at(p));
            store.ExtractRows(pos, yLo, yHi, out);
            const auto borderChanges = std::exchange(store.borderChanges, {});
            gate.unlock();
            level.MarkBorderLight(borderChanges);
            return;
        }
    }

    void LightStore::Extract(const Level& level, const ChunkPos& pos, int yLo, int yHi,
                             ChunkLighting::Result& out) {
        std::lock_guard storeLock(storeMutex);
        ExtractHeld(level, pos, yLo, yHi, out);
    }

    bool LightStore::ExtractLitOnly(const Level& level, const ChunkPos& pos, int yLo, int yHi,
                                    ChunkLighting::Result& out) {
        std::lock_guard storeLock(storeMutex);
        return ExtractLitOnlyHeld(level, pos, yLo, yHi, out);
    }

    void LightStore::ExtractHeld(const Level& level, const ChunkPos& pos, int yLo, int yHi,
                                 ChunkLighting::Result& out) {
        CheckGeneration();
        // Chunks unloaded far from anything still meshed are never next to an extract again, so sweep them out
        // once the store holds noticeably more than the level does; otherwise a moving player leaves a trail.
        if (columns.size() > level.chunks.size() + 32) {
            std::vector<ChunkPos> gone;
            for (const auto& [p, c] : columns)
                if (!level.chunks.contains(p))
                    gone.push_back(p);
            for (const ChunkPos& p : gone)
                Update(level.chunks, p, nullptr);
        }
        // Gone chunks first (their light leaves the neighbours), then the centre and its neighbours. Light near
        // this chunk can only come from within 15 blocks, so these nine are all that matter.
        for (int dz = -1; dz <= 1; dz++)
            for (int dx = -1; dx <= 1; dx++) {
                const ChunkPos p{pos.x + dx, pos.z + dz};
                if (!level.chunks.contains(p) && columns.contains(p))
                    Update(level.chunks, p, nullptr);
            }
        for (int dz = -1; dz <= 1; dz++)
            for (int dx = -1; dx <= 1; dx++)
                Sync(level, {pos.x + dx, pos.z + dz});
        ExtractRows(pos, yLo, yHi, out);
    }

    bool LightStore::ExtractLitOnlyHeld(const Level& level, const ChunkPos& pos, int yLo, int yHi,
                                        ChunkLighting::Result& out) {
        CheckGeneration();
        bool current = true;
        for (int dz = -1; dz <= 1; dz++)
            for (int dx = -1; dx <= 1; dx++) {
                const ChunkPos p{pos.x + dx, pos.z + dz};
                const auto chunk = level.chunks.find(p);
                const auto lit = columns.find(p);
                if (chunk == level.chunks.end()) {
                    current &= lit == columns.end();
                    continue;
                }
                if (lit == columns.end())
                    Update(level.chunks, p, &chunk->second); // never lit: nothing older to show
                else if (lit->second.version != chunk->second.version)
                    current = false;
            }
        ExtractRows(pos, yLo, yHi, out);
        return current;
    }

    void LightStore::ExtractRows(const ChunkPos& pos, int yLo, int yHi, ChunkLighting::Result& out) const {
        constexpr int kPadded = ChunkLighting::kPadded;
        out.yBase = yLo;
        out.rows = yHi - yLo + 1;
        out.packed.assign(static_cast<size_t>(std::max(0, out.rows)) * kPadded * kPadded, 0);
        const Column* around[3][3];
        for (int dz = 0; dz < 3; dz++)
            for (int dx = 0; dx < 3; dx++) {
                const auto c = columns.find({pos.x + dx - 1, pos.z + dz - 1});
                around[dz][dx] = c == columns.end() ? nullptr : &c->second;
            }
        constexpr size_t kLayer = kPadded * kPadded;
        struct Light {
            const uint8_t* cells;
            uint8_t uniform;
            uint8_t At(int cell) const {
                return cells ? cells[cell] : uniform;
            }
        };
        uint8_t* row = out.packed.data();
        for (int y = yLo; y <= yHi;) {
            const int last = std::min(yHi, y | 15);
            const size_t layers = static_cast<size_t>(last - y + 1);
            if (y > kTopY)
                std::memset(row, ChunkLighting::Result::kSkyOnly, layers * kLayer);
            if (y > kTopY || y < kMinY) {
                row += layers * kLayer;
                y = last + 1;
                continue;
            }
            const int s = SectionOf(y);
            std::array<Light, 9> lights;
            for (int i = 0; i < 9; i++) {
                const Column* c = around[i / 3][i % 3];
                lights[static_cast<size_t>(i)] =
                    c ? Light{c->Data(s), c->uniform[static_cast<size_t>(s)]} : Light{nullptr, 0};
            }
            if (std::ranges::all_of(lights, [&](const Light& light) {
                    return !light.cells && light.uniform == lights[0].uniform;
                })) {
                std::memset(row, lights[0].uniform, layers * kLayer);
                row += layers * kLayer;
                y = last + 1;
                continue;
            }
            for (; y <= last; y++)
                for (int z = -1; z <= 16; z++, row += kPadded) {
                    const Light* line = &lights[z < 0 ? 0 : (z > 15 ? 6 : 3)];
                    const int cell = CellOf(0, y, z);
                    row[0] = line[0].At(cell + 15);
                    if (line[1].cells)
                        std::memcpy(row + 1, line[1].cells + cell, 16);
                    else
                        std::memset(row + 1, line[1].uniform, 16);
                    row[17] = line[2].At(cell);
                }
        }
    }
}
