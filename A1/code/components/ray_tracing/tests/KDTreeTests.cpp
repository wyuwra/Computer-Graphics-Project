#include "RayTracingRenderer.hpp"
#include "importer/ScnImporter.hpp"
#include "asset/SceneBuilder.hpp"
#include "component/RenderComponent.hpp"
#include "server/Server.hpp"
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <Windows.h>
#include <random>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
using namespace NRenderer;
using namespace RayTracing;
namespace NRenderer {
    void Asset::genPreviewGlBuffersPerNode(NodeItem&) {}
    void Asset::genPreviewGlBuffersPerLight(LightItem&) {}
}
int checks=0;
void require(bool ok,const char* label) {
    if (!ok) throw std::runtime_error(label);
    ++checks; std::cout<<"PASS "<<label<<'\n';
}
bool equal(const RayCast::HitRecord& a,const RayCast::HitRecord& b) {
    return bool(a)==bool(b) && (!a || (a->t==b->t && a->material.getValue()==b->material.getValue()
        && a->triangleIndex==b->triangleIndex && a->normal==b->normal && a->barycentric==b->barycentric));
}
void boxTests() {
    AABB box; box.extend(Vec3{-1}); box.extend(Vec3{1}); double entry=0;
    require(box.intersect(RayCast::Ray{Vec3{0,0,-3},Vec3{0,0,1}},0,10,entry) && entry==2,"slab intersection returns entry distance");
    require(!box.intersect(RayCast::Ray{Vec3{2,0,-3},Vec3{0,0,1}},0,10,entry),"parallel ray outside slab misses");
    require(box.intersect(RayCast::Ray{Vec3{1,0,-3},Vec3{-0.0f,0,1}},0,10,entry),"parallel ray on box boundary is retained");
    require(box.intersect(RayCast::Ray{Vec3{0},Vec3{-1,0,0}},0,10,entry) && entry==0,"ray starting inside box is retained");
    require(!box.intersect(RayCast::Ray{Vec3{0,0,-3},Vec3{0,0,1}},0,1,entry),"box query respects maximum distance");
    require(box.intersect(RayCast::Ray{Vec3{0,0,-3},Vec3{0,0,1e-30f}},0,std::numeric_limits<float>::infinity(),entry)
        && std::isfinite(entry),"very small direction components remain finite");
}
void queryTests() {
    std::mt19937 rng(2412832); std::uniform_real_distribution<float> random(-5,5);
    std::vector<Sphere> spheres; std::vector<Triangle> triangles; std::vector<Plane> planes;
    for (int i=0;i<180;++i) {
        Sphere s; s.position=Vec3{random(rng),random(rng),random(rng)}; s.radius=0.1f+std::abs(random(rng))*0.08f;
        s.material.setIndex(i); spheres.push_back(s);
    }
    for (int i=0;i<220;++i) {
        Triangle t; const Vec3 p{random(rng),random(rng),random(rng)};
        t.v1=p; t.v2=p+Vec3{0.7f,0,0}; t.v3=p+Vec3{0,0.9f,0}; t.normal=Vec3{0,0,1};
        t.material.setIndex(180+i); triangles.push_back(t);
    }
    Plane floor; floor.position=Vec3{-8,-5,-8}; floor.u=Vec3{16,0,0}; floor.v=Vec3{0,0,16};
    floor.normal=Vec3{0,1,0}; floor.material.setIndex(500); planes.push_back(floor);
    Triangle spanning; spanning.v1=Vec3{-8,-3,0}; spanning.v2=Vec3{8,-3,0}; spanning.v3=Vec3{0,5,0};
    spanning.normal=Vec3{0,0,1}; spanning.material.setIndex(501); triangles.push_back(spanning);
    KDTree tree; tree.reset(spheres,triangles,planes,true);
    require(tree.nodeCount()>1,"mixed geometry builds a spatial tree");
    QueryStatistics brute,kd; bool same=true,shadows=true;
    for (int i=0;i<6000;++i) {
        Vec3 origin{random(rng)*1.7f,random(rng)*1.7f,random(rng)*1.7f};
        Vec3 d{random(rng),random(rng),random(rng)};
        if (i%4==0) { d=Vec3{0}; d[i%3]=(i%2)?-1.0f:1.0f; }
        const RayCast::Ray ray{origin,glm::normalize(d)};
        const float limit=i%3==0?0.5f:(i%3==1?5.0f:100.0f);
        const auto a=tree.closest(ray,0.0001f,limit,AccelerationMode::BruteForce,brute);
        const auto b=tree.closest(ray,0.0001f,limit,AccelerationMode::KDTree,kd);
        same &= equal(a,b);
        shadows &= tree.occluded(ray,0.01f,limit,AccelerationMode::BruteForce,brute)
            ==tree.occluded(ray,0.01f,limit,AccelerationMode::KDTree,kd);
    }
    require(same,"6000 seeded closest-hit queries preserve distance, material, triangle ID, normal and barycentrics");
    require(shadows,"6000 seeded occlusion queries match brute force");
    require(kd.primitiveTests<brute.primitiveTests/2,"KDTree reduces actual primitive intersection tests");

    spheres.clear(); triangles.clear(); planes.clear(); tree.reset(spheres,triangles,planes,true);
    require(!tree.closest(RayCast::Ray{Vec3{0},Vec3{0,0,1}},0,100,AccelerationMode::KDTree,kd),"empty tree returns a miss");
    for (int i=0;i<25;++i) { Sphere s; s.radius=1; s.material.setIndex(i); spheres.push_back(s); }
    tree.reset(spheres,triangles,planes,true);
    require(tree.nodeCount()==1,"fully overlapping geometry stops splitting");
    auto hit=tree.closest(RayCast::Ray{Vec3{0,0,-3},Vec3{0,0,1}},0.01f,10,AccelerationMode::KDTree,kd);
    require(hit && hit->material.index()==0,"coincident hits preserve canonical object order");
    require(!tree.occluded(RayCast::Ray{Vec3{0,0,-3},Vec3{0,0,1}},0.01f,2,AccelerationMode::KDTree,kd),"shadow interval excludes objects at the light distance");
    spheres.clear();
    for (int i=-12;i<=12;++i) { Sphere s; s.position=Vec3{float(i),0,0}; s.radius=0.2f; s.material.setIndex(i+12); spheres.push_back(s); }
    tree.reset(spheres,triangles,planes,true);
    bool boundary=true;
    for (float x : {-0.2f,0.0f,0.2f}) {
        RayCast::Ray ray{Vec3{x,0,-3},Vec3{0,0,1}};
        boundary &= equal(tree.closest(ray,0.01f,100,AccelerationMode::BruteForce,brute),
            tree.closest(ray,0.01f,100,AccelerationMode::KDTree,kd));
    }
    require(boundary,"parallel rays through spatial split boundaries match brute force");
    spheres.clear(); triangles.clear(); planes.clear();
    for (int y=0;y<12;++y) for(int x=0;x<12;++x) {
        Triangle t;t.v1=Vec3{x*0.3f-2,y*0.3f-2,0};t.v2=t.v1+Vec3{0.25f,0,0};t.v3=t.v1+Vec3{0,0.25f,0};
        t.normal=Vec3{0,0,-1};t.material.setIndex(x+y*12);triangles.push_back(t);
    }
    Plane wall;wall.position=Vec3{-3,-3,20};wall.u=Vec3{6,0,0};wall.v=Vec3{0,6,0};wall.normal=Vec3{0,0,-1};
    planes.push_back(wall);wall.position.z=-20;planes.push_back(wall);
    tree.reset(spheres,triangles,planes,true);
    require(tree.nodeCount()>1,"coplanar geometry retries other axes when longest-axis splitting degenerates");
    RayCast::Ray testRay{Vec3{0,0,-3},Vec3{0,0,1}};
    require(equal(tree.closest(testRay,0.01f,100,AccelerationMode::BruteForce,brute),
        tree.closest(testRay,0.01f,100,AccelerationMode::KDTree,kd)),"axis fallback preserves the closest coplanar hit");

}

std::vector<RGBA> image(SharedScene scene,AccelerationMode mode,RenderStatistics* stats=nullptr) {
    RayTracingRenderer renderer(scene,mode); auto result=renderer.render(); auto [pixels,w,h]=result;
    std::vector<RGBA> output(pixels,pixels+size_t(w)*h); renderer.release(result);
    if (stats) *stats=renderer.statistics(); return output;
}
SharedScene load(const std::filesystem::path& path) {
    Asset asset; ScnImporter importer; if (!importer.import(asset,path.string())) throw std::runtime_error("Cannot import KD comparison scene.");
    RenderSettings settings; settings.width=settings.height=96; settings.depth=8;
    AmbientSettings ambient; ambient.ambient=RGB{0.04f};
    NRenderer::Camera camera; camera.position=Vec3{0,1.2f,-6}; camera.lookAt=Vec3{0,-0.1f,0};
    return SceneBuilder(asset,settings,ambient,camera).build();
}
void renderTests(const std::filesystem::path& directory) {
    for (const char* name : {"step1_baseline.scn","step2_reflection.scn","step3_refraction.scn"}) {
        auto scene=load(directory/name); require(bool(scene),"build production comparison scene");
        const auto brute=image(scene,AccelerationMode::BruteForce),kd=image(scene,AccelerationMode::KDTree);
        require(brute==kd,"ordinary, mirror or glass scene matches pixel for pixel");
    }
    auto scene=load(directory/"step1_baseline.scn");
    Mesh mesh; mesh.positions={Vec3{-0.6f,-0.3f,0},Vec3{0.6f,-0.3f,0},Vec3{0,0.7f,0}};
    mesh.positionIndices={0,1,2}; mesh.material.setIndex(0); scene->meshBuffer.push_back(mesh);
    Model model; model.translation=Vec3{0,0.3f,-0.4f}; scene->models.push_back(model);
    Node node; node.type=Node::Type::MESH; node.entity=0; node.model=unsigned(scene->models.size()-1); scene->nodes.push_back(node);
    require(image(scene,AccelerationMode::BruteForce)==image(scene,AccelerationMode::KDTree),"expanded translated meshes preserve pixel results");
}
void adapterTest(const char* path,SharedScene scene) {
    struct Module { HMODULE handle; ~Module(){if(handle) FreeLibrary(handle);} } module{LoadLibraryW(std::filesystem::absolute(path).c_str())};
    require(module.handle!=nullptr,"load accelerated DLL");
    const auto expected=image(scene,AccelerationMode::BruteForce);
    for (const char* name : {"RayTracing_BruteForce","RayTracing_KDTree"}) {
        auto component=getServer().componentFactory.createComponent<RenderComponent>("Render",name);
        require(bool(component),"factory exposes both intersection modes");
        component->exec([]{},[]{},scene); auto& screen=getServer().screen;
        require(screen.getWidth()==96 && screen.getHeight()==96,"adapter publishes correct image dimensions");
        const auto pixels=screen.getPixels(); bool same=true;
        for (size_t i=0;i<expected.size();++i) same &= expected[i]==pixels[i];
        require(same,"both DLL adapters publish identical recursive pixels");
        component.reset(); screen.release();
    }
}
SharedScene grid(unsigned side) {
    auto scene=std::make_shared<Scene>(); scene->ambient.type=Ambient::Type::CONSTANT; scene->ambient.constant=RGB{0.04f};
    scene->camera.position=Vec3{0,0,-6}; scene->renderOption.width=scene->renderOption.height=96;
    Material material; material.type=1;
    material.registerProperty("diffuseColor",Property::Wrapper::RGBType{RGB{0.3f}}); scene->materials.push_back(material);
    PointLight light; light.position=Vec3{0,2,-3}; light.intensity=RGB{0.8f}; scene->pointLightBuffer.push_back(light);
    for (unsigned y=0;y<side;++y) for (unsigned x=0;x<side;++x) {
        const float a=-3+6.0f*x/side,b=-3+6.0f*y/side,step=6.0f/side;
        Triangle t; t.normal=Vec3{0,0,-1}; t.material.setIndex(0);
        t.v1=Vec3{a,b,0}; t.v2=Vec3{a+step,b,0}; t.v3=Vec3{a,b+step,0}; scene->triangleBuffer.push_back(t);
        t.v1=Vec3{a+step,b+step,0}; scene->triangleBuffer.push_back(t);
    }
    return scene;
}
void benchmark(const char* output) {
    std::filesystem::create_directories(output); std::ofstream csv(std::filesystem::path(output)/"kd_tree_validation.csv");
    csv<<"triangles,width,height,brute_build_ms,kd_build_ms,brute_render_ms,kd_render_ms,brute_primitive_tests,kd_primitive_tests,kd_box_tests,kd_nodes,speedup,pixels_equal\n";
    for (unsigned side : {16u,32u,64u}) {
        auto scene=grid(side); RenderStatistics a,b;
        const auto brute=image(scene,AccelerationMode::BruteForce,&a),kd=image(scene,AccelerationMode::KDTree,&b);
        require(brute==kd,"benchmark pixels are identical");
        require(b.primitiveTests<a.primitiveTests/2,"benchmark reduces primitive tests");
        const double speedup=a.renderMilliseconds/b.renderMilliseconds;
        csv<<side*side*2<<",96,96,"<<a.buildMilliseconds<<','<<b.buildMilliseconds<<','<<a.renderMilliseconds<<','<<b.renderMilliseconds
            <<','<<a.primitiveTests<<','<<b.primitiveTests<<','<<b.boxTests<<','<<b.treeNodes<<','<<speedup<<",true\n";
        std::cout<<"GRID "<<side*side*2<<" triangles: brute "<<a.renderMilliseconds<<" ms, KD "<<b.renderMilliseconds
            <<" ms, build "<<b.buildMilliseconds<<" ms, speedup "<<speedup<<"\n";
    }
}
int main(int argc,char** argv) {
    try {
        if(argc<3) throw std::runtime_error("Usage: RayTracingKDTreeTests scene-directory RayTracing.dll [benchmark-directory]");
        boxTests(); queryTests(); renderTests(argv[1]); adapterTest(argv[2],load(std::filesystem::path(argv[1])/"step3_refraction.scn"));
        if(argc>3) benchmark(argv[3]);
        std::cout<<"All "<<checks<<" KDTree checks passed.\n"; return 0;
    } catch(const std::exception& e) {std::cerr<<"FAIL "<<e.what()<<'\n'; return 1;}
}
