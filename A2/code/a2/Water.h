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
    static V safeInverse(V dir) {
        // A view parallel to a wall must not generate 0 * infinity.
        for(int k=0;k<3;++k)
            if(std::abs(dir[k])<1.e-8f) dir[k]=std::copysign(1.e-8f,dir[k]);
        return 1.f/dir;
    }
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
        float water=mix(mix(row(0),row(side),t.y),mix(row(plane),row(plane+side),t.y),t.z);
        // Clip the smoothed interface to the four wetted walls.
        return std::min(water,std::min(std::min(p.x,p.y),1.f-std::max(p.x,p.y)));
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
        V c=glm::mix(V(.003f,.012f,.027f),V(.48f,.70f,.94f),sky);
        auto panel=[](float x,float y,float w,float h) {
            return 1-glm::smoothstep(.56f,1.f,std::max(std::abs(x/w),std::abs(y/h)));
        };
        if(r.y>.01f) c+=V(9.f,10.f,12.f)*panel(r.x/r.y+.35f,r.z/r.y-.54f,1.16f,.12f);
        if(r.x<-.01f) c+=V(6,5.8f,5)*panel(-r.y/r.x+.3f,-r.z/r.x-.63f,.16f,.8f);
        if(r.z>.01f) c+=V(2.9f,3.4f,4)*panel(r.x/r.z-.4f,r.y/r.z-.5f,.25f,1.1f);
        return c;
    }
    V ceramic(V p,V dir) const {
        V n=glm::normalize(p-ball);
        float a=glm::max(0.f,glm::dot(n,V(-.48f,-.36f,.8f)));
        return V(.99f,.175f,.038f)*(.16f+1.16f*a)
            +(.024f+.13f*std::pow(1-sat(-glm::dot(dir,n)),4.f))*environment(glm::reflect(dir,n));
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
            if(ballHit(p,refr)<-p.z/refr.z || ballHit(V(p.x,p.y,1.04f),down)<t) continue;
            V q=p-refr*(p.z/refr.z);
            int x=int(std::floor(q.x*grid)), y=int(std::floor(q.y*grid));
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
            float shade=1-.81f*std::exp(-9*edge);
            V ground=glm::mix(V(.061f,.101f,.135f),V(.005f,.014f,.026f),glm::smoothstep(-1.1f,1.65f,p.y));
            return ground*shade;
        }
        if(edge>0) return edge<.005f?V(.04f,.075f,.10f):V(.32f,.53f,.63f);
        int a=int(sat(p.x)*(grid-1))+grid*int(sat(p.y)*(grid-1));
        float g=std::min(std::abs(p.x*8-std::round(p.x*8)),std::abs(p.y*8-std::round(p.y*8)));
        float tile=.62f+.38f*glm::smoothstep(.003f,.022f,g);
        float shadow=moving?1-.64f*std::exp(-50*glm::dot(glm::vec2(p-ball),glm::vec2(p-ball))):1;
        float wet=sat(depth[a]*20);
        float irradiance=1-.78f*wet+.44f*std::min(flux[a],6.f);
        return V(.48f,.59f,.61f)*(tile*shadow*irradiance);
    }
    V background(V p,V dir) const {
        float t=dir.z<-.001f?-p.z/dir.z:100.f;
        float hit=ballHit(p,dir);
        if(hit<t) return ceramic(p+dir*hit,dir);
        if(t<8 && t>=0) return floorColor(p+dir*t);
        return environment(dir);
    }
    // Composite the thin acrylic boundary on the same orthographic rays as the
    // water. The walls are visual guides, without secondary refraction.
    static V tank(V p,V dir,V color,float stop) {
        V inv=safeInverse(dir);
        V u=(V(-.007f,-.007f,-.032f)-p)*inv;
        V v=(V(1.007f,1.007f,1.f)-p)*inv;
        V lo=glm::min(u,v),hi=glm::max(u,v);
        float front=std::max({lo.x,lo.y,lo.z}),back=std::min({hi.x,hi.y,hi.z});
        if(front>=back) return color;
        for(float t:{back,front}) {
            if(t>stop+.0001f && t!=front) continue;
            V q=p+dir*t;
            float x=std::min(q.x+.007f,1.007f-q.x);
            float y=std::min(q.y+.007f,1.007f-q.y);
            float corner=std::max(x,y);
            bool top=q.z>.99999f;
            if(q.z<0) {
                float band=glm::smoothstep(-.032f,0.f,q.z);
                color=V(.018f,.044f,.061f)*(x<y?.78f:1.2f)*(.48f+band);
                if(q.z>-.004f || q.z<-.029f) color+=V(.075f,.105f,.125f);
            } else if(top) {
                float rim=std::min(x,y);
                if(rim<.007f)
                    color=glm::mix(color,V(.48f,.74f,.8f),rim<.002f?.53f:.15f);
            } else {
                float glint=std::exp(-square((corner-.002f)/.0017f));
                float facing=std::abs(x<y?dir.x:dir.y);
                float edge=1-glm::smoothstep(0.f,.009f,corner);
                color*=V(.972f,.993f,.998f);
                color+=V(.53f,.82f,.94f)*(.002f+.009f*(1-facing)+
                    .049f*edge+.22f*glint+.13f*glm::smoothstep(.995f,1.f,q.z));
                // Ten-centimetre graduations on the front left corner.
                float tick=std::round(q.z*10);
                if(y<x && q.y<0 && q.x>.008f && q.x<(tick==5?.058f:.032f) &&
                   std::abs(q.z-.1f*tick)<.0016f)
                    color=glm::mix(color,V(.72f,.86f,.91f),.72f);
            }
        }
        return color;
    }

    // Specular dielectric transport. Continue the transmitted path and follow
    // total internal reflections inside the water up to a fixed bounce limit.
    V trace(V p,V dir,float& stop) const {
        stop=-p.z/dir.z;
        V inv=safeInverse(dir);
        V a=(-.045f-p)*inv, b=(1.045f-p)*inv;
        V lo=glm::min(a,b), hi=glm::max(a,b);
        float start=std::max({lo.x,lo.y,lo.z}), end=std::min({hi.x,hi.y,hi.z,-p.z/dir.z});
        if(end<=start) return background(p,dir);
        p+=dir*start;
        float t=crossing(p,dir,end-start,false);
        stop=std::min(stop,start+std::min(ballHit(p,dir),t));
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
            V trans=glm::exp(-V(5.3f,1.48f,.97f)*len);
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
                V p=V(.5f,.5f,.48f)+2.f*eye+
                (right*(i+(sx+.5f)/count-n*.5f)+up*(n*.5f-j-(sy+.5f)/count))/(.597f*n);
                float stop;
                V radiance=trace(p,-eye,stop);
                c+=tank(p,-eye,radiance,stop);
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
