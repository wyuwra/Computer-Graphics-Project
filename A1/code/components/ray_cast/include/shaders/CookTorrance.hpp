#pragma once
#ifndef __COOK_TORRANCE_HPP__
#define __COOK_TORRANCE_HPP__
#include "Shader.hpp"

namespace RayCast
{
    // 各向同性、单次散射的 Cook-Torrance：GGX + Schlick + 可分离 Smith-GGX。
    class CookTorrance : public Shader
    {
    private:
        RGB baseColor;
        RGB ambientColor;
        RGB f0;
        float roughness;
        float metallic;

    public:
        CookTorrance(Material& material, vector<Texture>& textures);
        RGB shadeAmbient(const RGB& ambientLight) const override;
        RGB shade(const Vec3& in, const Vec3& out, const Vec3& normal) const override;
    };
}
#endif
