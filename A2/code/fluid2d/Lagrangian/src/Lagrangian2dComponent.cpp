#include "Lagrangian2dComponent.h"
#include "Logger.h"

namespace FluidSimulation::Lagrangian2d {
void Lagrangian2dComponent::shutDown() {
    delete view;
    view=nullptr;
}
void Lagrangian2dComponent::init() {
    shutDown();
    Glb::Timer::getInstance().clear();
    view=new a2::LiquidView<2>(moving);
    Glb::Logger::getInstance().addLog("PBF 2D initialized. Particles: " +
        std::to_string(view->scene.ps.particles.size()));
}
void Lagrangian2dComponent::simulate() {
    auto& solver=view->scene.solver;
    solver.fluid.iterations=passes;
    solver.fluid.viscosity=viscosity;
    for(int i=0;i<steps;++i) solver.solve();
}
GLuint Lagrangian2dComponent::getRenderedTexture() {
    return view->render(points,angle);
}
}
