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
    return 0;
} catch(const std::exception& error) {
    std::cerr<<error.what()<<std::endl;
    return 1;
}
