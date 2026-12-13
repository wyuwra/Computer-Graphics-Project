#pragma once
#include "intersections/intersections.hpp"
#include <cstdint>
#include <vector>

namespace RayTracing {
    enum class AccelerationMode { BruteForce, KDTree };
    struct QueryStatistics {
        uint64_t closestQueries = 0, shadowQueries = 0;
        uint64_t primitiveTests = 0, boxTests = 0;
    };
    struct AABB {
        NRenderer::Vec3 low{std::numeric_limits<float>::infinity()};
        NRenderer::Vec3 high{-std::numeric_limits<float>::infinity()};
        void extend(NRenderer::Vec3 point);
        bool intersect(const RayCast::Ray& ray, float tMin, float tMax, double& entry) const;
    };

    class KDTree {
    public:
        KDTree() = default;
        KDTree(const KDTree&) = delete;
        KDTree& operator=(const KDTree&) = delete;
        void reset(const std::vector<NRenderer::Sphere>& spheres,
            const std::vector<NRenderer::Triangle>& triangles,
            const std::vector<NRenderer::Plane>& planes, bool buildTree);
        RayCast::HitRecord closest(const RayCast::Ray&, float tMin, float tMax,
            AccelerationMode, QueryStatistics&) const;
        bool occluded(const RayCast::Ray&, float tMin, float tMax,
            AccelerationMode, QueryStatistics&) const;
        size_t nodeCount() const { return nodes.size(); }
        size_t leafReferences() const;
    private:
        struct Primitive { AABB bounds; unsigned type; size_t index; };
        struct Node {
            AABB bounds;
            int axis = -1, left = -1, right = -1;
            float split = 0;
            std::vector<size_t> objects;
        };
        const std::vector<NRenderer::Sphere>* spheres = nullptr;
        const std::vector<NRenderer::Triangle>* triangles = nullptr;
        const std::vector<NRenderer::Plane>* planes = nullptr;
        std::vector<Primitive> primitives;
        std::vector<Node> nodes;
        int build(const AABB&, const std::vector<size_t>&, unsigned depth);
        RayCast::HitRecord hit(size_t id, const RayCast::Ray&, float, float, QueryStatistics&) const;
        RayCast::HitRecord query(const RayCast::Ray&, float, float, bool any,
            AccelerationMode, QueryStatistics&) const;
    };
}
