#include "CeladonScene.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>

namespace Celadon {
    using NRenderer::RGB;
    using NRenderer::Vec2;
    using NRenderer::Vec3;

    namespace {
        constexpr float pi = std::numbers::pi_v<float>;

        unsigned surface(Study& study, RGB color, float roughness = 1) {
            const auto id = static_cast<unsigned>(study.surfaces.size());
            study.surfaces.push_back({color, roughness});
            return id;
        }

        unsigned glaze(Study& study, RGB color, float roughness, Vec3 center) {
            const auto id = surface(study, color, roughness);
            study.surfaces.back().glaze = true;
            study.surfaces.back().ceramicCenter = center;
            return id;
        }

        void triangle(Study& study, unsigned mat, Vec3 a, Vec3 b, Vec3 c,
            const std::array<Vec3, 3>* smooth = nullptr) {
            const Vec3 cross = glm::cross(b - a, c - a);
            if (glm::dot(cross, cross) < 1e-14f) return;
            auto& face = study.scene.triangleBuffer.emplace_back();
            face.v1 = a;
            face.v2 = b;
            face.v3 = c;
            face.normal = glm::normalize(cross);
            face.material.setIndex(mat);
            if (smooth) {
                face.hasVertexNormals = true;
                std::copy(smooth->begin(), smooth->end(), face.vertexNormals);
            }
        }

        void quad(Study& study, unsigned mat, Vec3 a, Vec3 b, Vec3 c, Vec3 d) {
            triangle(study, mat, a, b, c);
            triangle(study, mat, a, c, d);
        }

        void box(Study& study, unsigned mat, Vec3 lo, Vec3 hi) {
            const Vec3 a{lo.x, lo.y, lo.z}, b{hi.x, lo.y, lo.z};
            const Vec3 c{hi.x, hi.y, lo.z}, d{lo.x, hi.y, lo.z};
            const Vec3 e{lo.x, lo.y, hi.z}, f{hi.x, lo.y, hi.z};
            const Vec3 g{hi.x, hi.y, hi.z}, h{lo.x, hi.y, hi.z};
            quad(study, mat, e, f, g, h);
            quad(study, mat, b, a, d, c);
            quad(study, mat, a, e, h, d);
            quad(study, mat, f, b, c, g);
            quad(study, mat, d, h, g, c);
            quad(study, mat, a, b, f, e);
        }

        void plane(Study& study, unsigned mat, Vec3 origin, Vec3 u, Vec3 v, Vec3 normal) {
            auto& p = study.scene.planeBuffer.emplace_back();
            p.position = origin;
            p.u = u;
            p.v = v;
            p.normal = normal;
            p.material.setIndex(mat);
        }

        Vec2 interpolateProfile(Vec2 a, Vec2 b, Vec2 c, Vec2 d, float t) {
            const Vec2 first = 0.5f * (c - a);
            const Vec2 last = 0.5f * (d - b);
            const float t2 = t * t;
            const float t3 = t2 * t;
            return (2 * t3 - 3 * t2 + 1) * b + (t3 - 2 * t2 + t) * first
                + (-2 * t3 + 3 * t2) * c + (t3 - t2) * last;
        }

        void vessel(Study& study, Vec3 center, const std::vector<Vec2>& profile,
            unsigned body, unsigned rim, size_t rimSegment) {
            constexpr size_t subdivisions = 2;
            constexpr unsigned slices = 64;
            std::array<Vec2, slices> directions;
            for (unsigned i = 0; i < slices; ++i) {
                const float angle = 2 * pi * float(i) / slices;
                directions[i] = {std::cos(angle), std::sin(angle)};
            }

            std::vector<Vec2> rings;
            for (size_t i = 0; i + 1 < profile.size(); ++i) {
                const Vec2 a = profile[i == 0 ? 0 : i - 1];
                const Vec2 d = profile[std::min(i + 2, profile.size() - 1)];
                for (size_t j = 0; j < subdivisions; ++j) {
                    auto p = interpolateProfile(a, profile[i], profile[i + 1], d,
                        float(j) / subdivisions);
                    p.x = std::max(p.x, 0.0f);
                    p.y = std::max(p.y, 0.0f);
                    rings.push_back(p);
                }
            }
            rings.push_back(profile.back());

            const auto position = [&](size_t i, Vec2 dir) {
                const Vec2 ring = rings[i];
                return center + Vec3{ring.x * dir.x, ring.y, ring.x * dir.y};
            };
            const auto normal = [&](size_t i, Vec2 dir) {
                const Vec2 change = rings[std::min(i + 1, rings.size() - 1)]
                    - rings[i == 0 ? 0 : i - 1];
                return glm::normalize(Vec3{change.y * dir.x, -change.x, change.y * dir.y});
            };
            for (size_t i = 0; i + 1 < rings.size(); ++i) {
                const unsigned mat = i / subdivisions == rimSegment ? rim : body;
                for (unsigned j = 0; j < slices; ++j) {
                    const auto u = directions[j];
                    const auto v = directions[(j + 1) % slices];
                    const Vec3 a = position(i, u), b = position(i + 1, u);
                    const Vec3 c = position(i + 1, v), d = position(i, v);
                    const auto na = normal(i, u), nb = normal(i + 1, u);
                    const auto nc = normal(i + 1, v), nd = normal(i, v);
                    const std::array n1{na, nb, nc}, n2{na, nc, nd};
                    triangle(study, mat, a, b, c, &n1);
                    triangle(study, mat, a, c, d, &n2);
                }
            }
        }

        void sunlight(Study& study) {
            const Vec3 center{-5.02f, 2.23f, 3.27f};
            const Vec3 normal = glm::normalize(Vec3{.1f, 1.1f, -.85f} - center);
            auto& sun = study.scene.areaLightBuffer.emplace_back();
            sun.u = .42f * glm::normalize(glm::cross(Vec3{0, 1, 0}, normal));
            sun.v = .66f * glm::normalize(glm::cross(normal, sun.u));
            sun.position = center - 0.5f * (sun.u + sun.v);
            sun.radiance = RGB{174, 130, 86} / (.42f * .66f);
        }
    }

    Study makeStudy() {
        Study study;
        const auto wall = surface(study, {.52f, .493f, .44f});
        const auto stone = surface(study, {.69f, .635f, .54f});
        const auto bevel = surface(study, {.62f, .561f, .465f});
        const auto floor = surface(study, {.305f, .278f, .24f});
        const auto wood = surface(study, {.22f, .13f, .071f});
        plane(study, wall, {-12, -.3f, -1.66f}, {24, 0, 0}, {0, 8, 0}, {0, 0, 1});
        plane(study, floor, {-12, -.16f, -1.66f}, {24, 0, 0}, {0, 0, 16}, {0, 1, 0});
        plane(study, stone, {-12, 0, -1.66f}, {24, 0, 0}, {0, 0, 3.41f}, {0, 1, 0});
        quad(study, stone, {-12, -.031f, 1.80f}, {12, -.031f, 1.80f},
            {12, 0, 1.75f}, {-12, 0, 1.75f});
        quad(study, bevel, {-12, -.16f, 1.80f}, {12, -.16f, 1.80f},
            {12, -.031f, 1.80f}, {-12, -.031f, 1.80f});

        for (unsigned i = 0; i < 5; ++i) {
            const float x = -3.83f + .34f * i;
            box(study, wood, {x, -.12f, 1.08f}, {x + .112f, 3.80f, 1.16f});
        }

        const Vec3 vase{-.34f, .001f, .34f};
        const Vec3 bowl{1.12f, .001f, .91f};
        const auto jade = glaze(study, {.283f, .470f, .369f}, .245f, vase);
        const auto jadeLip = glaze(study, {.244f, .416f, .335f}, .228f, vase);
        const auto paleJade = glaze(study, {.420f, .561f, .463f}, .275f, bowl);
        const auto bowlLip = glaze(study, {.366f, .530f, .430f}, .245f, bowl);
        vessel(study, vase, {
            {0, 0}, {.246f, 0}, {.292f, .025f}, {.294f, .093f}, {.337f, .137f},
            {.423f, .227f}, {.514f, .379f}, {.552f, .56f}, {.553f, .72f},
            {.524f, .885f}, {.467f, 1.02f}, {.394f, 1.13f}, {.315f, 1.23f},
            {.263f, 1.335f}, {.233f, 1.455f}, {.224f, 1.566f},
            {.244f, 1.681f}, {.272f, 1.738f}, {.254f, 1.764f}, {.218f, 1.742f},
            {.199f, 1.698f}, {.185f, 1.568f}, {.185f, 1.442f}, {.202f, 1.31f},
            {.196f, 1.17f}, {0, 1.10f}
        }, jade, jadeLip, 17);
        vessel(study, bowl, {
            {0, 0}, {.226f, 0}, {.251f, .027f}, {.247f, .072f}, {.287f, .101f},
            {.385f, .156f}, {.472f, .228f}, {.540f, .326f}, {.585f, .431f},
            {.591f, .465f}, {.574f, .481f}, {.553f, .457f}, {.537f, .404f},
            {.494f, .314f}, {.426f, .23f}, {.322f, .171f}, {.204f, .147f}, {0, .145f}
        }, paleJade, bowlLip, 9);

        sunlight(study);
        study.eye = {1.33f, 2.35f, 10.64f};
        study.lookAt = {-.04f, .89f, .14f};
        study.focusOn = vase + Vec3{.04f, 1.57f, .22f};
        return study;
    }
}

namespace Celadon {
    namespace {
        unsigned optic(Study& s, float ior, RGB color) {
            auto id = surface(s, ior < 0 ? color : RGB{1});
            s.surfaces[id].ior = ior;
            if (ior > 0) s.surfaces[id].absorption = color;
            return id;
        }

        void panel(Study& s, Vec3 center, Vec3 target, float w, float h, RGB power) {
            auto& light = s.scene.areaLightBuffer.emplace_back();
            const auto n = glm::normalize(target-center);
            const Vec3 axis = std::abs(n.y)>.99f ? Vec3{0,0,1} : Vec3{0,1,0};
            light.u = w*glm::normalize(glm::cross(axis,n));
            light.v = h*glm::normalize(glm::cross(n,light.u));
            light.position = center-.5f*(light.u+light.v);
            light.radiance = power;
        }

        void ball(Study& s, unsigned mat, Vec3 center, float r) {
            auto& obj = s.scene.sphereBuffer.emplace_back();
            obj.position = center;
            obj.radius = r;
            obj.material.setIndex(mat);
        }

        // Superelliptic cross section, optional vertical flutes.
        void lathe(Study& s, unsigned mat, Vec3 o, std::vector<Vec2> rings,
                   float power=2, float ratio=1, float flutes=0) {
            constexpr int steps = 160;
            auto pos = [&](int j, Vec2 r) {
                float a = 2*pi*j/steps;
                float x=std::cos(a), z=std::sin(a);
                float scale = (1+flutes*std::cos(32*a)) /
                    std::pow(std::pow(std::abs(x),power)+std::pow(std::abs(z),power),1.f/power);
                return o+Vec3{r.x*x*scale,r.y,r.x*z*scale*ratio};
            };
            for (size_t i=1;i<rings.size();++i) for (int j=0;j<steps;++j) {
                const auto a=rings[i-1],b=rings[i];
                const auto p=pos(j,a), q=pos(j,b), r=pos(j+1,b), t=pos(j+1,a);
                if (flutes || std::abs(a.y-b.y)<1e-5f) {quad(s,mat,p,q,r,t); continue;}
                auto normal = [&](int k) {
                    return glm::normalize(glm::cross(pos(k,b)-pos(k,a),
                        pos(k+1,{1,0})-pos(k-1,{1,0})));
                };
                auto n=normal(j), m=normal(j+1);
                std::array<Vec3,3> l{n,n,m}, u{n,m,m};
                triangle(s,mat,p,q,r,&l);
                triangle(s,mat,p,r,t,&u);
            }
        }

        void drum(Study& s,unsigned mat,Vec3 o,float r,float h,float flute=0) {
            const float d=std::min(.012f,h*.2f);
            lathe(s,mat,o,{{0,0},{r-d,0},{r,d},{r,h-d},{r-d,h},{0,h}},2,1,flute);
        }

        void arch(Study& s,unsigned mat,float x,float z,float radius,float spring,float top,float depth) {
            for(int i=0;i<48;++i) {
                const float a=pi*i/48, b=pi*(i+1)/48;
                Vec3 p{x+radius*std::cos(a),spring+radius*std::sin(a),z};
                Vec3 q{x+radius*std::cos(b),spring+radius*std::sin(b),z};
                Vec3 u{p.x,top,z},v{q.x,top,z},d{0,0,-depth};
                quad(s,mat,p,u,v,q);
                quad(s,mat,q+d,v+d,u+d,p+d);
                quad(s,mat,p,q,q+d,p+d);
            }
        }
    }

    Study makeShowcase(Subject subject, float ior) {
        Study s;
        s.subject=subject;
        const auto stone=surface(s,{.74f,.63f,.48f});
        const auto gold=optic(s,-1,{.97f,.71f,.37f});
        if(subject==Subject::Sampling) {
            const auto glass=optic(s,ior,{.12f,.034f,.018f});
            ball(s,glass,{0,1.0003f,0},1.f);
            plane(s,surface(s,{.55f,.58f,.63f}),{-50,0,-50},{100,0,0},{0,0,100},{0,1,0});
            panel(s,{-3.6f,4.7f,-1.3f},{0,0,0},2.35f,1.65f,{12.f,9.5f,7.f});
            s.eye={.45f,5.25f,11.05f}; s.lookAt={.45f,.75f,0};
        } else if(subject==Subject::Studio) {
            const auto glass=optic(s,ior,{.048f,.011f,.017f});
            ball(s,glass,{0,1.0003f,0},1.f);
            plane(s,surface(s,{.57f,.55f,.51f}),{-50,0,-50},{100,0,0},{0,0,100},{0,1,0});
            s.eye={.77f,5.68f,11.68f}; s.lookAt={.77f,.72f,0};
        } else if(subject==Subject::Orb) {
            const auto crystal=optic(s,ior,{.061f,.014f,.009f});
            ball(s,crystal,{0,1.0003f,0},1.f);
            s.eye={0,1.51f,10.8f}; s.lookAt={0,.97f,0};
        } else if(subject==Subject::Glass) {
            const auto dark=surface(s,{.018f,.055f,.073f});
            const auto blue=optic(s,1.52f,{.99f,.17f,.042f});
            const auto amber=optic(s,1.48f,{.04f,.89f,2.5f});
            const auto clear=optic(s,1.5f,{.06f,.015f,.01f});
            box(s,dark,{-12,-1,-12},{12,0,12});
            const auto slate=surface(s,{.095f,.205f,.265f});
            box(s,slate,{-12,0,-3.8f},{12,10,-3.7f});
            panel(s,{-3.8f,1,-2.55f},{0,1,-3.7f},1.2f,2.4f,{10,16,20});
            drum(s,dark,{-.62f,0,-.36f},.79f,.46f);
            drum(s,gold,{-.62f,.461f,-.36f},.784f,.018f);
            ball(s,blue,{-.62f,1.225f,-.36f},.745f);
            ball(s,amber,{.68f,.58f,.27f},.579f);
            ball(s,optic(s,-1,{.92f,.94f,.97f}),{-.24f,.316f,1.15f},.315f);
            drum(s,clear,{1.32f,0,-.92f},.395f,1.52f,.023f);
            panel(s,{-3,3,1},{0,1,0},1.15f,4,{7,10,13});
            panel(s,{3,2,-2},{0,1,0},.72f,3.8f,{16,10,6});
            panel(s,{0,4,-1},{0,1,0},3,.55f,{5,6,7});
            s.eye={.56f,3.31f,10.8f}; s.lookAt={0,1,0};
        } else if(subject==Subject::Perfume) {
            const auto sand=surface(s,{.56f,.365f,.26f});
            const auto clear=optic(s,1.515f,{.018f,.025f,.042f});
            const auto amber=optic(s,1.36f,{.09f,.93f,2.95f});
            const auto black=surface(s,{.014f,.01f,.008f});
            box(s,sand,{-15,-1,-9},{15,-.32f,12});
            box(s,sand,{-15,-1,-3.3f},{15,9,-3.25f});
            drum(s,stone,{-.21f,-.32f,0},1.43f,.32f);
            lathe(s,clear,{0,.002f,0},{{0,0},{.61f,0},{.658f,.018f},{.69f,.06f},
                {.70f,.12f},{.70f,1.32f},{.688f,1.38f},{.645f,1.435f},{.58f,1.46f},
                {.24f,1.485f},{.19f,1.51f},{.19f,1.58f},{0,1.58f}},4.5f,.61f);
            lathe(s,amber,{0,0,0},{{0,.16f},{.54f,.16f},{.604f,.19f},{.633f,.25f},
                {.633f,1.18f},{.62f,1.173f},{0,1.173f}},4.5f,.57f);
            // A small radial foil emblem on the bottle face.
            const auto foil=surface(s,{.93f,.68f,.26f});
            for(int i=0;i<32;++i) {
                float a=i*pi/16;
                Vec3 o{0,.78f,.430f}, d{std::cos(a),std::sin(a),0}, t{-.006f*d.y,.006f*d.x,0};
                quad(s,foil,o+.047f*d-t,o+(i%2?.117f:.16f)*d-t,o+(i%2?.117f:.16f)*d+t,o+.047f*d+t);
            }
            drum(s,gold,{0,1.51f,0},.236f,.142f);
            drum(s,black,{0,1.652f,0},.228f,.035f);
            drum(s,gold,{0,1.689f,0},.365f,.39f,.0045f);
            drum(s,gold,{0,2.08f,0},.362f,.029f);
            panel(s,{-3,3.6f,1},{0,1,0},1.3f,3.8f,{8,7.3f,6.8f});
            panel(s,{2.9f,1.9f,-1.8f},{0,1,0},.48f,3.7f,{12,9,5});
            panel(s,{-4.4f,2,-2.5f},{0,1,0},.58f,3.3f,{8,6,4});
            panel(s,{3.8f,2.3f,3.5f},{0,1,0},1.1f,3.8f,{2,1.9f,1.7f});
            panel(s,{-1.55f,2.4f,4.7f},{0,1,0},1.35f,3,{.89f,.84f,.76f});
            s.eye={3.42f,2.85f,10.6f}; s.lookAt={0,1.03f,0};
        } else {
            const auto plaster=surface(s,{.81f,.67f,.49f});
            const auto tile=surface(s,{.09f,.52f,.54f});
            const auto water=optic(s,1.333f,{.65f,.115f,.074f});
            s.surfaces[water].ripple=true;
            box(s,tile,{-8,-1.2f,-12},{8,-1,13});
            plane(s,water,{-6,0,-10},{12,0,0},{0,0,21},{0,1,0});
            for(int side:{-1,1}) {
                float x=side<0?-7.f:2.15f;
                box(s,stone,{x,-1,-10},{x+4.85f,.14f,12});
                box(s,plaster,{side*4.5f-.2f,0,-9},{side*4.5f+.2f,side<0 ? 3.6f:2.f,12});
            }
            for(int i=0;i<5;++i)
                box(s,stone,{-2.16f,-1,-9},{2.16f,.14f-i*.16f,-5.f+i*.42f});
            const auto sea=surface(s,{.08f,.38f,.43f});
            box(s,sea,{-85,-.55f,-125},{85,-.45f,-9.8f});
            const auto hills=surface(s,{.31f,.47f,.51f});
            for (int i=-60;i<60;++i) {
                auto ridge=[](float x){return 1.48f+1.04f*std::sin(x*.19f)+.32f*std::cos(x*.8f)+.14f*std::sin(2*x);};
                float x=float(i);
                quad(s,hills,{x,-1,-43},{x+1,-1,-43},{x+1,ridge(x+1),-43},{x,ridge(x),-43});
            }
            for(int i=-1;i<=1;++i) {
                float x=i*3.74f;
                arch(s,plaster,x,-5.9f,1.52f,1.68f,6,.64f);
                box(s,plaster,{x+1.52f,.14f,-6.54f},{x+2.22f,6,-5.9f});
            }
            for(int i=0;i<5;++i) {
                float z=-4.4f+i*2.45f;
                box(s,plaster,{2.23f,.14f,z},{3.12f,5,z+.53f});
            }
            box(s,plaster,{2.23f,4.1f,-6},{4.5f,5,9});
            panel(s,{9.4f,11,2.7f},{0,0,-2},.84f,.84f,{710,595,448});
            s.eye={-1.45f,2.48f,8.3f}; s.lookAt={.36f,1.14f,-4};
        }
        s.focusOn=s.lookAt;
        return s;
    }
}
