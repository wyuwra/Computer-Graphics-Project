#include "RayTracingRenderer.hpp"
#include "RayCastRenderer.hpp"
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

// Only the OpenGL preview boundary is replaced; parsing and rendering are real.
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

template<class Renderer>
std::vector<RGBA> image(Renderer& renderer) {
    const auto result = renderer.render();
    const auto [pixels, width, height] = result;
    std::vector<RGBA> copy(pixels, pixels + size_t(width) * height);
    renderer.release(result);
    return copy;
}

float difference(const std::vector<RGBA>& a, const std::vector<RGBA>& b) {
    if (a.size() != b.size()) return std::numeric_limits<float>::infinity();
    float maximum = 0;
    for (size_t i = 0; i < a.size(); ++i) {
        for (int c = 0; c < 4; ++c) {
            if (!std::isfinite(a[i][c]) || !std::isfinite(b[i][c]))
                return std::numeric_limits<float>::infinity();
        }
        maximum = glm::max(maximum, glm::length(a[i] - b[i]));
    }
    return maximum;
}

SharedScene loadScene(const char* path, unsigned size = 128) {
    Asset asset;
    ScnImporter importer;
    if (!importer.import(asset, path)) throw std::runtime_error("Cannot import baseline SCN.");
    RenderSettings settings;
    settings.width = settings.height = size;
    AmbientSettings ambient;
    ambient.ambient = RGB{0.04f};
    NRenderer::Camera camera;
    camera.position = Vec3{0, 1.2f, -6};
    camera.lookAt = Vec3{0, -0.1f, 0};
    auto scene = SceneBuilder(asset, settings, ambient, camera).build();
    if (!scene) throw std::runtime_error("Cannot build baseline scene.");
    return scene;
}

void baselineTests(SharedScene scene) {
    require(scene->sphereBuffer.size() == 2 && scene->planeBuffer.size() == 1
        && scene->triangleBuffer.size() == 1, "SCN includes spheres, a plane and a triangle");
    const auto originalSphere = scene->sphereBuffer[0].position;
    const auto originalTriangle = scene->triangleBuffer[0].v1;
    const auto originalPlane = scene->planeBuffer[0].position;
    RayTracing::RayTracingRenderer renderer(scene);
    RayCast::RayCastRenderer reference(scene, RayCast::ShadingMode::Phong);
    const auto actual = image(renderer), expected = image(reference);
    require(difference(actual, expected) < 1e-6f, "baseline matches the Phong renderer pixel by pixel");
    require(difference(actual, image(renderer)) == 0, "rendering twice produces identical pixels");
    require(scene->sphereBuffer[0].position == originalSphere
        && scene->triangleBuffer[0].v1 == originalTriangle
        && scene->planeBuffer[0].position == originalPlane, "source geometry stays in model coordinates");
    size_t visible = 0;
    bool finite = true;
    for (const auto& pixel : actual) {
        finite &= std::isfinite(pixel.r) && std::isfinite(pixel.g) && std::isfinite(pixel.b)
            && pixel.r >= 0 && pixel.g >= 0 && pixel.b >= 0
            && pixel.r <= 1 && pixel.g <= 1 && pixel.b <= 1 && pixel.a == 1;
        visible += glm::length(RGB{pixel}) > 0.05f;
    }
    require(finite, "all display colors are finite and within range");
    require(visible > actual.size() / 3, "the baseline scene is visible");
    scene->pointLightBuffer.clear();
    require(difference(image(renderer), image(reference)) < 1e-6f, "ambient-only scene matches the reference");
}

SharedScene shadowScene() {
    auto scene = std::make_shared<Scene>();
    scene->renderOption.width = scene->renderOption.height = 2;
    scene->ambient.type = Ambient::Type::CONSTANT;
    scene->ambient.constant = RGB{0.04f};
    Material material;
    material.type = 1;
    material.registerProperty("ambientColor", PW::RGBType{RGB{0.2f}});
    material.registerProperty("diffuseColor", PW::RGBType{RGB{0.3f}});
    material.registerProperty("specularColor", PW::RGBType{RGB{0}});
    material.registerProperty("specularEx", PW::FloatType{32});
    scene->materials.push_back(material);
    Triangle receiver;
    receiver.v1 = Vec3{-1, -1, 0};
    receiver.v2 = Vec3{1, -1, 0};
    receiver.v3 = Vec3{0, 1, 0};
    receiver.normal = Vec3{0, 0, -1};
    receiver.material.setIndex(0);
    scene->triangleBuffer.push_back(receiver);
    PointLight light;
    light.position = Vec3{2, 0, -3};
    light.intensity = RGB{0.7f};
    scene->pointLightBuffer.push_back(light);
    return scene;
}

void shadowTests() {
    auto scene = shadowScene();
    RayTracing::RayTracingRenderer renderer(scene);
    const auto lit = image(renderer);
    Sphere blocker;
    blocker.position = Vec3{1, 0, -1.5f};
    blocker.radius = 0.3f;
    blocker.material.setIndex(0);
    scene->sphereBuffer.push_back(blocker);
    const RGB shadow = image(renderer)[1];
    require(glm::length(shadow - glm::sqrt(RGB{0.04f * 0.2f})) < 1e-6f,
        "a blocker before the light leaves ambient illumination");
    require(glm::length(RGB{lit[1]}) > glm::length(shadow) + 0.1f, "the blocker visibly darkens the receiver");
    scene->sphereBuffer[0].position = Vec3{3, 0, -4.5f};
    require(difference(image(renderer), lit) < 1e-6f, "a blocker beyond the light casts no shadow");
    scene->sphereBuffer.clear();
    scene->pointLightBuffer[0].intensity *= 0.5f;
    const PointLight second = scene->pointLightBuffer[0];
    scene->pointLightBuffer.push_back(second);
    require(difference(image(renderer), lit) < 1e-6f,
        "point-light contributions add while ambient is counted once");

    auto empty = std::make_shared<Scene>();
    empty->renderOption.width = 3;
    empty->renderOption.height = 2;
    empty->ambient.type = Ambient::Type::CONSTANT;
    RayTracing::RayTracingRenderer blank(empty);
    const auto pixels = image(blank);
    bool black = pixels.size() == 6;
    for (const auto& pixel : pixels) black &= pixel == RGBA{0, 0, 0, 1};
    require(black, "an empty scene renders a black background");
}

void adapterTest(const char* dllPath, SharedScene scene) {
    struct Module {
        HMODULE handle;
        ~Module() { if (handle) FreeLibrary(handle); }
    } module{LoadLibraryW(std::filesystem::absolute(dllPath).c_str())};
    if (!module.handle)
        throw std::runtime_error("Cannot load RayTracing.dll, Windows error " + std::to_string(GetLastError()));
    require(true, "Windows loads the production RayTracing DLL");
    bool registered = false;
    for (const auto& info : getServer().componentFactory.getComponentsInfo("Render"))
        registered |= info.name == "RayTracing";
    require(registered, "the Render Component registry contains RayTracing");
    auto component = getServer().componentFactory.createComponent<RenderComponent>("Render", "RayTracing");
    require(bool(component), "the component factory constructs RayTracing");
    unsigned callbacks = 0;
    component->exec([&] { ++callbacks; }, [&] { ++callbacks; }, scene);
    auto& screen = getServer().screen;
    require(callbacks == 2 && screen.getWidth() == scene->renderOption.width
        && screen.getHeight() == scene->renderOption.height, "the adapter completes the render and screen handoff");
    RayTracing::RayTracingRenderer cpu(scene);
    const auto expected = image(cpu);
    const auto pixels = screen.getPixels();
    const std::vector<RGBA> actual(pixels, pixels + expected.size());
    require(difference(actual, expected) == 0, "the DLL displays the CPU renderer's exact pixels");
    component.reset();
    screen.release();
}

void savePreview(const char* scenePath, const char* outputDirectory) {
    const auto scene = loadScene(scenePath, 512);
    RayTracing::RayTracingRenderer renderer(scene);
    const auto pixels = image(renderer);
    const std::filesystem::path output(outputDirectory);
    std::filesystem::create_directories(output);
    std::ofstream file(output / "baseline.ppm", std::ios::binary);
    if (!file) throw std::runtime_error("Cannot write baseline preview.");
    file << "P6\n512 512\n255\n";
    for (const auto& p : pixels) {
        const unsigned char rgb[] = {static_cast<unsigned char>(p.r * 255),
            static_cast<unsigned char>(p.g * 255), static_cast<unsigned char>(p.b * 255)};
        file.write(reinterpret_cast<const char*>(rgb), 3);
    }
    std::cout << "Saved actual renderer output: baseline.ppm\n";
}

int main(int argc, char** argv) {
    try {
        if (argc < 3) throw std::runtime_error("Usage: RayTracingBaselineTests scene.scn RayTracing.dll [preview-directory]");
        baselineTests(loadScene(argv[1]));
        shadowTests();
        adapterTest(argv[2], loadScene(argv[1]));
        if (argc > 3) savePreview(argv[1], argv[3]);
        std::cout << "All " << checks << " baseline checks passed.\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "FAIL " << error.what() << '\n';
        return 1;
    }
}
