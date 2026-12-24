#include "client/systems/javashaders/ShaderUsage.hpp"
#include "client/systems/javashaders/GlslTokens.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <charconv>
#include <cstdint>
#include <string>
#include <vector>

namespace perlin::jshader {
    namespace {
        constexpr size_t kMinIdentifier = 5, kMaxIdentifier = 12;

        enum CharClass : uint8_t { Other, Digit, Letter };
        constexpr auto kCharClass = [] {
            std::array<uint8_t, 256> classes{};
            for (int c = '0'; c <= '9'; c++)
                classes[static_cast<size_t>(c)] = Digit;
            for (int c = 'a'; c <= 'z'; c++)
                classes[static_cast<size_t>(c)] = classes[static_cast<size_t>(c - 'a' + 'A')] = Letter;
            classes['_'] = Letter;
            return classes;
        }();

        bool IdentifierStart(char c) {
            return kCharClass[static_cast<unsigned char>(c)] == Letter;
        }
        bool IdentifierPart(char c) {
            return kCharClass[static_cast<unsigned char>(c)] != Other;
        }

        std::string_view NextIdentifier(std::string_view text, size_t& at) {
            while (at < text.size() && !IdentifierStart(text[at]))
                at++;
            const size_t begin = at;
            while (at < text.size() && IdentifierPart(text[at]))
                at++;
            return text.substr(begin, at - begin);
        }

        bool AllDigits(std::string_view s) {
            return !s.empty() && std::all_of(s.begin(), s.end(), [](char d) {
                return d >= '0' && d <= '9';
            });
        }

        int Number(std::string_view digits) {
            // Preserve the zero fallback when the decimal suffix is out of range.
            int value = 0;
            std::from_chars(digits.data(), digits.data() + digits.size(), value);
            return value;
        }

        // Dynamic indices and macros reserve the same two fallback outputs.
        constexpr size_t kUnknownFragmentOutputs = 2;

        size_t FragmentDataCount(const std::vector<glsl::Tok>& tokens, size_t index) {
            if (index + 3 >= tokens.size() || tokens[index + 1].text != "[" ||
                tokens[index + 3].text != "]" || !AllDigits(tokens[index + 2].text))
                return kUnknownFragmentOutputs;
            const int location = std::min(Number(tokens[index + 2].text), kMaxColorTex - 1);
            return static_cast<size_t>(location + 1);
        }

        bool ShadowSampler(std::string_view word) {
            if (word == "shadow" || word == "watershadow" || word == "shadowtex")
                return true;
            constexpr std::string_view prefix = "shadowtex";
            // Preserve the permissive two-character suffix accepted for hardware samplers.
            if (word.starts_with(prefix) &&
                (word.size() == prefix.size() + 1 || word.size() == prefix.size() + 3))
                return word[prefix.size()] == '0' || word[prefix.size()] == '1';
            return false;
        }

        void Classify(std::string_view word, ShaderUsage& usage) {
            if (word.size() < kMinIdentifier || word.size() > kMaxIdentifier ||
                (word[0] != 'c' && word[0] != 'g' && word[0] != 's' && word[0] != 'w'))
                return;
            constexpr std::string_view colorPrefix = "colortex";
            constexpr std::string_view shadowPrefix = "shadowcolor";
            if (word.starts_with(colorPrefix) && AllDigits(word.substr(colorPrefix.size()))) {
                const int index = Number(word.substr(colorPrefix.size()));
                if (index < kMaxColorTex)
                    usage.colorTex[static_cast<size_t>(index)] = true;
            } else if (word.size() == 5 && word.starts_with("gaux") && word[4] >= '1' && word[4] <= '4') {
                // gaux1 through gaux4 alias colortex4 through colortex7.
                constexpr size_t firstAuxTexture = 4;
                usage.colorTex[firstAuxTexture + static_cast<size_t>(word[4] - '1')] = true;
            } else if (word.starts_with(shadowPrefix) && AllDigits(word.substr(shadowPrefix.size()))) {
                const int index = Number(word.substr(shadowPrefix.size()));
                if (index < kMaxShadowColor) {
                    usage.shadowColor[static_cast<size_t>(index)] = true;
                    usage.shadow = true;
                }
            } else if (word == "gcolor") {
                usage.colorTex[0] = true;
            } else if (word == "gdepth") {
                usage.colorTex[1] = true;
            } else if (word == "gnormal") {
                usage.colorTex[2] = true;
            } else if (word == "composite") {
                usage.colorTex[3] = true;
            } else if (word == "shadowcolor") {
                usage.shadowColor[0] = true;
                usage.shadow = true;
            } else if (ShadowSampler(word)) {
                usage.shadow = true;
            }
        }

        void ScanColorImages(std::string_view text, ShaderUsage& usage) {
            constexpr std::string_view kPrefix = "colorimg";
            for (size_t at = text.find(kPrefix); at != std::string_view::npos;
                 at = text.find(kPrefix, at + kPrefix.size())) {
                if (at > 0 && IdentifierPart(text[at - 1]))
                    continue;
                size_t end = at + kPrefix.size();
                while (end < text.size() && std::isdigit(static_cast<unsigned char>(text[end])))
                    end++;
                if (end == at + kPrefix.size() || (end < text.size() && IdentifierPart(text[end])))
                    continue;
                const int index = Number(text.substr(at + kPrefix.size(), end - at - kPrefix.size()));
                if (index >= 0 && index < kMaxColorTex)
                    usage.colorImage[static_cast<size_t>(index)] = true;
            }
        }
    }

    void ShaderUsage::Merge(const ShaderUsage& other) {
        for (size_t i = 0; i < colorTex.size(); i++) {
            colorTex[i] = colorTex[i] || other.colorTex[i];
            colorImage[i] = colorImage[i] || other.colorImage[i];
        }
        for (size_t i = 0; i < shadowColor.size(); i++)
            shadowColor[i] = shadowColor[i] || other.shadowColor[i];
        shadow = shadow || other.shadow;
        shadowTex1 = shadowTex1 || other.shadowTex1;
        depthTex1 = depthTex1 || other.depthTex1;
        depthTex2 = depthTex2 || other.depthTex2;
    }

    size_t FragmentOutputCount(const std::string& text) {
        // This is allocation planning, not shader reflection. Overestimation is
        // safe; the linked program determines the exact attachment order.
        if (!text.contains("gl_Frag") && !text.contains("out"))
            return 0;
        const auto tokens = glsl::Lex(text);
        size_t count = 0, implicit = 0;
        int braceDepth = 0, parenthesisDepth = 0;
        int explicitLocation = -1;
        for (size_t i = 0; i < tokens.size(); ++i) {
            const auto& word = tokens[i].text;
            if (tokens[i].kind == glsl::Tok::Directive) {
                if (word.contains("gl_FragData"))
                    count = std::max(count, kUnknownFragmentOutputs);
                if (word.contains("gl_FragColor"))
                    count = std::max<size_t>(count, 1);
                continue;
            }
            if (word == "gl_FragColor")
                count = std::max<size_t>(count, 1);
            if (word == "gl_FragData")
                count = std::max(count, FragmentDataCount(tokens, i));
            if (word == "{") {
                ++braceDepth;
                explicitLocation = -1;
            }
            if (word == "}") {
                --braceDepth;
                explicitLocation = -1;
            }
            if (word == "(")
                ++parenthesisDepth;
            if (word == ")")
                --parenthesisDepth;
            if (word == ";")
                explicitLocation = -1;
            if (braceDepth != 0)
                continue;
            if (word == "location" && parenthesisDepth == 1 && i + 2 < tokens.size() &&
                tokens[i + 1].text == "=" && AllDigits(tokens[i + 2].text))
                explicitLocation = std::min(Number(tokens[i + 2].text), kMaxColorTex - 1);
            if (word == "out" && parenthesisDepth == 0) {
                if (explicitLocation >= 0)
                    count = std::max(count, static_cast<size_t>(explicitLocation + 1));
                else
                    ++implicit;
                explicitLocation = -1;
            }
        }
        // Explicit outputs plus implicit ones can require additional slots.
        return std::min<size_t>(kMaxColorTex, count + implicit);
    }

    ShaderUsage ScanShaderText(std::string_view text) {
        ShaderUsage usage;
        size_t at = 0;
        for (std::string_view word = NextIdentifier(text, at); !word.empty(); word = NextIdentifier(text, at))
            Classify(word, usage);
        // shadowtex1HW uses the same texture. With watershadow present,
        // the legacy "shadow" sampler also resolves to index one. Keep
        // the snapshot for token-pasting macros we cannot prove unused.
        usage.shadowTex1 = text.contains("shadowtex1") || text.contains("watershadow") || text.contains("##");
        usage.depthTex1 = text.contains("depthtex1");
        usage.depthTex2 = text.contains("depthtex2");
        ScanColorImages(text, usage);
        return usage;
    }

}
