#pragma once
#include "client/ui/JsonUi.hpp"
#include "client/systems/resources/FontKind.hpp"
#include "client/systems/sprites/UiTextureMeta.hpp"
#include <jsonui/detail/UiLayout.hpp>

namespace perlin::ui {
    using jsonui::engine::FactoryItem;
    using jsonui::engine::UiData;
    using jsonui::engine::AnimHost;
    using jsonui::engine::LNode;

    using jsonui::engine::EvaluationCache;
    using jsonui::engine::LayoutDigest;

    // Older external jsonui checkouts only expose the tree overload.
    template <class Cache> uint64_t CachedLayoutDigest(Cache& cache) {
        if constexpr (requires { cache.Digest(); })
            return cache.Digest();
        else
            return LayoutDigest(*cache.Tree());
    }

    struct UiServices : jsonui::engine::UiServices {};

    // The host gives variables to the items of a factory, as $actionbar_text. Packs use them to choose
    // controls, so each distinct set of them compiles the template again.
    class FactoryTemplates {
    public:
        void Bind(UiServices& services, std::function<UiLibrary&()> library,
                  std::function<void(Node&)> prepare = {});
        // The library changed.
        void Clear();

    private:
        struct Entry {
            std::string key;
            Vars vars;
            std::shared_ptr<Node> node;
        };
        using Entries = std::unordered_multimap<size_t, Entry>;

        std::shared_ptr<Node> Find(const DeferredFactory& factory, const Vars& vars);

        std::function<UiLibrary&()> library;
        std::function<void(Node&)> prepare;
        Entries recent, older;
        std::unordered_set<std::string> missing;
    };

    std::unique_ptr<LNode> EvaluateTree(const Node& root, const UiData& data, const UiServices& services,
                                        float guiW, float guiH);

    // Incremental evaluation: reuses every control of the previous result whose bindings did not
    // change. The result belongs to `cache`; call cache.Reset() when the compiled tree is rebuilt.
    const LNode* EvaluateTree(const Node& root, const UiData& data, const UiServices& services,
                              EvaluationCache& cache, float guiW, float guiH);
}
