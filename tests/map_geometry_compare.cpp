#include "core/world/map_geometry.h"
#include <cstring>
#include <filesystem>
#include <iostream>
#include <stdexcept>

int main(int argc,char **argv) try {
  if (argc!=3) throw std::runtime_error("Expected original and packed directories");
  size_t maps=0;
  for (const auto &entry:std::filesystem::directory_iterator(argv[1])) {
    if (entry.path().extension()!=".glb") continue;
    for (const auto purpose:{Core::World::GeometryPurpose::Visibility,Core::World::GeometryPurpose::Grenades}) {
      Core::World::MapGeometry before,after;std::string error;
      if (!Core::World::LoadPhysicsGlb(entry.path(),purpose,before,error)) throw std::runtime_error("Original: "+error);
      if (!Core::World::LoadPhysicsGlb(std::filesystem::path(argv[2])/entry.path().filename(),purpose,after,error))
        throw std::runtime_error("Packed: "+error);
      if (before.vertices.size()!=after.vertices.size() || before.indices!=after.indices ||
          std::memcmp(before.vertices.data(),after.vertices.data(),before.vertices.size()*sizeof(float))!=0 ||
          std::memcmp(&before.boundsMin,&after.boundsMin,sizeof(before.boundsMin))!=0 ||
          std::memcmp(&before.boundsMax,&after.boundsMax,sizeof(before.boundsMax))!=0)
        throw std::runtime_error("Geometry differs: "+entry.path().filename().string());
    }
    ++maps;std::cout<<entry.path().filename().string()<<": both geometry purposes identical\n"<<std::flush;
  }
  if (!maps) throw std::runtime_error("No original maps");
  std::cout<<maps<<" maps compared using the production loader\n";return 0;
} catch (const std::exception &error) { std::cerr<<error.what()<<'\n';return 1; }
