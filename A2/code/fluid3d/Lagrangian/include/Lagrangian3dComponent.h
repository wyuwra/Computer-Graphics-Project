#pragma once
#include "a2/LiquidView.h"
#include "Component.h"
namespace FluidSimulation::Lagrangian3d {
class Lagrangian3dComponent : public Glb::Component {
public:
    a2::LiquidView<3>* view=nullptr;
    bool moving=false, points=false;
    int passes=5, steps=4;
    float angle=.56f, viscosity=.045f;
    Lagrangian3dComponent(char* label,int index) { description=label; id=index; }
    void init() override;
    void shutDown() override;
    void simulate() override;
    GLuint getRenderedTexture() override;
};
}
