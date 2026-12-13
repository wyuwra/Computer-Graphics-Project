#pragma once

#include "scene/Scene.hpp"
#include "Camera.hpp"
#include "intersections/intersections.hpp"
#include "shaders/ShaderCreator.hpp"
#include "KDTree.hpp"
#include "AreaLightSampler.hpp"
#include "Random.hpp"
#include <limits>
#include <tuple>

namespace RayTracing
{
    // Direct lighting and recursive mirror/dielectric transport for experiment 3.
    struct RenderStatistics : QueryStatistics {
        double buildMilliseconds = 0, renderMilliseconds = 0;
        size_t treeNodes = 0, leafReferences = 0;
        // Area light sampling: how many lights were prepared, how many rays each pixel
        // received and how many light samples survived the visibility test.
        size_t areaLights = 0;
        unsigned pixelSamples = 1;
        unsigned long long areaLightSamples = 0;
    };

    class RayTracingRenderer
    {
    public:
        using RenderResult = std::tuple<NRenderer::RGBA*, unsigned, unsigned>;

        explicit RayTracingRenderer(NRenderer::SharedScene source,
            AccelerationMode mode = AccelerationMode::BruteForce);
        const RenderStatistics& statistics() const { return stats; }
        RenderResult render();
        void release(const RenderResult& result);

    private:
        using Ray = RayCast::Ray;
        using HitRecord = RayCast::HitRecord;

        NRenderer::SharedScene source;
        AccelerationMode mode;
        KDTree index;
        mutable RenderStatistics stats;
        std::vector<NRenderer::Triangle> triangles;
        std::vector<NRenderer::Sphere> spheres;
        std::vector<NRenderer::Plane> planes;
        std::vector<RayCast::SharedShader> shaders;
        AreaLightSampler areaSampler;

        void prepare();
        HitRecord closestHit(const Ray& ray, float tMin = 0.01f,
            float tMax = std::numeric_limits<float>::infinity()) const;
        bool occluded(const NRenderer::Vec3& hitPoint, const NRenderer::Vec3& geometricNormal,
            const NRenderer::Vec3& lightPoint, std::optional<size_t> sampledLight = std::nullopt) const;
        NRenderer::Vec3 shadingNormal(const HitRecord& hit) const;
        // Builds one random direction towards an area light; returns false when the
        // chosen sample is back-facing, self-shadowed or blocked.
        bool sampleAreaLight(const NRenderer::Vec3& hitPoint, const NRenderer::Vec3& normal,
            Random& random, NRenderer::Vec3& direction, NRenderer::Vec3& radiance,
            float& weight) const;
        NRenderer::RGB trace(const Ray& ray, Random& random, unsigned reflectionDepth = 0) const;
    };
}
