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
    struct StudyOptions {
        int preset=0, panorama=0, sampler=1;
        int width=480, samples=32, bounces=10;
        float ior=1.51f, yaw=panoramas[0].yaw, exposure=panoramas[0].exposure;
        bool denoise=true;
    };
}
