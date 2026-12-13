#include "RayTracingRenderer.hpp"
#include "VertexTransformer.hpp"
#include "Dielectric.hpp"
#include <algorithm>
#include <cmath>
#include <memory>
#include <chrono>
#include <stdexcept>
#include <utility>

namespace RayTracing
{
    using namespace NRenderer;

    RayTracingRenderer::RayTracingRenderer(SharedScene scene, AccelerationMode selected)
        : source(std::move(scene)), mode(selected) {
        if (!source) throw std::invalid_argument("RayTracing requires a scene.");
    }

    void RayTracingRenderer::prepare() {
        // Transform a private copy so rendering again never accumulates translation.
        auto geometry = std::make_shared<Scene>();
        geometry->models = source->models;
        geometry->nodes = source->nodes;
        geometry->triangleBuffer = source->triangleBuffer;
        geometry->sphereBuffer = source->sphereBuffer;
        geometry->planeBuffer = source->planeBuffer;
        geometry->meshBuffer = source->meshBuffer;
        RayCast::VertexTransformer{}.exec(geometry);
        triangles = std::move(geometry->triangleBuffer);
        spheres = std::move(geometry->sphereBuffer);
        planes = std::move(geometry->planeBuffer);

        const auto start = std::chrono::steady_clock::now();
        index.reset(spheres, triangles, planes, mode == AccelerationMode::KDTree);
        stats.buildMilliseconds = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now()-start).count();
        stats.treeNodes = index.nodeCount();
        stats.leafReferences = index.leafReferences();

        shaders.clear();
        RayCast::ShaderCreator creator;
        for (auto& material : source->materials) {
            if (material.type == 2) {
                const auto ior = material.getProperty<Property::Wrapper::FloatType>("ior");
                if (ior && (!std::isfinite(ior->value) || ior->value <= 0))
                    throw std::invalid_argument("Dielectric ior must be finite and positive.");
                const auto tint = material.getProperty<Property::Wrapper::RGBType>("absorbed");
                if (tint) for (int c = 0; c < 3; ++c)
                    if (!std::isfinite(tint->value[c]))
                        throw std::invalid_argument("Dielectric absorbed channels must be finite.");
            }
            // Dielectric and Conductor use recursive transport instead of a local shader.
            shaders.push_back(material.type == 2 || material.type == 3
                ? nullptr : creator.create(material, source->textures));
        }

        // Rectangles are validated here so a broken scene fails before the first pixel
        // instead of producing an image full of NaNs.
        areaSampler.reset(source->areaLightBuffer);
        stats.areaLights = areaSampler.size();
    }

    auto RayTracingRenderer::closestHit(const Ray& ray, float tMin, float tMax) const -> HitRecord {
        return index.closest(ray, tMin, tMax, mode, stats);
    }

    bool RayTracingRenderer::occluded(const Vec3& hitPoint, const Vec3& geometricNormal,
        const Vec3& lightPoint, std::optional<size_t> sampledLight) const {
        // Offset to the lit side of the surface, then aim back at the original sample.
        constexpr float shadowOffset = 1e-4f;
        Vec3 origin = hitPoint + shadowOffset * geometricNormal;
        for (int axis = 0; axis < 3; ++axis) {
            if (geometricNormal[axis] != 0) {
                const float infinity = std::numeric_limits<float>::infinity();
                origin[axis] = std::nextafter(origin[axis],
                    std::copysign(infinity, geometricNormal[axis]));
            }
        }
        const Vec3 toLight = lightPoint - origin;
        const float distance = glm::length(toLight);
        if (distance == 0) return false;
        const Ray ray{origin, toLight / distance};
        const float tMax = std::nextafter(distance, 0.0f);
        return index.occluded(ray, 0.0f, tMax, mode, stats)
            || areaSampler.closest(ray, 0.0f, tMax, sampledLight).has_value();
    }

    Vec3 RayTracingRenderer::shadingNormal(const HitRecord& hit) const {
        if (hit->triangleIndex < 0) return hit->normal;
        const auto& triangle = triangles.at(static_cast<size_t>(hit->triangleIndex));
        Vec3 normal{0};
        for (int i = 0; i < 3; ++i) {
            Vec3 vertex = triangle.hasVertexNormals ? triangle.vertexNormals[i] : triangle.normal;
            vertex = glm::dot(vertex, vertex) > 1e-12f
                ? glm::normalize(vertex) : glm::normalize(triangle.normal);
            normal += hit->barycentric[i] * vertex;
        }
        return glm::dot(normal, normal) > 1e-12f ? glm::normalize(normal) : hit->normal;
    }

    bool RayTracingRenderer::sampleAreaLight(const Vec3& hitPoint, const Vec3& normal,
        Random& random, Vec3& direction, Vec3& radiance, float& weight) const {
        // One light is chosen per query, with probability proportional to its emitted
        // power, then one point is drawn uniformly on its rectangle. Dividing by that
        // combined density keeps the estimator unbiased regardless of light sizes.
        const size_t index = areaSampler.pick(random.uniform());
        const auto& light = areaSampler.light(index);
        const double u = random.uniform();
        const double v = random.uniform();
        const Vec3 onLight = areaSampler.samplePoint(index, u, v);

        const Vec3 toLight = onLight - hitPoint;
        const float squaredDistance = glm::dot(toLight, toLight);
        if (squaredDistance <= 1e-8f) return false;
        direction = toLight / std::sqrt(squaredDistance);

        // The emitter is one-sided: only the hemisphere its normal points to is lit.
        const float cosLight = -glm::dot(light.normal, direction);
        if (cosLight <= 0) return false;
        if (glm::dot(direction, normal) <= 0) return false;
        if (occluded(hitPoint, normal, onLight, index)) return false;

        // Convert the area density to solid angle with cosLight / distance^2.
        // The shading term already includes the cosine at the receiver.
        const double density = areaSampler.probability(index) / double(light.area);
        weight = float(double(cosLight) / double(squaredDistance) / density);
        if (!std::isfinite(weight) || weight <= 0) return false;
        radiance = light.radiance;
        ++stats.areaLightSamples;
        return true;
    }

    RGB RayTracingRenderer::trace(const Ray& ray, Random& random, unsigned reflectionDepth) const {
        // Secondary rays can hit nearby surfaces that the primary-ray tolerance skips.
        constexpr float reflectionEpsilon = 1e-4f;
        const float tMin = reflectionDepth == 0 ? 0.01f : reflectionEpsilon;
        const auto hit = closestHit(ray, tMin);
        const float surfaceT = hit ? hit->t : std::numeric_limits<float>::infinity();
        if (const auto emitter = areaSampler.closest(ray, tMin, surfaceT)) {
            const auto& light = areaSampler.light(*emitter);
            return glm::dot(ray.direction, light.normal) < 0 ? light.radiance : RGB{0};
        }
        if (!hit) return RGB{0};
        auto& material = source->materials.at(hit->material.index());
        if (material.type == 2) {
            if (reflectionDepth >= source->renderOption.depth) return RGB{0};
            const auto ior = material.getProperty<Property::Wrapper::FloatType>("ior");
            // Use the geometric outward normal to identify entering/exiting boundaries.
            const auto scatter = scatterDielectric(ray.direction, hit->normal, ior ? ior->value : 1.5f);
            RGB color{0};
            if (scatter.reflectance > 0) {
                const Ray reflected{hit->hitPoint + reflectionEpsilon * scatter.normal, scatter.reflected};
                color += scatter.reflectance * trace(reflected, random, reflectionDepth + 1);
            }
            if (!scatter.totalInternalReflection && scatter.reflectance < 1) {
                const Ray transmitted{hit->hitPoint - reflectionEpsilon * scatter.normal, scatter.transmitted};
                color += (1 - scatter.reflectance) * trace(transmitted, random, reflectionDepth + 1);
            }
            if (!scatter.entering) {
                // absorbed is RGB transmittance per scene unit. Beer-Lambert attenuation
                // applies to the segment just travelled inside glass, including TIR paths.
                const auto tint = material.getProperty<Property::Wrapper::RGBType>("absorbed");
                const RGB transmittance = tint ? clamp(tint->value) : RGB{1};
                const float distance = hit->t * glm::length(ray.direction);
                for (int c = 0; c < 3; ++c)
                    color[c] *= std::pow(transmittance[c], distance);
            }
            return color;
        }
        if (material.type == 3) {
            // Depth is the maximum number of reflected rays. At depth 0 ordinary
            // surfaces still have direct lighting, while mirrors have no bounced light.
            if (reflectionDepth >= source->renderOption.depth) return RGB{0};
            const auto reflect = material.getProperty<Property::Wrapper::RGBType>("reflect");
            const RGB reflectance = reflect ? clamp(reflect->value) : RGB{1};
            if (glm::dot(reflectance, reflectance) == 0) return RGB{0};

            const Vec3 incident = glm::normalize(ray.direction);
            Vec3 geometric = glm::normalize(hit->normal);
            if (glm::dot(incident, geometric) > 0) geometric = -geometric;
            Vec3 normal = shadingNormal(hit);
            if (glm::dot(normal, geometric) < 0) normal = -normal;
            Vec3 reflected = glm::reflect(incident, normal);
            // A smoothed normal must not send an outward reflection into the surface.
            if (glm::dot(reflected, geometric) <= 0)
                reflected = glm::reflect(incident, geometric);
            reflected = glm::normalize(reflected);
            const Vec3 origin = hit->hitPoint + reflectionEpsilon * geometric;
            return reflectance * trace(Ray{origin, reflected}, random, reflectionDepth + 1);
        }
        const auto& shader = *shaders.at(hit->material.index());
        const RGB ambient = source->ambient.type == Ambient::Type::CONSTANT
            ? source->ambient.constant : RGB{0};
        RGB color = shader.shadeAmbient(ambient);
        const Vec3 normal = shadingNormal(hit);
        for (const auto& light : source->pointLightBuffer) {
            const Vec3 toLight = light.position - hit->hitPoint;
            const float distance = glm::length(toLight);
            if (distance <= 1e-6f) continue;
            const Vec3 L = toLight / distance;
            if (glm::dot(L, hit->normal) <= 0.0f) continue;
            if (occluded(hit->hitPoint, hit->normal, light.position)) continue;
            color += shader.shade(-ray.direction, L, normal) * light.intensity;
        }
        if (areaSampler.hasEmission()) {
            Vec3 direction{0}, radiance{0};
            float weight = 0;
            if (sampleAreaLight(hit->hitPoint, hit->normal, random, direction, radiance, weight))
                color += shader.shade(-ray.direction, direction, normal) * radiance * weight;
        }
        return color;
    }

    auto RayTracingRenderer::render() -> RenderResult {
        const unsigned width = source->renderOption.width;
        const unsigned height = source->renderOption.height;
        if (width == 0 || height == 0)
            throw std::invalid_argument("RayTracing image dimensions must be positive.");
        stats = {};
        prepare();
        const auto renderStart = std::chrono::steady_clock::now();
        auto pixels = std::make_unique<RGBA[]>(size_t(width) * height);
        const RayCast::Camera camera(source->camera);

        if (areaSampler.empty()) {
            // Keep the original camera sample positions for the point-light baseline.
            stats.pixelSamples = 1;
            Random unused;
            for (unsigned y = 0; y < height; ++y) {
                for (unsigned x = 0; x < width; ++x) {
                    const auto ray = camera.shoot(float(x) / float(width), float(y) / float(height));
                    const RGB linear = trace(ray, unused);
                    pixels[size_t(height - y - 1) * width + x] = RGBA{glm::sqrt(clamp(linear)), 1};
                }
            }
        } else {
            // Use exactly the requested number of equal-area strata. A row with more
            // cells is proportionally taller, so each cell has area 1 / sampleCount.
            const unsigned sampleCount = std::max(1u, source->renderOption.samplesPerPixel);
            const auto rows = static_cast<unsigned>(std::sqrt(double(sampleCount)));
            const unsigned columns = sampleCount / rows;
            const unsigned extra = sampleCount % rows;
            stats.pixelSamples = sampleCount;
            const float scale = 1.0f / float(sampleCount);
            for (unsigned y = 0; y < height; ++y) {
                for (unsigned x = 0; x < width; ++x) {
                    RGB sum{0};
                    unsigned rowStart = 0;
                    for (unsigned row = 0; row < rows; ++row) {
                        const unsigned count = columns + (row < extra ? 1u : 0u);
                        for (unsigned column = 0; column < count; ++column) {
                            Random random(sampleSeed(x, y, rowStart + column));
                            const double jitterX = sampleCount > 1 ? random.uniform() : 0.5;
                            const double jitterY = sampleCount > 1 ? random.uniform() : 0.5;
                            const double pixelX = (column + jitterX) / count;
                            const double pixelY = (rowStart + jitterY * count) / sampleCount;
                            sum += trace(camera.shoot(
                                float((x + pixelX) / width), float((y + pixelY) / height)), random);
                        }
                        rowStart += count;
                    }
                    pixels[size_t(height - y - 1) * width + x] = RGBA{glm::sqrt(clamp(sum * scale)), 1};
                }
            }
        }
        stats.renderMilliseconds = std::chrono::duration<double, std::milli>(
            std::chrono::steady_clock::now()-renderStart).count();
        return {pixels.release(), width, height};
    }

    void RayTracingRenderer::release(const RenderResult& result) {
        delete[] std::get<0>(result);
    }
}
