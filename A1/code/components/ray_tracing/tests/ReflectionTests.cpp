#include "RayTracingRenderer.hpp"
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
void require(bool condition, const char* label) {
    if (!condition) throw std::runtime_error(label);
    ++checks;
    std::cout << "PASS " << label << '\n';
}
std::vector<RGBA> image(SharedScene scene) {
    RayTracing::RayTracingRenderer renderer(scene);
    const auto result = renderer.render();
    auto [pixels, width, height] = result;
    std::vector<RGBA> copy(pixels, pixels + size_t(width) * height);
    renderer.release(result);
    return copy;
}
RGB center(SharedScene scene) { return RGB{image(scene)[1]}; }
void expectColor(RGB actual, RGB expected, const char* label) {
    require(std::isfinite(actual.r) && std::isfinite(actual.g) && std::isfinite(actual.b)
        && glm::length(actual - expected) < 2e-5f, label);
}

Material mirror(RGB reflectance = RGB{1}) {
    Material material;
    material.type = 3;
    material.registerProperty("reflect", PW::RGBType{reflectance});
    return material;
}
SharedScene sceneBase() {
    auto scene = std::make_shared<Scene>();
    scene->renderOption.width = scene->renderOption.height = 2;
    scene->renderOption.depth = 4;
    scene->ambient.type = Ambient::Type::CONSTANT;
    scene->ambient.constant = RGB{0.25f};
    scene->materials.push_back(mirror());
    Material target;
    target.type = 1;
    target.registerProperty("ambientColor", PW::RGBType{RGB{0.8f, 0.2f, 0.05f}});
    target.registerProperty("diffuseColor", PW::RGBType{RGB{0}});
    target.registerProperty("specularColor", PW::RGBType{RGB{0}});
    scene->materials.push_back(target);
    return scene;
}
void addPlane(SharedScene scene, Vec3 point, Vec3 u, Vec3 v, Vec3 normal, unsigned material) {
    Plane plane;
    plane.position = point;
    plane.u = u;
    plane.v = v;
    plane.normal = glm::normalize(normal);
    plane.material.setIndex(material);
    scene->planeBuffer.push_back(plane);
}
RGB targetColor() { return RGB{0.25f} * RGB{0.8f, 0.2f, 0.05f}; }

void reflectionTests() {
    auto scene = sceneBase();
    addPlane(scene, Vec3{-2,-2,0}, Vec3{4,0,0}, Vec3{0,4,0}, Vec3{0,0,-1}, 0);
    addPlane(scene, Vec3{-2,-2,-5}, Vec3{4,0,0}, Vec3{0,4,0}, Vec3{0,0,1}, 1);
    expectColor(center(scene), glm::sqrt(targetColor()), "a front mirror reveals the target behind the camera");
    scene->renderOption.depth = 0;
    expectColor(center(scene), RGB{0}, "Depth 0 disables reflected rays");
    scene->renderOption.depth = 1;
    expectColor(center(scene), glm::sqrt(targetColor()), "Depth 1 reaches a directly reflected ordinary surface");
    const RGB tint{0.25f, 0.5f, 0.75f};
    scene->materials[0] = mirror(tint);
    expectColor(center(scene), glm::sqrt(tint * targetColor()), "reflection tint multiplies linear color before gamma");
    scene->materials[0] = mirror(RGB{0});
    expectColor(center(scene), RGB{0}, "zero reflectance returns black");
    scene->materials[0] = Material{};
    scene->materials[0].type = 3;
    expectColor(center(scene), glm::sqrt(targetColor()), "missing reflect property defaults to a white mirror");

    scene = sceneBase();
    addPlane(scene, Vec3{-0.5f,-0.5f,-0.5f}, Vec3{1,0,1}, Vec3{0,1,0}, Vec3{1,0,-1}, 0);
    addPlane(scene, Vec3{2,-0.5f,-0.5f}, Vec3{0,1,0}, Vec3{0,0,1}, Vec3{-1,0,0}, 1);
    expectColor(center(scene), glm::sqrt(targetColor()), "a 45-degree mirror turns the camera ray toward positive X");
    scene->planeBuffer[1].position.x = 0.005f;
    expectColor(center(scene), glm::sqrt(targetColor()), "secondary rays preserve surfaces less than 0.01 units away");

    scene = sceneBase();
    scene->materials[0] = mirror(RGB{0.5f});
    addPlane(scene, Vec3{-0.5f,-0.5f,-0.5f}, Vec3{1,0,1}, Vec3{0,1,0}, Vec3{1,0,-1}, 0);
    addPlane(scene, Vec3{1.5f,-0.5f,-0.5f}, Vec3{1,0,1}, Vec3{0,1,0}, Vec3{-1,0,1}, 0);
    addPlane(scene, Vec3{1.5f,-0.5f,2}, Vec3{1,0,0}, Vec3{0,1,0}, Vec3{0,0,-1}, 1);
    scene->renderOption.depth = 1;
    expectColor(center(scene), RGB{0}, "one reflection cannot pass two mirrors");
    scene->renderOption.depth = 2;
    expectColor(center(scene), glm::sqrt(RGB{0.25f} * targetColor()), "two reflections accumulate both mirror reflectances");

    scene = sceneBase();
    addPlane(scene, Vec3{-2,-2,0}, Vec3{4,0,0}, Vec3{0,4,0}, Vec3{0,0,-1}, 0);
    addPlane(scene, Vec3{-2,-2,-5}, Vec3{4,0,0}, Vec3{0,4,0}, Vec3{0,0,1}, 0);
    scene->renderOption.depth = 8;
    expectColor(center(scene), RGB{0}, "facing mirrors terminate at the configured depth");
}

SharedScene loadDemo(const char* path, unsigned size = 128) {
    Asset asset;
    ScnImporter importer;
    if (!importer.import(asset, path)) throw std::runtime_error("Cannot import reflection SCN.");
    RenderSettings settings;
    settings.width = settings.height = size;
    settings.depth = 4;
    AmbientSettings ambient;
    ambient.ambient = RGB{0.04f};
    NRenderer::Camera camera;
    camera.position = Vec3{0,1.2f,-6};
    camera.lookAt = Vec3{0,-0.1f,0};
    auto scene = SceneBuilder(asset, settings, ambient, camera).build();
    if (!scene) throw std::runtime_error("Cannot build reflection scene.");
    return scene;
}

void demoTests(SharedScene scene) {
    require(scene->sphereBuffer.size() == 2 && scene->planeBuffer.size() == 8,
        "the production SCN imports the room, rear panels and two spheres");
    const auto& material = scene->materials.at(scene->sphereBuffer[0].material.index());
    require(material.type == 3, "the sphere uses the existing Conductor material type");
    scene->renderOption.depth = 0;
    const auto noBounces = image(scene);
    scene->renderOption.depth = 4;
    const auto reflected = image(scene);
    const auto repeated = image(scene);
    require(reflected == repeated, "the recursive image is repeatable");
    bool finite = true, unchangedOutsideMirror = true;
    size_t mirrorPixels = 0, changedPixels = 0;
    Sphere worldMirror = scene->sphereBuffer[0];
    for (const auto& node : scene->nodes)
        if (node.type == Node::Type::SPHERE && node.entity == 0)
            worldMirror.position += scene->models.at(node.model).translation;
    const RayCast::Camera camera(scene->camera);
    const unsigned width = scene->renderOption.width, height = scene->renderOption.height;
    for (unsigned y = 0; y < height; ++y) {
        for (unsigned x = 0; x < width; ++x) {
            const size_t i = size_t(height - y - 1) * width + x;
            const auto ray = camera.shoot(float(x) / width, float(y) / height);
            const bool onMirror = bool(RayCast::Intersection::xSphere(ray, worldMirror, 0.01f, 100));
            const float delta = glm::length(reflected[i] - noBounces[i]);
            for (int c = 0; c < 4; ++c)
                finite &= std::isfinite(reflected[i][c]) && reflected[i][c] >= 0 && reflected[i][c] <= 1;
            if (onMirror) { ++mirrorPixels; changedPixels += delta > 0.05f; }
            else unchangedOutsideMirror &= delta == 0;
        }
    }
    require(finite, "recursive colors are finite and in display range");
    require(mirrorPixels > 100 && changedPixels > mirrorPixels / 2, "reflections visibly fill the mirror sphere");
    require(unchangedOutsideMirror, "changing reflection depth preserves ordinary surfaces");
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
        "the mirror image reaches the application screen");
    bool identical = true;
    for (size_t i = 0; i < expected.size(); ++i) identical &= expected[i] == pixels[i];
    require(identical, "the DLL and CPU renderer produce identical mirror pixels");
    component.reset();
    screen.release();
}

void savePreview(const char* scenePath, const char* outputDirectory) {
    auto scene = loadDemo(scenePath, 512);
    const auto pixels = image(scene);
    const std::filesystem::path output(outputDirectory);
    std::filesystem::create_directories(output);
    std::ofstream file(output / "reflection.ppm", std::ios::binary);
    if (!file) throw std::runtime_error("Cannot write reflection preview.");
    file << "P6\n512 512\n255\n";
    for (const auto& pixel : pixels) {
        const unsigned char rgb[] = {static_cast<unsigned char>(pixel.r * 255),
            static_cast<unsigned char>(pixel.g * 255), static_cast<unsigned char>(pixel.b * 255)};
        file.write(reinterpret_cast<const char*>(rgb), 3);
    }
    std::cout << "Saved actual renderer output: reflection.ppm\n";
}

int main(int argc, char** argv) {
    try {
        if (argc < 3) throw std::runtime_error("Usage: RayTracingReflectionTests scene.scn RayTracing.dll [preview-directory]");
        reflectionTests();
        demoTests(loadDemo(argv[1]));
        adapterTest(argv[2], loadDemo(argv[1]));
        if (argc > 3) savePreview(argv[1], argv[3]);
        std::cout << "All " << checks << " reflection checks passed.\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "FAIL " << error.what() << '\n';
        return 1;
    }
}
