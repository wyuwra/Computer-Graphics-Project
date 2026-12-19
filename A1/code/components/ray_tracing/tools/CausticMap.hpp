#pragma once
#include "CeladonScene.hpp"
#include <algorithm>
#include <cmath>
#include <numbers>
#include <vector>

namespace Celadon {
    // Parallel key light, one dielectric sphere and a Lambertian receiver at y=0.
    // The map stores irradiance per unit beam irradiance, in world space.
    class CausticMap {
        using V=NRenderer::Vec3;
        static constexpr float pi=std::numbers::pi_v<float>;
        static constexpr int size=768;
        static constexpr float scale=size/8.f;
        inline static const V beam=glm::normalize(V{.80f,-.578f,.22f});
        const V key{3.67f,2.49f,1.34f};
        V center{0};
        float radius=1;
        std::vector<V> grid;

        float beamProfile(V p) const {
            // A soft-edged strip in the plane perpendicular to the key light.
            V q=p-center;
            q-=beam*glm::dot(q,beam);
            float a=q.z-.35f*q.x;
            return .008f+.992f*std::exp(-1.78f*a*a-1.44f*q.x*q.x);
        }

        // Continuous value noise in tabletop coordinates, independent of camera rays.
        static float grain(float x,float z) {
            int i=int(std::floor(x)), j=int(std::floor(z));
            float u=glm::smoothstep(0.f,1.f,x-i), v=glm::smoothstep(0.f,1.f,z-j);
            auto h=[](int a,int b) {
                unsigned s=unsigned(a)*0x9e3779b9u+unsigned(b)*0x7f4a7c15u;
                s=(s^(s>>16))*0x7feb352du;
                s=(s^(s>>15))*0x846ca68bu;
                return float(s^(s>>16))*(2.f/4294967296.f)-1;
            };
            return glm::mix(glm::mix(h(i,j),h(i+1,j),u),glm::mix(h(i,j+1),h(i+1,j+1),u),v);
        }

        static float stone(V p) {
            float x=p.x+.32f*p.z,z=p.z-.26f*p.x;
            float vein=grain(x*1.7f,z*3.8f);
            float pores=grain(x*109,z*109);
            return 1+.017f*vein+.023f*grain(12*x,18*z+vein)+.037f*grain(48*x,60*z)
                +.078f*pores-.095f*glm::smoothstep(.56f,.8f,pores);
        }

        void deposit(V p,int c,float power) {
            float x=(p.x-1)*scale+size/2, z=p.z*scale+size/2;
            if (!(x>=0 && z>=0 && x<size-1 && z<size-1)) return;
            int i=int(x), j=int(z);
            x-=i; z-=j;
            for(int a=0;a<2;++a) for(int b=0;b<2;++b)
                grid[(j+b)*size+i+a][c]+=power*(a?x:1-x)*(b?z:1-z);
        }

        // Separable normalized kernel smooths the photon density estimate.
        void smooth() {
            std::vector<V> tmp(grid.size());
            for(int pass=0;pass<2;++pass) {
                for(int j=0;j<size;++j) for(int i=0;i<size;++i) {
                    const int k=j*size+i;
                    int pos=pass?j:i, step=pass?size:1;
                    V sum{0};
                    constexpr float weight[]={70,56,28,8,1};
                    for(int d=-4;d<=4;++d)
                        if(pos+d>=0 && pos+d<size) sum+=grid[k+d*step]*weight[std::abs(d)];
                    tmp[k]=sum/256.f;
                }
                grid.swap(tmp);
            }
        }

        V sample(V p) const {
            float x=(p.x-1)*scale+size/2, z=p.z*scale+size/2;
            if(grid.empty() || !(x>=0 && z>=0 && x<size-1 && z<size-1)) return V{0};
            int k=int(z)*size+int(x);
            return glm::mix(glm::mix(grid[k],grid[k+1],glm::fract(x)),
                            glm::mix(grid[k+size],grid[k+size+1],glm::fract(x)),glm::fract(z));
        }
    public:
        V matteSphere(V p,V normal) const {
            float cosine=std::max(0.f,glm::dot(normal,-beam));
            V fill=V{.21f,.32f,.46f}*(.7f+.3f*normal.y);
            return V{.66f,.72f,.79f}/pi*(fill+key*(cosine*beamProfile(p)));
        }

        void build(const Study& study,V indices,bool enabled) {
            const auto& sphere=study.scene.sphereBuffer.front();
            center=sphere.position;
            radius=sphere.radius;
            if(!enabled) return;
            grid.assign(size*size,V{0});
            V absorption=study.surfaces[sphere.material.index()].absorption;
            V u=glm::normalize(glm::cross(beam,V{0,1,0})), v=glm::cross(beam,u);
            constexpr int count=524288;
            // Equal-area Fibonacci disk perpendicular to the beam. The disk
            // already accounts for projected area; divide by receiver cell area.
            float packet=pi*radius*radius*scale*scale/count;
            for(int i=0;i<count;++i) {
                double angle=i*2.399963229728653;
                float r2=(i+.5f)/count, ci=std::sqrt(1-r2);
                V n=std::sqrt(r2)*(float(std::cos(angle))*u+float(std::sin(angle))*v)-ci*beam;
                V entry=center+radius*n;
                const float incident=beamProfile(entry)*packet;
                for(int c=0;c<3;++c) {
                    float eta=indices[c];
                    V inside=glm::normalize(glm::refract(beam,n,1.f/eta));
                    float ct=-glm::dot(inside,n);
                    float length=2*radius*ct;
                    V exitPoint=entry+inside*length;
                    V out=glm::refract(inside,glm::normalize(center-exitPoint),eta);
                    if(out.y>=-1.e-5f) continue;
                    // Equal incidence angles at both ends of a spherical chord.
                    float rs=(ci-eta*ct)/(ci+eta*ct), rp=(eta*ci-ct)/(eta*ci+ct);
                    float T=1-.5f*(rs*rs+rp*rp);
                    deposit(exitPoint-out*(exitPoint.y/out.y),c,
                            incident*T*T*std::exp(-absorption[c]*length));
                }
            }
            smooth();
        }

        V floorRadiance(V p,V albedo) const {
            V q=center-p;
            float t=glm::dot(q,-beam);
            float separation=glm::length(q+t*beam);
            // Approximate the edge softness of the direct shadow separately
            // from the collimated photons that form its sharp core.
            float penumbra=.016f+.061f*std::max(t,0.f);
            float visible=t<=0 ? 1.f : glm::smoothstep(radius-penumbra,radius+penumbra,separation);
            float r2=q.x*q.x+q.z*q.z;
            float contact=r2/(r2+.34f);
            // A diffuse blue-grey sweep with a single feathered transition
            // to the brighter tabletop, visible through the glass as well.
            float edge=p.z+.57f*p.x;
            float horizon=glm::smoothstep(-2.58f,-2.34f,edge);
            float back=glm::smoothstep(-4.8f,-.7f,p.z);
            V fill=glm::mix(V{.017f,.032f,.057f},V{.08f,.165f,.26f},back);
            fill+=V{1.25f,1.82f,2.09f}*(horizon*std::exp(-2.95f*(edge+2.42f)*(edge+2.42f)-.84f*p.x*p.x));
            fill+=V{.29f,.445f,.63f}*std::exp(-.15f*(p.z+8.6f)*(p.z+8.6f)-.10f*(p.x-1.1f)*(p.x-1.1f));
            return stone(p)*albedo/pi*(fill*contact+key*(V{-beam.y*visible*beamProfile(p)}+sample(p)));
        }

        static V sky(V d) {
            float elevation=glm::smoothstep(0.f,.78f,d.y);
            V sky=glm::mix(V{.005f,.013f,.024f},V{.26f,.51f,.64f},elevation);
            auto panel=[&](V axis,float w,float h,float softness) {
                axis=glm::normalize(axis);
                V right=glm::normalize(glm::cross(V{0,1,0},axis));
                float z=glm::dot(d,axis);
                if(z<=0) return 0.f;
                float x=glm::dot(d,right)/(w*z);
                float y=glm::dot(d,glm::cross(axis,right))/(h*z);
                return (1-glm::smoothstep(1-softness,1.f,std::abs(x)))*
                       (1-glm::smoothstep(1-softness,1.f,std::abs(y)))*(.68f+.32f*y);
            };
            float sun=std::max(0.f,glm::dot(d,-beam));
            return sky+V{1,.82f,.59f}*(330.f*std::exp(1270.f*(sun-1))+8.5f*std::exp(67.f*(sun-1)))
                +V{10.f,9.8f,9.3f}*panel({-.94f,1.08f,.45f},.055f,.25f,.72f)
                +V{6.8f,8.2f,10.f}*panel({-.74f,1.25f,-1.5f},.050f,.40f,.92f)
                +V{10,14,18}*panel({1,.42f,-1.08f},.03f,.51f,.78f)
                +V{1.6f,2.4f,3.1f}*panel({1,.42f,-1.08f},.19f,.69f,.95f)
                +V{1.4f,1.98f,2.36f}*panel({-1.41f,.69f,-1},.52f,.22f,.81f);
        }
    };
}
