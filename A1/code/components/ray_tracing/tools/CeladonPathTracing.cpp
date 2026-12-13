#include "AreaLightSampler.hpp"
#include "CeladonScene.hpp"
#include "Environment.hpp"
#include "KDTree.hpp"
#include "Random.hpp"

#include <algorithm>
#include <array>
#include <atomic>
#include <charconv>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <limits>
#include <numbers>
#include <stdexcept>
#include <string_view>
#include <syncstream>
#include <thread>
#include <vector>

namespace Celadon {
    using NRenderer::RGB;
    using NRenderer::Vec2;
    using NRenderer::Vec3;
    using RayCast::Ray;
    using RayTracing::Random;

    namespace {
        constexpr float pi = std::numbers::pi_v<float>;
        constexpr float infinity = std::numeric_limits<float>::infinity();
        constexpr auto acceleration = RayTracing::AccelerationMode::KDTree;

        struct Settings {
            bool adaptive = false, independent = false, qmc = false;
            Subject subject = Subject::Celadon;
            std::filesystem::path hdr;
            float angle=0, exposure=1;
            unsigned width = 640;
            unsigned samples = 128;
            unsigned bounces = 3;
            unsigned workers = std::clamp(std::thread::hardware_concurrency(), 1u, 16u);
        };

        unsigned option(std::string_view value, unsigned low, unsigned high) {
            unsigned parsed = 0;
            const auto [end, error] = std::from_chars(value.data(), value.data() + value.size(), parsed);
            if (error != std::errc{} || end != value.data() + value.size() || parsed < low || parsed > high) {
                throw std::invalid_argument("Render option is outside the supported range.");
            }
            return parsed;
        }

        Vec2 disk(float u, float v) {
            const float radius = std::sqrt(u), angle = 2 * pi * v;
            return radius * Vec2{std::cos(angle), std::sin(angle)};
        }

        struct Lens {
            Vec3 eye, forward, right, up;
            float focus;
            float aspect;
            float aperture, halfGate;

            Lens(const Study& study, float aspect)
                : eye(study.eye)
                , forward(glm::normalize(study.lookAt - eye))
                , right(glm::normalize(glm::cross(forward, Vec3{0, 1, 0})))
                , up(glm::cross(right, forward))
                , focus(glm::dot(study.focusOn - eye, forward))
                , aspect(aspect), aperture(study.subject == Subject::Celadon ? 1.f : (study.subject==Subject::Orb ? .43f : .32f)),
                  halfGate(.018f/(study.subject == Subject::Pool ? .058f : .085f)) {}

            Ray shoot(float u, float v, const Vec2& sample) const {
                // A 36 mm gate, 85 mm focal length and f/2.8. One scene unit is 0.15 m.

                constexpr float lensRadius = 0.085f / (2 * 2.8f * 0.15f);
                const Vec3 direction = forward + (2 * u - 1) * halfGate * right
                    + (1 - 2 * v) * (halfGate / aspect) * up;
                const Vec3 focalPoint = eye + focus * direction;
                const Vec3 origin = eye + (lensRadius * aperture) * (sample.x * right + sample.y * up);
                return {origin, glm::normalize(focalPoint - origin)};
            }
        };

        class Crackle {
        public:
            Crackle() {
                // Wrap the seed points circumferentially so the ceramic has no UV seam.
                for (unsigned y = 0; y < height; ++y) {
                    for (unsigned x = 0; x < width; ++x) {
                        const Vec2 p{(float(x) + 0.5f) * columns / width,
                            (float(y) + 0.5f) * rows / height};
                        const float edge = distanceToEdge(p);
                        texels[y * width + x] = 1 - glm::smoothstep(.017f, .067f, edge);
                    }
                }
            }

            float sample(Vec3 point, Vec3 center) const {
                const Vec3 local = point - center;
                const float u = glm::fract(std::atan2(local.z, local.x) / (2 * pi) + .5f);
                const float v = std::clamp(local.y / 1.81f, 0.0f, 1.0f);
                const float x = u * width, y = v * (height - 1);
                const auto ix = static_cast<unsigned>(x), iy = static_cast<unsigned>(y);
                const unsigned nextX = (ix + 1) % width, nextY = std::min(iy + 1, height - 1);
                const float lower = std::lerp(texels[iy * width + ix % width],
                    texels[iy * width + nextX], x - ix);
                const float upper = std::lerp(texels[nextY * width + ix % width],
                    texels[nextY * width + nextX], x - ix);
                return std::lerp(lower, upper, y - iy);
            }

        private:
            static constexpr int columns = 56, rows = 25;
            static constexpr unsigned width = 672, height = 300;
            std::vector<float> texels = std::vector<float>(width * height);

            static Vec2 feature(int x, int y) {
                const int wrapped = (x % columns + columns) % columns;
                Random seed(RayTracing::sampleSeed(unsigned(wrapped), unsigned(y), 913));
                const float u = float(seed.uniform()), v = float(seed.uniform());
                return {float(x) + .19f + .62f * u, float(y) + .19f + .62f * v};
            }

            static float distanceToEdge(Vec2 p) {
                const int x = int(std::floor(p.x)), y = int(std::floor(p.y));
                float best = infinity;
                int nearX = x, nearY = y;
                for (int j = y - 1; j <= y + 1; ++j) {
                    for (int i = x - 1; i <= x + 1; ++i) {
                        const Vec2 offset = feature(i, j) - p;
                        const float distance = glm::dot(offset, offset);
                        if (distance < best) {
                            best = distance;
                            nearX = i;
                            nearY = j;
                        }
                    }
                }
                const Vec2 near = feature(nearX, nearY);
                float distance = infinity;
                for (int j = nearY - 1; j <= nearY + 1; ++j) {
                    for (int i = nearX - 1; i <= nearX + 1; ++i) {
                        if (i == nearX && j == nearY) continue;
                        const auto far = feature(i, j);
                        distance = std::min(distance,
                            glm::dot(.5f * (near + far) - p, glm::normalize(far - near)));
                    }
                }
                return distance;
            }
        };

        struct Shading {
            Vec3 geometricNormal, normal, outgoing;
            RGB color;
            float alpha;
            bool glaze;
        };

        struct Scatter {
            RGB value{0};
            float pdf = 0;
            float cosine = 0;
        };

        float distribution(float nDotH, float alphaSquared) {
            const float d = nDotH * nDotH * (alphaSquared - 1) + 1;
            return alphaSquared / (pi * d * d);
        }

        float masking(float cosine, float alphaSquared) {
            return (2 * cosine) / (cosine + std::sqrt(alphaSquared
                + (1 - alphaSquared) * cosine * cosine));
        }

        float fresnel(float cosine) {
            constexpr float index = 1.48f;
            constexpr float r = (index - 1) / (index + 1);
            const float m = 1 - std::clamp(cosine, 0.0f, 1.0f);
            return r * r + (1 - r * r) * m * m * m * m * m;
        }

        constexpr float glossProbability = .26f;

        Scatter evaluate(const Shading& surface, Vec3 incoming) {
            const float cosI = glm::dot(surface.normal, incoming);
            if (cosI <= 0 || glm::dot(surface.geometricNormal, incoming) <= 0) return {};
            const float diffusePdf = cosI / pi;
            const RGB diffuse = surface.color / pi;
            if (!surface.glaze) return {diffuse, diffusePdf, cosI};

            const float cosO = std::max(1e-6f, glm::dot(surface.normal, surface.outgoing));
            const Vec3 half = glm::normalize(incoming + surface.outgoing);
            const float cosH = std::max(0.0f, glm::dot(surface.normal, half));
            const float vDotH = std::max(1e-6f, glm::dot(surface.outgoing, half));
            const float a2 = surface.alpha * surface.alpha;
            const float d = distribution(cosH, a2);
            const float reflected = fresnel(vDotH) * d * masking(cosI, a2) * masking(cosO, a2)
                / (4 * cosI * cosO);
            const float coatPdf = d * cosH / (4 * vDotH);
            // The diffuse porcelain is seen through a dielectric glaze in both directions.
            const RGB transmitted = (1 - fresnel(cosI)) * (1 - fresnel(cosO)) * diffuse;
            return {transmitted + RGB{reflected},
                std::lerp(diffusePdf, coatPdf, glossProbability), cosI};
        }

        Vec3 worldDirection(Vec3 normal, Vec2 xy, float z) {
            const Vec3 reference = std::abs(normal.y) > .9f ? Vec3{1, 0, 0} : Vec3{0, 1, 0};
            const Vec3 right = glm::normalize(glm::cross(reference, normal));
            return xy.x * right + xy.y * glm::cross(normal, right) + z * normal;
        }

        Vec3 sampleSurface(const Shading& surface, Random& rng, const Vec3* sample) {
            const float u = sample ? sample->x : float(rng.uniform());
            const float v = sample ? sample->y : float(rng.uniform());
            if (surface.glaze && (sample ? sample->z : rng.uniform()) < glossProbability) {
                const float a2 = surface.alpha * surface.alpha;
                const float cosH = std::sqrt((1 - u) / (1 + (a2 - 1) * u));
                const float radius = std::sqrt(std::max(0.0f, 1 - cosH * cosH));
                const float phi = 2 * pi * v;
                const Vec3 half = worldDirection(surface.normal,
                    {radius * std::cos(phi), radius * std::sin(phi)}, cosH);
                return glm::reflect(-surface.outgoing, half);
            }
            const Vec2 xy = disk(u, v);
            return worldDirection(surface.normal, xy, std::sqrt(std::max(0.0f, 1 - u)));
        }

        float powerWeight(float selected, float alternative) {
            const float a = selected * selected;
            return a / (a + alternative * alternative);
        }

        RGB sky(Vec3 direction) {
            if (direction.y <= 0) return {.030f, .035f, .043f};
            return glm::mix(RGB{.30f, .36f, .45f}, RGB{.193f, .295f, .486f},
                std::sqrt(direction.y));
        }

        class Integrator {
        public:
            Integrator(const Study& scene, const Settings& settings) : study(scene),
                environment(settings.hdr,settings.angle,settings.exposure) {
                tree.reset(study.scene.sphereBuffer, study.scene.triangleBuffer,
                    study.scene.planeBuffer, true);
                lights.reset(study.scene.areaLightBuffer);
            }

            RGB trace(Ray ray, Random& rng, Vec2 firstLightSample, unsigned bounces,
                RayTracing::QueryStatistics& stats, RGB* first, const Vec3* scatterSample, bool primary=true) const {
                RGB radiance{0}, throughput{1};
                float previousPdf = 0;
                bool delta = false;
                // Nested closed dielectric boundaries, starting in air.
                std::array<const Surface*, 18> media{};
                unsigned depth = 0;
                for (unsigned bounce = 0; bounce <= bounces; ++bounce) {
                    const auto hit = tree.closest(ray, 1e-5f, infinity, acceleration, stats);
                    const auto lightId = lights.closest(ray, 1e-5f, hit ? hit->t : infinity);
                    if (depth && hit && !lightId)
                        throughput *= glm::exp(-media[depth]->absorption * hit->t);
                    if (lightId) {
                        const auto& light = lights.light(*lightId);
                        const float cosine = -glm::dot(light.normal, ray.direction);
                        if (cosine > 0) {
                            const float distance = glm::dot(ray.origin - light.origin, light.normal) / cosine;
                            const float emitterPdf = solidAnglePdf(*lightId, distance * distance, cosine);
                            if (depth) throughput *= glm::exp(-media[depth]->absorption * distance);
                            const float mis = (bounce == 0 || delta) ? 1 : powerWeight(previousPdf, emitterPdf);
                            radiance += throughput * light.radiance * mis;
                        }
                        break;
                    }
                    if (!hit) {
                        if (environment) {
                            float pdf;
                            const auto incoming=environment.lookup(ray.direction,&pdf);
                            const float weight=(delta || bounce==0) ? 1.f : powerWeight(previousPdf,pdf);
                            radiance+=throughput*incoming*weight;
                            break;
                        }
                        RGB ambient = sky(ray.direction);
                        if (study.subject == Subject::Pool)
                            ambient = glm::mix(RGB{.65f,.87f,1.15f}, RGB{.07f,.29f,.68f},
                                std::sqrt(std::clamp(ray.direction.y*2.f,0.f,1.f)));
                        if (study.subject == Subject::Glass) ambient *= .22f;
                        radiance += throughput * ambient;
                        break;
                    }
                    if (bounce == bounces) break;

                    auto surface = shading(*hit, -ray.direction);
                    const auto& mat = study.surfaces[hit->material.index()];
                    delta = mat.ior != 0;
                    if (delta) {
                        const Vec3 p = hit->hitPoint;
                        Vec3 n = surface.normal;
                        if (mat.ripple) {
                            const float a = 12*p.z + 3*std::sin(2*p.x) + .8f*std::sin(9*p.x);
                            const float b = 24*p.z - 6*p.x + 1.7f*std::sin(5*p.x+3*p.z);
                            n = glm::normalize(n + Vec3{.022f*std::cos(a)+.018f*std::sin(b),
                                0, .058f*std::cos(a)+.031f*std::cos(b)+.016f*std::sin(48*p.z+8*p.x)});
                        }
                        Vec3 d = glm::reflect(ray.direction,n);
                        if (mat.ior < 0) {
                            throughput *= mat.color;
                        } else {
                            const bool leave = depth && media[depth] == &mat;
                            const float from = depth ? media[depth]->ior : 1.f;
                            const float to = leave ? (depth>1 ? media[depth-1]->ior : 1.f) : mat.ior;
                            const Vec3 t = glm::refract(ray.direction,n,from/to);
                            const float cosI = std::clamp(-glm::dot(ray.direction,n),0.f,1.f);
                            const float cosT = std::max(0.f,-glm::dot(t,n));
                            if (cosT > 0) {
                                const float rs = (from*cosI-to*cosT)/(from*cosI+to*cosT);
                                const float rp = (from*cosT-to*cosI)/(from*cosT+to*cosI);
                                const float F=.5f*(rs*rs+rp*rp);
                                // Split the first two interfaces of the isolated sphere.
                                // Spawn only the branch in air, so each child starts outside.
                                const bool split=environment && primary && bounce<2 &&
                                    ((bounce==0 && !depth) || (bounce==1 && leave));
                                if (split) {
                                    const Vec3 ext=leave ? t : d;
                                    const Vec3 g=surface.geometricNormal;
                                    const Ray child{offset(p,leave ? -g : g),glm::normalize(ext)};
                                    const Vec2 uv{float(rng.uniform()),float(rng.uniform())};
                                    const float factor=leave ? (1-F)*from*from/(to*to) : F;
                                    radiance+=throughput*factor*trace(child,rng,uv,bounces-bounce-1,
                                        stats,nullptr,nullptr,false);
                                    throughput*=leave ? F : (1-F);
                                }
                                if (split ? !leave : rng.uniform() >= F) {
                                    d = t;
                                    throughput *= (from*from)/(to*to);
                                    if (leave) --depth;
                                    else media[++depth] = &mat;
                                }
                            }
                        }
                        const Vec3 g = surface.geometricNormal;
                        ray = {offset(p,glm::dot(d,g)>0 ? g : -g),glm::normalize(d)};
                        continue;
                    }
                    // Broaden very narrow reflected light paths after the first event.
                    if (bounce > 0) surface.alpha = std::max(surface.alpha, .13f);
                    const Vec2 lightSample = bounce == 0 ? firstLightSample
                        : Vec2{float(rng.uniform()), float(rng.uniform())};
                    radiance += throughput * direct(hit->hitPoint, surface, lightSample, rng, stats);
                    if (first && bounce == 0) *first = radiance;
                    const Vec3 incoming = sampleSurface(surface, rng, bounce == 0 ? scatterSample : nullptr);
                    const auto scatter = evaluate(surface, incoming);
                    if (scatter.pdf <= 1e-8f) break;
                    throughput *= scatter.value * (scatter.cosine / scatter.pdf);
                    previousPdf = scatter.pdf;
                    if (bounce >= 2) {
                        const float survival = std::clamp(std::max({throughput.x, throughput.y,
                            throughput.z}), .08f, .96f);
                        if (rng.uniform() > survival) break;
                        throughput /= survival;
                    }
                    ray = {offset(hit->hitPoint, surface.geometricNormal), incoming};
                }
                return radiance;
            }

        private:
            const Study& study;
            Environment environment;
            RayTracing::KDTree tree;
            RayTracing::AreaLightSampler lights;
            Crackle crackle;

            static Vec3 offset(Vec3 point, Vec3 geometricNormal) {
                return point + .00016f * geometricNormal;
            }

            Shading shading(const RayCast::HitRecordBase& hit, Vec3 outgoing) const {
                const auto& material = study.surfaces[hit.material.index()];
                Vec3 geometric = hit.normal;
                Vec3 normal = geometric;
                if (hit.triangleIndex >= 0) {
                    const auto& face = study.scene.triangleBuffer[hit.triangleIndex];
                    if (face.hasVertexNormals) {
                        const auto w = hit.barycentric;
                        normal = glm::normalize(w.x * face.vertexNormals[0]
                            + w.y * face.vertexNormals[1] + w.z * face.vertexNormals[2]);
                    }
                }
                if (glm::dot(geometric, outgoing) < 0) {
                    normal = -normal;
                    geometric = -geometric;
                }
                if (glm::dot(normal, outgoing) <= 0) normal = geometric;
                const float line = material.glaze ? crackle.sample(hit.hitPoint, material.ceramicCenter) : 0;
                const float roughness = material.roughness + .028f * line;
                return {geometric, normal, outgoing,
                    material.color * (1 - .23f * line), roughness * roughness, material.glaze};
            }

            float solidAnglePdf(size_t id, float distanceSquared, float cosine) const {
                return float(lights.probability(id)) * distanceSquared / (lights.light(id).area * cosine);
            }

            RGB direct(Vec3 point, const Shading& surface, Vec2 sample, Random& rng,
                RayTracing::QueryStatistics& stats) const {
                if (environment) {
                    float pdf;
                    const auto wi=environment.sample(sample,pdf);
                    const auto bsdf=evaluate(surface,wi);
                    if (bsdf.pdf<=0 || pdf<=0) return RGB{0};
                    Ray shadow{offset(point,surface.geometricNormal),wi};
                    if (tree.occluded(shadow,0.f,infinity,acceleration,stats)) return RGB{0};
                    return bsdf.value*environment.lookup(wi)*(bsdf.cosine*powerWeight(pdf,bsdf.pdf)/pdf);
                }
                if (!lights.hasEmission()) return RGB{0};
                const size_t id = lights.pick(rng.uniform());
                const Vec3 target = lights.samplePoint(id, sample.x, sample.y);
                const Vec3 delta = target - point;
                const float squaredDistance = glm::dot(delta, delta);
                if (squaredDistance < 1e-8f) return RGB{0};
                const Vec3 incoming = delta / std::sqrt(squaredDistance);
                const auto& light = lights.light(id);
                const float cosLight = -glm::dot(light.normal, incoming);
                if (cosLight <= 0) return RGB{0};
                const auto scatter = evaluate(surface, incoming);
                if (scatter.pdf == 0) return RGB{0};

                const Vec3 origin = offset(point, surface.geometricNormal);
                const Vec3 shadow = target - origin;
                const float distance = glm::length(shadow);
                const Ray ray{origin, shadow / distance};
                const float end = std::nextafter(distance, 0.0f);
                if (tree.occluded(ray, 0.0f, end, acceleration, stats)
                    || lights.closest(ray, 0.0f, end, id)) return RGB{0};

                const float pdf = solidAnglePdf(id, squaredDistance, cosLight);
                return scatter.value * light.radiance * (scatter.cosine * powerWeight(pdf, scatter.pdf) / pdf);
            }
        };

        float srgb(float linear) {
            return linear <= .0031308f ? 12.92f * linear : 1.055f * std::pow(linear, 1 / 2.4f) - .055f;
        }

        std::array<unsigned char, 3> encode(RGB linear, float grain, bool compress=false) {
            linear *= 1.46f;
            const float y = glm::dot(linear, RGB{.2126f, .7152f, .0722f});
            constexpr float white = 1.65f;
            if (compress) {
                // Soft shoulder in bright sky reflections.
                for (int k=0;k<3;++k) {
                    const float t=std::pow(std::max(0.f,linear[k]),1.25f);
                    linear[k]=t/(.82f+t);
                }
            } else linear *= (1 + y / (white * white)) / (1 + y);
            std::array<unsigned char, 3> out;
            for (unsigned c = 0; c < out.size(); ++c) {
                const float display = srgb(std::max(linear[c], 0.0f)) + grain;
                out[c] = static_cast<unsigned char>(std::lround(255 * std::clamp(display, 0.0f, 1.0f)));
            }
            return out;
        }

        float radicalInverse(unsigned value, unsigned base) {
            float result = 0, weight = 1;
            while (value != 0) {
                weight /= base;
                result += float(value % base) * weight;
                value /= base;
            }
            return result;
        }

        void render(const Settings& settings, const std::filesystem::path& outputPath) {
            const unsigned height = settings.width * 3 / 5;
            const auto study = settings.subject == Subject::Celadon ? makeStudy() : makeShowcase(settings.subject);
            const Integrator integrator(study,settings);
            const Lens lens(study, float(settings.width) / height);
            const unsigned width = settings.width;
            const size_t pixels = size_t(width) * height;
            const unsigned pilot = settings.adaptive ? std::clamp(settings.samples / 24, 3u, 16u) : 0;
            const unsigned limit = settings.adaptive ? 4 * settings.samples : settings.samples;
            std::vector<Vec2> sequence(limit);
            for (unsigned i = 0; i < limit; ++i)
                sequence[i] = {radicalInverse(i + 1, 2), radicalInverse(i + 1, 3)};
            // Distinct Halton dimensions for light position and first BSDF sample.
            std::vector<Vec3> scattering(limit);
            if (settings.qmc) for (unsigned i = 0; i < limit; ++i)
                scattering[i] = {radicalInverse(i+1,5), radicalInverse(i+1,7), radicalInverse(i+1,11)};
            using Pixel = std::array<unsigned char, 3>;
            std::vector<Pixel> image(pixels);
            std::vector<unsigned> counts(pixels, settings.samples);
            std::vector<float> variance(pilot ? pixels : 0);
            const auto started = std::chrono::steady_clock::now();
            auto pass = [&](bool preview) {
                std::atomic<unsigned> row{0};
                // Disjoint random streams for pilot, production and legacy reference.
                const unsigned base = preview ? 200000 : (settings.independent ? 100000 : 0);
                auto rows = [&] {
                    RayTracing::QueryStatistics stats;
                    for (unsigned y = row++; y < height; y = row++) {
                        for (unsigned x = 0; x < width; ++x) {
                            const auto index = size_t(y) * width + x;
                            const unsigned n = preview ? pilot : counts[index];
                            RGB sum{0};
                            float mean = 0, m2 = 0, brightness = 0;
                            Random scramble(RayTracing::sampleSeed(x, y, base + 65536));
                            const Vec2 shift{float(scramble.uniform()), float(scramble.uniform())};
                            const Vec3 scatterShift{float(scramble.uniform()), float(scramble.uniform()),
                                float(scramble.uniform())};
                            for (unsigned s = 0; s < n; ++s) {
                                Random rng(RayTracing::sampleSeed(x, y, base + s));
                                const float dx = (s + float(rng.uniform())) / n;
                                const float dy = float(rng.uniform());
                                const float u = float(rng.uniform()), v = float(rng.uniform());
                                const Vec3 directionSample = glm::fract(scattering[s] + scatterShift);
                                RGB first{0};
                                const RGB value = integrator.trace(lens.shoot((x + dx) / width,
                                    (y + dy) / height, disk(u, v)), rng, glm::fract(sequence[s] + shift),
                                    settings.bounces, stats, preview ? &first : nullptr,
                                    settings.qmc && !preview ? &directionSample : nullptr);
                                if (preview) {
                                    // The stratified emitter sequence already reduces direct-light variance.
                                    const RGB yWeights{.2126f,.7152f,.0722f};
                                    brightness += glm::dot(value, yWeights) / n;
                                    const float l = glm::dot(value - .75f*first, yWeights);
                                    const float delta = l - mean;
                                    mean += delta / (s + 1);
                                    m2 += delta * (l - mean);
                                } else sum += value;
                            }
                            if (preview) {
                                // Approximate perceptual variance. Limit isolated pilot outliers.
                                variance[index] = std::clamp(m2 / ((n - 1) * (.04f + brightness)
                                    * (1 + brightness) * (1 + brightness)), 0.f, 3.f);
                            } else {
                                Random grain(RayTracing::sampleSeed(x, y, 4293));
                                const float mono = (float(grain.uniform()) + float(grain.uniform()) - 1) * .006f;
                                image[index] = encode(sum / float(n), mono, settings.subject==Subject::Orb);
                            }
                        }
                    }
                };
                std::vector<std::jthread> workers;
                for (unsigned i = 0; i < std::min(height, settings.workers); ++i) workers.emplace_back(rows);
            };
            if (pilot) {
                pass(true);
                // Pool nearby estimates before allocating in proportion to standard deviation.
                std::vector<float> weight(pixels);
                double total = 0;
                for (int y = 0; y < int(height); ++y) for (int x = 0; x < int(width); ++x) {
                    float sum = 0;
                    int n = 0;
                    for (int j = std::max(0,y-2); j <= std::min(int(height)-1,y+2); ++j)
                        for (int i = std::max(0,x-2); i <= std::min(int(width)-1,x+2); ++i) {
                            sum += variance[j*width+i];
                            ++n;
                        }
                    total += weight[y*width+x] = std::sqrt(sum / n + .0001f);
                }
                const unsigned floor = (settings.samples - pilot) / 3;
                const uint64_t budget = pixels * uint64_t(settings.samples - pilot - floor);
                // Cap weights then renormalize. Cumulative rounding preserves the exact budget.
                const float cap = float(3 * total / pixels);
                total = 0;
                for (auto& w : weight) total += w = std::min(w,cap);
                double prefix = 0;
                uint64_t used = 0;
                for (size_t i = 0; i < pixels; ++i) {
                    prefix += weight[i];
                    const uint64_t end = std::llround(budget * prefix / total);
                    counts[i] = floor + unsigned(end - used);
                    used = end;
                }
                // Redistribute any samples exceeding the sequence length to below-average pixels.
                uint64_t excess = 0;
                for (auto& n : counts) if (n > limit) { excess += n-limit; n = limit; }
                for (auto& n : counts) {
                    if (!excess) break;
                    if (n >= settings.samples - pilot) continue;
                    const auto add = std::min<uint64_t>(excess, settings.samples - pilot - n);
                    n += unsigned(add);
                    excess -= add;
                }
                if (excess || used != budget) throw std::runtime_error("Invalid sample allocation.");
                auto mapPath = outputPath;
                mapPath.replace_extension(".samples.pgm");
                std::ofstream map(mapPath, std::ios::binary);
                map << "P5\n" << width << ' ' << height << "\n255\n";
                for (auto n : counts) map.put(char(std::min(255u, (n + pilot)*128/settings.samples)));
                map.close();
                if (!map) throw std::runtime_error("Cannot write allocation map.");
                auto [lo,hi] = std::minmax_element(counts.begin(),counts.end());
                std::cout << "Pilot " << pilot << ", total SPP range " << *lo+pilot << ".."
                          << *hi+pilot << ", paths " << pixels*settings.samples << '\n';
            }
            pass(false);
            const auto save = [&](const std::filesystem::path& path, const auto& data) {
                std::ofstream out(path, std::ios::binary);
                out << "P6\n" << width << ' ' << height << "\n255\n";
                for (const auto& p : data) out.write(reinterpret_cast<const char*>(p.data()), 3);
                out.close();
                if (!out) throw std::runtime_error("Failed to write the image.");
            };
            save(outputPath, image);
            if (settings.independent) {
                // Display-only filter. Keep the unfiltered image for sampling comparisons.
                auto filtered = image;
                auto rgb = [&](size_t i) { return RGB(image[i][0],image[i][1],image[i][2]); };
                auto luminance = [](RGB c) { return glm::dot(c, RGB(.2126f,.7152f,.0722f)); };
                for (unsigned y = 1; y+1 < height; ++y) for (unsigned x = 1; x+1 < width; ++x) {
                    const int i = y*width+x;
                    std::array<RGB,8> neighbors;
                    int k = 0;
                    for (int dy=-1; dy<=1; ++dy) for (int dx=-1; dx<=1; ++dx)
                        if (dx || dy) neighbors[k++] = rgb(i+dy*int(width)+dx);
                    std::sort(neighbors.begin(), neighbors.end(),
                        [&](RGB a,RGB b){ return luminance(a)<luminance(b); });
                    const float sigma = std::clamp(64.f/std::sqrt(float(counts[i])), 3.f, 12.f);
                    RGB center = rgb(i);
                    // Require an isolated peak above even the brightest adjacent sample.
                    if (luminance(center)-luminance(neighbors.back()) > 2*sigma)
                        center = .5f*(neighbors[3]+neighbors[4]);
                    RGB sum = 2.f*center;
                    float norm = 2;
                    for (const auto& p : neighbors) {
                        const RGB diff = p-center;
                        const float w = std::exp(-glm::dot(diff,diff)/(6*sigma*sigma));
                        sum += p*w;
                        norm += w;
                    }
                    for (int c=0; c<3; ++c)
                        filtered[i][c] = static_cast<unsigned char>(std::lround(sum[c]/norm));
                }
                auto cleanPath = outputPath;
                cleanPath.replace_extension(".clean.ppm");
                save(cleanPath, filtered);
            }
            const auto elapsed = std::chrono::duration<double>(std::chrono::steady_clock::now() - started);
            std::cout << settings.width << 'x' << height << ", " << settings.samples << " SPP, "
                << settings.bounces << " surface bounces, " << elapsed.count() << " s\n";
        }
    }
}

int main(int argc, char** argv) {
    try {
        if (argc < 2 || argc > 11) {
            std::cerr << "Usage: CeladonStudy output.ppm [width] [samples] [bounces] [threads] [legacy|fixed|qmc|adaptive] [celadon|glass|pool|perfume|orb] [file.hdr] [yawDegrees] [exposure]\n";
            return 1;
        }
        Celadon::Settings settings;
        if (argc > 2) settings.width = Celadon::option(argv[2], 32, 4096);
        if (argc > 3) settings.samples = Celadon::option(argv[3], 1, 4096);
        if (argc > 4) settings.bounces = Celadon::option(argv[4], 1, 16);
        if (argc > 5) settings.workers = Celadon::option(argv[5], 1, 64);
        if (argc > 6) {
            const std::string_view mode(argv[6]);
            settings.adaptive = mode == "adaptive";
            settings.qmc = settings.adaptive || mode == "qmc";
            settings.independent = settings.qmc || mode == "fixed";
            if (!settings.independent && mode != "legacy") throw std::invalid_argument("Unknown sampling mode.");
            if (settings.adaptive && settings.samples < 16) throw std::invalid_argument("Adaptive mode needs at least 16 SPP.");
        }
        if (argc > 7) {
            const std::string_view scene(argv[7]);
            if (scene == "glass") settings.subject = Celadon::Subject::Glass;
            else if (scene == "pool") settings.subject = Celadon::Subject::Pool;
            else if (scene == "perfume") settings.subject = Celadon::Subject::Perfume;
            else if (scene == "orb") {
                if (argc<9) throw std::invalid_argument("Orb requires an HDR file.");
                settings.subject=Celadon::Subject::Orb;
                settings.hdr=argv[8];
                auto parse=[](std::string_view s) {
                    float x;
                    auto [end,ec]=std::from_chars(s.data(),s.data()+s.size(),x);
                    if(ec!=std::errc{} || end!=s.data()+s.size() || !std::isfinite(x))
                        throw std::invalid_argument("Invalid HDR option.");
                    return x;
                };
                if (argc>9) settings.angle=std::fmod(parse(argv[9]),360.f);
                if (argc>10) settings.exposure=parse(argv[10]);
                if (settings.hdr.empty() || !(settings.exposure>0 && settings.exposure<=100))
                    throw std::invalid_argument("Invalid panorama or exposure.");
            }
            else if (scene != "celadon") throw std::invalid_argument("Unknown scene.");
        }
        if (argc>8 && settings.subject!=Celadon::Subject::Orb)
            throw std::invalid_argument("HDR options require the orb scene.");
        Celadon::render(settings, argv[1]);
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}

