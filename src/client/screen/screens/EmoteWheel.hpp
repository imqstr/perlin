#pragma once

#include "client/systems/actor/EmoteCatalog.hpp"
#include "client/ui/Scene.hpp"

#include <array>
#include <algorithm>
#include <tuple>

namespace perlin::ui {
    enum class EmotePart {
        None,
        Slot,
        Browse,
        Card,
        Clear,
        Done,
        Search,
        ResetSearch,
        Scrollbar,
        PrevPage,
        NextPage
    };

    struct EmoteTarget {
        EmotePart part = EmotePart::None;
        int index = 0;
        bool operator==(const EmoteTarget&) const = default;
    };

    struct EmoteMenu {
        int page = 0;
        int pageCount = 1;
        void SyncPages(const emotes::Pages& pages) {
            // Keep saved wheels reachable even if a slot on an earlier wheel is cleared.
            int last = emotes::kPageCount - 1;
            while (last > 0 && pages[last] == emotes::Slots{})
                --last;
            const bool full = std::ranges::find(pages[last], emotes::Id::None) == pages[last].end();
            pageCount = std::min(emotes::kPageCount, last + 1 + int(full));
            page = std::clamp(page, 0, pageCount - 1);
        }
        void TurnPage(int delta) {
            page = (page + delta % pageCount + pageCount) % pageCount;
        }
        void CloseGallery() {
            const int keep = page, unlocked = pageCount;
            *this = {};
            page = keep;
            pageCount = unlocked;
        }
        bool browsing = false;
        emotes::Id selected = emotes::Id::None;
        int scroll = 0; // first emote row shown in the gallery list
        bool searching = false;
        std::string query;
        size_t caret = 0, selectionStart = 0, selectionEnd = 0;
        void Refilter();
        int Count() const {
            return static_cast<int>(results.size());
        }
        const emotes::Clip* At(int row) const {
            return row >= 0 && row < Count() ? results[row] : nullptr;
        }
        int Index() const;
        void Navigate(int delta, int rows);
        auto State() const {
            return std::tuple{page,      pageCount, browsing, selected,       scroll,
                              searching, revision,  caret,    selectionStart, selectionEnd};
        }

        // Only a populated slot on the play wheel can request network playback.
        emotes::Id Activate(EmoteTarget target, emotes::Slots& slots);

    private:
        std::vector<const emotes::Clip*> results;
        uint32_t revision = 0;
    };

    struct EmoteWheel {
        struct Box {
            int x = 0, y = 0, w = 0, h = 0;
            bool Contains(float px, float py) const {
                return px >= x && py >= y && px < x + w && py < y + h;
            }
            int MidX() const {
                return x + w / 2;
            }
            int MidY() const {
                return y + h / 2;
            }
        };

        int width, height, cx, cy, side;
        Box browse, prev, next, galleryPrev, galleryNext, panel, done, clear, list, search, reset, track;
        std::array<Box, 8> slots, assignments;
        int rowHeight = 0, visibleRows = 0;
        bool showPage = true;

        EmoteWheel(int w, int h);
        EmoteTarget Hit(float x, float y, const EmoteMenu& menu, const emotes::Slots& assigned) const;
        // The gallery row of emote `index` at `scroll`; empty (w = 0) when scrolled out of view.
        Box Card(int index, int scroll) const;
        int MaxScroll(const EmoteMenu& menu) const;
        Box Thumb(const EmoteMenu& menu) const;
        int DragScroll(const EmoteMenu& menu, float y, float grab) const;
        // The square a preview doll is drawn in; empty when that row is not visible.
        Box Preview(std::size_t index, bool browsing, int scroll = 0) const;
        SceneDoc Build(const EmoteMenu& menu, const emotes::Slots& assigned, EmoteTarget hover) const;
    };
}
