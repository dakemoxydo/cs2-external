#pragma once
#include <filesystem>
#include <fstream>
#include <nlohmann/json.hpp>
#include <stdexcept>
#include <vector>

namespace TestSupport {
// synthetic: one triangle repeated in three clip groups; no game assets needed.
inline void WritePhysicsGlb(const std::filesystem::path &path,bool badIndex=false,bool badView=false) {
  using J=nlohmann::json;
  const std::vector<float> positions{0,0,0,10,0,0,0,10,0};
  const std::vector<uint16_t> indices{0,1,static_cast<uint16_t>(badIndex?3:2)};
  J j={{"asset",{{"version","2.0"}}},{"buffers",J::array({{{"byteLength",44}}})},
       {"bufferViews",J::array({{{"buffer",0},{"byteLength",badView?500:36}},{{"buffer",0},{"byteOffset",36},{"byteLength",6}}})},
       {"accessors",J::array({{{"bufferView",0},{"componentType",5126},{"count",3},{"type","VEC3"}},
                              {{"bufferView",1},{"componentType",5123},{"count",3},{"type","SCALAR"}}})}};
  j["meshes"]=J::array();
  for (const char *name:{"physics_group","physics_playerclip","physics_grenadeclip"})
    j["meshes"].push_back({{"name",name},{"primitives",J::array({{{"attributes",{{"POSITION",0}}},{"indices",1}}})}});
  auto json=j.dump();while(json.size()%4)json+=' ';
  std::ofstream file(path,std::ios::binary);
  const auto put=[&](uint32_t value){file.write(reinterpret_cast<const char*>(&value),4);};
  put(0x46546c67);put(2);put(static_cast<uint32_t>(28+json.size()+44));
  put(static_cast<uint32_t>(json.size()));put(0x4e4f534a);file.write(json.data(),json.size());
  put(44);put(0x004e4942);file.write(reinterpret_cast<const char*>(positions.data()),36);
  file.write(reinterpret_cast<const char*>(indices.data()),6);file.put(0);file.put(0);file.flush();
  if(!file)throw std::runtime_error("Cannot write synthetic physics fixture");
}
}
