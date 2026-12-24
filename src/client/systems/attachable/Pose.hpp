#pragma once
#include <glm/glm.hpp>

#include <cstdint>
#include <cstring>
#include <deque>
#include <limits>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace perlin::attachable {
    struct Bone;
    struct Geometry;

    struct BoneXform {
        glm::vec3 position{0.0f};
        glm::vec3 rotation{0.0f};
        glm::vec3 scale{1.0f};
        bool entityRelativeRotation = false;
    };

    // The bones that an animation moved. A reference to one stays valid until a bone is erased.
    class Pose {
    public:
        using value_type = std::pair<std::string, BoneXform>;
        using iterator = std::deque<value_type>::iterator;
        using const_iterator = std::deque<value_type>::const_iterator;

        // Clips can read where the bones of the skeleton rest.
        const Geometry* skeleton = nullptr;

        size_t slot(std::string_view name) {
            const uint64_t print = fingerprint(name);
            if (const size_t known = find(name, print); known != none) {
                return known;
            }
            bones.emplace_back(name, BoneXform{});
            marks.push_back({print});
            return marks.size() - 1;
        }
        BoneXform& bone(size_t slot) {
            return bones[slot].second;
        }
        glm::vec3 restRotation(size_t slot);
        // From the joint of the parent.
        glm::vec3 restTranslation(size_t slot);

        BoneXform& operator[](std::string_view name) {
            return bone(slot(name));
        }
        iterator find(std::string_view name) {
            const size_t known = find(name, fingerprint(name));
            return known == none ? bones.end() : bones.begin() + static_cast<std::ptrdiff_t>(known);
        }
        const_iterator find(std::string_view name) const {
            const size_t known = find(name, fingerprint(name));
            return known == none ? bones.end() : bones.begin() + static_cast<std::ptrdiff_t>(known);
        }
        const BoneXform& at(std::string_view name) const {
            const size_t known = find(name, fingerprint(name));
            if (known == none) {
                throw std::out_of_range("bone");
            }
            return bones[known].second;
        }
        bool contains(std::string_view name) const {
            return find(name, fingerprint(name)) != none;
        }
        void erase(std::string_view name) {
            const size_t known = find(name, fingerprint(name));
            if (known == none) {
                return;
            }
            if (known + 1 != marks.size()) {
                bones[known] = std::move(bones.back());
                marks[known] = marks.back();
            }
            bones.pop_back();
            marks.pop_back();
        }
        void clear() {
            bones.clear();
            marks.clear();
            skeleton = nullptr;
        }
        bool empty() const {
            return marks.empty();
        }
        iterator begin() {
            return bones.begin();
        }
        iterator end() {
            return bones.end();
        }
        const_iterator begin() const {
            return bones.begin();
        }
        const_iterator end() const {
            return bones.end();
        }

    private:
        static constexpr size_t none = std::numeric_limits<size_t>::max();
        struct Mark {
            uint64_t print = 0;
            const Geometry* searched = nullptr;
            const Bone* rest = nullptr;
        };

        const Bone* resting(size_t slot);
        static uint64_t fingerprint(std::string_view name) {
            uint64_t head = 0, tail = 0;
            const char* text = name.data();
            const size_t size = name.size();
            if (size >= 8) {
                std::memcpy(&head, text, 8);
                std::memcpy(&tail, text + size - 8, 8);
            } else if (size >= 4) {
                std::memcpy(&head, text, 4);
                std::memcpy(&tail, text + size - 4, 4);
            } else if (size > 0) {
                head = static_cast<unsigned char>(text[0]) | static_cast<unsigned char>(text[size / 2]) << 8 |
                       static_cast<unsigned char>(text[size - 1]) << 16;
            }
            return (head ^ size) * 0x9E3779B97F4A7C15ull ^ tail;
        }
        size_t find(std::string_view name, uint64_t print) const {
            for (size_t i = 0; i < marks.size(); ++i) {
                if (marks[i].print == print && bones[i].first == name) {
                    return i;
                }
            }
            return none;
        }

        std::deque<value_type> bones;
        std::vector<Mark> marks;
    };
}
