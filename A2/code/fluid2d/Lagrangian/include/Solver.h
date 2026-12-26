#pragma once
#include "ParticleSystem2d.h"
#include "a2/Pbf.h"

namespace FluidSimulation::Lagrangian2d {
class Solver {
    ParticleSystem2d& ps;
public:
    a2::Pbf<2> fluid;
    explicit Solver(ParticleSystem2d& particles);
    void solve();
};
}
