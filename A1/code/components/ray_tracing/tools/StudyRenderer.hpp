#pragma once
#include "CeladonScene.hpp"
#include <algorithm>
#include <array>
#include <filesystem>
#include <thread>

namespace Celadon {
    enum class GlassStage { Diffuse, Mirror, Fixed, Fresnel };
    using Pixel = std::array<unsigned char,3>;
    struct Settings {
        bool adaptive = false, independent = false, qmc = false;
        Subject subject = Subject::Celadon;
        std::filesystem::path hdr;
        float angle=0, exposure=1, ior=1.51f;
        bool denoise=true;
        float abbe=0; // Zero disables three-band dispersion.
        bool caustics=true;
        float roughness=.18f;
        GlassStage stage=GlassStage::Fresnel;
        bool opticalTest=false; // Neutral glass, pinhole, no film grain.
        unsigned seed=0;
        unsigned width = 640;
        unsigned samples = 128;
        unsigned bounces = 3;
        unsigned workers = std::clamp(std::thread::hardware_concurrency(), 1u, 16u);
    };

    std::vector<Pixel> render(const Settings&, const std::filesystem::path& outputPath = {});
}
