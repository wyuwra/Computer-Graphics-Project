#pragma once

#include "scene/Scene.hpp"

#include <vector>

namespace Celadon {
    enum class Subject { Celadon, Glass, Pool, Perfume, Orb, Studio, Sampling };
    struct Surface {
        NRenderer::RGB color;
        float roughness;
        bool glaze = false;
        NRenderer::Vec3 ceramicCenter{0};
        float ior = 0; // Negative for a polished conductor, positive for a dielectric.
        NRenderer::RGB absorption{0};
        bool ripple = false;
    };

    struct Study {
        Subject subject = Subject::Celadon;
        NRenderer::Scene scene;
        std::vector<Surface> surfaces;
        NRenderer::Vec3 eye;
        NRenderer::Vec3 lookAt;
        NRenderer::Vec3 focusOn;
    };

    Study makeStudy();
    Study makeShowcase(Subject subject, float ior);
}

