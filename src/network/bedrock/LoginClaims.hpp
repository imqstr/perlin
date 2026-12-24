#pragma once
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace perlin::claims {

    struct Header {
        std::string alg = "ES384";
        std::string x5u;
    };

    struct Multiplayer {
        std::string cpk;
        std::string xid = "0";
        std::string xname;
        std::string identity;
        std::string leguuid;
        std::string mid;
        std::string iss = "self";
        std::string aud = "api://auth-minecraft-services/multiplayer";
        int64_t iat = 0;
        int64_t nbf = 0;
        int64_t exp = 0;
    };

    struct Fingerprint {
        std::string algorithm;
        std::string digest;
    };

    struct Fingerprints {
        std::vector<Fingerprint> fingerprint;
    };

    struct Assertion {
        std::string fingerprints;
        std::string token;
    };

    struct IdentityProvider {
        std::string domain;
        std::string protocol = "default";
    };

    struct Envelope {
        std::string assertion;
        IdentityProvider idp;
    };

    struct Chain {
        std::vector<std::string> chain{""};
    };

    struct ChainLink {
        int64_t exp = 0;
        int64_t nbf = 0;
        std::string identityPublicKey;
        bool certificateAuthority = true;
    };

    struct ExtraData {
        std::string displayName;
        std::string identity;
        std::string XUID;
    };

    struct SelfSignedLink {
        int64_t exp = 0;
        int64_t nbf = 0;
        std::string identityPublicKey;
        ExtraData extraData;
    };

    struct Identity {
        std::string Certificate;
        int AuthenticationType = 2;
        std::string Token;
    };

    // The identity of current clients, without the certificate chain.
    struct TokenIdentity {
        int AuthenticationType = 2;
        std::string Token;
    };

    struct SkinAnimation {
        int AnimationExpression = 0;
        double Frames = 0;
        std::string Image;
        int ImageHeight = 0;
        int ImageWidth = 0;
        int Type = 0;
    };

    struct PersonaPiece {
        bool IsDefault = false;
        std::string PackId;
        std::string PieceId;
        std::string PieceType;
        std::string ProductId;
    };

    struct PersonaPieceTintColor {
        std::vector<std::string> Colors;
        std::string PieceType;
    };

    // The client writes its keys sorted, and leaves out the optional ones it has no value for.
    struct ClientData {
        std::vector<SkinAnimation> AnimatedImageData;
        std::string ArmSize = "wide";
        std::string CapeData;
        std::string CapeId;
        int CapeImageHeight = 0;
        int CapeImageWidth = 0;
        bool CapeOnClassicSkin = false;
        int ClientEditorConnectionIntent = 0;
        bool ClientIsEditorCapable = false;
        int64_t ClientRandomId = 0;
        bool CompatibleWithClientSideChunkGen = false;
        int CurrentInputMode = 1;
        int DefaultInputMode = 1;
        std::string DeviceId;
        std::string DeviceModel;
        int DeviceOS = 0;
        bool FilterProfanity = false;
        std::string GameVersion;
        int GraphicsMode = 1;
        int GuiScale = 0;
        std::string LanguageCode = "en_US";
        int MaxViewDistance = 32;
        int MemoryTier = 4;
        std::optional<std::string> Nonce;
        bool OverrideSkin = false;
        std::vector<PersonaPiece> PersonaPieces;
        bool PersonaSkin = false;
        std::vector<PersonaPieceTintColor> PieceTintColors;
        std::string PlatformOfflineId;
        std::string PlatformOnlineId;
        int PlatformType = 0;
        std::optional<std::string> PlayFabId;
        bool PremiumSkin = false;
        std::string ProfileHash;
        std::string SelfSignedId;
        std::string ServerAddress;
        std::string SkinAnimationData;
        std::string SkinColor = "#0";
        std::string SkinData;
        std::string SkinGeometryData;
        std::string SkinGeometryDataEngineVersion;
        std::string SkinId;
        int SkinImageHeight = 64;
        int SkinImageWidth = 64;
        std::string SkinResourcePatch;
        std::string ThirdPartyName;
        std::optional<bool> ThirdPartyNameOnly;
        bool TrustedSkin = false;
        int UIProfile = 0;
    };

}
