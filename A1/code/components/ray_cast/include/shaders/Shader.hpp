#pragma once
#ifndef __SHADER_HPP__
#define __SHADER_HPP__

// 着色器基类头文件
// 定义了所有着色器的基本接口

#include "geometry/vec.hpp"
#include "common/macros.hpp"
#include "scene/Scene.hpp"

namespace RayCast
{
    using namespace NRenderer;
    using namespace std;

    constexpr float PI = 3.1415926535898f;  // 圆周率常量

    // 着色器基类
    // 提供了材质着色计算的基本接口
    class Shader
    {
    protected:
        Material& material;          // 材质参数
        vector<Texture>& textureBuffer;  // 纹理数组

    public:
        // 构造函数
        // material: 材质参数
        // textures: 纹理数组
        Shader(Material& material, vector<Texture>& textures)
            : material              (material)
            , textureBuffer         (textures)
        {}

        // 环境光独立于直接光照和阴影，默认材质不贡献环境光。
        virtual RGB shadeAmbient(const RGB& ambientLight) const { return RGB{0}; }

        // 计算直接光照的材质响应，光源强度由渲染器乘入。
        // in: 从表面指向相机的方向
        // out: 从表面指向光源的方向
        // normal: 表面法线
        // 返回着色计算的颜色值
        virtual RGB shade(const Vec3& in, const Vec3& out, const Vec3& normal) const = 0;
    };
    SHARE(Shader);  // 声明智能指针类型
}

#endif