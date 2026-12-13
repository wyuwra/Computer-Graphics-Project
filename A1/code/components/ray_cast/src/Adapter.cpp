#include "server/Server.hpp"
#include "component/RenderComponent.hpp"
#include "RayCastRenderer.hpp"
using namespace NRenderer;

namespace RayCast
{
    template<ShadingMode Mode>
    class ShadingAdapter : public RenderComponent {
    public:
        void render(SharedScene scene) override {
            RayCastRenderer renderer(scene, Mode);
            const auto result = renderer.render();
            auto [pixels, width, height] = result;
            getServer().screen.set(pixels, width, height);
            renderer.release(result);
        }
    };
    using PhongAdapter = ShadingAdapter<ShadingMode::Phong>;
    using GouraudAdapter = ShadingAdapter<ShadingMode::Gouraud>;
}

// 注册宏内部使用固定结构体名称，每项注册放在不同命名空间。
namespace DefaultComponent {
    REGISTER_RENDERER(RayCast,
        "Phong lighting, per-pixel shading. Supports triangle meshes, spheres and planes. "
        "One point light. Compare modes using gouraud_phong_sphere.scn.", RayCast::PhongAdapter);
}
namespace GouraudComponent {
    REGISTER_RENDERER(RayCast_Gouraud,
        "Gouraud Shading: light each triangle vertex, then interpolate linear RGB. "
        "Use gouraud_phong_sphere.scn. Analytic spheres do not use triangle interpolation.", RayCast::GouraudAdapter);
}
namespace PhongComponent {
    REGISTER_RENDERER(RayCast_Phong,
        "Phong Shading: interpolate and normalize vertex normals, then light each pixel. "
        "Uses the same Phong lighting and shadows as RayCast_Gouraud.", RayCast::PhongAdapter);
}
