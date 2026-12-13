#include "RayCastRenderer.hpp"
#include "VertexTransformer.hpp"
#include <memory>

namespace RayCast
{
    void RayCastRenderer::release(const RenderResult& result) {
        delete[] std::get<0>(result);
    }

    RGB RayCastRenderer::gamma(const RGB& rgb) {
        return glm::sqrt(rgb);
    }

    void RayCastRenderer::prepareGeometry() {
        auto geometry = std::make_shared<Scene>();
        geometry->models = scene.models;
        geometry->nodes = scene.nodes;
        geometry->triangleBuffer = scene.triangleBuffer;
        geometry->sphereBuffer = scene.sphereBuffer;
        geometry->planeBuffer = scene.planeBuffer;
        geometry->meshBuffer = scene.meshBuffer;
        VertexTransformer{}.exec(geometry);
        triangles = std::move(geometry->triangleBuffer);
        spheres = std::move(geometry->sphereBuffer);
        planes = std::move(geometry->planeBuffer);
    }

    Vec3 RayCastRenderer::vertexNormal(const Triangle& triangle, int vertex) const {
        const Vec3 n = triangle.hasVertexNormals ? triangle.vertexNormals[vertex] : triangle.normal;
        return glm::dot(n, n) > 1e-12f ? glm::normalize(n) : glm::normalize(triangle.normal);
    }

    RGB RayCastRenderer::ambientLight() const {
        return scene.ambient.type == Ambient::Type::CONSTANT ? scene.ambient.constant : RGB{0};
    }

    // 顶点处的直接光颜色。阴影在交点处统一处理，便于公平比较插值方式。
    RGB RayCastRenderer::directAt(const Vec3& point, const Vec3& normal, const Shader& shader) const {
        if (scene.pointLightBuffer.empty()) return RGB{0};
        const auto& light = scene.pointLightBuffer[0];
        const Vec3 toLight = light.position - point;
        const Vec3 toCamera = scene.camera.position - point;
        if (glm::dot(toLight, toLight) < 1e-12f || glm::dot(toCamera, toCamera) < 1e-12f)
            return RGB{0};
        const Vec3 L = glm::normalize(toLight);
        if (glm::dot(L, normal) <= 0.0f) return RGB{0};
        return shader.shade(glm::normalize(toCamera), L, normal) * light.intensity;
    }

    auto RayCastRenderer::render() -> RenderResult {
        prepareGeometry();
        ShaderCreator creator;
        shaderPrograms.clear();
        for (auto& material : scene.materials)
            shaderPrograms.push_back(creator.create(material, scene.textures));

        vertexColors.clear();
        if (shadingMode == ShadingMode::Gouraud) {
            vertexColors.resize(triangles.size());
            for (size_t i = 0; i < triangles.size(); ++i) {
                const auto& triangle = triangles[i];
                const auto& shader = *shaderPrograms.at(triangle.material.index());
                for (int v = 0; v < 3; ++v)
                    vertexColors[i][v] = directAt(triangle.v[v], vertexNormal(triangle, v), shader);
            }
        }

        const auto width = scene.renderOption.width, height = scene.renderOption.height;
        auto pixels = std::make_unique<RGBA[]>(width * height);
        const RayCast::Camera camera(scene.camera);
        for (unsigned int y = 0; y < height; ++y) {
            for (unsigned int x = 0; x < width; ++x) {
                const Ray ray = camera.shoot(float(x) / float(width), float(y) / float(height));
                // 必须先在线性颜色空间插值，最后才进行截断和伽马校正。
                pixels[(height - y - 1) * width + x] = RGBA{gamma(clamp(trace(ray))), 1};
            }
        }
        return {pixels.release(), width, height};
    }

    RGB RayCastRenderer::trace(const Ray& ray) {
        const auto hit = closestHit(ray);
        if (!hit) return RGB{0};
        const auto& shader = *shaderPrograms.at(hit->material.index());
        const RGB ambient = shader.shadeAmbient(ambientLight());
        if (scene.pointLightBuffer.empty()) return ambient;

        const auto& light = scene.pointLightBuffer[0];
        const Vec3 toLight = light.position - hit->hitPoint;
        const float distance = glm::length(toLight);
        if (distance <= 1e-6f) return ambient;
        const Vec3 L = toLight / distance;
        // 两种模式保持相同的几何可见性和逐交点阴影。
        if (glm::dot(L, hit->normal) <= 0.0f) return ambient;
        const auto shadowHit = closestHit(Ray{hit->hitPoint, L});
        if (shadowHit && shadowHit->t < distance) return ambient;

        if (hit->triangleIndex >= 0) {
            const size_t index = static_cast<size_t>(hit->triangleIndex);
            const Vec3 weights = hit->barycentric;
            if (shadingMode == ShadingMode::Gouraud) {
                const auto& colors = vertexColors[index];
                return ambient + weights.x * colors[0] + weights.y * colors[1] + weights.z * colors[2];
            }
            const auto& triangle = triangles[index];
            Vec3 normal = weights.x * vertexNormal(triangle, 0)
                        + weights.y * vertexNormal(triangle, 1)
                        + weights.z * vertexNormal(triangle, 2);
            normal = glm::dot(normal, normal) > 1e-12f ? glm::normalize(normal) : hit->normal;
            return ambient + shader.shade(-ray.direction, L, normal) * light.intensity;
        }
        // 解析球体和平面没有三角形插值，继续在交点处计算。
        return ambient + shader.shade(-ray.direction, L, hit->normal) * light.intensity;
    }

    HitRecord RayCastRenderer::closestHit(const Ray& ray) {
        HitRecord closest;
        float distance = FLOAT_INF;
        for (const auto& sphere : spheres) {
            auto hit = Intersection::xSphere(ray, sphere, 0.01f, distance);
            if (hit) { distance = hit->t; closest = hit; }
        }
        for (size_t i = 0; i < triangles.size(); ++i) {
            auto hit = Intersection::xTriangle(ray, triangles[i], 0.01f, distance);
            if (hit) {
                hit->triangleIndex = static_cast<int>(i);
                distance = hit->t;
                closest = hit;
            }
        }
        for (const auto& plane : planes) {
            auto hit = Intersection::xPlane(ray, plane, 0.01f, distance);
            if (hit) { distance = hit->t; closest = hit; }
        }
        return closest;
    }
}
