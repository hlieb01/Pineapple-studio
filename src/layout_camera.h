#pragma once
#include "scene.h"
#include <algorithm>
#include <cmath>
#include <array>

struct LayoutCamera {
    Vec3 position{6,5,8};
    double yaw=-.64,pitch=-.43, speed=5;
    bool enabled=false,grid=true;
};
struct LayoutRay { Vec3 origin,direction; };
struct LayoutPoint { double x=0,y=0,z=0; };
inline Vec3 LAdd(Vec3 a,Vec3 b) { return {a.x+b.x,a.y+b.y,a.z+b.z}; }
inline Vec3 LSub(Vec3 a,Vec3 b) { return {a.x-b.x,a.y-b.y,a.z-b.z}; }
inline Vec3 LMul(Vec3 a,double s) { return {a.x*s,a.y*s,a.z*s}; }
inline double LDot(Vec3 a,Vec3 b) { return a.x*b.x+a.y*b.y+a.z*b.z; }
inline Vec3 LCross(Vec3 a,Vec3 b) { return {a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x}; }
inline Vec3 LUnit(Vec3 a) { double n=std::sqrt(LDot(a,a)); return n>1e-12?LMul(a,1/n):Vec3{}; }
inline Vec3 LayoutForward(const LayoutCamera& c) {
    return {std::sin(c.yaw)*std::cos(c.pitch),std::sin(c.pitch),-std::cos(c.yaw)*std::cos(c.pitch)};
}
inline Vec3 LayoutRight(const LayoutCamera& c) { return {std::cos(c.yaw),0,std::sin(c.yaw)}; }
inline Vec3 LayoutUp(const LayoutCamera& c) { return LCross(LayoutRight(c),LayoutForward(c)); }
inline LayoutPoint LayoutProject(const LayoutCamera& c,Vec3 p,double aspect) {
    auto d=LSub(p,c.position); double z=LDot(d,LayoutForward(c));
    double denom=std::abs(z)>1e-6?z:1e-6, t=.5773502691896258;
    return {LDot(d,LayoutRight(c))/(denom*t*std::max(.01,aspect)),LDot(d,LayoutUp(c))/(denom*t),
            (z-.1)/(1000-.1)};
}
inline LayoutRay LayoutScreenRay(const LayoutCamera& c,double x,double y,double aspect) {
    auto d=LAdd(LayoutForward(c),LAdd(LMul(LayoutRight(c),x*.5773502691896258*aspect),LMul(LayoutUp(c),y*.5773502691896258)));
    return {c.position,LUnit(d)};
}
inline std::array<float,16> LayoutMatrix(const LayoutCamera& c,double aspect) {
    auto f=LayoutForward(c),r=LayoutRight(c),u=LayoutUp(c); double k=1.7320508075688772,z=1000.0/999.9;
    double a=k/std::max(.01,aspect);
    return {(float)(r.x*a),(float)(u.x*k),(float)(f.x*z),(float)f.x,
            (float)(r.y*a),(float)(u.y*k),(float)(f.y*z),(float)f.y,
            (float)(r.z*a),(float)(u.z*k),(float)(f.z*z),(float)f.z,
            (float)(-LDot(r,c.position)*a),(float)(-LDot(u,c.position)*k),
            (float)(-LDot(f,c.position)*z-.1*z),(float)-LDot(f,c.position)};
}
inline std::array<float,16> OrbitMatrix(double yaw,double pitch,double zoom,double width,double height) {
    double c=std::cos(yaw),s=std::sin(yaw),cp=std::cos(pitch),sp=std::sin(pitch);
    double k=std::min(width,height)*.15*zoom, x=2*k/width,y=2*k/height;
    return {(float)(c*x),(float)(-s*sp*y),(float)(-s*cp*.025),0,
            0,(float)(cp*y),(float)(-sp*.025),0,
            (float)(-s*x),(float)(-c*sp*y),(float)(-c*cp*.025),0,0,0,.5f,1};
}
inline bool LayoutGround(LayoutRay ray,Vec3& point) {
    if(std::abs(ray.direction.y)<1e-6) return false;
    double t=-ray.origin.y/ray.direction.y; if(t<0 || t>1000) return false;
    point=LAdd(ray.origin,LMul(ray.direction,t)); point.y=0; return true;
}
inline bool LayoutTriangle(LayoutRay ray,Vec3 a,Vec3 b,Vec3 c,double& distance) {
    auto e1=LSub(b,a),e2=LSub(c,a),h=LCross(ray.direction,e2);
    double det=LDot(e1,h); if(std::abs(det)<1e-8) return false;
    double inv=1/det; auto s=LSub(ray.origin,a); double u=inv*LDot(s,h); if(u<0 || u>1) return false;
    auto q=LCross(s,e1); double v=inv*LDot(ray.direction,q); if(v<0 || u+v>1) return false;
    double t=inv*LDot(e2,q); if(t<=.1 || t>=distance) return false;
    distance=t; return true;
}
inline int LayoutPick(const std::vector<SceneObject>& objects,LayoutRay ray) {
    double distance=1000; int hit=-1;
    for(size_t n=0;n<objects.size();++n) {
        auto& o=objects[n];
        for(auto& f:o.mesh.faces) for(size_t i=2;i<f.size();++i) {
            int ids[]={f[0],f[i-1],f[i]};
            if(ids[0]<0 || ids[1]<0 || ids[2]<0 || (size_t)ids[0]>=o.mesh.vertices.size() ||
               (size_t)ids[1]>=o.mesh.vertices.size() || (size_t)ids[2]>=o.mesh.vertices.size()) continue;
            if(LayoutTriangle(ray,SceneTransform(o,o.mesh.vertices[ids[0]]),SceneTransform(o,o.mesh.vertices[ids[1]]),
                              SceneTransform(o,o.mesh.vertices[ids[2]]),distance)) hit=(int)n;
        }
    }
    return hit;
}
