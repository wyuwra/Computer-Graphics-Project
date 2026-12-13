#include "KDTree.hpp"
#include <algorithm>
#include <cmath>
#include <numeric>
#include <stdexcept>

namespace RayTracing {
    using namespace NRenderer;
    void AABB::extend(Vec3 p) { low=glm::min(low,p); high=glm::max(high,p); }
    bool AABB::intersect(const RayCast::Ray& ray,float tMin,float tMax,double& entry) const {
        double begin=tMin, end=tMax;
        for (int axis=0;axis<3;++axis) {
            const double o=ray.origin[axis], d=ray.direction[axis];
            if (d==0) {
                if (o<low[axis] || o>high[axis]) return false;
                continue;
            }
            double a=(double(low[axis])-o)/d, b=(double(high[axis])-o)/d;
            if (a>b) std::swap(a,b);
            begin=std::max(begin,a); end=std::min(end,b);
            if (begin>end) return false;
        }
        entry=begin; return begin<=end;
    }

    void KDTree::reset(const std::vector<Sphere>& s,const std::vector<Triangle>& t,
        const std::vector<Plane>& p,bool makeTree) {
        spheres=&s; triangles=&t; planes=&p; primitives.clear(); nodes.clear();
        auto add=[&](AABB bounds,unsigned type,size_t index) {
            // Conservative padding includes flat surfaces and roundoff at edges.
            for (int a=0;a<3;++a) {
                if (!std::isfinite(bounds.low[a]) || !std::isfinite(bounds.high[a]))
                    throw std::invalid_argument("KDTree requires finite geometry bounds.");
                const float pad=1e-5f*std::max(1.0f,std::max(std::abs(bounds.low[a]),std::abs(bounds.high[a])));
                bounds.low[a]-=pad; bounds.high[a]+=pad;
            }
            primitives.push_back({bounds,type,index});
        };
        for (size_t i=0;i<s.size();++i) {
            AABB box; const Vec3 r{std::abs(s[i].radius)};
            box.extend(s[i].position-r); box.extend(s[i].position+r); add(box,0,i);
        }
        for (size_t i=0;i<t.size();++i) {
            AABB box; for (const auto& vertex:t[i].v) box.extend(vertex); add(box,1,i);
        }
        for (size_t i=0;i<p.size();++i) {
            AABB box; box.extend(p[i].position); box.extend(p[i].position+p[i].u);
            box.extend(p[i].position+p[i].v); box.extend(p[i].position+p[i].u+p[i].v); add(box,2,i);
        }
        if (makeTree && !primitives.empty()) {
            AABB root;
            for (const auto& primitive:primitives) { root.extend(primitive.bounds.low); root.extend(primitive.bounds.high); }
            std::vector<size_t> ids(primitives.size()); std::iota(ids.begin(),ids.end(),0);
            build(root,ids,0);
        }
    }

    int KDTree::build(const AABB& box,const std::vector<size_t>& ids,unsigned depth) {
        const int node=int(nodes.size()); nodes.push_back(Node{}); nodes[node].bounds=box;
        auto leaf=[&] { nodes[node].objects=ids; return node; };
        if (ids.size()<=8 || depth>=24 || nodes.size()+2>=std::max(size_t(3),primitives.size()*8)) return leaf();
        const Vec3 extent=box.high-box.low;
        int axes[3]={0,1,2};
        std::stable_sort(axes,axes+3,[&](int a,int b){return extent[a]>extent[b];});
        int axis=-1; float split=0; std::vector<size_t> left,right;
        for (int candidate:axes) {
            std::vector<float> centers; centers.reserve(ids.size());
            for (size_t id:ids) {
                const auto& bounds=primitives[id].bounds;
                centers.push_back(0.5f*std::max(bounds.low[candidate],box.low[candidate])
                    +0.5f*std::min(bounds.high[candidate],box.high[candidate]));
            }
            auto middle=centers.begin()+centers.size()/2;
            std::nth_element(centers.begin(),middle,centers.end()); float position=*middle;
            if (!(position>box.low[candidate] && position<box.high[candidate]))
                position=0.5f*box.low[candidate]+0.5f*box.high[candidate];
            if (!(position>box.low[candidate] && position<box.high[candidate])) continue;
            left.clear(); right.clear();
            for (size_t id:ids) {
                if (primitives[id].bounds.low[candidate]<=position) left.push_back(id);
                if (primitives[id].bounds.high[candidate]>=position) right.push_back(id);
            }
            if (left.empty() || right.empty() || left.size()==ids.size() || right.size()==ids.size()
                || double(left.size()+right.size())>1.8*double(ids.size())) continue;
            axis=candidate;split=position;break;
        }
        if (axis<0) return leaf();
        AABB a=box,b=box; a.high[axis]=split; b.low[axis]=split;
        const int l=build(a,left,depth+1),r=build(b,right,depth+1);
        nodes[node].axis=axis; nodes[node].split=split;
        nodes[node].left=l; nodes[node].right=r;
        return node;
    }
    size_t KDTree::leafReferences() const {
        size_t total=0; for (const auto& node:nodes) total+=node.objects.size(); return total;
    }

    RayCast::HitRecord KDTree::hit(size_t id,const RayCast::Ray& ray,float tMin,float tMax,QueryStatistics& stats) const {
        ++stats.primitiveTests;
        const auto& object=primitives[id];
        if (object.type==0) return RayCast::Intersection::xSphere(ray,(*spheres)[object.index],tMin,tMax);
        if (object.type==2) return RayCast::Intersection::xPlane(ray,(*planes)[object.index],tMin,tMax);
        auto record=RayCast::Intersection::xTriangle(ray,(*triangles)[object.index],tMin,tMax);
        if (record) record->triangleIndex=int(object.index);
        return record;
    }
    RayCast::HitRecord KDTree::query(const RayCast::Ray& ray,float tMin,float tMax,bool any,
        AccelerationMode mode,QueryStatistics& stats) const {
        RayCast::HitRecord best;
        if (!(tMax>tMin)) return best;
        float distance=tMax; size_t bestId=primitives.size();
        auto test=[&](size_t id) {
            // Preserve the brute-force object order for exactly coincident hits.
            const float upper=best?std::min(tMax,std::nextafter(distance,std::numeric_limits<float>::infinity())):tMax;
            auto candidate=hit(id,ray,tMin,upper,stats);
            if (candidate && (!best || candidate->t<distance || (candidate->t==distance && id<bestId))) {
                distance=candidate->t; best=candidate; bestId=id;
            }
            return bool(candidate);
        };
        if (mode==AccelerationMode::BruteForce || nodes.empty()) {
            for (size_t id=0;id<primitives.size();++id) if (test(id) && any) break;
            return best;
        }
        struct Pending { int node; double entry; };
        // At most one pending sibling per level; build depth is capped at 24.
        Pending stack[64]; unsigned count=0; double entry;
        ++stats.boxTests;
        if (!nodes[0].bounds.intersect(ray,tMin,tMax,entry)) return best;
        stack[count++]={0,entry};
        while (count) {
            const auto current=stack[--count];
            if (current.entry>double(std::nextafter(distance,std::numeric_limits<float>::infinity()))) continue;
            const auto& node=nodes[current.node];
            if (node.axis<0) {
                for (size_t id:node.objects) if (test(id) && any) return best;
                continue;
            }
            double a=0,b=0; stats.boxTests+=2;
            const float limit=best?std::min(tMax,std::nextafter(distance,std::numeric_limits<float>::infinity())):tMax;
            const bool l=nodes[node.left].bounds.intersect(ray,tMin,limit,a);
            const bool r=nodes[node.right].bounds.intersect(ray,tMin,limit,b);
            if (l && r) {
                if (a<=b) { stack[count++]={node.right,b}; stack[count++]={node.left,a}; }
                else { stack[count++]={node.left,a}; stack[count++]={node.right,b}; }
            } else if (l) stack[count++]={node.left,a};
            else if (r) stack[count++]={node.right,b};
        }
        return best;
    }
    RayCast::HitRecord KDTree::closest(const RayCast::Ray& ray,float a,float b,
        AccelerationMode mode,QueryStatistics& stats) const {
        ++stats.closestQueries; return query(ray,a,b,false,mode,stats);
    }
    bool KDTree::occluded(const RayCast::Ray& ray,float a,float b,
        AccelerationMode mode,QueryStatistics& stats) const {
        ++stats.shadowQueries; return bool(query(ray,a,b,true,mode,stats));
    }
}
