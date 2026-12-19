#define NOMINMAX
#include "StudyRenderer.hpp"
#include "component/RenderComponent.hpp"
#include "server/Server.hpp"
#include <windows.h>
#include <iostream>
#include <stdexcept>

using namespace NRenderer;
using Image = std::vector<Celadon::Pixel>;

Image run(StudyOptions options) {
    auto component=getServer().componentFactory.createComponent<RenderComponent>("Render","A1_PathTracing");
    if (!component) throw std::runtime_error("Missing A1 plugin");
    auto scene=std::make_shared<Scene>();
    scene->study=options;
    auto& screen=getServer().screen;
    component->exec([]{},[]{},scene);
    if (!screen.isUpdated() || screen.getWidth()!=options.width || screen.getHeight()!=options.width*3/5)
        throw std::runtime_error("Missing screen update");
    auto pixels=screen.getPixels();
    Image result(screen.getWidth()*screen.getHeight());
    for (size_t i=0;i<result.size();++i) for (int c=0;c<3;++c)
        result[i][c]=static_cast<unsigned char>(std::lround(pixels[i][c]*255));
    screen.release();
    return result;
}

int main(int argc,char** argv) try {
    if (argc!=2 || !LoadLibraryW(std::filesystem::absolute(argv[1]).c_str()))
        throw std::runtime_error("Could not load RayTracing.dll");
    StudyOptions o;
    o.width=100;
    o.samples=16;
    const auto base=run(o);
    Celadon::Settings s;
    s.subject=Celadon::Subject::Orb;
    s.width=o.width;
    s.samples=o.samples;
    s.bounces=o.bounces;
    s.hdr=std::filesystem::path("hdr")/panoramas[0].file;
    s.angle=o.yaw;
    s.exposure=o.exposure;
    s.independent=s.qmc=true;
    if (base!=Celadon::render(s)) throw std::runtime_error("Screen pixels differ from standalone render");
    o.denoise=s.denoise=false;
    const auto original=run(o);
    o.dispersion=true;
    o.abbe=20;
    const auto split=run(o);
    if (split==original) throw std::runtime_error("Dispersion ignored");
    // Compare each band with a separate monochromatic reference render.
    const double nd=o.ior;
    const double b=(nd-1.0)/(o.abbe*(1./(486.1*486.1)-1./(656.3*656.3)));
    constexpr double wavelengths[]={656.3,587.6,486.1};
    for (int c=0;c<3;++c) {
        const double w=wavelengths[c];
        s.ior=float(nd+b*(1./(w*w)-1./(587.6*587.6)));
        const auto expected=Celadon::render(s);
        for (size_t i=0;i<split.size();++i)
            if (split[i][c]!=expected[i][c]) throw std::runtime_error("Incorrect dispersion band");
    }
    o.ior=1.f;
    const auto air=run(o);
    o.dispersion=false;
    if (air!=run(o)) throw std::runtime_error("Dispersion at unit IOR");
    o.denoise=true;
    o.ior=1.33f;
    if (run(o)==base) throw std::runtime_error("IOR had no effect");
    o.ior=1.51f;
    o.panorama=1;
    if (run(o)==base) throw std::runtime_error("HDR had no effect");
    for (int i=1;i<=4;++i) {
        o.preset=i;
        o.sampler=i%3;
        o.denoise=i%2==0;
        if (run(o)==base) throw std::runtime_error("Preset ignored");
    }
    o=StudyOptions{};
    o.preset=5;
    o.width=160;
    o.samples=8;
    o.denoise=false;
    o.caustics=false;
    const auto shadow=run(o);
    o.caustics=true;
    const auto lit=run(o);
    int bright=0, changed=0;
    for (size_t i=0;i<lit.size();++i) {
        if(lit[i]!=shadow[i]) ++changed;
        if(lit[i][1]>shadow[i][1]+50 && i%o.width>o.width/2) ++bright;
        for (int c=0;c<3;++c)
            if(lit[i][c]<shadow[i][c]) throw std::runtime_error("Negative caustic flux");
    }
    if (bright<10 || changed>lit.size()/2) throw std::runtime_error("Expected localized focus");
    o.dispersion=true;
    o.abbe=20;
    if (run(o)==lit) throw std::runtime_error("Studio dispersion ignored");
    o=StudyOptions{};
    o.preset=6;
    o.denoise=false;
    o.width=100;
    o.samples=16;
    const auto lowDiscrepancy=run(o);
    s=Celadon::Settings{};
    s.subject=Celadon::Subject::Sampling;
    s.width=o.width;
    s.samples=o.samples;
    s.bounces=o.bounces;
    s.hdr=std::filesystem::path("hdr")/panoramas[0].file;
    s.angle=o.yaw;
    s.exposure=o.exposure;
    s.independent=s.qmc=true;
    s.denoise=false;
    s.workers=1;
    if (Celadon::render(s)!=lowDiscrepancy) throw std::runtime_error("Sampling plugin mismatch");
    s.seed=1;
    const auto changedSeed=Celadon::render(s);
    s.workers=3;
    if (changedSeed==lowDiscrepancy || Celadon::render(s)!=changedSeed)
        throw std::runtime_error("Sampling seed ignored or depends on thread count");
    o.seed=1;
    if (run(o)!=changedSeed) throw std::runtime_error("Sampling seed not forwarded");
    o.seed=0;
    s.seed=0;
    o.sampler=0;
    const auto random=run(o);
    o.sampler=2;
    const auto adaptive=run(o);
    if (random==lowDiscrepancy || adaptive==random || adaptive==lowDiscrepancy)
        throw std::runtime_error("Sampling strategy ignored");
    o.sampler=1;
    o.roughness=.42f;
    if (run(o)==lowDiscrepancy) throw std::runtime_error("Roughness ignored");
    o=StudyOptions{};
    o.width=96;
    o.samples=8;
    o.denoise=false;
    o.preset=7;
    o.caustics=false;
    Image previous;
    for (int stage=0;stage<4;++stage) {
        o.glassStage=stage;
        const auto current=run(o);
        if (current==previous) throw std::runtime_error("Glass stage ignored");
        previous=current;
    }
    o.caustics=true;
    const auto focused=run(o);
    if (focused==previous) throw std::runtime_error("Steps caustics ignored");
    o.dispersion=true;
    if (run(o)==focused) throw std::runtime_error("Steps dispersion ignored");
    for (int preset : {indexPreset,dispersionPreset}) {
        o.selectPreset(preset);
        o.width=160;
        s=Celadon::Settings{};
        s.subject=Celadon::Subject::Orb;
        s.opticalTest=s.independent=s.qmc=true;
        s.denoise=false;
        s.width=o.width;
        s.samples=24;
        s.bounces=10;
        const auto& env=preset==indexPreset ? panoramas[1] : stripes;
        s.hdr=std::filesystem::path("hdr")/env.file;
        s.angle=env.yaw;
        s.exposure=env.exposure;
        for (int i=0;i<4;++i) {
            if (preset==indexPreset) o.ior=s.ior=testIndices[i];
            else {
                o.abbe=s.abbe=testAbbe[i];
                o.dispersion=i!=0;
            }
            const auto result=run(o);
            if (result!=Celadon::render(s) || result==previous)
                throw std::runtime_error("Optical preset mismatch");
            previous=result;
        }
    }
    o.selectPreset(samplingPreset);
    if (o.panorama!=3 || o.seed!=1 || o.roughness!=.15f || o.samples!=64 || o.opticalTest())
        throw std::runtime_error("Sampling defaults mismatch");
    return 0;
} catch(const std::exception& error) {
    std::cerr<<error.what()<<std::endl;
    return 1;
}
