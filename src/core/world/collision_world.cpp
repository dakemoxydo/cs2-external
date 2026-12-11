#include "collision_world.h"
#include "vector_math.h"
#include <array>
#include <stdexcept>

namespace Core::World {
namespace {
Vec ClosestOnTriangle(Vec p, Vec a, Vec b, Vec c) {
  const auto ab=Sub(b,a),ac=Sub(c,a),ap=Sub(p,a);
  const float d1=Dot(ab,ap),d2=Dot(ac,ap);
  if (d1<=0&&d2<=0) return a;
  const auto bp=Sub(p,b); const float d3=Dot(ab,bp),d4=Dot(ac,bp);
  if (d3>=0&&d4<=d3) return b;
  const float vc=d1*d4-d3*d2;
  if (vc<=0&&d1>=0&&d3<=0) return Add(a,Mul(ab,d1/(d1-d3)));
  const auto cp=Sub(p,c); const float d5=Dot(ab,cp),d6=Dot(ac,cp);
  if (d6>=0&&d5<=d6) return c;
  const float vb=d5*d2-d1*d6;
  if (vb<=0&&d2>=0&&d6<=0) return Add(a,Mul(ac,d2/(d2-d6)));
  const float va=d3*d6-d5*d4;
  if (va<=0&&d4-d3>=0&&d5-d6>=0) return Add(b,Mul(Sub(c,b),(d4-d3)/((d4-d3)+(d5-d6))));
  const float inv=1/(va+vb+vc);
  return Add(a,Add(Mul(ab,vb*inv),Mul(ac,vc*inv)));
}
bool InTriangle(Vec p,Vec a,Vec b,Vec c,Vec n) {
  return Dot(Cross(Sub(b,a),Sub(p,a)),n)>=-1e-4f &&
         Dot(Cross(Sub(c,b),Sub(p,b)),n)>=-1e-4f &&
         Dot(Cross(Sub(a,c),Sub(p,c)),n)>=-1e-4f;
}
bool IntersectsBounds(Vec start,Vec delta,Vec min,Vec max,float radius,float limit) {
  float lo=0,hi=limit;
  for (int axis=0;axis<3;++axis) {
    const float s=Axis(start,axis),d=Axis(delta,axis),a=Axis(min,axis)-radius,b=Axis(max,axis)+radius;
    if (std::abs(d)<1e-8f) { if (s<a||s>b) return false; continue; }
    float t0=(a-s)/d,t1=(b-s)/d; if (t0>t1) std::swap(t0,t1);
    lo=std::max(lo,t0); hi=std::min(hi,t1); if (lo>hi) return false;
  }
  return true;
}
void SweepTriangle(Vec s,Vec d,float radius,Vec a,Vec b,Vec c,SweepHit &best) {
  const auto face=Unit(Cross(Sub(b,a),Sub(c,a)));
  const auto consider=[&](float t,Vec normal) {
    if (t<0 || t>best.fraction || !std::isfinite(t) || Dot(d,normal)>=-1e-6f) return;
    best={true,t,Add(s,Mul(d,t)),normal};
  };
  const auto nearest=ClosestOnTriangle(s,a,b,c),offset=Sub(s,nearest);
  const float distance=Length(offset);
  if (distance<radius-1e-4f) {
    const auto normal=distance>1e-6f ? Mul(offset,1/distance) : (Dot(d,face)<0 ? face : Mul(face,-1));
    consider(0,normal);
  }
  const float plane=Dot(Sub(s,a),face),speed=Dot(d,face);
  if (std::abs(speed)>1e-8f) for (float sign:{-1.0f,1.0f}) {
    const float t=(sign*radius-plane)/speed;
    const auto p=Sub(Add(s,Mul(d,t)),Mul(face,sign*radius));
    if (t>=0 && t<=best.fraction && InTriangle(p,a,b,c,face)) consider(t,Mul(face,sign));
  }
  // Edges are finite cylinders; endpoint spheres cover their caps.
  const std::array<Vec,3> points{a,b,c};
  for (size_t i=0;i<points.size();++i) {
    const auto from=points[i],edge=Sub(points[(i+1)%3],from),relative=Sub(s,from);
    const float edgeSq=Dot(edge,edge);
    if (edgeSq>1e-10f) {
      const auto q=Sub(relative,Mul(edge,Dot(relative,edge)/edgeSq));
      const auto v=Sub(d,Mul(edge,Dot(d,edge)/edgeSq));
      const float aa=Dot(v,v),bb=Dot(q,v),cc=Dot(q,q)-radius*radius,disc=bb*bb-aa*cc;
      if (aa>1e-10f && disc>=0) {
        const float t=(-bb-std::sqrt(disc))/aa;
        const auto center=Add(s,Mul(d,t)); const float u=Dot(Sub(center,from),edge)/edgeSq;
        if (u>=0&&u<=1) consider(t,Unit(Sub(center,Add(from,Mul(edge,u)))));
      }
    }
    const float aa=Dot(d,d),bb=Dot(relative,d),cc=Dot(relative,relative)-radius*radius,disc=bb*bb-aa*cc;
    if (aa>1e-10f&&disc>=0) {
      const float t=(-bb-std::sqrt(disc))/aa;
      consider(t,Unit(Sub(Add(s,Mul(d,t)),from)));
    }
  }
}
}

bool CollisionWorld::Build(const MapGeometry &geometry,std::stop_token stop) {
  triangles_.clear(); nodes_.clear();
  if (geometry.vertices.size()%3 || geometry.indices.size()%3 || geometry.indices.empty()) return false;
  triangles_.reserve(geometry.indices.size()/3);
  for (size_t i=0;i<geometry.indices.size();i+=3) {
    if (stop.stop_requested()) { triangles_.clear(); return false; }
    Triangle tri{}; Vec *points[]{&tri.a,&tri.b,&tri.c};
    for (size_t j=0;j<3;++j) {
      const size_t index=geometry.indices[i+j];
      if (index>=geometry.vertices.size()/3) { triangles_.clear(); return false; }
      *points[j]={geometry.vertices[index*3],geometry.vertices[index*3+1],geometry.vertices[index*3+2]};
      if (!Finite(*points[j])) { triangles_.clear(); return false; }
    }
    if (Length(Cross(Sub(tri.b,tri.a),Sub(tri.c,tri.a)))>1e-5f) triangles_.push_back(tri);
  }
  if (triangles_.empty()) return false;
  nodes_.reserve(triangles_.size()/2+1);
  try { BuildNode(0,static_cast<uint32_t>(triangles_.size()),stop); }
  catch (...) { triangles_.clear(); nodes_.clear(); return false; }
  return true;
}
uint32_t CollisionWorld::BuildNode(uint32_t first,uint32_t count,std::stop_token stop) {
  if (stop.stop_requested()) throw std::runtime_error("Map build cancelled");
  Node node; node.min={1e30f,1e30f,1e30f}; node.max={-1e30f,-1e30f,-1e30f};
  node.first=first; node.count=count;
  for (uint32_t i=first;i<first+count;++i) {
    const auto &t=triangles_[i]; node.min=Min(node.min,Min(t.a,Min(t.b,t.c))); node.max=Max(node.max,Max(t.a,Max(t.b,t.c)));
  }
  const auto index=static_cast<uint32_t>(nodes_.size()); nodes_.push_back(node);
  if (count<=8) return index;
  const auto span=Sub(node.max,node.min); const int axis=span.x>=span.y&&span.x>=span.z ? 0 : span.y>=span.z ? 1 : 2;
  const uint32_t half=count/2;
  std::nth_element(triangles_.begin()+first,triangles_.begin()+first+half,triangles_.begin()+first+count,
      [axis](const Triangle &a,const Triangle &b) { return Axis(Add(a.a,Add(a.b,a.c)),axis)<Axis(Add(b.a,Add(b.b,b.c)),axis); });
  const auto left=BuildNode(first,half,stop),right=BuildNode(first+half,count-half,stop);
  nodes_[index].count=0; nodes_[index].left=left; nodes_[index].right=right; return index;
}
SweepHit CollisionWorld::Raycast(Vec start,Vec end) const {
  SweepHit best; best.position=end;
  if (nodes_.empty()||!Finite(start)||!Finite(end)) return best;
  if (std::max({std::abs(start.x),std::abs(start.y),std::abs(start.z),std::abs(end.x),std::abs(end.y),std::abs(end.z)})>1e8f) return best;
  const auto delta=Sub(end,start);
  if (!Finite(delta)||Length(delta)<1e-6f) return best;
  std::array<uint32_t,64> stack{}; size_t size=1;
  while (size) {
    const auto &node=nodes_[stack[--size]];
    if (!IntersectsBounds(start,delta,node.min,node.max,0,best.fraction)) continue;
    if (!node.count) { stack[size++]=node.left; stack[size++]=node.right; continue; }
    for (uint32_t i=node.first;i<node.first+node.count;++i) {
      const auto &t=triangles_[i];
      const auto edge1=Sub(t.b,t.a),edge2=Sub(t.c,t.a),p=Cross(delta,edge2);
      const double determinant=Dot(edge1,p);
      if (std::abs(determinant)<1e-9) continue;
      const double inverse=1/determinant;
      const auto relative=Sub(start,t.a);
      const double u=Dot(relative,p)*inverse;
      if (u < -1e-6 || u>1.000001) continue;
      const auto q=Cross(relative,edge1);
      const double v=Dot(delta,q)*inverse;
      if (v < -1e-6 || u+v>1.000001) continue;
      const double fraction=Dot(edge2,q)*inverse;
      // Ignore the ray's own starting surface, but include a contact at its end.
      if (fraction<=1e-6 || fraction>best.fraction) continue;
      auto normal=Unit(Cross(edge1,edge2));
      if (Dot(normal,delta)>0) normal=Mul(normal,-1);
      best={true,static_cast<float>(fraction),Add(start,Mul(delta,static_cast<float>(fraction))),normal};
    }
  }
  return best;
}
SweepHit CollisionWorld::SweepSphere(Vec start,Vec end,float radius) const {
  SweepHit best; best.position=end;
  if (nodes_.empty() || !Finite(start) || !Finite(end) || !std::isfinite(radius) || radius<=0 || radius>32) return best;
  const auto delta=Sub(end,start);
  if (Length(delta)<1e-8f) return best;
  std::array<uint32_t,64> stack{}; size_t size=1;
  while (size) {
    const auto &node=nodes_[stack[--size]];
    if (!IntersectsBounds(start,delta,node.min,node.max,radius,best.fraction)) continue;
    if (node.count) for (uint32_t i=node.first;i<node.first+node.count;++i) {
      const auto &t=triangles_[i]; SweepTriangle(start,delta,radius,t.a,t.b,t.c,best);
    } else { stack[size++]=node.left; stack[size++]=node.right; }
  }
  return best;
}
} // namespace Core::World
