#pragma once
#include <glad/glad.h>
#include "Surface.h"

namespace a2 {
// Keep the course SceneView texture interface. CPU images have their origin at the top left.
template<int D> struct LiquidView {
    Scene<D> scene;
    Surface surface{D==3?400:600};
    float shownTime=-1,shownAngle=0;
    bool shownPoints=false;
    GLuint texture=0;
    explicit LiquidView(bool moving):scene(moving) {
        glGenTextures(1,&texture);
        glBindTexture(GL_TEXTURE_2D,texture);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
    }
    ~LiquidView() { glDeleteTextures(1,&texture); }
    GLuint render(bool points,float angle) {
        if(shownTime==scene.solver.fluid.time && shownPoints==points && shownAngle==angle) return texture;
        shownPoints=points;
        shownAngle=angle;
        shownTime=scene.solver.fluid.time;
        surface.draw(scene,points,angle);
        glBindTexture(GL_TEXTURE_2D,texture);
        glTexImage2D(GL_TEXTURE_2D,0,GL_RGB,surface.n,surface.n,0,GL_RGB,GL_UNSIGNED_BYTE,surface.rgb.data());
        return texture;
    }
};
}
