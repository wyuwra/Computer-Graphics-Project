#include "StudyRenderer.hpp"
#include <charconv>
#include <cmath>
#include <iostream>
#include <stdexcept>
#include <string_view>

namespace Celadon {
        unsigned option(std::string_view value, unsigned low, unsigned high) {
            unsigned parsed = 0;
            const auto [end, error] = std::from_chars(value.data(), value.data() + value.size(), parsed);
            if (error != std::errc{} || end != value.data() + value.size() || parsed < low || parsed > high) {
                throw std::invalid_argument("Render option is outside the supported range.");
            }
            return parsed;
        }

}

int main(int argc, char** argv) {
    try {
        if (argc < 2 || argc > 11) {
            std::cerr << "Usage: CeladonStudy output.ppm [width] [samples] [bounces] [threads] [legacy|fixed|qmc|adaptive] [celadon|glass|pool|perfume|orb] [file.hdr] [yawDegrees] [exposure]\n";
            return 1;
        }
        Celadon::Settings settings;
        if (argc > 2) settings.width = Celadon::option(argv[2], 32, 4096);
        if (argc > 3) settings.samples = Celadon::option(argv[3], 1, 4096);
        if (argc > 4) settings.bounces = Celadon::option(argv[4], 1, 16);
        if (argc > 5) settings.workers = Celadon::option(argv[5], 1, 64);
        if (argc > 6) {
            const std::string_view mode(argv[6]);
            settings.adaptive = mode == "adaptive";
            settings.qmc = settings.adaptive || mode == "qmc";
            settings.independent = settings.qmc || mode == "fixed";
            if (!settings.independent && mode != "legacy") throw std::invalid_argument("Unknown sampling mode.");
            if (settings.adaptive && settings.samples < 16) throw std::invalid_argument("Adaptive mode needs at least 16 SPP.");
        }
        if (argc > 7) {
            const std::string_view scene(argv[7]);
            if (scene == "glass") settings.subject = Celadon::Subject::Glass;
            else if (scene == "pool") settings.subject = Celadon::Subject::Pool;
            else if (scene == "perfume") settings.subject = Celadon::Subject::Perfume;
            else if (scene == "orb") {
                if (argc<9) throw std::invalid_argument("Orb requires an HDR file.");
                settings.subject=Celadon::Subject::Orb;
                settings.hdr=argv[8];
                auto parse=[](std::string_view s) {
                    float x;
                    auto [end,ec]=std::from_chars(s.data(),s.data()+s.size(),x);
                    if(ec!=std::errc{} || end!=s.data()+s.size() || !std::isfinite(x))
                        throw std::invalid_argument("Invalid HDR option.");
                    return x;
                };
                if (argc>9) settings.angle=std::fmod(parse(argv[9]),360.f);
                if (argc>10) settings.exposure=parse(argv[10]);
                if (settings.hdr.empty() || !(settings.exposure>0 && settings.exposure<=100))
                    throw std::invalid_argument("Invalid panorama or exposure.");
            }
            else if (scene != "celadon") throw std::invalid_argument("Unknown scene.");
        }
        if (argc>8 && settings.subject!=Celadon::Subject::Orb)
            throw std::invalid_argument("HDR options require the orb scene.");
        Celadon::render(settings, argv[1]);
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
