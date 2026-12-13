#include "RayTracingRenderer.hpp"
#include "component/RenderComponent.hpp"
#include "server/Server.hpp"
#include <exception>
#include <sstream>

namespace RayTracing {
    template<AccelerationMode Mode>
    class Adapter : public NRenderer::RenderComponent {
        void render(NRenderer::SharedScene scene) override try {
            RayTracingRenderer renderer(scene, Mode);
            const auto result = renderer.render();
            auto [pixels,width,height] = result;
            getServer().screen.set(pixels,width,height);
            renderer.release(result);
            const auto& stats = renderer.statistics();
            std::ostringstream message;
            message << "RayTracing " << (Mode==AccelerationMode::KDTree?"KDTree":"BruteForce")
                << ": index build " << stats.buildMilliseconds << " ms, render "
                << stats.renderMilliseconds << " ms, primitive tests " << stats.primitiveTests
                << ", box tests " << stats.boxTests << ", nodes " << stats.treeNodes
                << ", samples/pixel " << stats.pixelSamples
                << ", area lights " << stats.areaLights
                << ", area light samples " << stats.areaLightSamples;
            getServer().logger.log(message.str());
        } catch (const std::exception& error) {
            getServer().logger.error(std::string("RayTracing failed: ") + error.what());
        }
    };
}
namespace DefaultRayTracing {
    REGISTER_RENDERER(RayTracing, "Recursive ray tracing with brute-force intersections.",
        RayTracing::Adapter<RayTracing::AccelerationMode::BruteForce>);
}
namespace BruteForceRayTracing {
    REGISTER_RENDERER(RayTracing_BruteForce, "Mirrors, glass and shadows; checks every primitive.",
        RayTracing::Adapter<RayTracing::AccelerationMode::BruteForce>);
}
namespace AcceleratedRayTracing {
    REGISTER_RENDERER(RayTracing_KDTree, "Same recursive ray tracing with a spatial KD-Tree accelerator.",
        RayTracing::Adapter<RayTracing::AccelerationMode::KDTree>);
}
