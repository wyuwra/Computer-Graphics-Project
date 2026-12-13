#include "RayTracingRenderer.hpp"
#include "Dielectric.hpp"
#include "importer/ScnImporter.hpp"
#include "asset/SceneBuilder.hpp"
#include "component/RenderComponent.hpp"
#include "server/Server.hpp"
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <Windows.h>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
using namespace NRenderer;
using PW = Property::Wrapper;
namespace NRenderer {
    void Asset::genPreviewGlBuffersPerNode(NodeItem&) {}
    void Asset::genPreviewGlBuffersPerLight(LightItem&) {}
}
int checks = 0;
void require(bool ok, const char* label) {
    if (!ok) throw std::runtime_error(label);
    ++checks; std::cout << "PASS " << label << '\n';
}
void expectColor(RGB actual, RGB expected, const char* label) {
    require(std::isfinite(actual.r) && std::isfinite(actual.g) && std::isfinite(actual.b)
        && glm::length(actual - expected) < 1e-4f, label);
}
std::vector<RGBA> image(SharedScene scene) {
    RayTracing::RayTracingRenderer renderer(scene);
    auto result = renderer.render();
    auto [pixels,w,h] = result;
    std::vector<RGBA> copy(pixels,pixels + size_t(w)*h);
    renderer.release(result); return copy;
}
RGB center(SharedScene scene) { return RGB{image(scene)[1]}; }
void addPlane(SharedScene scene, Vec3 p, Vec3 u, Vec3 v, Vec3 n, unsigned m) {
    Plane plane; plane.position=p; plane.u=u; plane.v=v; plane.normal=glm::normalize(n);
    plane.material.setIndex(m); scene->planeBuffer.push_back(plane);
}
SharedScene base(float ior = 1.5f) {
    auto scene=std::make_shared<Scene>();
    scene->renderOption.width=scene->renderOption.height=2;
    scene->renderOption.depth=2;
    scene->ambient.type=Ambient::Type::CONSTANT; scene->ambient.constant=RGB{1};
    Material glass; glass.type=2; glass.registerProperty("ior",PW::FloatType{ior});
    glass.registerProperty("absorbed",PW::RGBType{RGB{1}}); scene->materials.push_back(glass);
    for (const RGB color : {RGB{0.4f,0,0}, RGB{0,0,0.4f}}) {
        Material m; m.type=1; m.registerProperty("ambientColor",PW::RGBType{color});
        m.registerProperty("diffuseColor",PW::RGBType{RGB{0}});
        m.registerProperty("specularColor",PW::RGBType{RGB{0}}); scene->materials.push_back(m);
    }
    return scene;
}
void boundaryTests() {
    using RayTracing::scatterDielectric;
    const Vec3 n{0,0,-1};
    auto s=scatterDielectric(Vec3{0,0,1},n,1.5f);
    require(s.entering && !s.totalInternalReflection,"normal incidence enters glass");
    expectColor(s.transmitted,Vec3{0,0,1},"normal transmission preserves direction");
    require(std::abs(s.reflectance-0.04f)<1e-6f,"air/glass normal Fresnel reflectance is 4 percent");
    s=scatterDielectric(Vec3{std::sqrt(0.5f),0,std::sqrt(0.5f)},n,1.5f);
    require(std::abs(s.transmitted.x-std::sqrt(0.5f)/1.5f)<1e-6f,"air-to-glass direction obeys Snell's law");
    s=scatterDielectric(Vec3{0.5f,0,std::sqrt(0.75f)},Vec3{0,0,1},1.5f);
    require(!s.entering && !s.totalInternalReflection,"glass exit swaps the incident and transmitted media");
    require(std::abs(s.transmitted.x-0.75f)<1e-6f,"glass-to-air exit bends away from the normal");
    s=scatterDielectric(Vec3{std::sqrt(0.75f),0,0.5f},Vec3{0,0,1},1.5f);
    require(s.totalInternalReflection && s.reflectance==1,"above-critical incidence gives pure total reflection");
    expectColor(s.reflected,Vec3{std::sqrt(0.75f),0,-0.5f},"total reflection reverses the normal component");
    s=scatterDielectric(Vec3{1,0,0},n,1.5f);
    require(std::isfinite(s.reflectance) && s.reflectance==1,"grazing incidence stays finite");
    const Vec3 d=glm::normalize(Vec3{0.9f,0,0.1f});
    s=scatterDielectric(d,n,1);
    require(s.reflectance==0 && !s.totalInternalReflection,"equal refractive indices have no Fresnel reflection");
    expectColor(s.transmitted,d,"index-matched transmission has no angular distortion");
    for (float invalid : {0.0f,-1.0f,std::numeric_limits<float>::quiet_NaN()}) {
        bool rejected=false;
        try { scatterDielectric(Vec3{0,0,1},n,invalid); } catch (const std::invalid_argument&) { rejected=true; }
        require(rejected,"invalid refractive index is rejected");
    }
}
void transportTests() {
    auto scene=base();
    addPlane(scene,Vec3{-2,-2,0},Vec3{4,0,0},Vec3{0,4,0},Vec3{0,0,-1},0);
    addPlane(scene,Vec3{-2,-2,-5},Vec3{4,0,0},Vec3{0,4,0},Vec3{0,0,1},1);
    addPlane(scene,Vec3{-2,-2,3},Vec3{4,0,0},Vec3{0,4,0},Vec3{0,0,-1},2);
    expectColor(center(scene),glm::sqrt(RGB{0.016f,0,0.384f}),"reflection and transmission mix in linear color space");
    scene->renderOption.depth=0;
    expectColor(center(scene),RGB{0},"Depth 0 terminates dielectric transport");

    scene=base(1);
    Sphere sphere; sphere.position=Vec3{0}; sphere.radius=1; sphere.material.setIndex(0);
    scene->sphereBuffer.push_back(sphere);
    addPlane(scene,Vec3{-2,-2,3},Vec3{4,0,0},Vec3{0,4,0},Vec3{0,0,-1},2);
    expectColor(center(scene),glm::sqrt(RGB{0,0,0.4f}),"a closed index-matched sphere transmits through entry and exit");
    scene->renderOption.depth=1;
    expectColor(center(scene),RGB{0},"a closed sphere requires two boundary interactions");
    scene->renderOption.depth=2;
    scene->materials[0].properties.clear();
    scene->materials[0].registerProperty("ior",PW::FloatType{1.5f});
    expectColor(center(scene),glm::sqrt(RGB{0,0,0.4f*0.96f*0.96f}),"both glass interfaces apply Fresnel transmission");
    scene->materials[0].properties.clear();
    scene->materials[0].registerProperty("ior",PW::FloatType{1});
    scene->materials[0].registerProperty("absorbed",PW::RGBType{RGB{0.5f}});
    expectColor(center(scene),glm::sqrt(RGB{0,0,0.1f}),"interior absorption follows travelled distance");

    scene=base(); scene->renderOption.depth=1;
    addPlane(scene,Vec3{-0.5f,-0.5f,0.5f},Vec3{1,0,-1},Vec3{0,1,0},Vec3{1,0,1},0);
    addPlane(scene,Vec3{-2,-0.5f,-0.5f},Vec3{0,1,0},Vec3{0,0,1},Vec3{1,0,0},1);
    expectColor(center(scene),glm::sqrt(RGB{0.4f,0,0}),"total internal reflection traces only the reflected target");
}

SharedScene loadDemo(const char* path, unsigned size=96) {
    Asset asset; ScnImporter importer;
    if (!importer.import(asset,path)) throw std::runtime_error("Cannot import refraction SCN.");
    RenderSettings settings; settings.width=settings.height=size; settings.depth=8;
    AmbientSettings ambient; ambient.ambient=RGB{0.04f};
    NRenderer::Camera camera; camera.position=Vec3{0,1.2f,-6}; camera.lookAt=Vec3{0,-0.1f,0};
    auto scene=SceneBuilder(asset,settings,ambient,camera).build();
    if (!scene) throw std::runtime_error("Cannot build refraction scene.");
    return scene;
}
void demoTests(SharedScene scene) {
    const size_t index=scene->sphereBuffer.at(0).material.index();
    require(scene->materials.at(index).type==2,"SCN imports the Dielectric material");
    const auto glass=image(scene);
    require(glass==image(scene),"dielectric rendering is repeatable");
    bool finite=true;
    for (const auto& p:glass) for (int c=0;c<4;++c) finite &= std::isfinite(p[c]) && p[c]>=0 && p[c]<=1;
    require(finite,"all recursive glass pixels are finite and within range");
    auto& props=scene->materials[index].properties;
    for (auto& p:props) if (p.key=="ior") p.valueWrapper=PW::FloatType{1};
    const auto matched=image(scene); size_t changed=0;
    for (size_t i=0;i<glass.size();++i) changed += glm::length(glass[i]-matched[i])>0.05f;
    require(changed>100,"refractive index visibly changes the image");
}

void adapterTest(const char* dllPath, SharedScene scene) {
    struct Module {
        HMODULE handle;
        ~Module() { if (handle) FreeLibrary(handle); }
    } module{LoadLibraryW(std::filesystem::absolute(dllPath).c_str())};
    require(module.handle != nullptr, "Windows loads the updated RayTracing DLL");
    auto component = getServer().componentFactory.createComponent<RenderComponent>("Render", "RayTracing");
    require(bool(component), "the factory constructs the recursive renderer");
    component->exec([] {}, [] {}, scene);
    const auto expected = image(scene);
    auto& screen = getServer().screen;
    const auto pixels = screen.getPixels();
    require(screen.getWidth() == scene->renderOption.width && screen.getHeight() == scene->renderOption.height,
        "the glass image reaches the application screen");
    bool identical = true;
    for (size_t i = 0; i < expected.size(); ++i) identical &= expected[i] == pixels[i];
    require(identical, "the DLL and CPU renderer produce identical glass pixels");
    component.reset();
    screen.release();
}

void savePreview(const char* scenePath, const char* outputDirectory) {
    auto scene = loadDemo(scenePath, 512);
    const auto pixels = image(scene);
    const std::filesystem::path output(outputDirectory);
    std::filesystem::create_directories(output);
    std::ofstream file(output / "refraction.ppm", std::ios::binary);
    if (!file) throw std::runtime_error("Cannot write refraction preview.");
    file << "P6\n512 512\n255\n";
    for (const auto& pixel : pixels) {
        const unsigned char rgb[] = {static_cast<unsigned char>(pixel.r * 255),
            static_cast<unsigned char>(pixel.g * 255), static_cast<unsigned char>(pixel.b * 255)};
        file.write(reinterpret_cast<const char*>(rgb), 3);
    }
    std::cout << "Saved actual renderer output: refraction.ppm\n";
}

int main(int argc,char** argv) {
    try {
        if (argc<3) throw std::runtime_error("Usage: RayTracingRefractionTests scene.scn RayTracing.dll [preview-directory]");
        boundaryTests(); transportTests(); demoTests(loadDemo(argv[1]));
        adapterTest(argv[2],loadDemo(argv[1]));
        if (argc>3) savePreview(argv[1],argv[3]);
        std::cout<<"All "<<checks<<" refraction checks passed.\n"; return 0;
    } catch (const std::exception& e) { std::cerr<<"FAIL "<<e.what()<<'\n'; return 1; }
}
