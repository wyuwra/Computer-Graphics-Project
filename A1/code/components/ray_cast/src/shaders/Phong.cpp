// Phong 光照模型：环境光 + 漫反射 + 镜面反射。
#include "shaders/Phong.hpp"

namespace RayCast
{
    Phong::Phong(Material& material, vector<Texture>& textures)
        : Shader(material, textures)
    {
        using PW = Property::Wrapper;
        auto diffuse = material.getProperty<PW::RGBType>("diffuseColor");
        diffuseColor = diffuse ? diffuse->value : RGB{1};

        // 兼容旧场景：缺少环境光系数时使用漫反射颜色。
        auto ambient = material.getProperty<PW::RGBType>("ambientColor");
        ambientColor = ambient ? ambient->value : diffuseColor;

        auto specular = material.getProperty<PW::RGBType>("specularColor");
        specularColor = specular ? specular->value : RGB{1};

        auto exponent = material.getProperty<PW::FloatType>("specularEx");
        specularEx = exponent ? glm::max(1.0f, exponent->value) : 1.0f;
    }

    RGB Phong::shadeAmbient(const RGB& ambientLight) const {
        return ambientLight * ambientColor;
    }

    RGB Phong::shade(const Vec3& in, const Vec3& out, const Vec3& normal) const {
        const Vec3 N = glm::normalize(normal);
        const Vec3 L = glm::normalize(out);
        const Vec3 V = glm::normalize(in);

        // 光源在背面时，不产生漫反射和镜面高光。
        const float NdotL = glm::max(0.0f, glm::dot(N, L));
        if (NdotL <= 0.0f) return RGB{0};

        // L 指向光源，实际入射方向为 -L，故 R = 2(N dot L)N - L。
        const Vec3 R = 2.0f * NdotL * N - L;
        const float RdotV = glm::clamp(glm::dot(R, V), 0.0f, 1.0f);
        const RGB diffuse = diffuseColor * NdotL;
        const RGB specular = specularColor * glm::pow(RdotV, specularEx);
        return diffuse + specular;
    }
}
