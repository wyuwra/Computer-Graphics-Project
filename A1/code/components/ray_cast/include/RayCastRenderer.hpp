#pragma once
#ifndef __RAY_CAST_HPP__
#define __RAY_CAST_HPP__
#include <array>
#include "scene/Scene.hpp"
#include "Camera.hpp"
#include "intersections/intersections.hpp"
#include "shaders/ShaderCreator.hpp"

namespace RayCast
{
    enum class ShadingMode { Gouraud, Phong };

    class RayCastRenderer
    {
    private:
        SharedScene spScene;
        Scene& scene;
        ShadingMode shadingMode;
        vector<SharedShader> shaderPrograms;
        // 世界坐标几何副本，避免重复渲染时再次平移原始数据。
        vector<Triangle> triangles;
        vector<Sphere> spheres;
        vector<Plane> planes;
        vector<std::array<RGB, 3>> vertexColors;

        RGB gamma(const RGB& rgb);
        void prepareGeometry();
        Vec3 vertexNormal(const Triangle& triangle, int vertex) const;
        RGB ambientLight() const;
        RGB directAt(const Vec3& point, const Vec3& normal, const Shader& shader) const;
        RGB trace(const Ray& ray);
        HitRecord closestHit(const Ray& ray);

    public:
        RayCastRenderer(SharedScene source, ShadingMode mode = ShadingMode::Phong)
            : spScene(source), scene(*source), shadingMode(mode) {}
        using RenderResult = tuple<RGBA*, unsigned int, unsigned int>;
        RenderResult render();
        void release(const RenderResult& result);
    };
}
#endif
