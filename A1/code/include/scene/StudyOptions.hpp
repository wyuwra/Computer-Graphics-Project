#pragma once

namespace NRenderer {
    struct Panorama {
        const char* title;
        const char* file;
        float yaw, exposure;
    };
    inline constexpr Panorama panoramas[] = {
        {"Lago d'Isola", "lago_disola.hdr", 63, .88f},
        {"Autumn Crossing", "autumn_crossing.hdr", 20, .49f},
        {"Noordhoek Sunset", "noordhoek_sunset.hdr", 7, .67f},
        {"Winter Lake", "winter_lake_01.hdr", 19, 1.47f}
    };
    inline constexpr int samplingPreset=6, indexPreset=8, dispersionPreset=9;
    inline constexpr float testIndices[]={1.f,1.33f,1.51f,2.42f};
    inline constexpr float testAbbe[]={0.f,60.f,30.f,15.f};
    inline constexpr Panorama stripes={"Grayscale bands","bands.hdr",11.25f,.52f};

    struct StudyOptions {
        int preset=0, panorama=0, sampler=1;
        int width=480, samples=32, bounces=10;
        float ior=1.51f, yaw=panoramas[0].yaw, exposure=panoramas[0].exposure;
        bool denoise=true, dispersion=false;
        float abbe=58.f;
        bool caustics=true;
        float roughness=.18f;
        int glassStage=3;
        int seed=0;

        bool opticalTest() const { return preset==indexPreset || preset==dispersionPreset; }

        // Start each experiment with its report settings. Do not leak the
        // test camera or glass parameters into the normal showcase scenes.
        void selectPreset(int next) {
            if (opticalTest() || preset==samplingPreset || next==samplingPreset ||
                next==indexPreset || next==dispersionPreset)
                *this=StudyOptions{};
            preset=next;
            if (!opticalTest() && preset!=samplingPreset) return;
            denoise=false;
            if (preset==samplingPreset) {
                panorama=3;
                samples=64;
                roughness=.15f;
                seed=1;
            } else {
                panorama=1;
                width=800;
                samples=24;
                dispersion=preset==dispersionPreset;
                abbe=15.f;
            }
            const auto& env=preset==dispersionPreset ? stripes : panoramas[panorama];
            yaw=env.yaw;
            exposure=env.exposure;
        }
    };
}
