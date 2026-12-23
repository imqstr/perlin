#include "world/level/levelgen/nether/WastesNoise.hpp"

#include "world/level/levelgen/bedrock/OverworldNoise.hpp"

#include <cmath>
#include <string>
#include <utility>

namespace perlin::server::nether {
    namespace {
        double Wrap(double x) {
            constexpr double period = 33554432.0;
            return x >= -period / 2 && x < period / 2 ? x : x - std::floor(x / period + 0.5) * period;
        }
    }

    bedrock::LegacyRandom PositionalSeed::Named(std::string_view name) const {
        uint32_t hash = 0;
        for (const unsigned char c : name) {
            hash = hash * 31u + c;
        }
        return bedrock::LegacyRandom(static_cast<int64_t>(static_cast<int32_t>(hash)) ^ seed);
    }

    WastesNoise::Layer::Layer(bedrock::LegacyRandom random, double layerFrequency, float layerAmplitude)
        : frequency(layerFrequency), amplitude(layerAmplitude) {
        for (double& o : origin) {
            o = random.NextDouble() * 256.0;
        }
        for (int i = 0; i < 256; ++i) {
            perm[static_cast<size_t>(i)] = static_cast<uint8_t>(i);
        }
        for (int i = 0; i < 256; ++i) {
            std::swap(perm[static_cast<size_t>(i)], perm[static_cast<size_t>(i + random.NextInt(256 - i))]);
        }
    }

    float WastesNoise::Layer::Sample(double x, double z) const {
        const double px = Wrap(x) + origin[0], py = origin[1], pz = Wrap(z) + origin[2];
        const int ix = static_cast<int>(std::floor(px)), iy = static_cast<int>(std::floor(py)),
                  iz = static_cast<int>(std::floor(pz));
        const float fx = static_cast<float>(px - static_cast<double>(ix)),
                    fy = static_cast<float>(py - static_cast<double>(iy)),
                    fz = static_cast<float>(pz - static_cast<double>(iz));
        const auto p = [&](int i) {
            return static_cast<int>(perm[static_cast<size_t>(i & 255)]);
        };
        const auto corner = [&](int dx, int dy, int dz) {
            return bedrock::Gradient(p(p(p(ix + dx) + iy + dy) + iz + dz), fx - static_cast<float>(dx),
                                     fy - static_cast<float>(dy), fz - static_cast<float>(dz));
        };
        const float u = bedrock::Fade(fx), v = bedrock::Fade(fy), w = bedrock::Fade(fz);
        const auto plane = [&](int dz) {
            return bedrock::Lerp(v, bedrock::Lerp(u, corner(0, 0, dz), corner(1, 0, dz)),
                                 bedrock::Lerp(u, corner(0, 1, dz), corner(1, 1, dz)));
        };
        return bedrock::Lerp(w, plane(0), plane(1));
    }

    WastesNoise::WastesNoise(bedrock::LegacyRandom random, int firstOctave, double baseAmplitude,
                             const std::vector<double>& octaves) {
        const int count = static_cast<int>(octaves.size());
        double frequency = std::pow(2.0, static_cast<double>(firstOctave));
        double amplitude = baseAmplitude * std::pow(0.5, static_cast<double>(-(count - 1))) /
                           (std::pow(0.5, static_cast<double>(-count)) - 1.0);
        struct Octave {
            int index;
            double frequency, amplitude;
        };
        std::vector<Octave> used;
        double sum = 0, deviation = 0;
        for (int i = 0; i < count; ++i, frequency *= 2.0, amplitude *= 0.5) {
            if (octaves[static_cast<size_t>(i)] == 0.0) {
                continue;
            }
            const double value = amplitude * octaves[static_cast<size_t>(i)];
            used.push_back({firstOctave + i, frequency, value});
            sum += std::abs(value);
            const double d = 0.2702247831245211 * std::abs(value);
            deviation += d * d;
        }
        const double normalization = (sum * 0.3333333333333333) / (std::sqrt(deviation) * std::sqrt(2.0));
        const PositionalSeed first(random), second(random);
        for (const Octave& o : used) {
            const std::string name = "octave_" + std::to_string(o.index);
            const float scaled = static_cast<float>(normalization * o.amplitude);
            layers.emplace_back(first.Named(name), o.frequency, scaled);
            layers.emplace_back(second.Named(name), o.frequency * 1.0181268882175227, scaled);
        }
    }

    float WastesNoise::At(int x, int z) const {
        float sum = 0.0f;
        for (const Layer& l : layers) {
            sum += l.amplitude * l.Sample(x * l.frequency, z * l.frequency);
        }
        return sum;
    }
}
