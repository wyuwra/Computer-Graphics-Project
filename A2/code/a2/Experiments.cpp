#include <fstream>
#include <iostream>
#include <iomanip>
#include <stdexcept>
#include <string>
#include "Surface.h"
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include <stb_image_write.h>
using namespace a2;

void check(bool ok,const char* message) {
    if(!ok) throw std::runtime_error(message);
}

template<int D> void experiment(bool moving, int passes, bool save, int steps) {
    Scene<D> s(moving);
    auto& f=s.solver.fluid;
    f.iterations=passes;
    auto& particles=s.ps.particles;
    size_t count=particles.size();
    check(count==(D==2?1368:6500),"incorrect initial lattice");
    std::string name=std::to_string(D)+(moving?"ball":"dam")+std::to_string(passes);
    std::ofstream log;
    if(save) {
        log.open(name+".csv");
        check(bool(log),"cannot create CSV");
        log<<"step,time,count,mean_compression,peak_compression,height,front,max_speed,projections\n";
    }
    int hits=0;
    float worst=0, sum=0;
    for(int i=0;i<=steps;++i) {
        if(i) s.solver.solve();
        float height=0, front=0, speed=0;
        check(count==particles.size(),"particle count changed");
        for(auto& a:particles) {
            for(int j=0;j<D;++j) {
                check(a.position[j]>=s.d*.5f-1e-5f && a.position[j]<=1-s.d*.5f+1e-5f,"wall");
                check(std::isfinite(a.velocity[j]),"velocity");
            }
            check(a.density>0 && std::isfinite(a.density),"density");
            check(a.blockId<s.ps.blockExtens.size(),"grid");
            if(moving) check(glm::distance(a.position,f.center())>=f.radius+.5f*s.d-1e-5f,"solid");
            height+=a.position[D-1];
            front=std::max(front,a.position.x);
            speed=std::max(speed,glm::length(a.velocity));
        }
        height/=count;
        hits+=f.contacts;
        worst=std::max(worst,f.peakCompression);
        sum+=f.meanCompression;
        if(save) log<<i<<','<<f.time<<','<<count<<','<<f.meanCompression<<','<<f.peakCompression<<','
                    <<height<<','<<front<<','<<speed<<','<<f.contacts<<'\n';
        if(save && passes==5 && (i==0 || i==128 || i==224 || i==320 || i==448 || i==640 || i==960)) {
            Surface image(760);
            if(i==320) {
                image.draw(s,true);
                check(stbi_write_png((name+"_points.png").c_str(),image.n,image.n,3,image.rgb.data(),0)!=0,"PNG");
            }
            image.draw(s);
            check(stbi_write_png((name+"_"+std::to_string(i)+".png").c_str(),image.n,image.n,3,image.rgb.data(),0)!=0,"PNG");
        }
        check(speed<20,"excessive velocity");
        if(i==steps) {
            if(passes==5) check(worst<.5f,"excessive compression");
            std::cout<<name<<" avg="<<sum/steps<<" peak="<<worst<<" height="<<height
                     <<" front="<<front<<" contacts="<<hits<<std::endl;
            check(height<.42f && front>.68f,"dam failed to spread");
            if(moving) check(hits>0,"no solid contact");
        }
    }
}

template<int D> void freeFall() {
    Scene<D> s;
    auto& p=s.ps.particles;
    p.resize(1);
    p[0].position=typename Scene<D>::V(.5f);
    for(int i=0;i<20;++i) s.solver.solve();
    check(std::abs(p[0].position[D-1]-(.5f-9.8f*s.dt*s.dt*210))<2e-5f,"free fall");
}
// Paired views of the same simulation times, for the report demonstration.
int exportFrames() {
    Scene<2> plane(true);
    Scene<3> tank(true);
    constexpr int width=464;
    Surface frame(width);
    std::vector<uint8_t> pair(6*width*width);
    for(int k=0;k<=120;++k) {
        if(k) for(int step=0;step<8;++step) {
            plane.solver.solve();
            tank.solver.solve();
        }
        auto panel=[&](auto& s,int offset) {
            frame.draw(s);
            for(int y=0;y<width;++y)
                std::copy_n(frame.rgb.data()+3*width*y,3*width,pair.data()+6*width*y+offset);
        };
        panel(plane,0);
        panel(tank,3*width);
        if(!stbi_write_png(("water_"+std::to_string(k)+".png").c_str(),2*width,width,3,pair.data(),0))
            return 1;
    }
    return 0;
}

int experiments(bool save) try {
    freeFall<2>(); freeFall<3>();
    int steps=save?960:256;
    for(bool moving:{false,true}) {
        experiment<2>(moving,5,save,steps);
        experiment<3>(moving,5,save,steps);
    }
    if(save) { experiment<2>(false,3,true,steps); experiment<3>(false,3,true,steps); }
    return 0;
} catch(std::exception& e) { std::cerr<<e.what()<<std::endl; return 1; }
