#include "shaders/CookTorrance.hpp"
#include <algorithm>
#include <cmath>

namespace RayCast
{
    namespace {
        float finiteOr(float value, float fallback) {
            return std::isfinite(value) ? value : fallback;
        }
        RGB coefficient(RGB value) {
            for (int i = 0; i < 3; ++i)
                value[i] = glm::clamp(finiteOr(value[i], 0.0f), 0.0f, 1.0f);
            return value;
        }
        bool unitVector(const Vec3& value, Vec3& result) {
            const float length2 = glm::dot(value, value);
            if (!std::isfinite(length2) || length2 < 1e-20f) return false;
            result = value / std::sqrt(length2);
            return true;
        }
    }

    CookTorrance::CookTorrance(Material& material, vector<Texture>& textures)
        : Shader(material, textures)
    {
        using PW = Property::Wrapper;
        const auto base = material.getProperty<PW::RGBType>("baseColor");
        const auto ambient = material.getProperty<PW::RGBType>("ambientColor");
        const auto rough = material.getProperty<PW::FloatType>("roughness");
        const auto metal = material.getProperty<PW::FloatType>("metallic");
        const auto etaProperty = material.getProperty<PW::Vec3Type>("eta");
        const auto kappaProperty = material.getProperty<PW::Vec3Type>("kappa");
        baseColor = coefficient(base ? base->value : RGB{0.5f});
        ambientColor = coefficient(ambient ? ambient->value : RGB{0.2f});
        // 不处理理想镜面 delta 分布，将零粗糙度限制到有限的 GGX 窄波瓣。
        roughness = glm::clamp(finiteOr(rough ? rough->value : 0.35f, 0.35f), 0.02f, 1.0f);
        metallic = glm::clamp(finiteOr(metal ? metal->value : 0.0f, 0.0f), 0.0f, 1.0f);
        const Vec3 eta = etaProperty ? etaProperty->value : Vec3{1.5f};
        const Vec3 kappa = kappaProperty ? kappaProperty->value : Vec3{0};
        // 相对空气的复折射率得到 F0；double 中间值避免大参数平方溢出。
        for (int i = 0; i < 3; ++i) {
            const double n = std::max(1e-4, double(finiteOr(eta[i], 1.5f)));
            const double k = std::max(0.0, double(finiteOr(kappa[i], 0.0f)));
            f0[i] = float(((n - 1) * (n - 1) + k * k)
                        / ((n + 1) * (n + 1) + k * k));
        }
    }

    RGB CookTorrance::shadeAmbient(const RGB& ambientLight) const {
        // 教学框架的常量环境光近似，与直接光 BRDF 独立。
        return ambientLight * ambientColor;
    }

    RGB CookTorrance::shade(const Vec3& in, const Vec3& out, const Vec3& normal) const {
        Vec3 V, L, N, H;
        if (!unitVector(in, V) || !unitVector(out, L) || !unitVector(normal, N)) return RGB{0};
        const float NoV = glm::clamp(glm::dot(N, V), 0.0f, 1.0f);
        const float NoL = glm::clamp(glm::dot(N, L), 0.0f, 1.0f);
        if (NoV <= 0 || NoL <= 0 || !unitVector(L + V, H)) return RGB{0};
        const float NoH = glm::clamp(glm::dot(N, H), 0.0f, 1.0f);
        const float VoH = glm::clamp(glm::dot(V, H), 0.0f, 1.0f);

        const float alpha = roughness * roughness;
        const float alpha2 = alpha * alpha;
        // GGX: alpha^2 / (pi * ((NoH^2)*(alpha^2-1)+1)^2).
        // 等价写法避免 NoH=1 且 alpha 很小时的相消误差。
        const float noH2 = NoH * NoH;
        const float d = (1.0f - noH2) + alpha2 * noH2;
        const float D = alpha2 / (PI * d * d);

        const float x = 1.0f - VoH;
        const RGB F = f0 + (RGB{1} - f0) * (x * x * x * x * x);

        // G1(c)=2c/(c+sqrt(alpha^2+(1-alpha^2)c^2)); G=G1(NoL)*G1(NoV).
        // 代数约分后直接求 G/(4*NoL*NoV)，防止掠射角处除零。
        const float gL = NoL + std::sqrt(alpha2 + (1.0f - alpha2) * NoL * NoL);
        const float gV = NoV + std::sqrt(alpha2 + (1.0f - alpha2) * NoV * NoV);
        const RGB specularBRDF = D * F / (gL * gV);
        const RGB diffuseBRDF = (1.0f - metallic) * (RGB{1} - F) * baseColor / PI;
        // 与现有 Shader 接口一致：包含入射余弦，光源强度由渲染器乘入。
        return (diffuseBRDF + specularBRDF) * NoL;
    }
}
