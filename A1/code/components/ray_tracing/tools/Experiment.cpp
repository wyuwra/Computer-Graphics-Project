#include "RayTracingRenderer.hpp"
#include "Dielectric.hpp"
#include "importer/ScnImporter.hpp"
#include "asset/SceneBuilder.hpp"
#include <chrono>
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <stdexcept>
using namespace NRenderer;
using namespace RayTracing;
using PW=Property::Wrapper;
namespace NRenderer {
void Asset::genPreviewGlBuffersPerNode(NodeItem&) {}
void Asset::genPreviewGlBuffersPerLight(LightItem&) {}
}
struct Frame { std::vector<RGBA> pixels; RenderStatistics stats; double fullMs; };
Frame render(SharedScene scene,AccelerationMode mode) {
    const auto start=std::chrono::steady_clock::now();
    RayTracingRenderer renderer(scene,mode); const auto result=renderer.render();
    const double full=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count();
    auto [pixels,w,h]=result; Frame frame{{pixels,pixels+size_t(w)*h},renderer.statistics(),full};
    renderer.release(result);
    for (const auto& p:frame.pixels) for(int c=0;c<4;++c)
        if(!std::isfinite(p[c]) || p[c]<0 || p[c]>1) throw std::runtime_error("Nonfinite or invalid image color.");
    return frame;
}
void save(const std::filesystem::path& path,const std::vector<RGBA>& pixels,unsigned size) {
    std::ofstream file(path,std::ios::binary); if(!file) throw std::runtime_error("Cannot write image.");
    file<<"P6\n"<<size<<' '<<size<<"\n255\n";
    for(const auto& p:pixels) { unsigned char rgb[]={static_cast<unsigned char>(p.r*255),static_cast<unsigned char>(p.g*255),static_cast<unsigned char>(p.b*255)}; file.write(reinterpret_cast<char*>(rgb),3); }
}
void matching(const Frame& a,const Frame& b) {
    if(a.pixels!=b.pixels) throw std::runtime_error("Brute force and KDTree pixels differ.");
}
SharedScene load(const std::filesystem::path& path) {
    Asset asset; ScnImporter importer; if(!importer.import(asset,path.string())) throw std::runtime_error("Cannot import experiment SCN.");
    RenderSettings settings; settings.width=settings.height=512; settings.depth=8;
    AmbientSettings ambient; ambient.ambient=RGB{0.04f};
    NRenderer::Camera camera; camera.position=Vec3{0,1.2f,-6}; camera.lookAt=Vec3{0,-0.1f,0};
    auto scene=SceneBuilder(asset,settings,ambient,camera).build();
    if(!scene) throw std::runtime_error("Cannot build experiment scene."); return scene;
}
Material matte(RGB color) {
    Material m; m.type=1; m.registerProperty("diffuseColor",PW::RGBType{color});
    m.registerProperty("ambientColor",PW::RGBType{color}); m.registerProperty("specularColor",PW::RGBType{RGB{0}}); return m;
}
void addPlane(SharedScene scene,Vec3 p,Vec3 u,Vec3 v,Vec3 n,unsigned material) {
    Plane plane; plane.position=p; plane.u=u; plane.v=v; plane.normal=glm::normalize(n); plane.material.setIndex(material); scene->planeBuffer.push_back(plane);
}
SharedScene tirScene() {
    auto scene=std::make_shared<Scene>(); scene->ambient.type=Ambient::Type::CONSTANT; scene->ambient.constant=RGB{0.35f};
    scene->renderOption.depth=8; scene->renderOption.width=scene->renderOption.height=512;
    Material glass; glass.type=2; glass.registerProperty("ior",PW::FloatType{1.5f}); glass.registerProperty("absorbed",PW::RGBType{RGB{1}});
    scene->materials={glass,matte(RGB{0.7f,0.08f,0.05f}),matte(RGB{0.06f,0.15f,0.75f}),matte(RGB{0.1f,0.7f,0.2f})};
    addPlane(scene,Vec3{-4,-4,4},Vec3{8,0,-8},Vec3{0,8,0},Vec3{1,0,1},0);
    for(int i=0;i<10;++i) addPlane(scene,Vec3{-3,-4,-8+1.5f*i},Vec3{0,8,0},Vec3{0,0,1.5f},Vec3{1,0,0},unsigned(1+i%2));
    addPlane(scene,Vec3{-6,-4,4},Vec3{12,0,0},Vec3{0,8,0},Vec3{0,0,-1},3);
    return scene;
}
SharedScene wave(unsigned side) {
    auto scene=std::make_shared<Scene>(); scene->ambient.type=Ambient::Type::CONSTANT; scene->ambient.constant=RGB{0.04f};
    scene->camera.position=Vec3{0,0,-6}; scene->renderOption.depth=8; scene->materials.push_back(matte(RGB{0.3f,0.45f,0.55f}));
    PointLight light; light.position=Vec3{0,2,-3}; light.intensity=RGB{0.8f}; scene->pointLightBuffer.push_back(light);
    auto vertex=[&](unsigned x,unsigned y) {const float a=-3+6.0f*x/side,b=-3+6.0f*y/side; return Vec3{a,b,0.35f*std::sin(1.5f*a)*std::cos(1.5f*b)};};
    for(unsigned y=0;y<side;++y) for(unsigned x=0;x<side;++x) {
        const Vec3 a=vertex(x,y),b=vertex(x+1,y),c=vertex(x,y+1),d=vertex(x+1,y+1);
        Triangle t; t.material.setIndex(0); t.v1=a;t.v2=b;t.v3=c;t.normal=-glm::normalize(glm::cross(b-a,c-a));scene->triangleBuffer.push_back(t);
        t.v1=d;t.v2=b;t.v3=c;t.normal=glm::normalize(glm::cross(b-d,c-d));scene->triangleBuffer.push_back(t);
    }
    return scene;
}
void writeScene(SharedScene scene,const std::filesystem::path& path) {
    std::ofstream file(path); file<<std::setprecision(std::numeric_limits<float>::max_digits10);
    auto vec=[&](Vec3 p){file<<p.x<<' '<<p.y<<' '<<p.z<<'\n';};
    file<<"Begin Material\n";
    for(size_t i=0;i<scene->materials.size();++i) {
        auto& m=scene->materials[i];file<<"Material M"<<i<<' '<<m.type<<'\n';
        for(auto& p:m.properties) {
            file<<"Prop "<<p.key;
            if(p.type==Property::Type::RGB) {file<<" RGB ";vec(std::get<PW::RGBType>(p.valueWrapper).value);}
            else if(p.type==Property::Type::FLOAT) file<<" Float "<<std::get<PW::FloatType>(p.valueWrapper).value<<'\n';
            else throw std::runtime_error("Unsupported fixture property.");
        }
    }
    file<<"End\nBegin Model\nModel Fixture\nTranslation 0 0 0\n";
    for(size_t i=0;i<scene->triangleBuffer.size();++i) { const auto& t=scene->triangleBuffer[i]; file<<"Triangle T"<<i<<" M"<<t.material.index()<<"\nN ";vec(t.normal);
        file<<"V1 ";vec(t.v1);file<<"V2 ";vec(t.v2);file<<"V3 ";vec(t.v3); }
    for(size_t i=0;i<scene->sphereBuffer.size();++i) {const auto& p=scene->sphereBuffer[i];file<<"Sphere S"<<i<<" M"<<p.material.index()<<"\nP ";vec(p.position);file<<"R "<<p.radius<<"\nN 0 0 1\n";}
    for(size_t i=0;i<scene->planeBuffer.size();++i) {const auto& p=scene->planeBuffer[i];file<<"Plane P"<<i<<" M"<<p.material.index()<<"\nN ";vec(p.normal);file<<"P ";vec(p.position);file<<"U ";vec(p.u);file<<"V ";vec(p.v);}
    file<<"End\nBegin Light\n";
    for(size_t i=0;i<scene->pointLightBuffer.size();++i) {const auto& l=scene->pointLightBuffer[i];file<<"Point L"<<i<<"\nIRV ";vec(l.intensity);file<<"P ";vec(l.position);}
    file<<"End\n";
}
void effects(const std::filesystem::path& directory,const std::filesystem::path& output) {
    std::ofstream csv(output/"effects.csv");csv<<"effect,width,height,pixels_equal,changed_control_pixels,tir_pixels,transmitting_pixels\n";
    for(const char* name:{"shadow","reflection","refraction","tir"}) {
        const std::string id=name;
        auto scene=id=="tir"?tirScene():load(directory/(id=="shadow"?"step1_baseline.scn":id=="reflection"?"step2_reflection.scn":"step3_refraction.scn"));
        const auto brute=render(scene,AccelerationMode::BruteForce),kd=render(scene,AccelerationMode::KDTree);matching(brute,kd);
        save(output/(id+"_brute.ppm"),brute.pixels,512);save(output/(id+"_kd.ppm"),kd.pixels,512);
        size_t changed=0,tirCount=0,transmitting=0;
        if(id=="reflection") scene->materials.at(scene->sphereBuffer[0].material.index())=matte(RGB{0.3f});
        if(id=="refraction") {
            auto& m=scene->materials.at(scene->sphereBuffer[0].material.index());
            for(auto& p:m.properties) if(p.key=="ior") p.valueWrapper=PW::FloatType{1};
        }
        if(id=="shadow") { // Remove the sphere occluders to reveal the illuminated floor.
            scene->sphereBuffer.clear(); scene->nodes.erase(std::remove_if(scene->nodes.begin(),scene->nodes.end(),[](const Node& n){return n.type==Node::Type::SPHERE;}),scene->nodes.end());
        }
        if(id=="tir") {
            std::vector<RGBA> mask(512*512,RGBA{0,0,0,1}); const RayCast::Camera camera(scene->camera);
            for(unsigned y=0;y<512;++y) for(unsigned x=0;x<512;++x) {
                const auto ray=camera.shoot(float(x)/512,float(y)/512);
                const auto hit=RayCast::Intersection::xPlane(ray,scene->planeBuffer[0],0.01f,100);
                if(!hit) throw std::runtime_error("TIR verification ray misses interface.");
                const auto scatter=scatterDielectric(ray.direction,hit->normal,1.5f);
                const float sin2=2.25f*(1-glm::dot(ray.direction,hit->normal)*glm::dot(ray.direction,hit->normal));
                if(scatter.entering || scatter.totalInternalReflection!=(sin2>1)) throw std::runtime_error("TIR classification mismatch.");
                if(scatter.totalInternalReflection) {++tirCount; mask[size_t(511-y)*512+x]=RGBA{1,1,1,1};}
                else ++transmitting;
            }
            if(!tirCount || !transmitting) throw std::runtime_error("TIR scene must contain both angular regimes.");
            save(output/"tir_mask.ppm",mask,512);
            for(auto& p:scene->materials[0].properties) if(p.key=="ior") p.valueWrapper=PW::FloatType{1};
            writeScene(tirScene(),directory/"experiments/tir_interface.scn");
        }
        const auto control=render(scene,AccelerationMode::KDTree);save(output/(id+"_control.ppm"),control.pixels,512);
        for(size_t i=0;i<control.pixels.size();++i) changed+=glm::length(control.pixels[i]-kd.pixels[i])>0.02f;
        if(changed<100) throw std::runtime_error("Effect control has insufficient visible differences.");
        csv<<id<<",512,512,true,"<<changed<<','<<tirCount<<','<<transmitting<<'\n';csv.flush();
        std::cout<<"EFFECT "<<id<<": identical modes, control changes "<<changed<<", TIR "<<tirCount<<std::endl;
    }
}
void measure(const std::string& name,SharedScene scene,unsigned repeats,unsigned size,std::ofstream& csv) {
    scene->renderOption.width=scene->renderOption.height=size;
    const auto warmA=render(scene,AccelerationMode::BruteForce),warmB=render(scene,AccelerationMode::KDTree);matching(warmA,warmB);
    for(unsigned run=0;run<repeats;++run) {
        Frame a,b;
        if(run%2==0) {a=render(scene,AccelerationMode::BruteForce);b=render(scene,AccelerationMode::KDTree);}
        else {b=render(scene,AccelerationMode::KDTree);a=render(scene,AccelerationMode::BruteForce);}
        matching(a,b); if(a.pixels!=warmA.pixels) throw std::runtime_error("Repeated image changed.");
        for(unsigned mode=0;mode<2;++mode) {const auto& f=mode?b:a; const auto& s=f.stats;
            csv<<name<<','<<scene->triangleBuffer.size()<<','<<scene->sphereBuffer.size()<<','<<scene->planeBuffer.size()<<','<<size<<','<<size<<','<<scene->renderOption.depth<<','<<run+1<<','<<((run%2)==mode?"first":"second")<<','<<(mode?"kd":"brute")
               <<','<<s.buildMilliseconds<<','<<s.renderMilliseconds<<','<<f.fullMs<<','<<s.primitiveTests<<','<<s.boxTests<<','<<s.treeNodes<<','<<s.closestQueries<<','<<s.shadowQueries<<",true\n";
        }
        csv.flush();std::cout<<"TIMING "<<name<<" "<<run+1<<'/'<<repeats<<" brute="<<a.stats.renderMilliseconds<<" kd="<<b.stats.renderMilliseconds<<" ms"<<std::endl;
    }
}
SharedScene unified(unsigned side) {
    auto scene=std::make_shared<Scene>();scene->ambient.type=Ambient::Type::CONSTANT;scene->ambient.constant=RGB{0.04f};
    scene->camera.position=Vec3{0,1.2f,-6};scene->camera.lookAt=Vec3{0,-0.1f,0};
    scene->renderOption.width=scene->renderOption.height=512;scene->renderOption.depth=8;
    scene->materials={matte(RGB{0.65f}),matte(RGB{0.65f,0.08f,0.06f}),matte(RGB{0.08f,0.5f,0.16f}),matte(RGB{0.12f,0.15f,0.2f})};
    Material glass;glass.type=2;glass.registerProperty("ior",PW::FloatType{1.5f});glass.registerProperty("absorbed",PW::RGBType{RGB{1}});scene->materials.push_back(glass);
    Material mirror;mirror.type=3;mirror.registerProperty("reflect",PW::RGBType{RGB{0.95f}});scene->materials.push_back(mirror);
    addPlane(scene,Vec3{-2.7f,-1,-2},Vec3{5.4f,0,0},Vec3{0,0,5.8f},Vec3{0,1,0},0);
    addPlane(scene,Vec3{-2.7f,3,-2},Vec3{5.4f,0,0},Vec3{0,0,5.8f},Vec3{0,-1,0},0);
    addPlane(scene,Vec3{2.7f,-1,-2},Vec3{0,4,0},Vec3{0,0,5.8f},Vec3{-1,0,0},1);
    addPlane(scene,Vec3{-2.7f,-1,-2},Vec3{0,4,0},Vec3{0,0,5.8f},Vec3{1,0,0},2);
    for(unsigned y=0;y<side;++y) for(unsigned x=0;x<side;++x) {
        const float a=-2.7f+5.4f*x/side,b=-1+4.0f*y/side,dx=5.4f/side,dy=4.0f/side;
        Triangle t;t.normal=Vec3{0,0,-1};t.material.setIndex(((x*8/side+y*8/side)%2)?0:3);
        t.v1=Vec3{a,b,3.8f};t.v2=Vec3{a+dx,b,3.8f};t.v3=Vec3{a,b+dy,3.8f};scene->triangleBuffer.push_back(t);
        t.v1=Vec3{a+dx,b+dy,3.8f};scene->triangleBuffer.push_back(t);
    }
    Sphere sphere;sphere.position=Vec3{0.9f,-0.15f,0.4f};sphere.radius=0.85f;sphere.material.setIndex(4);scene->sphereBuffer.push_back(sphere);
    sphere.position=Vec3{-0.95f,-0.3f,0.6f};sphere.radius=0.7f;sphere.material.setIndex(5);scene->sphereBuffer.push_back(sphere);
    PointLight light;light.position=Vec3{-0.8f,2.6f,-1.5f};light.intensity=RGB{0.85f};scene->pointLightBuffer.push_back(light);
    return scene;
}
void runUnified(const std::filesystem::path& directory,const std::filesystem::path& output,unsigned repeats,unsigned size) {
    auto scene=unified(16);const auto a=render(scene,AccelerationMode::BruteForce),b=render(scene,AccelerationMode::KDTree);matching(a,b);
    save(output/"unified_brute.ppm",a.pixels,512);save(output/"unified_kd.ppm",b.pixels,512);
    auto matched=unified(16);for(auto& p:matched->materials[4].properties) if(p.key=="ior")p.valueWrapper=PW::FloatType{1};
    save(output/"unified_ior1.ppm",render(matched,AccelerationMode::KDTree).pixels,512);
    auto ordinary=unified(16);ordinary->materials[5]=matte(RGB{0.3f});
    save(output/"unified_matte.ppm",render(ordinary,AccelerationMode::KDTree).pixels,512);
    std::ofstream csv(output/"performance_raw.csv");csv<<std::setprecision(10);
    csv<<"scene,triangles,spheres,planes,width,height,depth,run,order,mode,index_ms,render_ms,full_ms,primitive_tests,box_tests,nodes,closest_queries,shadow_queries,pixels_equal\n";
    for(unsigned side:{16u,32u,64u}) {
        scene=unified(side);const std::string name="cornell_"+std::to_string(side*side*2);
        writeScene(scene,directory/"experiments"/(name+".scn"));
        auto imported=load(directory/"experiments"/(name+".scn"));imported->renderOption.width=imported->renderOption.height=32;
        scene->renderOption.width=scene->renderOption.height=32;matching(render(scene,AccelerationMode::KDTree),render(imported,AccelerationMode::KDTree));
        measure(name,scene,repeats,size,csv);
    }
    std::cout<<"Unified scene effects, imported geometry and all paired pixels verified."<<std::endl;
}
int main(int argc,char** argv) {
    try {
        if(argc<3) throw std::runtime_error("Usage: RayTracingExperiment scene-directory output-directory [repeats=5] [size=128]");
        const std::filesystem::path directory(argv[1]),output(argv[2]);
        const unsigned repeats=argc>3?unsigned(std::stoul(argv[3])):5,size=argc>4?unsigned(std::stoul(argv[4])):128;
        if(repeats<3 || repeats>20 || size<32 || size>512) throw std::runtime_error("Invalid experiment parameters.");
        std::filesystem::create_directories(output);std::filesystem::create_directories(directory/"experiments");
        if(argc>5 && std::string(argv[5])=="unified") {runUnified(directory,output,repeats,size);return 0;}
        effects(directory,output);
        std::ofstream csv(output/"performance_raw.csv");csv<<std::setprecision(10);
        csv<<"scene,triangles,spheres,planes,width,height,depth,run,order,mode,index_ms,render_ms,full_ms,primitive_tests,box_tests,nodes,closest_queries,shadow_queries,pixels_equal\n";
        for(const char* name:{"step1_baseline","step2_reflection","step3_refraction"}) measure(name,load(directory/(std::string(name)+".scn")),repeats,size,csv);
        measure("tir_interface",tirScene(),repeats,size,csv);
        for(unsigned side:{16u,32u,64u}) {
            auto scene=wave(side); const std::string name="wave_"+std::to_string(side*side*2);
            writeScene(scene,directory/"experiments"/(name+".scn"));
            auto imported=load(directory/"experiments"/(name+".scn"));imported->camera=scene->camera;
            imported->renderOption.width=imported->renderOption.height=32;scene->renderOption.width=scene->renderOption.height=32;
            matching(render(scene,AccelerationMode::KDTree),render(imported,AccelerationMode::KDTree));
            measure(name,scene,repeats,size,csv);
        }
        std::cout<<"All effect, import, pixel equality and repeated performance checks passed."<<std::endl;return 0;
    } catch(const std::exception& e) {std::cerr<<"FAIL "<<e.what()<<std::endl;return 1;}
}
