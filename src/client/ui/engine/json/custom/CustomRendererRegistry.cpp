#include "client/ui/engine/json/custom/ICustomRenderer.hpp"
#include <functional>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
namespace perlin::ui::engine::json {
    void CustomRendererRegistry::add(std::string_view name, UniqueFunction<std::unique_ptr<ICustomRenderer>()> factory) {
        if (factory)
            this->mFactories.insert_or_assign(std::string{ name }, std::move(factory));
        else
            this->mFactories.erase(std::string{ name });
    }
    std::unique_ptr<ICustomRenderer> CustomRendererRegistry::create(std::string_view name) const {
        auto it = this->mFactories.find(std::string{ name });
        return it == this->mFactories.end() ? nullptr : it->second();
    }
} // namespace perlin::ui::engine::json
