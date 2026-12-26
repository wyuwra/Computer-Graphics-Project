#pragma once
#include "a2/LiquidView.h"
#include "Component.h"
namespace FluidSimulation::Lagrangian2d {
class Lagrangian2dComponent : public Glb::Component {
public:
    a2::LiquidView<2>* view=nullptr;
    bool moving=false, points=false;
    int passes=5, steps=4;
    float angle=.56f, viscosity=.045f;
    Lagrangian2dComponent(char* label,int index) { description=label; id=index; }
    void init() override;
    void shutDown() override;
    void simulate() override;
    GLuint getRenderedTexture() override;
};
}
