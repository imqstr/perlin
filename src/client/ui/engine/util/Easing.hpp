#pragma once

#include <cmath>
#include <concepts>
#include <functional>
#include <numbers>
#include <type_traits>

namespace perlin::ui::engine {
    template<std::floating_point T>
    T easeLinear(T x) {
        return x;
    }

    template<std::floating_point T>
    T easeInSine(T x) {
        return static_cast<T>(1) - std::cos((x * std::numbers::pi_v<T>) / static_cast<T>(2));
    }

    template<std::floating_point T>
    T easeOutSine(T x) {
        return std::sin((x * std::numbers::pi_v<T>) / static_cast<T>(2));
    }

    template<std::floating_point T>
    T easeInOutSine(T x) {
        return -(std::cos(std::numbers::pi_v<T> * x) - static_cast<T>(1)) / static_cast<T>(2);
    }

    template<std::floating_point T>
    T easeInQuad(T x) {
        return x * x;
    }

    template<std::floating_point T>
    T easeOutQuad(T x) {
        return static_cast<T>(1) - (static_cast<T>(1) - x) * (static_cast<T>(1) - x);
    }

    template<std::floating_point T>
    T easeInOutQuad(T x) {
        constexpr auto half = static_cast<T>(0.5);
        constexpr auto two = static_cast<T>(2);

        return x < half
            ? two * x * x
            : static_cast<T>(1) - std::pow(-two * x + two, static_cast<T>(2)) / two;
    }

    template<std::floating_point T>
    T easeInCubic(T x) {
        return x * x * x;
    }

    template<std::floating_point T>
    T easeOutCubic(T x) {
        const auto val = static_cast<T>(1) - x;
        return static_cast<T>(1) - val * val * val;
    }

    template<std::floating_point T>
    T easeInOutCubic(T x) {
        constexpr auto half = static_cast<T>(0.5);
        constexpr auto two = static_cast<T>(2);

        return x < half
            ? static_cast<T>(4) * x * x * x
            : static_cast<T>(1) - std::pow(-two * x + two, static_cast<T>(3)) / two;
    }

    template<std::floating_point T>
    T easeInQuart(T x) {
        return x * x * x * x;
    }

    template<std::floating_point T>
    T easeOutQuart(T x) {
        const auto val = static_cast<T>(1) - x;
        return static_cast<T>(1) - val * val * val * val;
    }

    template<std::floating_point T>
    T easeInOutQuart(T x) {
        constexpr auto half = static_cast<T>(0.5);
        constexpr auto two = static_cast<T>(2);

        return x < half
            ? static_cast<T>(8) * x * x * x * x
            : static_cast<T>(1) - std::pow(-two * x + two, static_cast<T>(4)) / two;
    }

    template<std::floating_point T>
    T easeInQuint(T x) {
        return x * x * x * x * x;
    }

    template<std::floating_point T>
    T easeOutQuint(T x) {
        const auto val = static_cast<T>(1) - x;
        return static_cast<T>(1) - val * val * val * val * val;
    }

    template<std::floating_point T>
    T easeInOutQuint(T x) {
        constexpr auto half = static_cast<T>(0.5);
        constexpr auto two = static_cast<T>(2);

        return x < half
            ? static_cast<T>(16) * x * x * x * x * x
            : static_cast<T>(1) - std::pow(-two * x + two, static_cast<T>(5)) / two;
    }

    template<std::floating_point T>
    T easeInExpo(T x) {
        return x == static_cast<T>(0)
            ? static_cast<T>(0)
            : std::pow(static_cast<T>(2), static_cast<T>(10) * x - static_cast<T>(10));
    }

    template<std::floating_point T>
    T easeOutExpo(T x) {
        return x == static_cast<T>(1)
            ? static_cast<T>(1)
            : static_cast<T>(1) - std::pow(static_cast<T>(2), static_cast<T>(-10) * x);
    }

    template<std::floating_point T>
    T easeInOutExpo(T x) {
        constexpr auto zero = static_cast<T>(0);
        constexpr auto one = static_cast<T>(1);
        constexpr auto half = static_cast<T>(0.5);
        constexpr auto two = static_cast<T>(2);

        if (x == zero) {
            return zero;
        }

        if (x == one) {
            return one;
        }

        return x < half
            ? std::pow(two, static_cast<T>(20) * x - static_cast<T>(10)) / two
            : (two - std::pow(two, static_cast<T>(-20) * x + static_cast<T>(10))) / two;
    }

    template<std::floating_point T>
    T easeInCirc(T x) {
        return static_cast<T>(1) - std::sqrt(static_cast<T>(1) - x * x);
    }

    template<std::floating_point T>
    T easeOutCirc(T x) {
        const auto val = x - static_cast<T>(1);
        return std::sqrt(static_cast<T>(1) - val * val);
    }

    template<std::floating_point T>
    T easeInOutCirc(T x) {
        constexpr auto half = static_cast<T>(0.5);
        constexpr auto one = static_cast<T>(1);
        constexpr auto two = static_cast<T>(2);

        if (x < half) {
            const auto val = two * x;
            return (one - std::sqrt(one - val * val)) / two;
        }

        const auto val = -two * x + two;
        return (std::sqrt(one - val * val) + one) / two;
    }

    template<std::floating_point T>
    T easeInBack(T x) {
        constexpr auto c1 = static_cast<T>(1.70158);
        constexpr auto c3 = c1 + static_cast<T>(1);

        return c3 * x * x * x - c1 * x * x;
    }

    template<std::floating_point T>
    T easeOutBack(T x) {
        constexpr auto c1 = static_cast<T>(1.70158);
        constexpr auto c3 = c1 + static_cast<T>(1);

        const auto val = x - static_cast<T>(1);
        return static_cast<T>(1) + c3 * val * val * val + c1 * val * val;
    }

    template<std::floating_point T>
    T easeInOutBack(T x) {
        constexpr auto c1 = static_cast<T>(1.70158);
        constexpr auto c2 = c1 * static_cast<T>(1.525);
        constexpr auto half = static_cast<T>(0.5);
        constexpr auto two = static_cast<T>(2);

        if (x < half) {
            const auto val = two * x;
            return (val * val * ((c2 + static_cast<T>(1)) * val - c2)) / two;
        }

        const auto val = two * x - two;
        return (val * val * ((c2 + static_cast<T>(1)) * val + c2) + two) / two;
    }

    template<std::floating_point T>
    T easeInElastic(T x) {
        constexpr auto zero = static_cast<T>(0);
        constexpr auto one = static_cast<T>(1);
        constexpr auto two = static_cast<T>(2);
        constexpr auto c4 = (two * std::numbers::pi_v<T>) / static_cast<T>(3);

        if (x == zero) {
            return zero;
        }

        if (x == one) {
            return one;
        }

        return -std::pow(two, static_cast<T>(10) * x - static_cast<T>(10)) *
               std::sin((x * static_cast<T>(10) - static_cast<T>(10.75)) * c4);
    }

    template<std::floating_point T>
    T easeOutElastic(T x) {
        constexpr auto zero = static_cast<T>(0);
        constexpr auto one = static_cast<T>(1);
        constexpr auto two = static_cast<T>(2);
        constexpr auto c4 = (two * std::numbers::pi_v<T>) / static_cast<T>(3);

        if (x == zero) {
            return zero;
        }

        if (x == one) {
            return one;
        }

        return std::pow(two, static_cast<T>(-10) * x) *
                   std::sin((x * static_cast<T>(10) - static_cast<T>(0.75)) * c4) +
               one;
    }

    template<std::floating_point T>
    T easeInOutElastic(T x) {
        constexpr auto zero = static_cast<T>(0);
        constexpr auto one = static_cast<T>(1);
        constexpr auto two = static_cast<T>(2);
        constexpr auto half = static_cast<T>(0.5);
        constexpr auto c5 = (two * std::numbers::pi_v<T>) / static_cast<T>(4.5);

        if (x == zero) {
            return zero;
        }

        if (x == one) {
            return one;
        }

        if (x < half) {
            return -(std::pow(two, static_cast<T>(20) * x - static_cast<T>(10)) *
                     std::sin((static_cast<T>(20) * x - static_cast<T>(11.125)) * c5)) /
                   two;
        }

        return (std::pow(two, static_cast<T>(-20) * x + static_cast<T>(10)) *
                std::sin((static_cast<T>(20) * x - static_cast<T>(11.125)) * c5)) /
                   two +
               one;
    }

    template<std::floating_point T>
    T easeOutBounce(T x) {
        constexpr auto n1 = static_cast<T>(7.5625);
        constexpr auto d1 = static_cast<T>(2.75);

        if (x < static_cast<T>(1) / d1) {
            return n1 * x * x;
        }

        if (x < static_cast<T>(2) / d1) {
            x -= static_cast<T>(1.5) / d1;
            return n1 * x * x + static_cast<T>(0.75);
        }

        if (x < static_cast<T>(2.5) / d1) {
            x -= static_cast<T>(2.25) / d1;
            return n1 * x * x + static_cast<T>(0.9375);
        }

        x -= static_cast<T>(2.625) / d1;
        return n1 * x * x + static_cast<T>(0.984375);
    }

    template<std::floating_point T>
    T easeInBounce(T x) {
        return static_cast<T>(1) - easeOutBounce(static_cast<T>(1) - x);
    }

    template<std::floating_point T>
    T easeInOutBounce(T x) {
        constexpr auto half = static_cast<T>(0.5);
        constexpr auto one = static_cast<T>(1);
        constexpr auto two = static_cast<T>(2);

        return x < half
            ? (one - easeOutBounce(one - two * x)) / two
            : (one + easeOutBounce(two * x - one)) / two;
    }

    template<
        std::floating_point T,
        auto Start,
        auto End
    >
        requires (
            std::invocable<decltype(Start), T> &&
            std::invocable<decltype(End), T> &&
            std::same_as<T, std::invoke_result_t<decltype(Start), T>> &&
            std::same_as<T, std::invoke_result_t<decltype(End), T>>
        )
    T easeCombine(T x) {
        constexpr auto half = static_cast<T>(0.5);
        constexpr auto two = static_cast<T>(2);

        if (x < half) {
            return half * std::invoke(Start, x * two);
        }

        return half + half * std::invoke(End, (x - half) * two);
    }
}