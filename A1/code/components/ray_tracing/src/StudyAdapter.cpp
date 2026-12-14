#define NOMINMAX
#include "StudyRenderer.hpp"
#include "component/RenderComponent.hpp"
#include "server/Server.hpp"
#include <windows.h>
#include <stdexcept>

namespace StudyPlugin {
    class Advanced : public NRenderer::RenderComponent {
        void render(NRenderer::SharedScene scene) override try {
            using namespace Celadon;
            const auto& o = scene->study;
            constexpr Subject subjects[] = {Subject::Orb, Subject::Celadon, Subject::Glass,
                                            Subject::Pool, Subject::Perfume};
            if (unsigned(o.preset)>=std::size(subjects) || unsigned(o.panorama)>=std::size(NRenderer::panoramas)
                || unsigned(o.sampler)>2 || o.width<80 || o.width>2560 || o.samples<1 || o.samples>1024
                || o.bounces<2 || o.bounces>16 || (o.sampler==2 && o.samples<16)
                || !(o.ior>=1 && o.ior<=2.5f && o.exposure>0 && o.exposure<=10 && std::isfinite(o.yaw)))
                throw std::invalid_argument("Invalid A1 settings");
            Settings s;
            s.subject=subjects[o.preset];
            s.width=o.width;
            s.samples=o.samples;
            s.bounces=o.bounces;
            s.independent=true;
            s.adaptive=o.sampler==2;
            s.qmc=o.sampler!=0;
            s.denoise=o.denoise;
            if (s.subject==Subject::Orb) {
                wchar_t exe[32768];
                const auto length=GetModuleFileNameW(nullptr,exe,DWORD(std::size(exe)));
                if (!length || length>=std::size(exe)) throw std::runtime_error("Cannot locate executable");
                auto dir=std::filesystem::path(exe).parent_path();
                if (!std::filesystem::exists(dir/"hdr")) dir=dir.parent_path();
                s.hdr=dir/"hdr"/NRenderer::panoramas[o.panorama].file;
                s.ior=o.ior;
                s.angle=o.yaw;
                s.exposure=o.exposure;
            }
            const auto pixels=Celadon::render(s);
            std::vector<NRenderer::RGBA> rgba;
            rgba.reserve(pixels.size());
            for (const auto& p : pixels)
                rgba.emplace_back(p[0]/255.f,p[1]/255.f,p[2]/255.f,1.f);
            getServer().screen.set(rgba.data(),s.width,s.width*3/5);
            getServer().logger.log("A1 render complete: "+std::to_string(s.samples)+" samples/pixel");
        } catch (const std::exception& e) {
            getServer().logger.error(std::string("A1 render failed: ")+e.what());
        }
    };
    REGISTER_RENDERER(A1_PathTracing, "A1 preset scenes with built-in cameras. No scene import needed.", Advanced);
}
