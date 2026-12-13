#pragma once
#include "client/ui/engine/pch.hpp"

#include <cstddef>
#include <type_traits>
#include <utility>

namespace perlin::ui::engine {
    // A move-only callable holder. The engine targets platforms whose standard
    // library does not ship std::move_only_function, so this small equivalent
    // stores the callable behind a type-erased pointer and supports empty state.
    template <class Signature> class UniqueFunction;

    template <class R, class... Args> class UniqueFunction<R(Args...)> {
    public:
        UniqueFunction() noexcept = default;
        UniqueFunction(std::nullptr_t) noexcept {
        }
        template <class F, class = std::enable_if_t<
                               !std::is_same_v<std::decay_t<F>, UniqueFunction>
                               && std::is_invocable_r_v<R, std::decay_t<F>&, Args...>>>
        UniqueFunction(F&& callable) : mState{ new Model<std::decay_t<F>>{ std::forward<F>(callable) } } {
        }
        UniqueFunction(UniqueFunction&& other) noexcept : mState{ std::exchange(other.mState, nullptr) } {
        }
        UniqueFunction& operator=(UniqueFunction&& other) noexcept {
            if (this != &other) {
                this->reset();
                this->mState = std::exchange(other.mState, nullptr);
            }
            return *this;
        }
        UniqueFunction(const UniqueFunction&) = delete;
        UniqueFunction& operator=(const UniqueFunction&) = delete;
        ~UniqueFunction() {
            this->reset();
        }
        UniqueFunction& operator=(std::nullptr_t) noexcept {
            this->reset();
            return *this;
        }
        [[nodiscard]] explicit operator bool() const noexcept {
            return this->mState != nullptr;
        }
        [[nodiscard]] bool empty() const noexcept {
            return this->mState == nullptr;
        }
        void reset() noexcept {
            delete this->mState;
            this->mState = nullptr;
        }
        R operator()(Args... arguments) const {
            if (!this->mState) std::terminate();
            return this->mState->invoke(std::forward<Args>(arguments)...);
        }

    private:
        struct Concept {
            virtual ~Concept() = default;
            virtual R invoke(Args... arguments) = 0;
        };
        template <class F> struct Model final : Concept {
            template <class G> explicit Model(G&& callable) : mCallable{ std::forward<G>(callable) } {
            }
            R invoke(Args... arguments) override {
                if constexpr (std::is_void_v<R>)
                    mCallable(std::forward<Args>(arguments)...);
                else
                    return mCallable(std::forward<Args>(arguments)...);
            }
            F mCallable;
        };
        Concept* mState{};
    };
} // namespace perlin::ui::engine
