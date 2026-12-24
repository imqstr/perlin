#include "network/nethernet/ServerIdentity.hpp"

#include "util/Base64.hpp"

#include <openssl/bn.h>
#include <openssl/core_names.h>
#include <openssl/evp.h>
#include <openssl/bio.h>
#include <openssl/pem.h>
#include <openssl/rand.h>
#include <openssl/crypto.h>

#include <cerrno>
#include <cstring>
#include <system_error>
#ifdef _WIN32
#include <windows.h>
#else
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

#include <cstdio>
#include <filesystem>

#include <ctime>
#include <sstream>
#include <vector>

namespace perlin::server {
    namespace {
        constexpr int kTokenLifetimeSeconds = 60;
        constexpr int kCoordinateBytes = 48;

        std::string EscapeJson(const std::string& s) {
            std::string out;
            for (char c : s) {
                if (c == '"' || c == '\\') {
                    out += '\\';
                    out += c;
                } else {
                    out += c;
                }
            }
            return out;
        }

        std::string Coordinate(EVP_PKEY* key, const char* name) {
            BIGNUM* bn = nullptr;
            if (!key || EVP_PKEY_get_bn_param(key, name, &bn) != 1)
                return {};
            std::string raw(kCoordinateBytes, '\0');
            BN_bn2binpad(bn, reinterpret_cast<unsigned char*>(raw.data()), kCoordinateBytes);
            BN_free(bn);
            return raw;
        }
    }

    struct ServerIdentity::Impl {
        es384::Key key;
        std::string publicDer;
        std::string x, y;
    };

    ServerIdentity::ServerIdentity() : impl(std::make_unique<Impl>()) {
        Adopt(es384::Generate());
    }

    namespace {
        namespace fs = std::filesystem;
        enum class ReadResult { Missing, Loaded, Error };

        // Do not interpret an access error or corrupt PEM as a missing identity.
        ReadResult ReadKey(const fs::path& path, es384::Key& out, std::string& note) {
            std::error_code ec;
            const auto status = fs::symlink_status(path, ec);
            if (status.type() == fs::file_type::not_found &&
                (!ec || ec == std::errc::no_such_file_or_directory))
                return ReadResult::Missing;
            if (ec || !fs::is_regular_file(status)) {
                note = "cannot read identity " + path.string() +
                       (ec ? ": " + ec.message() : ": not a regular file");
                return ReadResult::Error;
            }
            // BIO avoids passing a FILE* across the OpenSSL/Windows CRT boundary.
            BIO* in = BIO_new_file(path.string().c_str(), "rb");
            if (!in) {
                note = "cannot open existing identity " + path.string();
                return ReadResult::Error;
            }
            // A key encrypted with a passphrase is not supported; never prompt a daemon on stdin.
            out = es384::Own(PEM_read_bio_PrivateKey(
                in, nullptr,
                [](char*, int, int, void*) {
                    return 0;
                },
                nullptr));
            BIO_free(in);
            EVP_PKEY* key = out.get();
            char group[80]{};
            size_t length = 0;
            EVP_PKEY_CTX* ctx = key ? EVP_PKEY_CTX_new(key, nullptr) : nullptr;
            const bool valid = key && EVP_PKEY_is_a(key, "EC") &&
                               EVP_PKEY_get_group_name(key, group, sizeof(group), &length) == 1 &&
                               (std::strcmp(group, "secp384r1") == 0 || std::strcmp(group, "P-384") == 0) &&
                               ctx && EVP_PKEY_check(ctx) == 1;
            EVP_PKEY_CTX_free(ctx);
            if (!valid) {
                out.reset();
                note = "existing identity " + path.string() +
                       " is not a valid unencrypted P-384 private key; restore it from backup";
                return ReadResult::Error;
            }
            return ReadResult::Loaded;
        }

        enum class PublishResult { Saved, Exists, Error };

        // Write a complete key to a private temporary file, then publish without replacing an existing
        // destination. A simultaneous startup can only win once; the other loads the winner's key.
        PublishResult PublishKey(const fs::path& path, EVP_PKEY* key, std::string& note) {
            BIO* mem = BIO_new(BIO_s_mem());
            char* bytes = nullptr;
            if (!mem || PEM_write_bio_PrivateKey(mem, key, nullptr, nullptr, 0, nullptr, nullptr) != 1) {
                BIO_free(mem);
                note = "could not encode server identity";
                return PublishResult::Error;
            }
            const long length = BIO_get_mem_data(mem, &bytes);
            const auto finish = [&](PublishResult result) {
                if (length > 0 && bytes)
                    OPENSSL_cleanse(bytes, static_cast<size_t>(length));
                BIO_free(mem);
                return result;
            };
            if (length <= 0)
                return finish(PublishResult::Error);
            std::error_code ec;
            if (!path.parent_path().empty())
                fs::create_directories(path.parent_path(), ec);
            if (ec) {
                note = "could not create identity directory: " + ec.message();
                return finish(PublishResult::Error);
            }
            unsigned char random[16];
            if (RAND_bytes(random, sizeof(random)) != 1) {
                note = "could not generate temporary identity filename";
                return finish(PublishResult::Error);
            }
            std::string suffix = ".tmp-";
            constexpr char hex[] = "0123456789abcdef";
            for (unsigned char c : random) {
                suffix += hex[c >> 4];
                suffix += hex[c & 15];
            }
            fs::path temp = path;
            temp += suffix;
            PublishResult result = PublishResult::Error;
#ifdef _WIN32
            HANDLE f = CreateFileW(temp.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL,
                                   nullptr);
            if (f == INVALID_HANDLE_VALUE) {
                note = "could not create temporary identity (Windows error " +
                       std::to_string(GetLastError()) + ")";
                return finish(result);
            }
            DWORD written = 0;
            const bool ok = WriteFile(f, bytes, static_cast<DWORD>(length), &written, nullptr) &&
                            written == static_cast<DWORD>(length) && FlushFileBuffers(f);
            const bool closed = CloseHandle(f) != 0;
            if (ok && closed) {
                // No MOVEFILE_REPLACE_EXISTING: an existing key is never overwritten.
                if (MoveFileExW(temp.c_str(), path.c_str(), MOVEFILE_WRITE_THROUGH))
                    result = PublishResult::Saved;
                else if (const DWORD e = GetLastError(); e == ERROR_ALREADY_EXISTS || e == ERROR_FILE_EXISTS)
                    result = PublishResult::Exists;
                else
                    note = "could not publish identity (Windows error " + std::to_string(e) + ")";
            } else {
                note = "could not write temporary identity";
            }
            DeleteFileW(temp.c_str());
#else
            const int f = ::open(temp.c_str(), O_WRONLY | O_CREAT | O_EXCL, S_IRUSR | S_IWUSR);
            if (f < 0) {
                note = "could not create temporary identity: " + std::string(std::strerror(errno));
                return finish(result);
            }
            size_t done = 0;
            while (done < static_cast<size_t>(length)) {
                const ssize_t n = ::write(f, bytes + done, static_cast<size_t>(length) - done);
                if (n < 0 && errno == EINTR)
                    continue;
                if (n <= 0)
                    break;
                done += static_cast<size_t>(n);
            }
            const bool synced = done == static_cast<size_t>(length) && ::fsync(f) == 0;
            const bool closed = ::close(f) == 0;
            if (synced && closed) {
                if (::link(temp.c_str(), path.c_str()) == 0) {
                    result = PublishResult::Saved;
                    const fs::path parent = path.parent_path().empty() ? fs::path(".") : path.parent_path();
                    const int dir = ::open(parent.c_str(), O_RDONLY | O_DIRECTORY);
                    if (dir >= 0) {
                        (void)::fsync(dir);
                        ::close(dir);
                    }
                } else if (errno == EEXIST) {
                    result = PublishResult::Exists;
                } else {
                    note = "could not publish identity: " + std::string(std::strerror(errno));
                }
            } else {
                note = "could not write temporary identity";
            }
            ::unlink(temp.c_str());
#endif
            return finish(result);
        }
    }

    bool ServerIdentity::LoadOrCreate(const std::string& path, std::string& note) {
        note.clear();
        if (path.empty()) {
            note = "no identity path configured";
            return false;
        }
        es384::Key loaded;
        const auto read = [&] {
            return ReadKey(std::filesystem::path(path), loaded, note);
        };
        auto status = read();
        if (status == ReadResult::Error)
            return false;
        if (status == ReadResult::Missing) {
            if (!Valid())
                Adopt(es384::Generate());
            if (!Valid()) {
                note = "could not generate a P-384 identity";
                return false;
            }
            switch (PublishKey(path, impl->key.get(), note)) {
            case PublishResult::Saved:
                note = "new identity saved to " + path;
                return true;
            case PublishResult::Exists:
                status = read();
                break;
            case PublishResult::Error:
                // Do not expose an ephemeral identity to players: a subsequent restart would reset trust.
                return false;
            }
        }
        if (status != ReadResult::Loaded) {
            if (note.empty())
                note = "identity disappeared during startup: " + path;
            return false;
        }
        Adopt(std::move(loaded));
        if (!Valid()) {
            note = "could not adopt identity " + path;
            return false;
        }
        note = "loaded from " + path;
        return true;
    }

    uint64_t ServerIdentity::NetworkId() const {
        if (!Valid())
            return 0;
        unsigned char digest[32]{};
        unsigned int length = 0;
        if (EVP_Digest(impl->publicDer.data(), impl->publicDer.size(), digest, &length, EVP_sha256(),
                       nullptr) != 1 ||
            length < 8)
            return 0;
        uint64_t id = 0;
        for (int i = 0; i < 8; ++i)
            id = (id << 8) | digest[i];
        return id == 0 ? 1 : id;
    }

    std::string ServerIdentity::Fingerprint() const {
        if (!Valid())
            return {};
        unsigned char digest[32];
        unsigned int len = 0;
        EVP_Digest(impl->publicDer.data(), impl->publicDer.size(), digest, &len, EVP_sha256(), nullptr);
        static const char* hex = "0123456789ABCDEF";
        std::string out;
        for (unsigned i = 0; i < len; i++) {
            if (i)
                out += ':';
            out += hex[digest[i] >> 4];
            out += hex[digest[i] & 15];
        }
        return out;
    }

    void ServerIdentity::Adopt(es384::Key key) {
        impl->key = std::move(key);
        impl->publicDer = es384::PublicDer(impl->key.get());
        impl->x = Coordinate(impl->key.get(), OSSL_PKEY_PARAM_EC_PUB_X);
        impl->y = Coordinate(impl->key.get(), OSSL_PKEY_PARAM_EC_PUB_Y);
    }

    ServerIdentity::~ServerIdentity() = default;

    bool ServerIdentity::Valid() const {
        return impl->key && !impl->publicDer.empty() && impl->x.size() == kCoordinateBytes &&
               impl->y.size() == kCoordinateBytes;
    }

    std::string ServerIdentity::SignDetached(const std::string& payload) const {
        return es384::SignDetached(impl->key.get(), payload);
    }

    std::string ServerIdentity::Token() const {
        if (!Valid())
            return {};
        const std::string header = "{\"alg\":\"ES384\",\"x5u\":\"" + B64Standard(impl->publicDer) + "\"}";
        const long long now = static_cast<long long>(std::time(nullptr));
        const std::string claims = "{\"cpk\":{\"crv\":\"P-384\",\"kty\":\"EC\",\"x\":\"" + B64Url(impl->x) +
                                   "\",\"y\":\"" + B64Url(impl->y) +
                                   "\"},\"exp\":" + std::to_string(now + kTokenLifetimeSeconds) +
                                   ",\"iat\":" + std::to_string(now) + "}";
        return es384::SignToken(impl->key.get(), header, claims);
    }

    std::string ServerIdentity::FingerprintPayload(const std::string& algorithm, const std::string& digest) {
        return "{\"fingerprint\":[{\"algorithm\":\"" + EscapeJson(algorithm) + "\",\"digest\":\"" +
               EscapeJson(digest) + "\"}]}";
    }

    std::string ServerIdentity::AnswerIdentity(const std::string& algorithm,
                                               const std::string& digest) const {
        const std::string fingerprints = SignDetached(FingerprintPayload(algorithm, digest));
        const std::string token = Token();
        if (fingerprints.empty() || token.empty())
            return {};
        const std::string assertion =
            "{\"fingerprints\":\"" + EscapeJson(fingerprints) + "\",\"token\":\"" + EscapeJson(token) + "\"}";
        const std::string envelope = "{\"assertion\":\"" + EscapeJson(assertion) +
                                     "\",\"idp\":{\"domain\":\"self\",\"protocol\":\"default\"}}";
        return B64Standard(envelope);
    }

    namespace {
        std::vector<std::string> Lines(const std::string& sdp) {
            std::vector<std::string> lines;
            std::istringstream in(sdp);
            std::string line;
            while (std::getline(in, line)) {
                if (!line.empty() && line.back() == '\r')
                    line.pop_back();
                if (!line.empty())
                    lines.push_back(line);
            }
            return lines;
        }

        std::string Join(const std::vector<std::string>& lines) {
            std::string out;
            for (const std::string& l : lines)
                out += l + "\r\n";
            return out;
        }
    }

    std::string AddAnswerIdentity(const std::string& sdp, const ServerIdentity& identity) {
        std::vector<std::string> lines = Lines(sdp);
        std::string algorithm, digest;
        for (const std::string& l : lines)
            if (l.starts_with("a=fingerprint:")) {
                const std::string v = l.substr(14);
                const size_t space = v.find(' ');
                if (space != std::string::npos) {
                    algorithm = v.substr(0, space);
                    digest = v.substr(space + 1);
                }
                break;
            }
        if (algorithm.empty())
            return sdp;
        const std::string value = identity.AnswerIdentity(algorithm, digest);
        if (value.empty())
            return sdp;
        size_t at = 0;
        while (at < lines.size() && !lines[at].starts_with("m="))
            at++;
        lines.insert(lines.begin() + static_cast<std::ptrdiff_t>(at), "a=identity:" + value);
        return Join(lines);
    }

    std::string AddHostCandidate(const std::string& sdp, const std::string& address, uint16_t port) {
        if (address.empty() || port == 0 || address == "0.0.0.0" || address == "::")
            return sdp;
        std::vector<std::string> lines = Lines(sdp);
        size_t insertAt = lines.size();
        for (size_t i = 0; i < lines.size(); i++) {
            const std::string& l = lines[i];
            if (l.starts_with("a=candidate:") && l.find(" " + address + " ") != std::string::npos)
                return sdp;
            if (l == "a=end-of-candidates")
                insertAt = i;
        }
        if (insertAt == lines.size()) {
            for (size_t i = 0; i < lines.size(); i++)
                if (lines[i].starts_with("a=candidate:"))
                    insertAt = i + 1;
        }
        lines.insert(lines.begin() + static_cast<std::ptrdiff_t>(insertAt),
                     "a=candidate:9 1 udp 2113937151 " + address + " " + std::to_string(port) +
                         " typ host generation 0");
        return Join(lines);
    }
}
