#pragma once

#include "scene/Light.hpp"
#include "geometry/vec.hpp"
#include "Ray.hpp"

#include <cstddef>
#include <optional>
#include <vector>

namespace RayTracing
{
    // A rectangle light flattened into the form the renderer needs:
    // point(a, b) = origin + a * edgeU + b * edgeV with a, b in [0, 1].
    // radiance is emitted only on the side the unit normal points to.
    struct PreparedAreaLight
    {
        NRenderer::Vec3 origin{0};
        NRenderer::Vec3 edgeU{0};
        NRenderer::Vec3 edgeV{0};
        NRenderer::Vec3 normal{0, 0, 1};
        NRenderer::Vec3 radiance{0};
        // Dual basis for finding the local coordinates of a ray intersection.
        glm::dvec3 dualU{0}, dualV{0};
        float area = 0;
        // Selection weight: emitted power is proportional to luminance * area.
        double weight = 0;
    };

    // Turns the scene's area lights into sampleable rectangles and draws points on them.
    // Sampling is uniform over the rectangle, so the area density is 1 / area and no
    // special-case maths is needed for short or long rectangles.
    class AreaLightSampler
    {
    public:
        // Throws std::invalid_argument for invalid geometry or radiance.
        void reset(const std::vector<NRenderer::AreaLight>& lights);

        bool empty() const { return prepared.empty(); }
        bool hasEmission() const { return totalWeight > 0; }
        size_t size() const { return prepared.size(); }
        const PreparedAreaLight& light(size_t index) const { return prepared.at(index); }

        // Finds the closest rectangle on either side, optionally excluding the target light.
        std::optional<size_t> closest(const RayCast::Ray& ray, float tMin, float tMax,
            std::optional<size_t> ignored = std::nullopt) const;

        // Requires hasEmission(). Chooses a light with probability proportional to its weight.
        size_t pick(double u) const;
        // Probability that pick() returns this light.
        double probability(size_t index) const;
        // Uniform point on light `index`; a and b in [0, 1).
        NRenderer::Vec3 samplePoint(size_t index, double a, double b) const;

    private:
        std::vector<PreparedAreaLight> prepared;
        double totalWeight = 0;
    };
}
