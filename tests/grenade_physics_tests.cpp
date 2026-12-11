#include "core/world/map_geometry.h"
#include "core/world/collision_world.h"
#include "core/world/vector_math.h"
#include "features/grenades/prediction.h"
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <limits>
#include <nlohmann/json.hpp>
#include <stdexcept>

using namespace Core::World;
using namespace Features::Grenade;
namespace {
void Require(bool condition,const char *message) { if (!condition) throw std::runtime_error(message); }
bool Close(float a,float b,float tolerance=0.01f) { return std::abs(a-b)<tolerance; }
MapGeometry Floor(float height=0) {
  return {{-10000,-10000,height,10000,-10000,height,10000,10000,height,-10000,10000,height},
          {0,1,2,0,2,3},{},{}};
}
void Put32(std::ofstream &file,uint32_t value) { file.write(reinterpret_cast<const char*>(&value),4); }
void WriteFixture(const std::filesystem::path &path,bool badIndex=false,bool badView=false) {
  using J=nlohmann::json;
  const std::vector<float> positions{0,0,0,10,0,0,0,10,0};
  const std::vector<uint16_t> indices{0,1,static_cast<uint16_t>(badIndex ? 3 : 2)};
  J j={{"asset",{{"version","2.0"}}},{"buffers",J::array({{{"byteLength",44}}})},
       {"bufferViews",J::array({{{"buffer",0},{"byteLength",badView ? 500 : 36}},{{"buffer",0},{"byteOffset",36},{"byteLength",6}}})},
       {"accessors",J::array({{{"bufferView",0},{"componentType",5126},{"count",3},{"type","VEC3"}},
                              {{"bufferView",1},{"componentType",5123},{"count",3},{"type","SCALAR"}}})}};
  j["meshes"]=J::array();
  for (const char *name:{"physics_group","physics_playerclip","physics_grenadeclip"})
    j["meshes"].push_back({{"name",name},{"primitives",J::array({{{"attributes",{{"POSITION",0}}},{"indices",1}}})}});
  auto json=j.dump(); while (json.size()%4) json+=' ';
  std::ofstream file(path,std::ios::binary);
  Put32(file,0x46546c67); Put32(file,2); Put32(file,static_cast<uint32_t>(28+json.size()+44));
  Put32(file,static_cast<uint32_t>(json.size())); Put32(file,0x4e4f534a); file.write(json.data(),json.size());
  Put32(file,44); Put32(file,0x004e4942);
  file.write(reinterpret_cast<const char*>(positions.data()),36);
  file.write(reinterpret_cast<const char*>(indices.data()),6); file.put(0); file.put(0);
}
}
int main(int argc,char **argv) try {
  if (argc==2) {
    size_t maps=0,total=0;
    for (const auto &entry:std::filesystem::directory_iterator(argv[1])) {
      if (entry.path().extension()!=".glb") continue;
      MapGeometry geometry; std::string error;
      Require(LoadPhysicsGlb(entry.path(),GeometryPurpose::Grenades,geometry,error),error.c_str());
      CollisionWorld world; const auto begin=std::chrono::steady_clock::now();
      Require(world.Build(geometry),"Real map BVH failed");
      const auto milliseconds=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-begin).count();
      std::cout<<entry.path().filename().string()<<": "<<world.TriangleCount()<<" triangles, BVH "<<milliseconds<<" ms\n";
      total+=world.TriangleCount(); ++maps;
    }
    Require(maps>0,"No map assets tested"); std::cout<<maps<<" maps, "<<total<<" triangles passed\n"; return 0;
  }
  CollisionWorld world; Require(world.Build(Floor()),"Floor build failed");
  auto hit=world.SweepSphere({0,0,10},{0,0,-10},2);
  Require(hit.hit&&Close(hit.fraction,0.4f)&&Close(hit.position.z,2)&&hit.normal.z>0.99f,"Sphere floor contact incorrect");
  hit=world.SweepSphere({0,0,-10},{0,0,10},2);
  Require(hit.hit&&Close(hit.position.z,-2)&&hit.normal.z<-.99f,"Two-sided contact failed");
  Require(!world.SweepSphere({0,0,1},{0,0,10},2).hit,"Separating initial overlap blocked movement");
  Require(world.SweepSphere({0,0,1},{0,0,-10},2).fraction==0,"Initial overlap not captured");
  const float nan=std::numeric_limits<float>::quiet_NaN();
  Require(!world.SweepSphere({nan,0,0},{0,0,0}).hit,"NaN sweep accepted");
  MapGeometry triangle{{0,0,0,10,0,0,0,10,0},{0,1,2},{},{}};
  Require(world.Build(triangle),"Triangle build failed");
  hit=world.SweepSphere({5,-1,10},{5,-1,-10},2);
  Require(hit.hit&&Close(hit.position.z,std::sqrt(3.0f)),"Edge capsule missed");
  hit=world.SweepSphere({-1,-1,10},{-1,-1,-10},2);
  Require(hit.hit&&Close(hit.position.z,std::sqrt(2.0f)),"Vertex sphere missed");
  Require(!world.SweepSphere({-3,-3,10},{-3,-3,-10},2).hit,"Sweep outside triangle falsely hit");
  triangle.indices[2]=99; Require(!world.Build(triangle)&&world.TriangleCount()==0,"Invalid geometry retained old world");
  std::stop_source cancelled; cancelled.request_stop(); Require(!world.Build(Floor(),cancelled.get_token()),"Cancelled BVH succeeded");
  Require(world.Build(Floor(-10000)),"Distant floor failed");
  Physics physics; physics.horizon=1;
  const auto free=Predict(Kind::HE,{0,0,100},{100,0,100},world,physics);
  Require(free.end==EndReason::Horizon&&Close(free.points.back().position.x,100)&&Close(free.points.back().position.z,40),"Analytic ballistic reference differs");
  Held held; held.kind=Kind::HE; held.valid=true; held.eye={0,0,64}; held.angles={0,0};
  const auto full=MakeLaunch(held,world,physics); held.strength=0;
  const auto weak=MakeLaunch(held,world,physics);
  Require(full.valid&&weak.valid&&Close(Length(full.velocity),675)&&Close(Length(weak.velocity),202.5f),"Throw strength mapping failed");
  held.strength=1; held.playerVelocity={80,0,0};
  const auto moving=MakeLaunch(held,world,physics);
  Require(Close(moving.velocity.x-full.velocity.x,100),"Player velocity inheritance failed");
  held.angles.x=nan; Require(!MakeLaunch(held,world,physics).valid,"Nonfinite throw accepted");
  physics.gravity=nan; Require(Predict(Kind::HE,{},{},world,physics).points.empty(),"Nonfinite physics accepted");
  physics={}; physics.horizon=5; Require(world.Build(Floor()),"Floor restore failed");
  const auto bounced=Predict(Kind::HE,{0,0,30},{100,0,-100},world,physics);
  Require(bounced.end==EndReason::Fuse&&Close(bounced.points.back().time,1.5f),"HE fuse lifetime failed");
  bool bounce=false; for(const auto &point:bounced.points) { bounce|=point.bounce; Require(point.position.z>=1.99f,"Trajectory tunneled through floor"); }
  Require(bounce,"Bounce was not recorded");
  const auto fire=Predict(Kind::Molotov,{0,0,30},{0,0,-100},world,physics);
  Require(fire.end==EndReason::Surface,"Fire grenade did not terminate on floor");
  const auto unknown=Predict(Kind::HE,{0,0,2000},{100,0,0},world,physics,0,false);
  Require(unknown.end==EndReason::Horizon&&Close(unknown.points.back().time,5),"Unknown projectile age fabricated fuse");
  const auto expired=Predict(Kind::HE,{0,0,30},{},world,physics,2,true);
  Require(expired.end==EndReason::Fuse&&expired.points.size()==1,"Expired fuse kept flying");
  const auto fixture=std::filesystem::current_path()/"grenade-geometry-fixture.glb";
  struct Cleanup { std::filesystem::path path; ~Cleanup(){std::error_code ec;std::filesystem::remove(path,ec);} } cleanup{fixture};
  MapGeometry geometry; std::string error;
  WriteFixture(fixture);
  Require(LoadPhysicsGlb(fixture,GeometryPurpose::Visibility,geometry,error)&&geometry.indices.size()==3,"Visibility clip filtering failed");
  Require(LoadPhysicsGlb(fixture,GeometryPurpose::Grenades,geometry,error)&&geometry.indices.size()==6,"Grenadeclip not retained");
  WriteFixture(fixture,true);
  Require(!LoadPhysicsGlb(fixture,GeometryPurpose::Grenades,geometry,error)&&geometry.vertices.empty(),"Cross-primitive invalid index accepted");
  WriteFixture(fixture,false,true); Require(!LoadPhysicsGlb(fixture,GeometryPurpose::Grenades,geometry,error),"Invalid buffer view accepted");
  { std::ofstream f(fixture); f<<"truncated"; }
  Require(!LoadPhysicsGlb(fixture,GeometryPurpose::Grenades,geometry,error),"Truncated GLB accepted");
  Require(FindMapAsset("../escape").empty(),"Unsafe map name accepted");
  std::cout<<"Synthetic grenade physics: analytic flight, sweeps, overlap, edges, vertices, bounces, fuses, invalid data and GLB validation passed\n";
  return 0;
} catch(const std::exception &e) { std::cerr<<e.what()<<'\n'; return 1; }
