#pragma once
#include "CeladonScene.hpp"
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <numbers>
#include <sstream>
#include <stdexcept>
#include <vector>

namespace Celadon {
    // Radiance RGBE, modern scanline RLE, standard -Y +X orientation.
    class Environment {
        using Color = NRenderer::RGB;
        using Direction = NRenderer::Vec3;
        static constexpr double pi = std::numbers::pi;
        int w=0, h=0;
        float yaw=0, gain=1;
        std::vector<Color> pixels;
        std::vector<double> cdf, omega;
        double probability(int i) const {
            return (cdf[i] - (i ? cdf[i-1] : 0.0)) / (cdf.back()*omega[i/w]);
        }
    public:
        Environment(const std::filesystem::path& file, float degrees, float exposure) {
            if (file.empty()) return;
            std::ifstream in(file,std::ios::binary);
            if (!in) throw std::runtime_error("Cannot open HDR panorama.");
            std::string line,sy,sx;
            bool rgbe=false;
            while (std::getline(in,line) && !line.empty() && line!="\r")
                if (line.starts_with("FORMAT=32-bit_rle_rgbe")) rgbe=true;
            std::getline(in,line);
            std::istringstream dims(line);
            if (!rgbe || !(dims>>sy>>h>>sx>>w) || sy!="-Y" || sx!="+X" ||
                w<8 || h<2 || w>8192 || h>4096)
                throw std::runtime_error("Expected -Y +X Radiance RGBE panorama up to 8192x4096.");
            yaw=degrees/360.f;
            std::vector<unsigned char> data((std::istreambuf_iterator<char>(in)),{});
            size_t at=0;
            auto byte=[&]() -> int {
                if (at>=data.size()) throw std::runtime_error("Truncated RGBE file.");
                return data[at++];
            };
            pixels.resize(w*h);
            cdf.resize(w*h);
            omega.resize(h);
            std::vector<unsigned char> row(4*w);
            double total=0, logL=0;
            for (int y=0;y<h;++y) {
                if (byte()!=2 || byte()!=2 || byte()!=w/256 || byte()!=w%256)
                    throw std::runtime_error("Unexpected RGBE scanline.");
                for (int c=0;c<4;++c) for(int x=0;x<w;) {
                    int code=byte(), n=code>128 ? code-128 : code;
                    if (!n || x+n>w) throw std::runtime_error("Invalid RGBE packet.");
                    int v=code>128 ? byte() : 0;
                    while (n--) row[c*w+x++]=static_cast<unsigned char>(code>128?v:byte());
                }
                omega[y]=2*pi/w*(std::cos(pi*y/h)-std::cos(pi*(y+1)/h));
                for(int x=0;x<w;++x) {
                    int i=y*w+x,e=row[3*w+x];
                    auto& p=pixels[i];
                    p=Color(row[x],row[w+x],row[2*w+x])*(e?std::ldexp(1.f,e-136):0.f);
                    double l=glm::dot(p,Color{.2126f,.7152f,.0722f});
                    logL+=std::log(1e-8+l)*omega[y];
                    total+=l*omega[y];
                    cdf[i]=total;
                }
            }
            if (!(total>0)) throw std::runtime_error("No incident light in panorama.");
            gain=static_cast<float>(.22*exposure/std::exp(logL/(4*pi)));
        }
        explicit operator bool() const { return w!=0; }

        Color lookup(Direction d,float* pdf=nullptr) const {
            float u=glm::fract(.5f+yaw+float(std::atan2(d.x,-d.z)/(2*pi)));
            float v=float(std::acos(std::clamp(d.y,-1.f,1.f))/pi);
            if (pdf) *pdf=float(probability(std::min(h-1,int(v*h))*w+std::min(w-1,int(u*w))));
            float x=u*w-.5f,y=std::clamp(v*h-.5f,0.f,float(h-1));
            int a=int(std::floor(x)),b=int(y);
            auto line=[&](int j){
                return glm::mix(pixels[j*w+(a+w)%w],pixels[j*w+(a+1)%w],x-a);
            };
            return gain*glm::mix(line(b),line(std::min(h-1,b+1)),y-b);
        }

        // A texel is selected by its integrated luminance. Remap the CDF residual
        // to longitude and sample uniformly in cos(theta) within that texel.
        Direction sample(NRenderer::Vec2 u,float& pdf) const {
            double s=std::min(double(u.x),.9999999999999999)*cdf.back();
            int i=int(std::upper_bound(cdf.begin(),cdf.end(),s)-cdf.begin());
            i=std::min(i,w*h-1);
            double lo=i ? cdf[i-1] : 0;
            double x=(i%w+(s-lo)/(cdf[i]-lo))/w;
            int y=i/w;
            double phi=2*pi*(x-.5-yaw);
            double c=std::lerp(std::cos(pi*y/h),std::cos(pi*(y+1)/h),double(u.y));
            double r=std::sqrt(std::max(0.,1-c*c));
            pdf=float(probability(i));
            return Direction{float(r*std::sin(phi)),float(c),float(-r*std::cos(phi))};
        }
    };
}

