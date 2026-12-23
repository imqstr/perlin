#pragma once
// Cubic terrain splines of the overworld router (offset, factor and jaggedness), built in the game's
// float arithmetic so every knot lands on the same value.

#include <memory>
#include <vector>

namespace perlin::server::bedrock {

    enum class SplineCoordinate { Continents, Erosion, Weirdness, Ridges };

    struct SplineInput {
        float continents, erosion, weirdness, ridges;
        float Get(SplineCoordinate c) const {
            switch (c) {
            case SplineCoordinate::Continents:
                return continents;
            case SplineCoordinate::Erosion:
                return erosion;
            case SplineCoordinate::Weirdness:
                return weirdness;
            case SplineCoordinate::Ridges:
                return ridges;
            }
            return 0.0f;
        }
    };

    class Spline {
    public:
        Spline(float constant) : constant(constant) {}
        Spline(SplineCoordinate coordinate, std::vector<float> locations, std::vector<Spline> values,
               std::vector<float> derivatives)
            : multipoint(true), coordinate(coordinate), locations(std::move(locations)),
              values(std::move(values)), derivatives(std::move(derivatives)) {}
        float Sample(const SplineInput& input) const;
        bool IsConstant() const {
            return !multipoint;
        }
        float Constant() const {
            return constant;
        }

    private:
        bool multipoint = false;
        float constant = 0.0f;
        SplineCoordinate coordinate = SplineCoordinate::Continents;
        std::vector<float> locations;
        std::vector<Spline> values;
        std::vector<float> derivatives;
    };

    float PeaksAndValleys(float weirdness);
    Spline OverworldOffset();
    Spline OverworldFactor();
    Spline OverworldJaggedness();
}
