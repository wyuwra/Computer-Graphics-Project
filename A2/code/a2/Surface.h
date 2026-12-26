#pragma once
#include "Water.h"
#include <cstdint>

namespace a2 {
// Orthographic screen-space liquid reconstruction. Depth grows towards the eye.
struct Surface {
    using C=glm::vec3;
    int n;
    std::vector<float> z,thick,tmp,solid,speed;
    std::vector<uint8_t> rgb;
    explicit Surface(int width):n(width),z(n*n),thick(n*n),tmp(n*n),
        solid(n*n),speed(n*n),rgb(3*n*n) {}

    void put(int i,C color) {
        for(int c=0;c<3;++c) rgb[3*i+c]=uint8_t(glm::clamp(color[c],0.f,255.f));
    }
    void disc(float x,float y,float depth,float r,float v,bool ball=false) {
        for(int j=std::max(0,int(y-r));j<=std::min(n-1,int(y+r));++j)
            for(int i=std::max(0,int(x-r));i<=std::min(n-1,int(x+r));++i) {
                float t=r*r-(i-x)*(i-x)-(j-y)*(j-y);
                if(t<=0) continue;
                int a=j*n+i;
                float dz=std::sqrt(t);
                if(ball) solid[a]=depth+dz;
                else {
                    float w=t/(r*r);
                    w=w*w*w;
                    thick[a]+=w;
                    tmp[a]+=w*v;
                    if(depth+dz>z[a]) {z[a]=depth+dz;speed[a]=v;}
                }
            }
    }
    C normal(const std::vector<float>& field,int i,float limit) const {
        auto diff=[&](int step) {
            float a=field[i+step]-field[i],b=field[i]-field[i-step];
            if(std::abs(a)>limit) return std::abs(b)>limit?0.f:b;
            return std::abs(b)>limit?a:.5f*(a+b);
        };
        return glm::normalize(C(-diff(1),-diff(n),1));
    }

    template<int D>
    void draw(const Scene<D>& scene,bool points=false,float angle=.56f) {
        if constexpr(D==3) {
            if(!points) {
                Water(scene).render(n,angle,rgb);
                return;
            }
        }
        const auto& fluid=scene.solver.fluid;
        std::fill(tmp.begin(),tmp.end(),0.f);
        std::fill(z.begin(),z.end(),-1e6f);
        std::fill(solid.begin(),solid.end(),-1e6f);
        std::fill(thick.begin(),thick.end(),0.f);
        float scale=n*(D==2?.9f:.62f);
        float cs=std::cos(angle),sn=std::sin(angle);
        float tilt=.46f, up=std::sqrt(1-tilt*tilt);
        auto project=[&](auto v) {
            C q;
            if constexpr(D==2) q=C(v.x-.5f,.5f-v.y,0);
            else {
                v-=.5f;
                float near=sn*v.x-cs*v.y;
                q=C(cs*v.x+sn*v.y,tilt*near-up*v.z,up*near+tilt*v.z);
            }
            return q*scale+C(.5f*n,.5f*n,0);
        };
        const float d=scene.d*scale;
        for(auto& p:scene.ps.particles) {
            C a=project(p.position);
            disc(a.x,a.y,a.z,d*(points?.44f:1.55f),glm::length(p.velocity));
        }
        if(fluid.moving) {
            C c=project(fluid.center());
            disc(c.x,c.y,c.z,fluid.radius*scale,0,true);
        }
        C light=glm::normalize(C(-.48f,-.84f,.62f));
        C halfDir=glm::normalize(light+C(0,0,1));
        for(int y=0;y<n;++y) for(int x=0;x<n;++x) {
            int i=y*n+x;
            C bg=glm::mix(C(229,241,247),C(250,252,253),float(y)/n);
            float a=(x-.5f*n)/scale,b=(y-.5f*n)/scale;
            float near=(b-.5f*up)/tilt;
            float u=D==2?a:cs*a+sn*near, v=D==2?b:sn*a-cs*near;
            float edge=.5f-std::max(std::abs(u),std::abs(v));
            if(edge>=0) {
                bg=D==2?C(248,252,254):C(186,209,220);
                if(std::min(std::abs(u*10-std::round(u*10)),std::abs(v*10-std::round(v*10)))<6/scale)
                    bg-=C(14);
                if(edge<2/scale) bg=C(91,129,148);
            }
            if(z[i]<-1e4f && solid[i]<-1e4f) {put(i,bg); continue;}
            if(solid[i]>z[i]) {
                C N=normal(solid,i,scale);
                put(i,C(251,113,39)*(.53f+.57f*glm::max(0.f,glm::dot(N,light)))+
                      C(115)*std::pow(glm::max(0.f,glm::dot(N,halfDir)),42.f));
                continue;
            }
            // Normalized compact interpolation for continuous velocity contours.
            float velocity=points?speed[i]:tmp[i]/std::max(thick[i],1e-8f);
            C c=glm::mix(C(13,46,92),C(0,175,180),glm::clamp(velocity/3,0.f,1.f));
            c=glm::mix(c,C(255,205,88),glm::clamp((velocity-3)/2,0.f,1.f));
            float coverage=points?1.f:glm::smoothstep(.33f,.55f,thick[i]);
            put(i,glm::mix(bg,c,coverage));
        }
    }
};
}
