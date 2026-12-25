#pragma once
#include "client/ui/Scene.hpp"
#include "client/ui/Scrollbar.hpp"
#include "client/systems/resources/TextureLoader.hpp"
#include <algorithm>
#include <array>
#include <atomic>
#include <memory>
#include <map>
#include <chrono>
#include <string>
#include <vector>

namespace perlin::screen::wardrobe_ui {
    enum class Tab { Skins, Capes, Favorites };
    enum class Sort { Recent, Name, Resolution, Favorites };
    enum class Menu { Closed, SortBy, Arms, Delete, Player, Rename, Edit };
    inline constexpr std::array sorts = {"Recently added", "Name A-Z", "Highest resolution",
                                         "Favorites first"};
    inline constexpr std::array models = {"Auto", "Classic", "Slim"};
    struct Lookup {
        std::atomic<bool> finished = false;
        std::string error, png;
        bool cape = false, slim = false;
        Texture image;
        std::string portrait;
        int originalHeight = 0;
    };
    // Downloads the skin of a Java player, or the cape when the lookup asks for it.
    void FetchSkin(const std::string& username, Lookup& result);
    inline bool ValidName(std::string_view name) {
        return !name.empty() && name.size() <= 16 &&
               name.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_") ==
                   std::string_view::npos;
    }
    struct Panel {
        Tab tab = Tab::Skins;
        Sort sort = Sort::Recent;
        Menu menu = Menu::Closed;
        int heldButton = -1;
        Menu heldMenu = Menu::Closed;
        std::string search, confirmation, message, username, lookupMessage;
        std::map<std::string, std::string> names;
        std::string editOriginal;
        std::string editKey, editName, lastNameClick, capeStatus, baseCape;
        std::chrono::steady_clock::time_point lastClick{};
        bool saveEdit = false, editFavorite = false, editModel = false, capeTouched = false,
             profileRead = false;
        int armChoice = 0;
        bool Editing() const {
            return menu == Menu::Rename || menu == Menu::Edit;
        }
        void Rename(const std::string& original) {
            const auto start = editName.find_first_not_of(" ");
            auto name = start == std::string::npos
                            ? std::string{}
                            : editName.substr(start, editName.find_last_not_of(" ") - start + 1);
            if (name.empty() || name == original)
                names.erase(editKey);
            else
                names[editKey] = name;
        }
        size_t capeCount = 0;
        bool capesReady = false;
        bool pin = false;
        bool focused = false, capeTarget = false, find = false, ready = false, reveal = false;
        std::shared_ptr<Lookup> lookup;
        float scroll = 0;
        ui::ScrollbarDrag drag;
        std::vector<std::string> favorites;
        void Open(Tab next) {
            tab = next;
            capeTarget = next == Tab::Capes;
            search.clear();
            scroll = 0;
            focused = false;
            confirmation.clear();
            message.clear();
            drag.Reset();
            menu = Menu::Closed;
        }
        void ClearResult() {
            lookup.reset();
            pin = find = ready = false;
            lookupMessage.clear();
        }
    };
    struct Rect {
        int x, y, w, h;
        bool Contains(float mx, float my) const {
            return mx >= x && mx < x + w && my >= y && my < y + h;
        }
    };
    struct Layout {
        Rect search, add, list, stage, preview, drop, arms, dialog, input, find, star, editField, editStar,
            editArms;
        std::array<Rect, 3> tabs, footer, actions;
        std::array<Rect, 4> tools;
        int rowHeight, thumb;
        Layout(int w, int h, const Panel* panel = nullptr) {
            const int m = w >= 550 && h >= 270 ? 12 : 5, gap = 5;
            const int width = w - 2 * m, left = std::max(150, width * 40 / 100), right = width - left - gap;
            const int top = m + 25, bottom = h - m - 25, rx = m + left + gap;
            const int addWidth = std::max(78, width * 17 / 100);
            search = {m, m, width - addWidth - gap, 20};
            add = {w - m - addWidth, m, addWidth, 20};
            int dropH = h < 220 ? 0 : 25;
            list = {m, top + 49, left, bottom - top - 49 - dropH};
            drop = {m, bottom - 20, left, dropH ? 20 : 0};
            stage = {rx, top, right, bottom - top - 25};
            int ph = std::min(stage.h - 16, (right - 4) * 3 / 2), pw = std::min(right - 4, ph * 2 / 3);
            preview = {rx + (right - pw) / 2, top + (stage.h - 14 - ph) / 2, pw, ph};
            const int button = width / 5;
            int aw = std::min(190, right);
            arms = {rx + (right - aw) / 2, bottom - 20, aw, 20};
            int dw = std::min(270, width), dh = std::min(143, h - 8);
            if (panel && panel->menu == Menu::Player && !panel->ready)
                dh = panel->lookupMessage.empty() ? 80 : 98;
            if (panel && panel->menu == Menu::Edit)
                dh = std::min(dh, panel->editModel ? 134 : 108);
            dialog = {(w - dw) / 2, (h - dh) / 2, dw, dh};
            input = {dialog.x + 8, dialog.y + 26, dw - 72, 20};
            star = {dialog.x + dw - 30, dialog.y + 57, 20, 20};
            for (int i = 0; i < 4; ++i)
                tools[i] = {m + left - 20 - (3 - i) * 23, top + 24, 20, 20};
            editField = {dialog.x + 8, dialog.y + 26, dw - 16, 20};
            editStar = {dialog.x + 8, dialog.y + 53, dw - 16, 20};
            editArms = {dialog.x + 8, dialog.y + 79, dw - 16, 20};
            find = {input.x + input.w + 4, input.y, 52, 20};
            for (int i = 0; i < 3; ++i) {
                tabs[i] = {m + i * (left + 3) / 3, top, (i + 1) * (left + 3) / 3 - i * (left + 3) / 3 - 3,
                           20};
                if (left < 180) {
                    int tabWidth = (left - 65) / 2;
                    tabs[i] = {m + i * (tabWidth + 3), top, i == 2 ? left - 2 * (tabWidth + 3) : tabWidth,
                               20};
                }

                footer[i] = {w - m - button - (2 - i) * (button + 4), bottom + 5, button, 20};
                actions[i] = {dialog.x + 8 + i * (dw - 12) / 3, dialog.y + dh - 28, (dw - 12) / 3 - 4, 20};
            }
            thumb = std::clamp(h / 10, 20, 46);
            rowHeight = std::max(34, thumb + 8);
        }
        // Leave list selection, text editing and drag gestures on pointer-down.
        bool Click(Panel& panel, float x, float y, bool pressed, bool down) const {
            if (!pressed && (down || panel.heldButton < 0))
                return false;
            int target = -1, index = 0;
            const auto test = [&](Rect rect) {
                if (rect.Contains(x, y))
                    target = index;
                ++index;
            };
            if (panel.menu == Menu::Closed) {
                test(add);
                test(arms);
                for (auto r : tabs)
                    test(r);
                for (auto r : tools)
                    test(r);
                for (auto r : footer)
                    test(r);
            } else if (panel.menu == Menu::Player || panel.menu == Menu::Edit || panel.menu == Menu::Delete) {
                for (auto r : actions)
                    test(r);
                if (panel.menu == Menu::Player)
                    test(find);
                if (panel.menu == Menu::Edit) {
                    test(editStar);
                    if (panel.editModel)
                        test(editArms);
                }
            }
            if (pressed) {
                panel.heldMenu = panel.menu;
                panel.heldButton = target;
                return target < 0;
            }
            const bool activate = panel.heldMenu == panel.menu && panel.heldButton == target;
            panel.heldButton = -1;
            return activate;
        }
        // Mirror the resolution line across the divider. Keep hit boxes with the icons.
        int IconY(int rowY) const {
            return rowY + (rowHeight - 3) / 2 - 14;
        }
        Rect StarRect(int rowY) const {
            return {list.x + list.w - 28, IconY(rowY) - 2, 18, 16};
        }
        Rect EditRect(int rowY) const {
            return {list.x + list.w - 46, IconY(rowY) - 2, 18, 16};
        }
        Rect NameRect(int rowY) const {
            return {list.x + thumb + 9, rowY + (rowHeight - 3) / 2 - 14, list.w - thumb - 57, 14};
        }
        Rect Choice(Menu menu, int i) const {
            if (menu == Menu::Arms)
                return {arms.x, arms.y - 54 + i * 18, arms.w, 18};
            return {list.x + list.w - 118, tools[1].y + 20 + i * 18, 118, 18};
        }
    };
    inline bool JavaSize(int width, int height) {
        return width == 64 && (height == 32 || height == 64);
    }
    struct Row {
        std::string label, image, path, key, stamp;
        int y = 0, width = 0, height = 0;
        long long modified = 0;
        bool cape = false, slim = false, selected = false, favorite = false, local = false;
        std::string heading;
        int extent = 0;
        // Zero for user entries. Default ranks are independent of the active sort.
        int defaultRank = 0;
        bool Builtin() const {
            return defaultRank != 0;
        }
        bool Editable() const {
            return !Builtin() && !path.empty();
        }
        bool NoCape() const {
            return cape && path.empty();
        }
        bool BedrockOnly() const {
            return cape ? local : !path.empty() && !JavaSize(width, height);
        }
    };
    inline bool Before(const Row& a, const Row& b, Sort order) {
        if (a.cape != b.cape)
            return !a.cape;
        if (a.Builtin() != b.Builtin())
            return !a.Builtin();
        if (a.Builtin())
            return a.defaultRank < b.defaultRank;
        if (a.path.empty() != b.path.empty())
            return a.path.empty();
        if (a.BedrockOnly() != b.BedrockOnly())
            return a.cape ? a.BedrockOnly() : !a.BedrockOnly();
        if (order == Sort::Recent && a.modified != b.modified)
            return a.modified > b.modified;
        if (order == Sort::Resolution && a.width != b.width)
            return a.width > b.width;
        if (order == Sort::Favorites && a.favorite != b.favorite)
            return a.favorite;
        return a.label < b.label;
    }
    struct View {
        std::vector<Row> rows;
        int height = 0, hover = -1, toolHover = -1, choice = -1, model = 0, total = 0, position = 0;
        bool dirty = false, slim = false, canRemove = false, canDownload = false, overStar = false,
             overEdit = false, overName = false;
        ui::Scrollbar bar;

        // Headings and the compact No Cape button share one scroll coordinate system.
        void Arrange(int rowHeight, bool mixed) {
            height = 0;
            total = int(rows.size());
            const Row* previous = nullptr;
            for (auto& row : rows) {
                row.heading.clear();
                if (!row.NoCape() &&
                    (!previous || previous->NoCape() || previous->cape != row.cape ||
                     previous->Builtin() != row.Builtin() || previous->BedrockOnly() != row.BedrockOnly())) {
                    if (mixed)
                        row.heading = row.cape ? "Capes - " : "Skins - ";
                    row.heading += row.Builtin()       ? "Defaults"
                                   : row.BedrockOnly() ? "Bedrock Only"
                                   : row.cape          ? "Default"
                                                       : "ALL";
                    height += 17;
                }
                row.y = height;
                row.extent = row.NoCape() ? 24 : rowHeight;
                height += row.extent;
                previous = &row;
            }
        }
        int HitRow(int y) const {
            auto it = std::upper_bound(rows.begin(), rows.end(), y, [](int point, const Row& row) {
                return point < row.y;
            });
            if (it == rows.begin())
                return -1;
            --it;
            return y < it->y + it->extent - 3 ? int(it - rows.begin()) : -1;
        }
    };
    inline Texture CapeThumbnail(const std::vector<unsigned char>& pixels, int width, int height) {
        const int scale = width / 64;
        if (scale < 1 || width % 64 || height < scale * 17 || pixels.size() < size_t(width) * height * 4)
            return {};
        Texture result;
        result.width = scale * 10;
        result.height = scale * 16;
        result.pixels.resize(result.width * result.height * 4);
        for (int y = 0; y < result.height; ++y)
            std::copy_n(pixels.data() + 4 * ((y + scale) * width + scale), 4 * result.width,
                        result.pixels.data() + 4 * y * result.width);
        return result;
    }
    ui::SceneDoc Draw(int w, int h, const Layout&, const Panel&, const View&, const std::string& preview);
}
