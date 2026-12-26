#pragma once
#include <algorithm>
#include <type_traits>
#include "fluid2d/Lagrangian/include/Solver.h"
#include "fluid3d/Lagrangian/include/Solver.h"

namespace a2 {
template<int D> struct Scene {
    using V=glm::vec<D,float>;
    using System=std::conditional_t<D==2,FluidSimulation::Lagrangian2d::ParticleSystem2d,
                                        FluidSimulation::Lagrangian3d::ParticleSystem3d>;
    using Solver=std::conditional_t<D==2,FluidSimulation::Lagrangian2d::Solver,
                                        FluidSimulation::Lagrangian3d::Solver>;
    System ps;
    Solver solver{ps};
    static constexpr int resolution=D==2?72:32;
    static constexpr float d=1.f/resolution;
    static constexpr float dt=.0015625f;

    Scene(bool obstacle=false) {
        if constexpr(D==2) {
            Lagrangian2dPara::scale=1; Lagrangian2dPara::dt=dt;
        } else {
            Lagrangian3dPara::scale=1; Lagrangian3dPara::dt=dt;
        }
        ps.scale=1;
        ps.particleRadius=.5f*d; ps.particleDiameter=d;
        ps.particleVolume=D==2?d*d:d*d*d;
        ps.supportRadius=2*d; ps.supportRadius2=4*d*d;
        ps.setContainerSize(V(0),V(1));
        V corner(0), size(1);
        size.x=(D==2?24:10)*d;
        size[D-1]=(D==2?57:25)*d;
        if constexpr(D==3) {corner.y=3*d;size.y=26*d;}
        ps.addFluidBlock(corner,corner+size,V(0),d);
        solver.fluid.moving=obstacle;
        ps.updateBlockInfo();
    }
};
}
