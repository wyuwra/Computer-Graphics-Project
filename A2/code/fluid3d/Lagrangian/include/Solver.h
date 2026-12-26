#pragma once
#include "ParticleSystem3d.h"
#include "a2/Pbf.h"

namespace FluidSimulation::Lagrangian3d {
class Solver {
    ParticleSystem3d& ps;
public:
    a2::Pbf<3> fluid;
    explicit Solver(ParticleSystem3d& particles);
    void solve();
};
}
