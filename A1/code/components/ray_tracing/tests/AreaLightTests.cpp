#include "RayTracingRenderer.hpp"
#include "AreaLightSampler.hpp"
#include "importer/ScnImporter.hpp"
#include "asset/SceneBuilder.hpp"
#include "component/RenderComponent.hpp"
#include "server/Server.hpp"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <vector>

using namespace NRenderer;
using PW = Property::Wrapper;

// The test links the real renderer; only the OpenGL preview boundary is stubbed out.
namespace NRenderer {
    void Asset::genPreviewGlBuffersPerNode(NodeItem&) {}
    void Asset::genPreviewGlBuffersPerLight(LightItem&) {}
}

namespace
{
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

    // Display pixels hold sqrt(linear); this recovers the linear luminance used for
    // comparisons so brightness ratios stay meaningful.
    float linearLuminance(const RGBA& pixel) {
        const Vec3 linear{pixel.r * pixel.r, pixel.g * pixel.g, pixel.b * pixel.b};
        return 0.2126f * linear.r + 0.7152f * linear.g + 0.0722f * linear.b;
    }

    Material diffuseMaterial(float reflectance = 0.6f) {
        Material material;
        material.type = 1; // Phong: ambient + diffuse, no specular highlight.
        material.registerProperty("ambientColor", PW::RGBType{RGB{0}});
        material.registerProperty("diffuseColor", PW::RGBType{RGB{reflectance}});
        material.registerProperty("specularColor", PW::RGBType{RGB{0}});
        material.registerProperty("specularEx", PW::FloatType{1});
        return material;
    }

    // Ground plane at y = -1 seen from the front, one rectangle light above it and an
    // optional sphere between the two. Ambient is zero, so every non-zero pixel is
    // direct light and shadowed pixels are truly black.
    SharedScene softShadowScene(float lightHalfSize, RGB radiance, unsigned size,
        unsigned samplesPerPixel, bool blocker) {
        auto scene = std::make_shared<Scene>();
        scene->renderOption.width = scene->renderOption.height = size;
        scene->renderOption.depth = 4;
        scene->renderOption.samplesPerPixel = samplesPerPixel;
        scene->ambient.type = Ambient::Type::CONSTANT;
        scene->ambient.constant = RGB{0};
        scene->materials.push_back(diffuseMaterial());
        // A black blocker keeps its own pixels out of the penumbra measurement:
        // only the ground can show intermediate brightness.
        scene->materials.push_back(diffuseMaterial(0));

        Plane ground;
        ground.position = Vec3{-20, -1, -20};
        ground.u = Vec3{40, 0, 0};
        ground.v = Vec3{0, 0, 40};
        ground.normal = Vec3{0, 1, 0};
        ground.material.setIndex(0);
        scene->planeBuffer.push_back(ground);

        if (blocker) {
            Sphere sphere;
            sphere.position = Vec3{0, -0.2f, 0};
            sphere.radius = 0.7f;
            sphere.material.setIndex(1);
            scene->sphereBuffer.push_back(sphere);
        }

        AreaLight light;
        light.position = Vec3{-lightHalfSize, 3, -lightHalfSize};
        light.u = Vec3{2 * lightHalfSize, 0, 0};
        light.v = Vec3{0, 0, 2 * lightHalfSize};
        light.radiance = radiance;
        scene->areaLightBuffer.push_back(light);

        scene->camera.position = Vec3{0, 2.6f, -6.5f};
        scene->camera.lookAt = Vec3{0, 0.2f, 0};
        scene->camera.fov = 45;
        scene->camera.aspect = 1;
        return scene;
    }

    SharedScene pointShadowScene(unsigned size, bool blocker) {
        auto scene = softShadowScene(1, RGB{0}, size, 1, blocker);
        scene->areaLightBuffer.clear();
        PointLight light;
        light.position = Vec3{0, 3, 0};
        light.intensity = RGB{0.8f};
        scene->pointLightBuffer.push_back(light);
        return scene;
    }

    // Number of pixels that are only partly lit: brightness strictly between the full
    // light and the shadow. A point light produces a binary shadow, an area light a
    // gradient penumbra. The blocker is black, so it never counts as half lit.
    size_t penumbraPixels(const std::vector<RGBA>& shadowed, const std::vector<RGBA>& lit) {
        if (shadowed.size() != lit.size()) throw std::runtime_error("Image sizes differ.");
        size_t partial = 0;
        for (size_t i = 0; i < shadowed.size(); ++i) {
            const float open = linearLuminance(lit[i]);
            if (open < 1e-3f) continue;
            const float ratio = linearLuminance(shadowed[i]) / open;
            partial += ratio > 0.03f && ratio < 0.9f;
        }
        return partial;
    }

    void samplerTests() {
        RayTracing::AreaLightSampler sampler;
        AreaLight rectangle;
        rectangle.position = Vec3{-1, 2, -1};
        rectangle.u = Vec3{2, 0, 0};
        rectangle.v = Vec3{0, 0, 2};
        rectangle.radiance = RGB{1};
        sampler.reset({rectangle});
        require(sampler.size() == 1 && !sampler.empty(), "sampler accepts one rectangular light");
        require(std::fabs(sampler.light(0).area - 4.0f) < 1e-5f, "rectangle area equals |u x v|");
        require(glm::length(sampler.light(0).normal - Vec3{0, -1, 0}) < 1e-6f,
            "the emitter normal is normalize(u x v)");
        require(std::fabs(sampler.probability(0) - 1.0) < 1e-12, "a single light has probability one");

        bool inside = true, centred = true;
        Vec3 mean{0};
        const int samples = 4000;
        for (int i = 0; i < samples; ++i) {
            RayTracing::Random random(0x51ED + uint64_t(i));
            const Vec3 point = sampler.samplePoint(0, random.uniform(), random.uniform());
            inside &= point.x >= -1.0001f && point.x <= 1.0001f
                && point.z >= -1.0001f && point.z <= 1.0001f && std::fabs(point.y - 2) < 1e-5f;
            mean += point;
        }
        mean /= float(samples);
        centred = glm::length(mean - Vec3{0, 2, 0}) < 0.1f;
        require(inside, "every sampled point lies on the rectangle");
        require(centred, "uniform samples average to the rectangle centre");

        AreaLight second = rectangle;
        second.position = Vec3{5, 2, 5};
        second.radiance = RGB{3};
        sampler.reset({rectangle, second});
        require(std::fabs(sampler.probability(1) - 0.75) < 1e-12,
            "light selection follows luminance times area");
        size_t picked[2] = {0, 0};
        for (int i = 0; i < 4000; ++i) {
            RayTracing::Random random(0xBEEF + uint64_t(i));
            ++picked[sampler.pick(random.uniform())];
        }
        require(picked[1] > 2800 && picked[1] < 3200,
            "sampled light frequencies match the selection weights");

        bool degenerateThrows = false;
        AreaLight degenerate = rectangle;
        degenerate.u = Vec3{1, 0, 0};
        degenerate.v = Vec3{2, 0, 0};
        try { sampler.reset({degenerate}); }
        catch (const std::invalid_argument&) { degenerateThrows = true; }
        require(degenerateThrows, "a zero-area rectangle is rejected");

        AreaLight black = rectangle;
        black.radiance = RGB{0};
        sampler.reset({black});
        require(sampler.size() == 1 && !sampler.hasEmission() && sampler.probability(0) == 0,
            "a switched-off rectangle is valid and contributes zero light");
        sampler.reset({black, rectangle, black});
        require(sampler.pick(0) == 1 && sampler.pick(1) == 1,
            "light selection skips switched-off rectangles");

        bool nanThrows = false;
        AreaLight broken = rectangle;
        broken.position = Vec3{std::nanf(""), 2, -1};
        try { sampler.reset({broken}); }
        catch (const std::invalid_argument&) { nanThrows = true; }
        require(nanThrows, "non-finite geometry is rejected");

        bool emptyOk = true;
        try { sampler.reset({}); }
        catch (...) { emptyOk = false; }
        require(emptyOk && sampler.empty(), "a scene without area lights is valid");
    }

    void shapeTests() {
        const unsigned size = 64, spp = 36;

        // Same receiver and blocker, only the light type changes.
        auto area = softShadowScene(1, RGB{1}, size, spp, true);
        auto areaLit = softShadowScene(1, RGB{1}, size, spp, false);
        auto point = pointShadowScene(size, true);
        auto pointLit = pointShadowScene(size, false);

        RayTracing::RayTracingRenderer areaRenderer(area);
        RayTracing::RayTracingRenderer areaLitRenderer(areaLit);
        RayTracing::RayTracingRenderer pointRenderer(point);
        RayTracing::RayTracingRenderer pointLitRenderer(pointLit);

        const auto areaShadowed = image(areaRenderer);
        const auto areaUnshadowed = image(areaLitRenderer);
        const auto pointShadowed = image(pointRenderer);
        const auto pointUnshadowed = image(pointLitRenderer);

        const size_t areaPenumbra = penumbraPixels(areaShadowed, areaUnshadowed);
        const size_t pointPenumbra = penumbraPixels(pointShadowed, pointUnshadowed);
        std::cout << "  penumbra pixels: area=" << areaPenumbra
            << " point=" << pointPenumbra << '\n';
        require(pointPenumbra <= 4, "a point light keeps a hard, binary shadow");
        require(areaPenumbra > 120, "an area light produces a wide soft penumbra");
        require(areaPenumbra > 20 * (pointPenumbra + 1), "the area light is far softer than the point light");

        // A physically larger emitter must widen the penumbra.
        RayTracing::RayTracingRenderer broad(softShadowScene(1.8f, RGB{1}, size, spp, true));
        const auto broadShadowed = image(broad);
        RayTracing::RayTracingRenderer broadLit(softShadowScene(1.8f, RGB{1}, size, spp, false));
        const size_t broadPenumbra = penumbraPixels(broadShadowed, image(broadLit));
        RayTracing::RayTracingRenderer narrow(softShadowScene(0.35f, RGB{0.4f}, size, spp, true));
        const auto narrowShadowed = image(narrow);
        RayTracing::RayTracingRenderer narrowLit(softShadowScene(0.35f, RGB{0.4f}, size, spp, false));
        const size_t narrowPenumbra = penumbraPixels(narrowShadowed, image(narrowLit));
        std::cout << "  penumbra pixels: broad=" << broadPenumbra
            << " narrow=" << narrowPenumbra << '\n';
        require(broadPenumbra > narrowPenumbra * 2, "a larger rectangle widens the penumbra");

        // Light only leaves the side its normal points to; flipping u and v turns the
        // light upside down and the scene goes black.
        auto flipped = softShadowScene(1, RGB{1}, size, spp, true);
        std::swap(flipped->areaLightBuffer[0].u, flipped->areaLightBuffer[0].v);
        RayTracing::RayTracingRenderer flippedRenderer(flipped);
        bool dark = true;
        for (const auto& pixel : image(flippedRenderer))
            dark &= pixel.r == 0 && pixel.g == 0 && pixel.b == 0;
        require(dark, "the rectangle emits only towards its front side");
    }

    void estimatorTests() {
        const unsigned size = 32, spp = 25;

        auto scene = softShadowScene(1, RGB{0.5f}, size, spp, true);
        RayTracing::RayTracingRenderer renderer(scene);
        const auto half = image(renderer);
        const auto repeat = image(renderer);
        require(half == repeat, "area light rendering is deterministic");

        const auto& stats = renderer.statistics();
        require(stats.areaLights == 1 && stats.pixelSamples == spp && stats.areaLightSamples > 0,
            "statistics report area lights and pixel samples");

        scene->areaLightBuffer[0].radiance = RGB{1};
        const auto full = image(renderer);
        double sumHalf = 0, sumFull = 0;
        for (size_t i = 0; i < half.size(); ++i) {
            sumHalf += linearLuminance(half[i]);
            sumFull += linearLuminance(full[i]);
        }
        const double ratio = sumFull / sumHalf;
        std::cout << "  radiance ratio measured " << ratio << '\n';
        require(std::fabs(ratio - 2.0) < 1e-3, "brightness is linear in radiance");

        // Two lights of different colours must both reach the receiver.
        auto two = softShadowScene(1, RGB{0}, size, spp, false);
        two->areaLightBuffer[0].radiance = RGB{1, 0, 0};
        AreaLight blue = two->areaLightBuffer[0];
        blue.radiance = RGB{0, 0, 1};
        blue.position = Vec3{3, 3, -1};
        blue.u = Vec3{2, 0, 0};
        blue.v = Vec3{0, 0, 2};
        two->areaLightBuffer.push_back(blue);
        RayTracing::RayTracingRenderer twoRenderer(two);
        double red = 0, blueness = 0;
        for (const auto& pixel : image(twoRenderer)) {
            red += pixel.r * pixel.r;
            blueness += pixel.b * pixel.b;
        }
        std::cout << "  red=" << red << " blue=" << blueness << '\n';
        require(red > 0.5 && blueness > 0.2, "both coloured lights contribute");

        // Blocking the light removes most of the light but leaves the lit image brighter.
        auto blocked = softShadowScene(1, RGB{1}, size, spp, true);
        auto open = softShadowScene(1, RGB{1}, size, spp, false);
        RayTracing::RayTracingRenderer blockedRenderer(blocked);
        RayTracing::RayTracingRenderer openRenderer(open);
        double blockedSum = 0, openSum = 0;
        for (const auto& pixel : image(blockedRenderer)) blockedSum += linearLuminance(pixel);
        for (const auto& pixel : image(openRenderer)) openSum += linearLuminance(pixel);
        std::cout << "  blocked total " << blockedSum << " open total " << openSum << '\n';
        require(blockedSum > 0 && blockedSum < 0.9 * openSum,
            "the blocker darkens the receiver without turning it black");
    }

    void visibilityTests() {
        auto scene = std::make_shared<Scene>();
        scene->renderOption.width = scene->renderOption.height = 1;
        scene->renderOption.samplesPerPixel = 1;
        scene->renderOption.depth = 1;
        scene->camera.position = Vec3{0, 0, -3};
        scene->camera.lookAt = Vec3{0, 0, 0};
        scene->ambient.constant = RGB{0};

        AreaLight light;
        light.position = Vec3{-1, 1, 0};
        light.u = Vec3{2, 0, 0};
        light.v = Vec3{0, -2, 0};
        light.radiance = RGB{0.25f};
        scene->areaLightBuffer = {light};
        RayTracing::RayTracingRenderer renderer(scene);
        const auto red = [&] { return image(renderer).front().r; };
        require(std::abs(red() - 0.5f) < 1e-6f, "the camera sees the emitter front");
        std::swap(scene->areaLightBuffer.front().u, scene->areaLightBuffer.front().v);
        require(red() == 0, "the emitter back is dark");

        Plane surface;
        surface.position = Vec3{-1, -1, -1};
        surface.u = Vec3{2, 0, 0};
        surface.v = Vec3{0, 2, 0};
        surface.normal = Vec3{0, 0, -1};
        surface.material.setIndex(0);
        scene->materials = {diffuseMaterial()};
        scene->planeBuffer = {surface};
        scene->areaLightBuffer.front() = light;
        require(red() == 0, "closer geometry hides the emitter");

        Material mirror;
        mirror.type = 3;
        mirror.registerProperty("reflect", PW::RGBType{RGB{1}});
        scene->materials.front() = mirror;
        scene->planeBuffer.front().position.z = 0;
        light.position = Vec3{-1, -1, -4};
        light.v = Vec3{0, 2, 0};
        scene->areaLightBuffer.front() = light;
        require(std::abs(red() - 0.5f) < 1e-6f, "a mirror reflects the emitter front");

        scene->materials.front() = diffuseMaterial();
        light.position = Vec3{1.99f, -0.01f, -2};
        light.u = Vec3{0.02f, 0, 0};
        light.v = Vec3{0, 0.02f, 0};
        light.radiance = RGB{10000};
        scene->areaLightBuffer.front() = light;

        RayTracing::RayTracingRenderer accelerated(scene, RayTracing::AccelerationMode::KDTree);
        const auto fastRed = [&] { return image(accelerated).front().r; };
        const float open = red();
        require(open > 0 && fastRed() == open, "both intersection modes light the receiver");
        Sphere blocker;
        blocker.position = Vec3{0.003f, 0, -0.003f};
        blocker.radius = 0.0012f;
        blocker.material.setIndex(0);
        scene->sphereBuffer = {blocker};
        require(red() == 0 && fastRed() == 0,
            "a blocker less than 0.01 units from the receiver casts a shadow");
        scene->sphereBuffer.clear();

        AreaLight panel = light;
        panel.position = Vec3{0.7f, -0.3f, -1};
        panel.u = Vec3{0.6f, 0, 0};
        panel.v = Vec3{0, 0.6f, 0};
        panel.radiance = RGB{0};
        scene->areaLightBuffer.push_back(panel);
        require(red() == 0, "another rectangle can occlude the sampled emitter");
        scene->areaLightBuffer.pop_back();

        scene->areaLightBuffer.front().radiance = RGB{0};
        require(red() == 0 && renderer.statistics().areaLightSamples == 0,
            "rendering with all area lights switched off succeeds");
        PointLight point;
        point.position = Vec3{1, 0, -2};
        point.intensity = RGB{1};
        scene->pointLightBuffer.push_back(point);
        require(red() > 0 && renderer.statistics().areaLightSamples == 0,
            "point lighting still works when the area light is off");
    }

    void sampleCountTests() {
        auto scene = softShadowScene(1, RGB{1}, 1, 1, false);
        RayTracing::RayTracingRenderer renderer(scene);
        for (const unsigned requested : {0u, 1u, 2u, 8u, 32u, 128u}) {
            scene->renderOption.samplesPerPixel = requested;
            image(renderer);
            if (renderer.statistics().pixelSamples != std::max(1u, requested))
                throw std::runtime_error("Incorrect samples per pixel for request "
                    + std::to_string(requested));
        }
        require(true, "camera uses exactly the requested sample count, with a minimum of one");
    }

    void savePreviews(const char* directory) {
        const std::filesystem::path output(directory);
        std::filesystem::create_directories(output);
        const auto save = [&](const char* name, SharedScene scene) {
            RayTracing::RayTracingRenderer renderer(scene);
            const auto pixels = image(renderer);
            const unsigned size = scene->renderOption.width;
            std::ofstream file(output / name, std::ios::binary);
            if (!file) throw std::runtime_error("Cannot write area light preview.");
            file << "P6\n" << size << ' ' << size << "\n255\n";
            for (const auto& p : pixels) {
                const unsigned char rgb[] = {static_cast<unsigned char>(p.r * 255),
                    static_cast<unsigned char>(p.g * 255), static_cast<unsigned char>(p.b * 255)};
                file.write(reinterpret_cast<const char*>(rgb), 3);
            }
            std::cout << "Saved " << (output / name).string() << " in "
                << renderer.statistics().renderMilliseconds << " ms\n";
        };
        save("area_light_soft_shadow.ppm", softShadowScene(1.2f, RGB{1.6f}, 400, 64, true));
        save("point_light_hard_shadow.ppm", pointShadowScene(400, true));
    }
}

int main(int argc, char** argv) {
    try {
        samplerTests();
        shapeTests();
        estimatorTests();
        visibilityTests();
        sampleCountTests();
        if (argc > 1) savePreviews(argv[1]);
        std::cout << "All " << checks << " area light checks passed.\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "FAIL " << error.what() << '\n';
        return 1;
    }
}
