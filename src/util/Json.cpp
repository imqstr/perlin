#include "util/Json.hpp"

namespace perlin::json {
    namespace {
        // The parser recurses once per level.
        constexpr int kMaxDepth = 256;

        bool TooDeep(std::string_view text) {
            int depth = 0;
            bool quoted = false;
            for (size_t i = 0; i < text.size(); i++) {
                const char c = text[i];
                if (quoted) {
                    i += c == '\\';
                    quoted = c != '"';
                } else if (c == '"') {
                    quoted = true;
                } else if (c == '{' || c == '[') {
                    if (++depth > kMaxDepth) {
                        return true;
                    }
                } else if (c == '}' || c == ']') {
                    depth--;
                }
            }
            return false;
        }

        // A large object builds its lookup table on the first search, which readers on two threads must not do.
        void BuildLookups(const Node& node) {
            if (const auto* array = node.get_if<Node::array_t>()) {
                for (const Node& child : *array) {
                    BuildLookups(child);
                }
            } else if (const auto* object = node.get_if<Node::object_t>()) {
                (void)object->find(std::string_view());
                for (const auto& [key, child] : *object) {
                    BuildLookups(child);
                }
            }
        }
    }

    Document::Document(Node tree) : value(std::move(tree)) {
        BuildLookups(value);
    }

    std::optional<Document> Document::Parse(std::string_view text, bool comments, std::string* error) {
        if (TooDeep(text)) {
            if (error) {
                *error = "nesting too deep";
            }
            return std::nullopt;
        }
        Node tree;
        const auto failed =
            comments
                ? glz::read<glz::opts{
                      .null_terminated = false, .comments = true, .error_on_unknown_keys = false}>(tree, text)
                : glz::read<glz::opts{.null_terminated = false, .error_on_unknown_keys = false}>(tree, text);
        if (failed) {
            if (error) {
                *error = glz::format_error(failed, text);
            }
            return std::nullopt;
        }
        return Document(std::move(tree));
    }

}
