#include "client/systems/javashaders/ShaderUsage.hpp"

#include <gtest/gtest.h>
#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <cstring>
#include <random>
#include <string>
#include <vector>

using namespace perlin::jshader;

namespace {
    struct Reference {
        bool colorTex[kMaxColorTex] = {};
        bool shadowColor[2] = {};
        bool shadow = false;
        bool depth1 = false, depth2 = false;
        bool image[kMaxColorTex] = {};
    };

    Reference ReferenceScan(const std::string& text) {
        Reference reference;
        const size_t size = text.size();
        for (size_t i = 0; i < size;) {
            const unsigned char c = static_cast<unsigned char>(text[i]);
            if (!(std::isalpha(c) || c == '_')) {
                i++;
                continue;
            }
            size_t end = i + 1;
            while (end < size && (std::isalnum(static_cast<unsigned char>(text[end])) || text[end] == '_'))
                end++;
            const size_t length = end - i;
            if (length >= 5 && length <= 12) {
                const char* word = text.data() + i;
                const auto digits = [&](size_t prefix) {
                    return length > prefix && std::all_of(word + prefix, word + length, [](char d) {
                               return d >= '0' && d <= '9';
                           });
                };
                if (length > 8 && std::strncmp(word, "colortex", 8) == 0 && digits(8)) {
                    const int index = std::atoi(std::string(word + 8, length - 8).c_str());
                    if (index < kMaxColorTex)
                        reference.colorTex[index] = true;
                } else if (length == 5 && std::strncmp(word, "gaux", 4) == 0 && word[4] >= '1' &&
                           word[4] <= '4') {
                    reference.colorTex[3 + (word[4] - '0')] = true;
                } else if (length > 11 && std::strncmp(word, "shadowcolor", 11) == 0 && digits(11)) {
                    const int index = std::atoi(std::string(word + 11, length - 11).c_str());
                    if (index < 2) {
                        reference.shadowColor[index] = true;
                        reference.shadow = true;
                    }
                } else if (length == 6 && std::strncmp(word, "gcolor", 6) == 0) {
                    reference.colorTex[0] = true;
                } else if (length == 6 && std::strncmp(word, "gdepth", 6) == 0) {
                    reference.colorTex[1] = true;
                } else if (length == 7 && std::strncmp(word, "gnormal", 7) == 0) {
                    reference.colorTex[2] = true;
                } else if (length == 9 && std::strncmp(word, "composite", 9) == 0) {
                    reference.colorTex[3] = true;
                } else if (length == 11 && std::strncmp(word, "shadowcolor", 11) == 0) {
                    reference.shadowColor[0] = true;
                    reference.shadow = true;
                } else if ((length == 9 && std::strncmp(word, "shadowtex", 9) == 0) ||
                           ((length == 10 || length == 12) && std::strncmp(word, "shadowtex", 9) == 0 &&
                            (word[9] == '0' || word[9] == '1')) ||
                           (length == 6 && std::strncmp(word, "shadow", 6) == 0)) {
                    reference.shadow = true;
                }
            }
            i = end;
        }
        reference.depth1 = text.find("depthtex1") != std::string::npos;
        reference.depth2 = text.find("depthtex2") != std::string::npos;
        for (size_t at = text.find("colorimg"); at != std::string::npos; at = text.find("colorimg", at + 8)) {
            if (at > 0 && (std::isalnum(static_cast<unsigned char>(text[at - 1])) || text[at - 1] == '_'))
                continue;
            size_t end = at + 8;
            while (end < text.size() && std::isdigit(static_cast<unsigned char>(text[end])))
                end++;
            if (end == at + 8 || (end < text.size() &&
                                  (std::isalnum(static_cast<unsigned char>(text[end])) || text[end] == '_')))
                continue;
            const int index = std::atoi(text.substr(at + 8, end - at - 8).c_str());
            if (index >= 0 && index < kMaxColorTex)
                reference.image[index] = true;
        }
        return reference;
    }

    bool Same(const Reference& r, const ShaderUsage& u) {
        for (int i = 0; i < kMaxColorTex; i++)
            if (r.colorTex[i] != u.colorTex[static_cast<size_t>(i)] ||
                r.image[i] != u.colorImage[static_cast<size_t>(i)])
                return false;
        return r.shadowColor[0] == u.shadowColor[0] && r.shadowColor[1] == u.shadowColor[1] &&
               r.shadow == u.shadow && r.depth1 == u.depthTex1 && r.depth2 == u.depthTex2;
    }

    void Differential(const std::string& text, const std::string& label) {
        EXPECT_TRUE(Same(ReferenceScan(text), ScanShaderText(text))) << "matches original: " + label;
    }
}

TEST(ShaderUsage, ShadowDepthTextures) {
    EXPECT_FALSE(ScanShaderText("uniform sampler2D shadowtex0HW, shadowcolor0;").shadowTex1)
        << "single shadow depth";
    for (const char* name : {"shadowtex1", "shadowtex1HW", "watershadow", "shadowtex ## N"}) {
        auto merged = ScanShaderText("shadow");
        merged.Merge(ScanShaderText(name));
        EXPECT_TRUE(merged.shadowTex1) << name;
    }
}

TEST(ShaderUsage, MatchesTheReference) {
    const std::vector<std::string> corpus = {
        "",
        "uniform sampler2D colortex0, colortex7;",
        "uniform sampler2D colortex15; colortex16 colortex99999999999",
        "gcolor gdepth gaux1 gaux2 gaux3 gaux4 gaux5 gaux0",
        "uniform sampler2D gnormal; uniform sampler2D composite;",
        "shadowcolor0 shadowcolor1 shadowcolor2 shadowcolor",
        "shadowtex0 shadowtex1 shadowtex0HW shadowtex1HW shadowtex2 shadowtex",
        "shadow shadows myshadow shadow_ x_shadow",
        "depthtex0 depthtex1 depthtex2",
        "layout(rgba8) uniform image2D colorimg3; colorimg12 xcolorimg4 colorimg5x colorimg",
        "2colortex3 colortex 9colortex1",
        "colortex8colortex9 colortex3\ncolortex4;colortex5",
    };
    for (size_t i = 0; i < corpus.size(); i++)
        Differential(corpus[i], "corpus " + std::to_string(i));

    const std::vector<std::string> vocabulary = {
        "colortex", "gaux", "gcolor", "gdepth", "shadowcolor", "shadowtex", "shadow", "colorimg",
        "depthtex", "0",    "1",      "2",      "3",           "7",         "12",     "17",
        "HW",       "_",    " ",      "\n",     ";",           "x",         "9",      "watercolor"};
    std::mt19937 rng(12345);
    for (int trial = 0; trial < 20000; trial++) {
        std::string text;
        const int pieces = static_cast<int>(rng() % 12);
        for (int p = 0; p < pieces; p++)
            text += vocabulary[rng() % vocabulary.size()];
        Differential(text, "fuzz '" + text + "'");
    }
}

TEST(ShaderUsage, OnlyShadowSamplersNeedShadows) {
    const ShaderUsage water = ScanShaderText("uniform sampler2DShadow watershadow;");
    EXPECT_TRUE(water.shadow) << "watershadow requires shadow resources";
    EXPECT_FALSE(ScanShaderText("uniform sampler2D noise;").shadow)
        << "unrelated source does not use shadows";
}

TEST(ShaderUsage, MergeAccumulates) {
    ShaderUsage merged;
    merged.Merge(ScanShaderText("colortex2"));
    merged.Merge(ScanShaderText("colorimg4 depthtex1"));
    EXPECT_TRUE(merged.colorTex[2]) << "merge accumulates";
    EXPECT_TRUE(merged.colorImage[4]);
    EXPECT_TRUE(merged.depthTex1);
    EXPECT_FALSE(merged.depthTex2);
}
