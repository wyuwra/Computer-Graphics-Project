#include "Lagrangian3dComponent.h"
#include "Logger.h"

namespace FluidSimulation::Lagrangian3d {
void Lagrangian3dComponent::shutDown() {
    delete view;
    view=nullptr;
}
void Lagrangian3dComponent::init() {
    shutDown();
    Glb::Timer::getInstance().clear();
    view=new a2::LiquidView<3>(moving);
    Glb::Logger::getInstance().addLog("PBF 3D initialized. Particles: " +
        std::to_string(view->scene.ps.particles.size()));
}
void Lagrangian3dComponent::simulate() {
    auto& solver=view->scene.solver;
    solver.fluid.iterations=passes;
    solver.fluid.viscosity=viscosity;
    for(int i=0;i<steps;++i) solver.solve();
}
GLuint Lagrangian3dComponent::getRenderedTexture() {
    return view->render(points,angle);
}
}
