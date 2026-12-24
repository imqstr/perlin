#include "main/ServerLog.hpp"
#include "util/Log.hpp"
#include "util/Strings.hpp"
#include "util/ThreadName.hpp"

#include <miniz.h>

#include <chrono>
#include <cstdio>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <vector>

namespace perlin::server {
    namespace {
        std::mutex mutex;
        std::FILE* file = nullptr;

        std::tm LocalTime(std::time_t t) {
            std::tm out{};
#ifdef _WIN32
            localtime_s(&out, &t);
#else
            localtime_r(&t, &out);
#endif
            return out;
        }

        // A .gz file: header, raw deflate stream, crc32 and length (RFC 1952).
        bool GzipFile(const std::filesystem::path& from, const std::filesystem::path& to) {
            std::ifstream in(from, std::ios::binary);
            if (!in)
                return false;
            const std::vector<char> data((std::istreambuf_iterator<char>(in)),
                                         std::istreambuf_iterator<char>());
            size_t packedSize = 0;
            void* packed = tdefl_compress_mem_to_heap(data.data(), data.size(), &packedSize,
                                                      TDEFL_DEFAULT_MAX_PROBES | TDEFL_GREEDY_PARSING_FLAG);
            if (!packed && !data.empty())
                return false;
            std::ofstream out(to, std::ios::binary | std::ios::trunc);
            const unsigned char header[10] = {0x1f, 0x8b, 8, 0, 0, 0, 0, 0, 0, 0xff};
            out.write(reinterpret_cast<const char*>(header), sizeof header);
            if (packed)
                out.write(static_cast<const char*>(packed), static_cast<std::streamsize>(packedSize));
            mz_free(packed);
            const mz_ulong crc =
                mz_crc32(MZ_CRC32_INIT, reinterpret_cast<const unsigned char*>(data.data()), data.size());
            const uint32_t size = static_cast<uint32_t>(data.size());
            for (const uint32_t v : {static_cast<uint32_t>(crc), size})
                for (int i = 0; i < 4; i++)
                    out.put(static_cast<char>(v >> (8 * i)));
            return out.good();
        }

        void WriteServerLine(LogLevel level, std::string_view, std::string_view text) {
            constexpr const char* kNames[] = {"INFO", "WARN", "ERROR"};
            const std::tm now =
                LocalTime(std::chrono::system_clock::to_time_t(std::chrono::system_clock::now()));
            char stamp[16];
            std::strftime(stamp, sizeof stamp, "%H:%M:%S", &now);
            const std::string line = "[" + std::string(stamp) + "] [" +
                                     (ThreadName().empty() ? std::string("Worker") : ThreadName()) + "/" +
                                     kNames[static_cast<int>(level)] + "]: " + str::StripFormatting(text) +
                                     "\n";
            std::lock_guard lock(mutex);
            for (std::FILE* out : {level == LogLevel::Info ? stdout : stderr, file}) {
                if (out) {
                    std::fwrite(line.data(), 1, line.size(), out);
                    std::fflush(out);
                }
            }
        }
    }

    void StartServerLog(const std::string& dir) {
        namespace fs = std::filesystem;
        std::error_code ec;
        fs::create_directories(dir, ec);
        const fs::path latest = fs::path(dir) / "latest.log";
        if (fs::exists(latest, ec) && fs::file_size(latest, ec) > 0) {
            const auto written = fs::last_write_time(latest, ec);
            const auto sys = std::chrono::time_point_cast<std::chrono::system_clock::duration>(
                written - fs::file_time_type::clock::now() + std::chrono::system_clock::now());
            const std::tm day = LocalTime(std::chrono::system_clock::to_time_t(sys));
            char date[16];
            std::strftime(date, sizeof date, "%Y-%m-%d", &day);
            for (int n = 1; n < 10000; n++) {
                const fs::path archive =
                    fs::path(dir) / (std::string(date) + "-" + std::to_string(n) + ".log.gz");
                if (fs::exists(archive, ec))
                    continue;
                if (GzipFile(latest, archive))
                    fs::remove(latest, ec);
                break;
            }
        }
        file = std::fopen(latest.string().c_str(), "ab");
        logSink = WriteServerLine;
    }
}
