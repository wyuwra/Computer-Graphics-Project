#include "AreaLightSampler.hpp"

#include <algorithm>
#include <cmath>
#include <string>
#include <stdexcept>

namespace RayTracing
{
    using namespace NRenderer;

    namespace
    {
        bool finite(const Vec3& v) {
            return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z);
        }

        // Relative luminance; only the ratio between lights matters for selection.
        double luminance(const Vec3& c) {
            return 0.2126 * double(c.r) + 0.7152 * double(c.g) + 0.0722 * double(c.b);
        }
    }

    void AreaLightSampler::reset(const std::vector<AreaLight>& lights) {
        prepared.clear();
        totalWeight = 0;

        size_t index = 0;
        for (const auto& source : lights) {
            const Vec3 origin = source.position;
            const Vec3 edgeU = source.u;
            const Vec3 edgeV = source.v;
            const Vec3 radiance = source.radiance;
            const auto report = [index](const char* what) {
                throw std::invalid_argument(std::string("Area light #") + std::to_string(index)
                    + " " + what);
            };
            if (!finite(origin) || !finite(edgeU) || !finite(edgeV))
                report("has non-finite geometry.");
            if (!finite(radiance) || radiance.x < 0 || radiance.y < 0 || radiance.z < 0)
                report("needs finite, non-negative radiance.");

            const glm::dvec3 u(edgeU), v(edgeV);
            const auto cross = glm::cross(u, v);
            const double squaredArea = glm::dot(cross, cross);
            const float area = static_cast<float>(std::sqrt(squaredArea));
            if (!std::isfinite(area) || area <= 1e-8f)
                report("has a degenerate or out-of-range rectangle (check U and V).");

            PreparedAreaLight light;
            light.origin = origin;
            light.edgeU = edgeU;
            light.edgeV = edgeV;
            light.normal = Vec3(cross / std::sqrt(squaredArea));
            light.dualU = glm::cross(v, cross) / squaredArea;
            light.dualV = glm::cross(cross, u) / squaredArea;
            light.radiance = radiance;
            light.area = area;
            light.weight = luminance(radiance) * double(light.area);
            if (!std::isfinite(light.weight) || light.area <= 0)
                report("produces a non-finite sampling weight.");

            totalWeight += light.weight;
            prepared.push_back(light);
            ++index;
        }

        if (!std::isfinite(totalWeight))
            throw std::invalid_argument("Area light sampling weight overflows.");
    }

    std::optional<size_t> AreaLightSampler::closest(const RayCast::Ray& ray, float tMin,
        float tMax, std::optional<size_t> ignored) const {
        std::optional<size_t> hit;
        double closestT = tMax;
        for (size_t i = 0; i < prepared.size(); ++i) {
            if (ignored == i) continue;
            const auto& light = prepared[i];
            const glm::dvec3 direction(ray.direction), normal(light.normal);
            const auto origin = glm::dvec3(ray.origin) - glm::dvec3(light.origin);
            const double denominator = glm::dot(direction, normal);
            if (std::abs(denominator) < 1e-8) continue;
            const double t = -glm::dot(origin, normal) / denominator;
            if (t <= tMin || t >= closestT) continue;

            const auto offset = origin + t * direction;
            const double u = glm::dot(offset, light.dualU);
            const double v = glm::dot(offset, light.dualV);
            if (u < 0 || u > 1 || v < 0 || v > 1) continue;
            hit = i;
            closestT = t;
        }
        return hit;
    }

    size_t AreaLightSampler::pick(double u) const {
        if (!hasEmission())
            throw std::logic_error("AreaLightSampler::pick called with no emitting lights.");
        double target = std::clamp(u, 0.0, std::nextafter(1.0, 0.0)) * totalWeight;
        size_t lastEmitting = 0;
        for (size_t i = 0; i < prepared.size(); ++i) {
            const double weight = prepared[i].weight;
            if (weight == 0) continue;
            if (target < weight) return i;
            target -= weight;
            lastEmitting = i;
        }
        // Rounding at the top of the range can leave the target on the last boundary.
        return lastEmitting;
    }

    double AreaLightSampler::probability(size_t index) const {
        const double weight = prepared.at(index).weight;
        return hasEmission() ? weight / totalWeight : 0;
    }

    Vec3 AreaLightSampler::samplePoint(size_t index, double a, double b) const {
        const auto& light = prepared.at(index);
        const float s = static_cast<float>(std::clamp(a, 0.0, 1.0));
        const float t = static_cast<float>(std::clamp(b, 0.0, 1.0));
        return light.origin + s * light.edgeU + t * light.edgeV;
    }
}
