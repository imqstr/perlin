#include "client/ui/engine/text/FontSystem.hpp"
#include "client/ui/engine/content/UiContent.hpp"
#include "client/ui/engine/UiBehaviourSwitches.hpp"
#include "client/ui/engine/UiServices.hpp"
#include "client/ui/engine/backend/IUiRenderBackend.hpp"
#include "client/ui/engine/text/FontFaces.hpp"
#include "client/ui/engine/text/TextLayout.hpp"
#include "client/ui/engine/text/TextMeasure.hpp"
#include "client/ui/engine/util/FiniteClamp.hpp"
#include "client/ui/engine/util/Utf8Decode.hpp"
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <functional>
#include <glm/vec2.hpp>
#include <map>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>
namespace perlin::ui::engine::text {
    namespace {
        constexpr std::size_t MaxTextBytes{ 8192 }, MaxEditBytes{ 65536 }, MaxLayouts{ 128 }, MaxCachedGlyphs{ 32768 };
        TextStyle clean(TextStyle s) {
            s.mSize = finiteClamp(s.mSize, 0, 0, 256);
            s.mWrapWidth = finiteClamp(s.mWrapWidth, 0, 0, 1.e7F);
            s.mLinePadding = finiteClamp(s.mLinePadding, 0, -256, 256);
            return s;
        }
        std::string substitute(std::string_view raw, const TextOptions& options, const content::StringTable* table) {
            if (options.mArguments.empty()) return std::string(raw);
            std::vector<std::string_view> args;
            for (const auto& arg : options.mArguments) {
                std::string_view value = arg;
                if (table && value.starts_with('%')) {
                    auto it = table->mEntries.find(value.substr(1));
                    if (it != table->mEntries.end()) value = it->second.mValue;
                }
                args.push_back(value.substr(0, MaxTextBytes));
            }
            std::string output;
            for (std::size_t i{}; i < raw.size(); ++i) {
                if (raw[i] == '$' && i + 1 < raw.size() && (raw[i + 1] == 's' || raw[i + 1] == 'd')) {
                    ++i;
                    continue;
                }
                output += raw[i];
            }
            auto replace = [&](std::size_t at, std::string_view arg) {
                const auto take = std::min(arg.size(), MaxTextBytes - at);
                output.replace(at, 2, arg.substr(0, take));
                if (output.size() > MaxTextBytes) output.resize(MaxTextBytes);
                return take;
            };
            std::size_t n{}, pos{};
            while ((pos = output.find('%', pos)) != output.npos) {
                if (pos + 1 == output.size() || (output[pos + 1] != 's' && output[pos + 1] != 'd')) {
                    ++pos;
                    continue;
                }
                replace(pos, n < args.size() ? args[n] : std::string_view{});
                ++n;
                if (pos && output[pos - 1] == '%') --pos;
            }
            for (pos = 0; (pos = output.find('%', pos)) != output.npos;) {
                if (pos + 1 == output.size() || output[pos + 1] < '0' || output[pos + 1] > '9') {
                    ++pos;
                    continue;
                }
                auto index = n + static_cast<unsigned>(output[pos + 1] - '0');
                if (index && index <= args.size())
                    pos += replace(pos, args[index - 1]);
                else
                    pos += 2;
            }
            return output;
        }
    } // namespace
    struct FontSystem::State {
        using Key = std::tuple<std::string, FontId, float, std::uint32_t, bool, TextAlign, float, float, TextOptions>;
        TextMatchFilter mFilter{};
        bool mFiltering{};
        FontFaces mFaces;
        GlyphCache mGlyphs{};
        std::map<Key, TextLayout> mLayouts{};
        std::deque<decltype(mLayouts)::iterator> mOrder{};
        std::size_t mGlyphCount{};
        TextOptions mOptions{};
        std::shared_ptr<const content::StringTable> mStrings{};
        std::vector<std::string> mNames{};
        std::map<std::string, FontId, std::less<>> mIds{};
        float mGuiScale{ 1 };
        std::vector<ObfuscationClock> mClocks{};
        std::uint64_t mGeneration{};
        State(IUiAssets& assets, IUiJobs& jobs, IUiRenderBackend& backend) : mFaces(assets, jobs, backend) {
            for (auto name : content::NativeFontNames)
                this->intern(name);
        }
        FontId intern(std::string_view name) {
            if (name.empty() || name.size() > 1024) return {};
            if (auto it = this->mIds.find(name); it != this->mIds.end()) return it->second;
            if (this->mNames.size() >= 8192) return {};
            FontId id{ static_cast<std::uint32_t>(this->mNames.size()) };
            this->mNames.emplace_back(name);
            this->mIds.emplace(this->mNames.back(), id);
            return id;
        }
        void invalidate() {
            this->mOrder.clear();
            this->mLayouts.clear();
            this->mGlyphs.clear();
            this->mGlyphCount = 0;
            ++this->mGeneration;
        }
        std::string_view name(FontId font) const {
            auto id = static_cast<std::size_t>(font);
            return id < this->mNames.size() ? std::string_view(this->mNames[id]) : "default";
        }
    };
    FontSystem::FontSystem(IUiAssets& assets, IUiJobs& jobs, IUiRenderBackend& backend)
        : mState(new State(assets, jobs, backend)) {
    }
    void FontSystem::ReleaseState::operator()(State* state) const noexcept {
        delete state;
    }
    void FontSystem::onFontsChanged(std::shared_ptr<const content::FontData> fonts) {
        this->mState->invalidate();
        this->mState->mClocks.clear();
        if (fonts)
            for (const auto& name : fonts->mRegistrationOrder)
                this->mState->intern(name);
        this->mState->mFaces.setFonts(std::move(fonts));
    }
    std::optional<std::uint32_t> FontAccess::texturePage(const FontSystem& system, std::uint32_t backendWord) {
        return system.mState->mFaces.texturePage(backendWord);
    }
    FontId FontAccess::font(FontSystem& system, std::string_view name) {
        return system.mState->intern(FontFaces::slot(name));
    }
    float FontAccess::size(std::string_view name) {
        if (name == "small") return .5F;
        if (name == "large") return 2.F;
        if (name == "extra_large") return 4.F;
        return 1.F;
    }
    void FontAccess::language(FontSystem& system, std::string_view locale, std::shared_ptr<const content::StringTable> strings) {
        auto& s = *system.mState;
        locale = locale.substr(0, 128);
        if (s.mFaces.mLocale == locale && s.mStrings == strings) return;
        if (s.mFaces.mLocale != locale) {
            s.mFaces.mLocale = locale;
            s.mFaces.reset();
        }
        s.mStrings = std::move(strings);
        s.invalidate();
    }
    void
    FontAccess::filter(FontSystem& system, bool playerEnabled, bool localEnabled, bool textContext, TextMatchFilter matcher) {
        auto& s = *system.mState;
        s.mFiltering = playerEnabled && localEnabled && textContext;
        s.mFilter = std::move(matcher);
        s.invalidate();
    }
    void FontAccess::options(FontSystem& system, TextOptions options) {
        options.mMaxHeight = finiteClamp(options.mMaxHeight, 0, 0, 1.e7F);
        if (options.mArguments.size() > 64) options.mArguments.resize(64);
        std::size_t remaining = MaxTextBytes;
        for (auto& arg : options.mArguments) {
            if (arg.size() > remaining) arg.resize(remaining);
            remaining -= arg.size();
        }
        system.mState->mOptions = std::move(options);
    }
    void FontAccess::switches(FontSystem& system, const UiBehaviourSwitches& switches) {
        auto& s = *system.mState;
        auto& old = s.mFaces.mSwitches;
        if (old.mLinearBitmapAtOddGuiScale != switches.mLinearBitmapAtOddGuiScale) s.invalidate();
        old.mLinearBitmapAtOddGuiScale = switches.mLinearBitmapAtOddGuiScale;
    }
    bool FontAccess::update(FontSystem& system, double, float guiScale) {
        auto& s = *system.mState;
        guiScale = finiteClamp(guiScale, 1, .01F, 256);
        bool changed = s.mFaces.update() || s.mGuiScale != guiScale;
        s.mGuiScale = guiScale;
        if (changed) s.invalidate();
        return changed;
    }
    unsigned FontAccess::queue(FontSystem& fonts, FontId id, float delta, float interval) {
        auto& s = *fonts.mState;
        auto index = static_cast<std::size_t>(id);
        if (index >= s.mNames.size()) index = 0;
        if (s.mClocks.size() <= index) s.mClocks.resize(index + 1);
        auto& clock = s.mClocks[index];
        clock.mStream = static_cast<std::uint32_t>(index + 1);
        clock.advance(delta, interval);
        return clock.mVariant;
    }
    bool ObfuscationClock::advance(float delta, float interval) {
        if (!this->mStream || !std::isfinite(delta) || delta <= 0 || !std::isfinite(interval) || interval <= 0) return false;
        const double elapsed = this->mRemainder + delta;
        const double steps = std::floor(elapsed / interval);
        this->mRemainder = std::fmod(elapsed, interval);
        if (steps < 1) return false;
        this->mRoll += static_cast<std::uint32_t>(std::fmod(steps, 4294967296.));
        auto random = this->mRoll + 0x9e3779b9U * this->mStream;
        for (;;) {
            random ^= random >> 16;
            random *= 0x7feb352dU;
            random ^= random >> 15;
            random *= 0x846ca68bU;
            random ^= random >> 16;
            if (random >= 6) break;
            random += 0x9e3779b9U;
        }
        const auto previous = this->mVariant;
        this->mVariant = random % 10;
        return previous != this->mVariant;
    }
    std::string FontAccess::translated(const FontSystem& fonts, std::string_view key, std::string argument) {
        const auto* table = fonts.mState->mStrings.get();
        if (!table) return argument;
        const auto it = table->mEntries.find(key);
        if (it == table->mEntries.end()) return argument;
        TextOptions options;
        options.mArguments.push_back(std::move(argument));
        return substitute(std::string_view(it->second.mValue).substr(0, MaxTextBytes), options, table);
    }
    std::uint64_t FontAccess::generation(const FontSystem& system) {
        return system.mState->mGeneration;
    }
    const TextLayout& FontSystem::layout(std::string_view input, const TextStyle& style) {
        auto& s = *this->mState;
        auto st = clean(style);
        const auto& o = s.mOptions;
        input = input.substr(0, o.mEditing ? MaxEditBytes : MaxTextBytes);
        State::Key key{ std::string(input), st.mFont,      st.mSize,        st.mColor, st.mShadow,
                        st.mAlign,          st.mWrapWidth, st.mLinePadding, o };
        if (auto it = s.mLayouts.find(key); it != s.mLayouts.end()) return it->second;
        if (o.mLocalize && s.mStrings) {
            auto it = s.mStrings->mEntries.find(input);
            if (it != s.mStrings->mEntries.end()) input = std::string_view(it->second.mValue).substr(0, MaxTextBytes);
        }
        auto text = o.mLocalize ? substitute(input, o, s.mStrings.get()) : std::string(input);
        if (o.mEnableProfanityFilter && s.mFiltering && s.mFilter) {
            std::vector<std::uint8_t> match(text.size());
            s.mFilter(text, match);
            std::string masked{};
            std::string_view rest = text;
            while (!rest.empty()) {
                auto before = rest;
                if (!takeUtf8(rest)) break;
                auto length = before.size() - rest.size();
                auto flags = std::span(match).subspan(text.size() - before.size(), length);
                if (std::ranges::any_of(flags, [](auto value) { return value != 0; }))
                    masked += '#';
                else
                    masked += before.substr(0, length);
            }
            text = std::move(masked);
        }
        MeasureContext ctx{ s.mFaces, s.mGlyphs, st, o, s.name(st.mFont), s.name(o.mBackup), s.mGuiScale };
        auto result = measureText(ctx, text);
        result.mFont = st.mFont;
        if (ctx.mFace == "UIFont" && s.mFaces.mLocale == "ja_JP") result.mFont = s.intern("SmoothSmall");
        const auto weight = result.mGlyphs.size() + (o.mEditing ? input.size() : 0);
        while (!s.mOrder.empty() && (s.mLayouts.size() >= MaxLayouts || s.mGlyphCount + weight > MaxCachedGlyphs)) {
            auto oldest = s.mOrder.front();
            s.mOrder.pop_front();
            s.mGlyphCount -= oldest->second.mGlyphs.size();
            if (std::get<TextOptions>(oldest->first).mEditing) s.mGlyphCount -= std::get<0>(oldest->first).size();
            s.mLayouts.erase(oldest);
        }
        auto it = s.mLayouts.emplace(std::move(key), std::move(result)).first;
        s.mOrder.push_back(it);
        s.mGlyphCount += weight;
        return it->second;
    }
    void FontSystem::emit(const TextLayout& layout, glm::vec2 origin, std::uint16_t clip, std::vector<UiQuad>& out) {
        FontAccess::emitVariant(layout, origin, clip, out, 0);
    }
    void FontAccess::emitVariant(
        const TextLayout& layout, glm::vec2 origin, std::uint16_t clip, std::vector<UiQuad>& out, unsigned selected
    ) {
        for (const auto& g : layout.mGlyphs) {
            auto q = g.mQuad;
            q.mRect.x += origin.x;
            q.mRect.y += origin.y;
            q.mClip = clip;
            if (g.mVariantSet && g.mVariantSet <= layout.mVariants.size()) {
                const auto& variant = layout.mVariants[g.mVariantSet - 1][selected % 10];
                q.mRect += variant.mRectDelta;
                q.mUvRect = variant.mUv;
                q.mTexture = variant.mTexture;
            }
            out.push_back(q);
        }
    }
} // namespace perlin::ui::engine::text
