#pragma once
#include "geometry/vec.hpp"
#include <cmath>
#include <stdexcept>

namespace RayTracing {
    struct DielectricScatter {
        NRenderer::Vec3 normal, reflected, transmitted{0};
        float reflectance = 1;
        bool entering = true;
        bool totalInternalReflection = false;
    };

    // An air/dielectric boundary. Outward normal defines the material interior.
    inline DielectricScatter scatterDielectric(NRenderer::Vec3 direction,
        NRenderer::Vec3 outward, float ior) {
        if (!std::isfinite(ior) || ior <= 0)
            throw std::invalid_argument("Dielectric ior must be finite and positive.");
        direction = glm::normalize(direction);
        outward = glm::normalize(outward);
        DielectricScatter result;
        result.entering = glm::dot(direction, outward) < 0;
        result.normal = result.entering ? outward : -outward;
        result.reflected = glm::normalize(glm::reflect(direction, result.normal));
        if (ior == 1.0f) {
            result.reflectance = 0;
            result.transmitted = direction;
            return result;
        }
        const float ni = result.entering ? 1.0f : ior;
        const float nt = result.entering ? ior : 1.0f;
        const float eta = ni / nt;
        const float ci = glm::clamp(-glm::dot(direction, result.normal), 0.0f, 1.0f);
        const float sin2t = eta * eta * glm::max(0.0f, 1 - ci * ci);
        if (sin2t > 1) {
            result.totalInternalReflection = true;
            return result;
        }
        const float ct = std::sqrt(glm::max(0.0f, 1 - sin2t));
        result.transmitted = glm::normalize(eta * direction + (eta * ci - ct) * result.normal);
        // Exact unpolarized Fresnel reflectance, averaged over s and p polarization.
        const float rs = (ni * ci - nt * ct) / (ni * ci + nt * ct);
        const float rp = (nt * ci - ni * ct) / (nt * ci + ni * ct);
        result.reflectance = glm::clamp(0.5f * (rs * rs + rp * rp), 0.0f, 1.0f);
        return result;
    }
}
