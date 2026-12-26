#pragma once
#ifdef min
#undef min
#undef max
#endif
#include <algorithm>
#include <cmath>
#include <vector>
#include <glm/glm.hpp>

namespace a2 {
template<int D> class Pbf {
    using V = glm::vec<D,float>;
    struct Pair { int i,j; V gradient; float weight; };
    std::vector<Pair> pairs;
    std::vector<V> gradient, change;
    std::vector<float> norm, lambda;
    // Sum of (1-r^2/h^2)^3 on a square/cubic lattice with spacing h/2.
    static constexpr float k = 1.f / (D==2 ? 3.1875f : 5.15625f);

    template<class System>
    void neighbors(System& ps) {
        auto& p=ps.particles;
        for(auto& a:p) {
            a.blockId=ps.getBlockIdByPosition(a.position);
            a.density=k;
        }
        ps.updateBlockInfo(); // previous positions move with their particles
        pairs.clear();
        gradient.assign(p.size(),V(0));
        norm.assign(p.size(),0);
        float inv=1/ps.supportRadius2;
        for(int i=0;i<int(p.size());++i) {
            for(int offset:ps.blockIdOffs) {
                int b=int(p[i].blockId)+offset;
                if(b<0 || b>=int(ps.blockExtens.size())) continue;
                auto span=ps.blockExtens[b];
                for(int j=std::max(i+1,int(span.x));j<int(span.y);++j) {
                    V r=p[i].position-p[j].position;
                    float q=1-glm::dot(r,r)*inv;
                    if(q<=0) continue;
                    float w=k*q*q*q;
                    V g=(-6*k*inv*q*q)*r;
                    pairs.push_back({i,j,g,w});
                    p[i].density+=w; p[j].density+=w;
                    gradient[i]+=g; gradient[j]-=g;
                    norm[i]+=glm::dot(g,g); norm[j]+=glm::dot(g,g);
                }
            }
        }
    }

public:
    int iterations=5;
    float viscosity=.045f;
    bool moving=false;
    float time=0, meanCompression=0, peakCompression=0;
    int contacts=0;
    static constexpr float radius=.123f;
    V center() const {
        V c(.5f);
        c.x=.5f+.26f*std::cos(7.f*time);
        c[D-1]=.217f;
        return c;
    }

    template<class System>
    void step(System& ps,float dt,V gravity,float rest) {
        auto& p=ps.particles;
        if(p.empty() || dt<=0) return;
        float d=ps.particleDiameter;
        V lo=ps.lowerBound+(ps.supportRadius-d+.5f*d);
        V hi=ps.upperBound-(ps.supportRadius-d+.5f*d);
        time+=dt;
        contacts=0;
        auto project=[&](V x) {
            x=glm::clamp(x,lo,hi);
            if(moving) {
                V r=x-center();
                float len=glm::length(r);
                if(len<radius+.5f*d) {
                    ++contacts;
                    V up(0); up[D-1]=1;
                    x=center()+(radius+.5f*d)*(len>1e-7f?r/len:up);
                }
            }
            return glm::clamp(x,lo,hi);
        };
        for(auto& a:p) {
            a.previous=a.position;
            a.position=project(a.position+dt*(a.velocity+gravity*dt));
        }
        lambda.resize(p.size());
        for(int pass=0;pass<=iterations;++pass) {
            neighbors(ps);
            if(pass==iterations) break; // final neighbors for viscosity and diagnostics
            change.assign(p.size(),V(0));
            for(int i=0;i<int(p.size());++i) {
                float c=std::max(0.f,p[i].density-1);
                lambda[i]=-c/(norm[i]+glm::dot(gradient[i],gradient[i])+.01f/(d*d));
            }
            for(auto& e:pairs) {
                V r=p[e.i].position-p[e.j].position;
                V dx=(lambda[e.i]+lambda[e.j])*e.gradient;
                float len=glm::length(r);
                if(len<.82f*d) {
                    V axis(0); axis[0]=1;
                    dx+=.22f*(.82f*d-len)*(len>1e-7f?r/len:axis);
                }
                change[e.i]+=dx; change[e.j]-=dx;
            }
            for(int i=0;i<int(p.size());++i) {
                V dx=.65f*change[i];
                float len=glm::length(dx);
                if(len>.25f*d) dx*=.25f*d/len;
                p[i].position=project(p[i].position+dx);
            }
        }
        meanCompression=peakCompression=0;
        for(auto& a:p) {
            float c=std::max(0.f,a.density-1);
            meanCompression+=c;
            peakCompression=std::max(peakCompression,c);
            a.density*=rest;
            a.velocity=(a.position-a.previous)/dt;
        }
        meanCompression/=float(p.size());
        change.assign(p.size(),V(0));
        for(auto& e:pairs) {
            V dv=viscosity*e.weight*(p[e.j].velocity-p[e.i].velocity);
            change[e.i]+=dv; change[e.j]-=dv;
        }
        for(int i=0;i<int(p.size());++i) {
            V v=p[i].velocity+change[i];
            for(int a=0;a<D;++a)
                if((p[i].position[a]<=lo[a] && v[a]<0) ||
                   (p[i].position[a]>=hi[a] && v[a]>0)) v[a]=0;
            p[i].velocity=v;
        }
    }
};
}
