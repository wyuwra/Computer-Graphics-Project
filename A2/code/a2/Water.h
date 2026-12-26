#pragma once
#include "Scene.h"

namespace a2 {
// Object-space surface. Values are positive inside. The padding covers the kernel
// around the tank and the finite difference stencil, even at the floor.
class Water {
    using V=glm::vec3;
    static constexpr int res=96, border=8, side=res+2*border, plane=side*side;
    static constexpr float dx=1.f/res, d=Scene<3>::d;
    std::vector<float> phi;
    bool moving;
    V ball;
    float radius;
    static float sat(float x) {return std::clamp(x,0.f,1.f);}
    static float square(float x) {return x*x;}
    static float mix(float a,float b,float t) {return a+t*(b-a);}
    static int index(int i,int j,int k) {return i+side*j+plane*k;}

    void reconstruct(const Scene<3>& s) {
        // Weighted particle centers (Zhu & Bridson). Clamp the field in sparse
        // neighborhoods so two disconnected drops do not enclose empty space.
        constexpr float h=2.15f*d;
        std::vector<glm::vec4> moment(phi.size(),glm::vec4(0));
        for(const auto& p:s.ps.particles) {
            V q=p.position*float(res)+float(border);
            glm::ivec3 center(q+.5f);
            for(int z=center.z-6;z<=center.z+6;++z)
                for(int y=center.y-6;y<=center.y+6;++y) {
                    float r2=square(y-q.y)+square(z-q.z);
                    for(int x=center.x-6;x<=center.x+6;++x) {
                        float w=1-(r2+square(x-q.x))*square(dx/h);
                        if(w>0) moment[index(x,y,z)]+=glm::vec4(q,1.f)*(w*w*w);
                    }
                }
        }
        #pragma omp parallel for num_threads(12)
        for(int k=0;k<side;++k) for(int j=0;j<side;++j) for(int i=0;i<side;++i) {
            int a=index(i,j,k);
            auto m=moment[a];
            if(m.w<1e-5f) {phi[a]=-2*d;continue;}
            V p=V(i,j,k);
            float field=.69f*d-glm::length(p-V(m)/m.w)*dx;
            phi[a]=std::min(field,(m.w-.48f)*d);
        }
        std::vector<float> tmp(phi.size(),-2*d);
        for(int stride:{1,side,plane}) {
            #pragma omp parallel for num_threads(12)
            for(int i=plane;i<int(phi.size())-plane;++i)
                tmp[i]=.25f*(phi[i-stride]+2*phi[i]+phi[i+stride]);
            phi.swap(tmp);
        }
    }
    float field(V p) const {
        V u=p*float(res)+float(border);
        glm::ivec3 a(u);
        if(unsigned(a.x)>=side-1 || unsigned(a.y)>=side-1 || unsigned(a.z)>=side-1)
            return -2*d;
        V t=u-V(a);
        const float* f=&phi[index(a.x,a.y,a.z)];
        auto row=[&](int j){return mix(f[j],f[j+1],t.x);};
        return mix(mix(row(0),row(side),t.y),mix(row(plane),row(plane+side),t.y),t.z);
    }
    V normal(V p) const {
        V g;
        for(int k=0;k<3;++k) {
            V off(0);off[k]=dx;
            g[k]=field(p-off)-field(p+off);
        }
        return glm::dot(g,g)>1e-15f?glm::normalize(g):V(0,0,1);
    }
    // Refine the first sign change along a ray. This also finds exit surfaces
    // that are hidden in a camera-facing depth map.
    float crossing(V p,V dir,float end,bool inside) const {
        float prev=0;
        for(float t=0;t<end;) {
            prev=t;
            t=std::min(end,t+1.05f*dx);
            if((field(p+dir*t)>0)==inside) continue;
            for(int j=0;j<6;++j) {
                float mid=(prev+t)*.5f;
                if((field(p+dir*mid)>0)==inside) prev=mid; else t=mid;
            }
            return t;
        }
        return 100;
    }
    float ballHit(V p,V dir) const {
        if(!moving) return 100;
        V q=p-ball;
        float b=glm::dot(q,dir), det=b*b+radius*radius-glm::dot(q,q);
        if(det<=0 || b>=0) return 100;
        return std::max(0.f,-b-std::sqrt(det));
    }
    static V environment(V r) {
        // Diffuse skylight and three rectangular studio reflectors.
        float sky=glm::smoothstep(-.14f,.55f,r.z);
        V c=glm::mix(V(.002f,.009f,.028f),V(.32f,.61f,1.08f),sky);
        auto panel=[](float x,float y,float w,float h) {
            return 1-glm::smoothstep(.86f,1.f,std::max(std::abs(x/w),std::abs(y/h)));
        };
        if(r.y>.01f) c+=V(9.f,10.f,12.f)*panel(r.x/r.y+.35f,r.z/r.y-.54f,1.2f,.19f);
        if(r.x<-.01f) c+=V(6,5.8f,5)*panel(-r.y/r.x+.3f,-r.z/r.x-.63f,.16f,.8f);
        if(r.z>.01f) c+=V(2.9f,3.4f,4)*panel(r.x/r.z-.4f,r.y/r.z-.5f,.25f,1.1f);
        return c;
    }
    V ceramic(V p,V dir) const {
        V n=glm::normalize(p-ball);
        float a=glm::max(0.f,glm::dot(n,V(-.48f,-.36f,.8f)));
        return V(1.05f,.21f,.043f)*(.24f+.92f*a)+.085f*environment(glm::reflect(dir,n));
    }

    static constexpr int grid=256;
    std::vector<float> flux,depth;
    void illuminate() {
        // Vertical parallel light. Deposit refracted rays on the tiled floor.
        constexpr int count=grid*2;
        flux.assign(grid*grid,0);
        depth.assign(grid*grid,0);
        std::vector<int> lands(count*count,-1);
        #pragma omp parallel for schedule(dynamic,4) num_threads(12)
        for(int j=0;j<count;j+=2) for(int row=j;row<j+2;++row) for(int i=0;i<count;++i) {
            V p((i+.5f)/count,(row+.5f)/count,1.04f), down(0,0,-1);
            float t=crossing(p,down,1.04f,false);
            if(t>1.04f) continue;
            p+=down*t;
            depth[i/2+grid*(j/2)]+=.25f*p.z;
            V refr=glm::refract(down,normal(p),1.f/1.333f);
            V q=p-refr*(p.z/refr.z);
            int x=int(q.x*grid), y=int(q.y*grid);
            if(unsigned(x)<grid && unsigned(y)<grid) lands[row*count+i]=x+y*grid;
        }
        for(int hit:lands) if(hit>=0) flux[hit]+=.25f;
        for(auto buf:{&flux,&depth}) {
            std::vector<float> tmp(*buf);
            for(int step:{1,grid,1,grid}) {
                for(int i=grid;i<grid*(grid-1);++i)
                    tmp[i]=.25f*((*buf)[i-step]+2*(*buf)[i]+(*buf)[i+step]);
                buf->swap(tmp);
            }
        }
    }
    V floorColor(V p) const {
        float edge=std::max(std::abs(p.x-.5f),std::abs(p.y-.5f))-.5f;
        if(edge>.014f) {
            float shade=1-.78f*std::exp(-16*edge);
            V ground=glm::mix(V(.054f,.112f,.165f),V(.005f,.015f,.039f),sat((p.y+.48f)*.65f));
            return ground*shade;
        }
        if(edge>0) return edge<.005f?V(.04f,.075f,.10f):V(.32f,.53f,.63f);
        int a=int(sat(p.x)*(grid-1))+grid*int(sat(p.y)*(grid-1));
        float g=std::min(std::abs(p.x*8-std::round(p.x*8)),std::abs(p.y*8-std::round(p.y*8)));
        float tile=.62f+.38f*glm::smoothstep(.003f,.022f,g);
        float shadow=moving?1-.64f*std::exp(-50*glm::dot(glm::vec2(p-ball),glm::vec2(p-ball))):1;
        float wet=sat(depth[a]*20);
        float irradiance=1-.78f*wet+.44f*std::min(flux[a],6.f);
        return V(.39f,.51f,.57f)*(tile*shadow*irradiance);
    }
    V background(V p,V dir) const {
        float t=dir.z<-.001f?-p.z/dir.z:100.f;
        float hit=ballHit(p,dir);
        if(hit<t) return ceramic(p+dir*hit,dir);
        if(t<8 && t>=0) return floorColor(p+dir*t);
        return environment(dir);
    }
    // Specular dielectric transport. Continue the transmitted path and follow
    // total internal reflections inside the water up to a fixed bounce limit.
    V trace(V p,V dir) const {
        V inv=1.f/dir;
        V a=(-.045f-p)*inv, b=(1.045f-p)*inv;
        V lo=glm::min(a,b), hi=glm::max(a,b);
        float start=std::max({lo.x,lo.y,lo.z}), end=std::min({hi.x,hi.y,hi.z,-p.z/dir.z});
        if(end<=start) return background(p,dir);
        p+=dir*start;
        float t=crossing(p,dir,end-start,false);
        if(t>=100 || ballHit(p,dir)<t) return background(p,dir);
        p+=dir*t;
        V n=normal(p);
        if(glm::dot(n,dir)>0) n=-n;
        float f=.02037f+.97963f*std::pow(1-sat(-glm::dot(n,dir)),5.f);
        V L=f*environment(glm::reflect(dir,n));
        V throughput(1-f);
        dir=glm::refract(dir,n,1.f/1.333f);
        const V scatter(.002f,.061f,.128f);
        for(int bounce=0;bounce<4;++bounce) {
            p+=.0007f*dir;
            float ground=dir.z<-.0001f?std::max(0.f,-p.z/dir.z):100.f;
            float hit=ballHit(p,dir);
            float limit=std::min({ground,hit,1.85f});
            float len=std::min(crossing(p,dir,limit,true),limit);
            V trans=glm::exp(-V(5.7f,1.54f,.77f)*len);
            L+=throughput*(1.f-trans)*scatter;
            throughput*=trans;
            p+=dir*len;
            if(len==ground) return L+throughput*floorColor(p);
            if(len==hit) return L+throughput*ceramic(p,dir);
            n=-normal(p);
            if(glm::dot(n,dir)>0) n=-n;
            V out=glm::refract(dir,n,1.333f);
            if(glm::dot(out,out)>.5f) {
                float r=.02037f+.97963f*std::pow(1-sat(-glm::dot(n,out)),5.f);
                return L+throughput*glm::mix(background(p,out),environment(glm::reflect(dir,n)),r);
            }
            dir=glm::reflect(dir,n);
        }
        return L+throughput*scatter;
    }
public:
    explicit Water(const Scene<3>& scene):phi(side*plane),moving(scene.solver.fluid.moving),
        ball(scene.solver.fluid.center()),radius(scene.solver.fluid.radius) {
        reconstruct(scene);
        illuminate();
    }
    void render(int n,float angle,std::vector<uint8_t>& rgb) const {
        float cs=std::cos(angle),sn=std::sin(angle);
        V right(cs,sn,0), eye(sn*.887919f,-cs*.887919f,.46f);
        V up=glm::cross(eye,right);
        int count=n>=720?2:1;
        #pragma omp parallel for schedule(dynamic,4) num_threads(12)
        for(int j=0;j<n;++j) for(int i=0;i<n;++i) {
            V c(0);
            for(int sy=0;sy<count;++sy) for(int sx=0;sx<count;++sx) {
                V p=V(.5f,.5f,.41f)+2.f*eye+
                (right*(i+(sx+.5f)/count-n*.5f)+up*(n*.5f-j-(sy+.5f)/count))/(.605f*n);
                c+=trace(p,-eye);
            }
            c/=float(count*count);
            for(int k=0;k<3;++k) {
                float x=c[k];
                rgb[3*(i+n*j)+k]=uint8_t(255*std::sqrt(sat(1.19f*x/(.74f+x))));
            }
        }
    }
};
}
