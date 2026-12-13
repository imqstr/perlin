#include "client/ui/engine/json/custom/InventoryRenderers.hpp"
#include "client/ui/engine/HudSnapshot.hpp"
#include "client/ui/engine/UiEvents.hpp"
#include "client/ui/engine/UiPreview.hpp"
#include "client/ui/engine/UiServices.hpp"
#include "client/ui/engine/UiTypes.hpp"
#include "client/ui/engine/draw/DrawContext.hpp"
#include "client/ui/engine/json/controls/ControlTree.hpp"
#include "client/ui/engine/json/custom/ICustomRenderer.hpp"
#include "client/ui/engine/json/defs/DefValue.hpp"
#include "client/ui/engine/util/FnvHash.hpp"
#include "client/ui/engine/util/LenientJson.hpp"
#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <glm/vec2.hpp>
#include <glm/vec4.hpp>
#include <limits>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <variant>
#include <vector>

namespace perlin::ui::engine::json {
    namespace {
        constexpr std::size_t MaxEntries{ 256 };
        constexpr std::size_t MaxIdentifierBytes{ 512 };
        constexpr float SlotSide{ 16.f };
        constexpr unsigned MaxTargetAxis{ 4096 };
        constexpr unsigned MaxTargetPixels{ MaxTargetAxis * MaxTargetAxis };

        struct Fields {
            const CustomContext* mContext{};
            const DefValue* mRecord{};

            DefValue get(std::string_view name) const {
                if (this->mRecord) return this->mRecord->get(name);
                if (!this->mContext) return {};
                const auto& c = *this->mContext;
                if (c.mTree && c.mTree->alive(c.mControl)) {
                    const auto& node = c.mTree->node(c.mControl);
                    if (auto value = node.mBag.find(name); value != node.mBag.end()) return value->second;
                    if (auto value = node.mProperties.find(name); value != node.mProperties.end()) return value->second;
                }
                auto scalar = c.mProperties.mValues.find(perlin::ui::engine::fnv1a32Hash(name));
                if (scalar != c.mProperties.mValues.end()) return DefValue(scalar->second);
                return {};
            }
            float number(std::string_view name, float fallback) const {
                const auto value = this->get(name);
                double n = fallback;
                if (auto i = std::get_if<std::int64_t>(value.scalar())) n = static_cast<double>(*i);
                if (auto d = std::get_if<double>(value.scalar())) n = *d;
                return std::isfinite(n) && std::abs(n) <= std::numeric_limits<float>::max() ? static_cast<float>(n) : fallback;
            }
            bool flag(std::string_view name, bool fallback) const {
                const auto v = this->get(name);
                const auto b = std::get_if<bool>(v.scalar());
                return b ? *b : fallback;
            }
        };
        std::uint32_t uintField(const Fields& fields, std::string_view name, std::uint32_t fallback) {
            const auto value = fields.get(name);
            const auto n = std::get_if<std::int64_t>(value.scalar());
            if (!n) return fallback;
            return static_cast<std::uint32_t>(std::clamp<std::int64_t>(*n, 0, std::numeric_limits<std::uint32_t>::max()));
        }
        ItemIconKey itemKey(const Fields& fields) {
            const auto data = fields.get("#item_renderer_data");
            const Fields record{ nullptr, &data };
            const auto& item = data.object() ? record : fields;
            auto id = item.get("#item_identifier");
            if (id.isNull()) id = item.get("#item_id_aux");
            if (id.isNull() && !data.object()) id = data;
            ItemIconKey key;
            if (auto s = id.string(); s && s->size() <= MaxIdentifierBytes)
                key.mItem = *s;
            else if (auto i = std::get_if<std::int64_t>(id.scalar()))
                key.mItem = std::to_string(*i);
            if (!key.mItem.empty()) {
                key.mVariant = uintField(item, "#item_variant", 0);
                key.mCount = uintField(item, "#item_count", 1);
                key.mEnchanted = item.flag("#item_enchanted", false);
            }
            return key;
        }
        bool same(const PreviewRequest& a, const PreviewRequest& b) {
            return a.mKind == b.mKind && a.mSubject == b.mSubject && a.mExtent == b.mExtent && a.mRotation == b.mRotation
                   && a.mItem.mItem == b.mItem.mItem && a.mItem.mVariant == b.mItem.mVariant && a.mItem.mCount == b.mItem.mCount
                   && a.mItem.mEnchanted == b.mItem.mEnchanted;
        }
        std::uint64_t subject(const Fields& fields, std::uint64_t fallback = 0) {
            for (auto key : { "#preview_subject", "#entity_id", "#skin_index" }) {
                const auto value = fields.get(key);
                if (auto i = std::get_if<std::int64_t>(value.scalar())) return static_cast<std::uint64_t>(*i);
                if (auto s = value.string(); s && !s->empty() && s->size() <= 20) {
                    std::uint64_t result{};
                    auto end = s->data() + s->size();
                    auto parsed = std::from_chars(s->data(), end, result);
                    if (parsed.ec == std::errc{} && parsed.ptr == end) return result;
                }
            }
            return fallback;
        }
        struct Part {
            UiRect mRect{};
            ItemIcon mIcon{};
        };
        class InventoryRenderer final : public ICustomRenderer {
        public:
            InventoryRenderer(UiServices& services, PreviewKind kind, bool hudPlayer)
                : mServices{ services }, mKind{ kind }, mHudPlayer{ hudPlayer } {
            }
            ~InventoryRenderer() override {
                this->trim(0);
            }
            void update(float, const CustomContext& c) override {
                this->mParts.clear();
                this->mUsed = 0;
                this->mRemainingPixels = MaxTargetPixels;
                if (c.mTransient && c.mAlpha > 0 && c.mRect.mSize.x > 0 && c.mRect.mSize.y > 0
                    && std::isfinite(c.mInputs.mGuiScale) && c.mInputs.mGuiScale > 0)
                    this->populate(c);
                this->trim(this->mUsed);
            }
            void draw(DrawContext& draw, const UiRect&) override {
                for (const auto& part : this->mParts)
                    draw.drawImage(part.mIcon.mTexture, part.mRect, part.mIcon.mUvRect, 0xffffffffU);
            }

        private:
            struct Ticket {
                PreviewRequest mRequest{};
                PreviewTicket mTicket{};
            };
            UiServices& mServices;
            PreviewKind mKind;
            bool mHudPlayer{};
            std::vector<Ticket> mTickets{};
            std::vector<Part> mParts{};
            DefValue mListEnvelope{};
            DefValue mParsedList{};
            DefValue itemList(const Fields& fields) {
                const bool bundle = this->mKind == PreviewKind::Bundle;
                const auto direct = fields.get(bundle ? "#bundle_items" : "#hotbar_items");
                if (direct.array()) return direct;
                auto envelope = fields.get(bundle ? "#bundle_items_json" : "#hotbar_items_json");
                constexpr std::size_t MaxEnvelopeBytes{ 64U << 10 };
                const auto text = envelope.string();
                if (!text || text->size() > MaxEnvelopeBytes) {
                    this->mListEnvelope = {};
                    this->mParsedList = {};
                    return {};
                }
                if (envelope == this->mListEnvelope) return this->mParsedList;
                this->mParsedList = {};
                auto parsed = perlin::ui::engine::LenientJson::parse(*text);
                if (parsed && parsed->root().isArray() && parsed->root().size() <= MaxEntries)
                    this->mParsedList = DefValue::read(parsed->root());
                this->mListEnvelope = std::move(envelope);
                return this->mParsedList;
            }
            std::size_t mUsed{};
            unsigned mRemainingPixels{};
            void trim(std::size_t count) {
                while (this->mTickets.size() > count) {
                    const auto ticket = this->mTickets.back().mTicket;
                    if (ticket != PreviewTicket{}) this->mServices.mPreviews.release(ticket);
                    this->mTickets.pop_back();
                }
            }
            void emit(const UiRect& rect, PreviewRequest request, float guiScale, bool preview) {
                if (!(rect.mSize.x > 0 && rect.mSize.y > 0) || !std::isfinite(rect.mSize.x) || !std::isfinite(rect.mSize.y)
                    || !std::isfinite(rect.mOrigin.x) || !std::isfinite(rect.mOrigin.y))
                    return;
                if (!preview) {
                    if (auto icon = this->mServices.mItemIcons.icon(request.mItem)) this->mParts.push_back({ rect, *icon });
                    return;
                }
                auto axis = [guiScale](float length) {
                    return static_cast<unsigned>(std::clamp(std::ceil(double(length) * guiScale), 1., double(MaxTargetAxis)));
                };
                request.mExtent = { axis(rect.mSize.x), axis(rect.mSize.y) };
                const auto pixels = request.mExtent.x * request.mExtent.y;
                if (pixels > this->mRemainingPixels) return;
                this->mRemainingPixels -= pixels;
                if (this->mUsed == this->mTickets.size()) this->mTickets.emplace_back();
                auto& slot = this->mTickets[this->mUsed++];
                auto& service = this->mServices.mPreviews;
                if (slot.mTicket == PreviewTicket{} || !same(slot.mRequest, request)) {
                    if (slot.mTicket != PreviewTicket{}) service.release(slot.mTicket);
                    slot.mTicket = service.request(request);
                    slot.mRequest = std::move(request);
                }
                if (slot.mTicket != PreviewTicket{})
                    if (auto tex = service.poll(slot.mTicket)) this->mParts.push_back({ rect, ItemIcon{ *tex } });
            }
            void populate(const CustomContext& c) {
                const Fields fields{ &c };
                const auto* hud = c.mInputs.mHud;
                if (this->mHudPlayer
                    && (!hud || hud->mHideGui || !hud->mPresentation.mPlayerPresent || hud->mPresentation.mPlayerRemoved
                        || !fields.flag("#hud_player_active", false)))
                    return;
                PreviewRequest req{
                    .mKind = this->mKind,
                    .mSubject = subject(fields),
                    .mRotation = { fields.number("#preview_yaw", fields.number("starting_rotation", 0)),
                                  fields.number("#preview_pitch", 0) }
                };
                const auto scale = c.mInputs.mGuiScale;
                if (this->mKind == PreviewKind::FlyingItem) {
                    const auto* h = c.mInputs.mHud;
                    if (!h || h->mHideGui || !h->mUi) return;
                    const auto& all = h->mUi->mFlyingItems;
                    const auto items = std::span<const FlyingItem>(all).first(std::min(all.size(), MaxEntries));
                    bool cancel{};
                    if (this->mServices.mEvents.wants(UiEventKind::FlyingItems))
                        this->mServices.mEvents.flyingItems(*c.mTransient, items, cancel);
                    if (cancel) return;
                    const glm::vec2 size{ fields.number("#icon_width", SlotSide), fields.number("#icon_height", SlotSide) };
                    for (const auto& item : items) {
                        if (item.mItem.mItem.empty() || item.mItem.mItem.size() > MaxIdentifierBytes || !item.mItem.mCount
                            || !std::isfinite(item.mProgress))
                            continue;
                        const float t = std::clamp(item.mProgress, 0.f, 1.f);
                        const glm::vec2 position{ std::lerp(item.mStart.x, item.mEnd.x, t),
                                                  std::lerp(item.mStart.y, item.mEnd.y, t) };
                        req.mItem = item.mItem;
                        this->emit({ position, size }, req, scale, fields.flag("#preview_3d", true));
                    }
                    return;
                }
                if (this->mKind == PreviewKind::Hotbar || this->mKind == PreviewKind::Bundle) {
                    if (this->mKind == PreviewKind::Hotbar && c.mInputs.mHud && c.mInputs.mHud->mHideGui) return;
                    const auto list = this->itemList(fields);
                    if (const auto records = list.array()) {
                        const auto count = std::min(records->size(), MaxEntries);
                        const auto columns = std::max(1.f, std::floor(c.mRect.mSize.x / SlotSide));
                        for (std::size_t i{}; i < count; ++i) {
                            Fields entry{ nullptr, &(*records)[i] };
                            auto part = req;
                            part.mSubject = subject(entry, req.mSubject);
                            part.mRotation = { entry.number("#preview_yaw", req.mRotation.x),
                                               entry.number("#preview_pitch", req.mRotation.y) };
                            part.mItem = itemKey(entry);
                            if (part.mItem.mItem.empty() || !part.mItem.mCount) continue;
                            const float index = static_cast<float>(i);
                            const glm::vec2 pos{ entry.number("#icon_x", std::fmod(index, columns) * SlotSide),
                                                 entry.number("#icon_y", std::floor(index / columns) * SlotSide) };
                            const glm::vec2 size{ entry.number("#icon_width", SlotSide), entry.number("#icon_height", SlotSide) };
                            this->emit({ c.mRect.mOrigin + pos, size }, std::move(part), scale, entry.flag("#preview_3d", true));
                        }
                    }
                    return;
                }
                if (this->mKind == PreviewKind::Panorama && !fields.flag("#panorama_loaded", true)) return;
                req.mItem = itemKey(fields);
                if (this->mKind == PreviewKind::Item && (req.mItem.mItem.empty() || !req.mItem.mCount)) return;
                this->emit(
                    c.mRect,
                    std::move(req),
                    scale,
                    this->mKind != PreviewKind::Item || fields.flag("#preview_3d", fields.flag("#item_is_block", false))
                );
            }
        };
    } // namespace
    ItemIconKey inventoryItemKey(const CustomContext& context) {
        return itemKey({ &context });
    }
    void registerInventoryRenderers(CustomRendererRegistry& registry, UiServices& services) {
        for (auto [name, kind] : {
                 std::pair{ "paper_doll_renderer",        PreviewKind::PaperDoll      },
                 { "hud_player_renderer",        PreviewKind::Player         },
                 { "live_player_renderer",       PreviewKind::Player         },
                 { "live_horse_renderer",        PreviewKind::Horse          },
                 { "inventory_item_renderer",    PreviewKind::Item           },
                 { "hotbar_renderer",            PreviewKind::Hotbar         },
                 { "flying_item_renderer",       PreviewKind::FlyingItem     },
                 { "enchanting_book_renderer",   PreviewKind::EnchantingBook },
                 { "equipment_preview_renderer", PreviewKind::Equipment      },
                 { "actor_portrait_renderer",    PreviewKind::ActorPortrait  },
                 { "3d_structure_renderer",      PreviewKind::Structure      },
                 { "panorama_renderer",          PreviewKind::Panorama       },
                 { "bundle_tooltip_renderer",    PreviewKind::Bundle         }
        })
            registry.add(name, [&services, kind, hudPlayer = std::string_view(name) == "hud_player_renderer"] {
                return std::make_unique<InventoryRenderer>(services, kind, hudPlayer);
            });
    }
} // namespace perlin::ui::engine::json
