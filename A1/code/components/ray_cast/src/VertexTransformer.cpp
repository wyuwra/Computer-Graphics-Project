// 准备世界坐标几何；由渲染器传入几何副本，不改动原始场景。
#include "VertexTransformer.hpp"
#include <stdexcept>

namespace RayCast
{
    void VertexTransformer::exec(SharedScene spScene) {
        auto& scene = *spScene;
        for (const auto& node : scene.nodes) {
            const Vec3 translation = scene.models.at(node.model).translation;
            if (node.type == Node::Type::TRIANGLE) {
                auto& triangle = scene.triangleBuffer.at(node.entity);
                for (auto& position : triangle.v) position += translation;
            }
            else if (node.type == Node::Type::SPHERE) {
                scene.sphereBuffer.at(node.entity).position += translation;
            }
            else if (node.type == Node::Type::PLANE) {
                scene.planeBuffer.at(node.entity).position += translation;
            }
            else if (node.type == Node::Type::MESH) {
                const auto& mesh = scene.meshBuffer.at(node.entity);
                if (mesh.positionIndices.size() % 3 != 0)
                    throw std::runtime_error("RayCast requires triangulated meshes.");
                for (auto index : mesh.positionIndices) {
                    if (index >= mesh.positions.size())
                        throw std::runtime_error("Mesh position index is out of range.");
                }

                // 缺少 vn 时，根据共享位置索引累积面积加权法线。
                vector<Vec3> generated(mesh.positions.size(), Vec3{0});
                for (size_t f = 0; f < mesh.positionIndices.size(); f += 3) {
                    const auto a = mesh.positionIndices[f];
                    const auto b = mesh.positionIndices[f + 1];
                    const auto c = mesh.positionIndices[f + 2];
                    const Vec3 n = glm::cross(mesh.positions[b] - mesh.positions[a],
                                              mesh.positions[c] - mesh.positions[a]);
                    generated[a] += n;
                    generated[b] += n;
                    generated[c] += n;
                }
                const bool indexedNormals = mesh.normalIndices.size() == mesh.positionIndices.size();
                for (size_t f = 0; f < mesh.positionIndices.size(); f += 3) {
                    Triangle triangle;
                    triangle.material = mesh.material;
                    for (int i = 0; i < 3; ++i)
                        triangle.v[i] = mesh.positions[mesh.positionIndices[f + i]] + translation;
                    const Vec3 face = glm::cross(triangle.v2 - triangle.v1, triangle.v3 - triangle.v1);
                    if (glm::dot(face, face) < 1e-12f) continue;
                    triangle.normal = glm::normalize(face);
                    for (int i = 0; i < 3; ++i) {
                        Vec3 n = generated[mesh.positionIndices[f + i]];
                        if (indexedNormals && mesh.normalIndices[f + i] < mesh.normals.size())
                            n = mesh.normals[mesh.normalIndices[f + i]];
                        triangle.vertexNormals[i] = glm::dot(n, n) > 1e-12f
                            ? glm::normalize(n) : triangle.normal;
                    }
                    triangle.hasVertexNormals = true;
                    scene.triangleBuffer.push_back(triangle);
                }
            }
        }
    }
}
