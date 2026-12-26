#include "fluid3d/Lagrangian/include/Solver.h"

namespace FluidSimulation::Lagrangian3d {
Solver::Solver(ParticleSystem3d& particles) : ps(particles) {}
void Solver::solve() {
    using namespace Lagrangian3dPara;
    fluid.step(ps, dt, glm::vec3(gravityX, gravityY, -gravityZ), density);
}
}
