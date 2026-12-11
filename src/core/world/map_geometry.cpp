#include "map_geometry.h"
#include "vector_math.h"
#include <array>
#include <cstring>
#include <fstream>
#include <limits>
#include <nlohmann/json.hpp>
#include <stdexcept>
#include <windows.h>

namespace Core::World {
namespace {
using Json = nlohmann::json;
constexpr size_t kMaxBytes = 512u*1024u*1024u;
struct Accessor { size_t offset, stride, count, component; std::string type; };
size_t Number(const Json &object, const char *key, size_t fallback=0) {
  if (!object.contains(key)) return fallback;
  const auto &v=object.at(key);
  if (!v.is_number_unsigned() && !(v.is_number_integer() && v.get<int64_t>()>=0))
    throw std::runtime_error("Invalid nonnegative GLB field");
  return v.get<size_t>();
}
template<class T> T Read(const std::vector<uint8_t> &data, size_t offset) {
  if (offset>data.size() || sizeof(T)>data.size()-offset) throw std::runtime_error("Truncated GLB");
  T value{}; std::memcpy(&value,data.data()+offset,sizeof(T)); return value;
}
bool SkipMesh(std::string name, GeometryPurpose purpose) {
  for (auto &ch:name) if (ch>='A'&&ch<='Z') ch=static_cast<char>(ch-'A'+'a');
  if (name.find("clip")==std::string::npos) return false;
  // Projectile blockers are intentionally retained, unlike visual occluders.
  return purpose==GeometryPurpose::Visibility || name.find("grenadeclip")==std::string::npos;
}
}

bool LoadPhysicsGlb(const std::filesystem::path &path, GeometryPurpose purpose,
                    MapGeometry &output, std::string &error) {
  output={}; error.clear();
  try {
    std::ifstream file(path,std::ios::binary|std::ios::ate);
    if (!file) throw std::runtime_error("Cannot open map geometry");
    const auto size=file.tellg();
    if (size<28 || size>static_cast<std::streamoff>(kMaxBytes)) throw std::runtime_error("Invalid map size");
    std::vector<uint8_t> bytes(static_cast<size_t>(size));
    file.seekg(0); file.read(reinterpret_cast<char*>(bytes.data()),size);
    if (!file || Read<uint32_t>(bytes,0)!=0x46546c67 || Read<uint32_t>(bytes,4)!=2 ||
        Read<uint32_t>(bytes,8)!=bytes.size()) throw std::runtime_error("Invalid GLB v2 header");
    const size_t jsonSize=Read<uint32_t>(bytes,12);
    if (Read<uint32_t>(bytes,16)!=0x4e4f534a || jsonSize>bytes.size()-20 || jsonSize%4)
      throw std::runtime_error("Invalid JSON chunk");
    const size_t binHeader=20+jsonSize;
    const size_t binSize=Read<uint32_t>(bytes,binHeader);
    if (Read<uint32_t>(bytes,binHeader+4)!=0x004e4942 || binHeader+8>bytes.size() ||
        binSize>bytes.size()-binHeader-8) throw std::runtime_error("Invalid BIN chunk");
    const size_t binStart=binHeader+8;
    const auto gltf=Json::parse(bytes.begin()+20,bytes.begin()+binHeader);
    if (gltf.at("asset").at("version")!="2.0" || gltf.at("buffers").size()!=1 ||
        gltf.at("buffers")[0].contains("uri") || Number(gltf.at("buffers")[0],"byteLength")>binSize)
      throw std::runtime_error("Unsupported GLB buffer");
    const auto &views=gltf.at("bufferViews");
    std::vector<Accessor> accessors;
    for (const auto &a:gltf.at("accessors")) {
      if (a.contains("sparse") || a.value("normalized",false)) throw std::runtime_error("Unsupported map accessor");
      const auto &v=views.at(Number(a,"bufferView",SIZE_MAX));
      const size_t component=Number(a,"componentType");
      const size_t width=component==5121 ? 1 : component==5123 ? 2 :
                         (component==5125 || component==5126) ? 4 : 0;
      const auto type=a.at("type").get<std::string>();
      const size_t count=Number(a,"count"), viewStart=Number(v,"byteOffset"), viewSize=Number(v,"byteLength");
      const size_t components=type=="SCALAR" ? 1 : type=="VEC2" ? 2 : type=="VEC3" ? 3 :
                              type=="VEC4" ? 4 : type=="MAT4" ? 16 : 0;
      const size_t offset=Number(a,"byteOffset"), element=width*components;
      const size_t stride=Number(v,"byteStride",element);
      if (!element || !count || Number(v,"buffer")!=0 || viewStart>binSize || viewSize>binSize-viewStart ||
          offset>viewSize || element>viewSize-offset || stride<element ||
          count-1>(viewSize-offset-element)/stride) throw std::runtime_error("Map accessor out of bounds");
      accessors.push_back({binStart+viewStart+offset,stride,count,component,type});
    }
    MapGeometry candidate;
    for (const auto &mesh:gltf.at("meshes")) {
      if (SkipMesh(mesh.value("name",std::string{}),purpose)) continue;
      for (const auto &p:mesh.at("primitives")) {
        if (Number(p,"mode",4)!=4 || !p.contains("attributes") || !p["attributes"].contains("POSITION")) continue;
        const auto &pos=accessors.at(Number(p["attributes"],"POSITION",SIZE_MAX));
        if (pos.type!="VEC3" || pos.component!=5126) throw std::runtime_error("Invalid map positions");
        const size_t base=candidate.vertices.size()/3;
        constexpr size_t kMaxVertices=16u*1024u*1024u;
        if (pos.count>kMaxVertices-base) throw std::runtime_error("Too many map vertices");
        for (size_t i=0;i<pos.count;++i) {
          const auto v=Read<Vec>(bytes,pos.offset+i*pos.stride);
          if (!Finite(v) || std::max({std::abs(v.x),std::abs(v.y),std::abs(v.z)})>1e7f)
            throw std::runtime_error("Nonfinite or unbounded map position");
          candidate.vertices.insert(candidate.vertices.end(),{v.x,v.y,v.z});
        }
        const auto emit=[&](size_t index) {
          if (index>=pos.count || candidate.indices.size()>=48u*1024u*1024u)
            throw std::runtime_error("Map index out of bounds");
          candidate.indices.push_back(static_cast<uint32_t>(base+index));
        };
        if (p.contains("indices")) {
          const auto &idx=accessors.at(Number(p,"indices",SIZE_MAX));
          if (idx.type!="SCALAR" || idx.component==5126 || idx.count%3) throw std::runtime_error("Invalid triangle indices");
          for (size_t i=0;i<idx.count;++i) {
            const auto o=idx.offset+i*idx.stride;
            emit(idx.component==5121 ? Read<uint8_t>(bytes,o) : idx.component==5123 ? Read<uint16_t>(bytes,o) : Read<uint32_t>(bytes,o));
          }
        } else {
          if (pos.count%3) throw std::runtime_error("Incomplete triangle");
          for (size_t i=0;i<pos.count;++i) emit(i);
        }
      }
    }
    if (candidate.indices.empty()) throw std::runtime_error("Map has no usable triangles");
    candidate.boundsMin={1e30f,1e30f,1e30f}; candidate.boundsMax={-1e30f,-1e30f,-1e30f};
    for (size_t i=0;i<candidate.vertices.size();i+=3) {
      const Vec p{candidate.vertices[i],candidate.vertices[i+1],candidate.vertices[i+2]};
      candidate.boundsMin=Min(candidate.boundsMin,p); candidate.boundsMax=Max(candidate.boundsMax,p);
    }
    output=std::move(candidate); return true;
  } catch (const std::exception &e) { error=e.what(); return false; }
}

std::filesystem::path FindMapAsset(const std::string &mapName) {
  if (mapName.empty() || mapName.size()>128 || !std::all_of(mapName.begin(),mapName.end(),[](unsigned char c) {
        return (c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9')||c=='_'; })) return {};
  wchar_t executable[32768]{};
  const auto length=GetModuleFileNameW(nullptr,executable,32768);
  if (!length || length>=32768) return {};
  auto root=std::filesystem::path(executable).parent_path();
  for (int i=0;i<6 && !root.empty();++i) {
    std::error_code ec;
    for (const auto &suffix:{"_physics.glb",".glb"}) {
      const auto path=root/"assets"/"maps"/(mapName+suffix);
      if (std::filesystem::is_regular_file(path,ec)) return path;
    }
    const auto parent=root.parent_path(); if (parent==root) break; root=parent;
  }
  return {};
}
} // namespace Core::World
