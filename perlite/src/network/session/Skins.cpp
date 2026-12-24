#include "network/session/Skins.hpp"

#include "util/Base64.hpp"
#include "util/Strings.hpp"

namespace perlin::server {
    namespace {
        int ImageSide(json::View v, const char* key, int fallback) {
            const int64_t n = v[key].int64(fallback);
            return n > 0 && n <= 1024 ? static_cast<int>(n) : fallback;
        }
    }

    std::array<uint8_t, 16> ParseUuid(const std::string& text, uint64_t fallbackSeed) {
        std::array<uint8_t, 16> text16{};
        int n = 0;
        for (size_t i = 0; i < text.size() && n < 32; i++) {
            const char c = text[i];
            int v;
            if (c >= '0' && c <= '9')
                v = c - '0';
            else if (c >= 'a' && c <= 'f')
                v = c - 'a' + 10;
            else if (c >= 'A' && c <= 'F')
                v = c - 'A' + 10;
            else
                continue;
            text16[static_cast<size_t>(n / 2)] =
                static_cast<uint8_t>((text16[static_cast<size_t>(n / 2)] << 4) | v);
            n++;
        }
        if (n != 32) {
            for (size_t i = 0; i < 16; i++)
                text16[i] = static_cast<uint8_t>((fallbackSeed * 0x9E3779B97F4A7C15ull) >> (i * 4));
        }
        std::array<uint8_t, 16> wire{};
        for (size_t i = 0; i < 8; i++) {
            wire[i] = text16[7 - i];
            wire[8 + i] = text16[15 - i];
        }
        return wire;
    }

    proto::Skin SkinFromClientData(json::View c) {
        proto::Skin s;
        s.skinId = c["SkinId"].str("Standard_Custom");
        s.skinResourcePack = B64UrlDecode(c["SkinResourcePatch"].str());
        s.skinData.width = ImageSide(c, "SkinImageWidth", 64);
        s.skinData.height = ImageSide(c, "SkinImageHeight", 64);
        const std::string rgba = B64UrlDecode(c["SkinData"].str());
        const size_t want =
            static_cast<size_t>(s.skinData.width) * static_cast<size_t>(s.skinData.height) * 4;
        s.skinData.data.assign(rgba.begin(), rgba.end());
        if (s.skinData.data.size() != want) {
            s.skinData.width = 64;
            s.skinData.height = 64;
            s.skinData.data.assign(64 * 64 * 4, 0x80);
        }
        s.capeData.width = ImageSide(c, "CapeImageWidth", 0);
        s.capeData.height = ImageSide(c, "CapeImageHeight", 0);
        const std::string cape = B64UrlDecode(c["CapeData"].str());
        if (cape.size() == static_cast<size_t>(s.capeData.width) * static_cast<size_t>(s.capeData.height) * 4)
            s.capeData.data.assign(cape.begin(), cape.end());
        else
            s.capeData = {};
        s.geometryData = B64UrlDecode(c["SkinGeometryData"].str());
        s.geometryDataVersion = c["SkinGeometryDataEngineVersion"].str();
        s.animationData = B64UrlDecode(c["SkinAnimationData"].str());
        s.capeId = c["CapeId"].str();
        s.fullSkinId = s.skinId + s.capeId;
        s.armSize = c["ArmSize"].str() == "slim" ? proto::SkinArmSize::Slim : proto::SkinArmSize::Wide;
        s.premium = c["PremiumSkin"].boolean();
        s.persona = c["PersonaSkin"].boolean();
        s.capeOnClassic = c["CapeOnClassicSkin"].boolean();
        if (const std::string color = c["SkinColor"].str(); color.size() > 1 && color[0] == '#') {
            if (uint64_t parsed; str::Parse(std::string_view(color).substr(1), parsed, 16)) {
                const uint32_t v = static_cast<uint32_t>(parsed);
                s.skinColor = static_cast<int32_t>(color.size() <= 7 ? (0xFF000000u | v) : v);
            }
        }
        for (json::View a : c["AnimatedImageData"].items()) {
            proto::SkinAnimationsEntry anim;
            anim.skinImage.width = ImageSide(a, "ImageWidth", 0);
            anim.skinImage.height = ImageSide(a, "ImageHeight", 0);
            const std::string frames = B64UrlDecode(a["Image"].str());
            if (frames.size() !=
                static_cast<size_t>(anim.skinImage.width) * static_cast<size_t>(anim.skinImage.height) * 4)
                continue;
            anim.skinImage.data.assign(frames.begin(), frames.end());
            anim.animationType = static_cast<uint32_t>(a["Type"].int64());
            anim.animationFrames = static_cast<float>(a["Frames"].number());
            anim.expressionType = static_cast<uint32_t>(a["AnimationExpression"].int64());
            s.animations.push_back(std::move(anim));
        }
        static const char* const kPieceNames[] = {"",
                                                  "persona_skeleton",
                                                  "persona_body",
                                                  "persona_skin",
                                                  "persona_bottom",
                                                  "persona_feet",
                                                  "persona_dress",
                                                  "persona_top",
                                                  "persona_high_pants",
                                                  "persona_hands",
                                                  "persona_outerwear",
                                                  "persona_facial_hair",
                                                  "persona_mouth",
                                                  "persona_eyes",
                                                  "persona_hair",
                                                  "persona_hood"};
        for (json::View piece : c["PersonaPieces"].items()) {
            proto::SkinPersonalPiecesEntry e;
            e.pieceId = piece["PieceId"].str();
            const std::string type = piece["PieceType"].str();
            for (size_t i = 1; i < std::size(kPieceNames); i++)
                if (type == kPieceNames[i])
                    e.pieceType = static_cast<proto::PersonaPieceType>(i);
            e.packId.bytes = ParseUuid(piece["PackId"].str(), 0);
            e.isDefaultPiece = piece["IsDefault"].boolean();
            e.productId = piece["ProductId"].str();
            s.personalPieces.push_back(std::move(e));
        }
        for (json::View tint : c["PieceTintColors"].items()) {
            proto::SkinPieceTintColorsEntry e;
            e.pieceType = tint["PieceType"].str();
            for (size_t i = 0; i < 4 && i < tint["Colors"].size(); i++) {
                const std::string col = tint["Colors"][i].str();
                if (col.size() > 1 && col[0] == '#')
                    if (uint64_t parsed; str::Parse(std::string_view(col).substr(1), parsed, 16))
                        e.colors[i] = static_cast<int32_t>(static_cast<uint32_t>(parsed));
            }
            s.pieceTintColors.push_back(std::move(e));
        }
        s.trusted = "true";
        return s;
    }
}
