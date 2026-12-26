#include "fluid2d/Lagrangian/include/Solver.h"

namespace FluidSimulation::Lagrangian2d {
Solver::Solver(ParticleSystem2d& particles) : ps(particles) {}
void Solver::solve() {
    using namespace Lagrangian2dPara;
    fluid.step(ps, dt, glm::vec2(gravityX, -gravityY), density);
}
}
