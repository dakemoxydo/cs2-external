#include "core/game/local_geometry.h"
#include "core/sdk/entity_classes.h"
#include "core/sdk/offset_parser.h"
#include "core/math/math.h"
#include <cstring>
#include <fstream>
#include <iostream>
#include <iterator>
#include <limits>
#include <stdexcept>

namespace {
constexpr uintptr_t pawn=0x20000;
SDK::Vector3 origin{100,200,300},view{0,0,64};
bool failOffset=false,failOrigin=false;
void Require(bool condition,const char *message) { if(!condition)throw std::runtime_error(message); }
}
namespace Core {
// Test address space only: this suite never opens or reads another process.
NTSTATUS Process::NtRead(void *address,void *buffer,size_t size) {
  const auto p=reinterpret_cast<uintptr_t>(address);
  if(size!=sizeof(SDK::Vector3))return -1;
  if(p==pawn+0x100&&!failOrigin) {std::memcpy(buffer,&origin,size);return 0;}
  if(p==pawn+0x200&&!failOffset) {std::memcpy(buffer,&view,size);return 0;}
  return -1;
}
}
int main(int argc,char **argv)try {
  SDK::OffsetParser parser;SDK::OffsetFileLoader::FileResult files;
  files.offsetsJson=R"({"client.dll":{"dwEntityList":4096,"dwLocalPlayerPawn":8192,"dwViewMatrix":12288}})";
  // Real class ownership, synthetic values. The previous fixture incorrectly
  // declared the inherited field on C_CSPlayerPawn and masked this regression.
  files.clientJson=R"({"client.dll":{"classes":{
    "C_BaseModelEntity":{"fields":{"m_vecViewOffset":512}},
    "C_BasePlayerPawn":{"fields":{"m_vOldOrigin":256}}
  }}})";
  auto offsets=parser.Parse(files);
  Require(offsets.m_vecViewOffset==0x200,"Inherited C_BaseModelEntity view offset missing");
  SDK::CPlayerPawn player(pawn,&offsets);
  auto eye=player.GetCameraPos();
  Require(eye&&eye->x==100&&eye->y==200&&eye->z==364,"Standing camera not at eyes");
  view.z=46;eye=player.GetCameraPos();Require(eye&&eye->z==346,"Crouched camera used standing height");
  failOffset=true;Require(!player.GetCameraPos(),"Failed offset read became feet");failOffset=false;
  failOrigin=true;Require(!player.GetCameraPos(),"Failed origin read became a valid camera");failOrigin=false;
  view={};Require(!player.GetCameraPos(),"Zero offset became a valid camera");
  view={0,0,std::numeric_limits<float>::quiet_NaN()};Require(!player.GetCameraPos(),"Nonfinite offset accepted");
  offsets.m_vecViewOffset=0;Require(!player.GetCameraPos(),"Missing schema offset became feet");
  files={};files.offsetsHpp="#define client_dwEntityList 0x1000\n";
  files.clientHpp="#define C_BaseModelEntity_m_vecViewOffset 0x200\n";
  Require(parser.Parse(files).m_vecViewOffset==0x200,"C_BaseModelEntity header field missing");
  // Geometric reproduction: using feet makes a level target demand a large
  // upward pitch; the captured eye position makes that correction exactly zero.
  const auto camera=Core::ComposeEyePosition({0,0,0},{0,0,64});Require(camera.has_value(),"Reference camera invalid");
  const auto correct=Core::Math::CalcAngle(*camera,{1000,0,64});
  const auto broken=Core::Math::CalcAngle({0,0,0},{1000,0,64});
  Require(std::abs(correct.x)<0.001f&&broken.x < -3.0f,"Eye/feet aiming regression not reproduced");
  if(argc==3) {
    std::ifstream a(argv[1]),b(argv[2]);Require(a.good()&&b.good(),"Cached schema unavailable");
    files={};files.offsetsJson=std::string(std::istreambuf_iterator<char>(a),{});
    files.clientJson=std::string(std::istreambuf_iterator<char>(b),{});
    const auto parsed=parser.Parse(files);
    const auto json=nlohmann::json::parse(files.clientJson);
    const auto expected=json.at("client.dll").at("classes").at("C_BaseModelEntity").at("fields").at("m_vecViewOffset").get<ptrdiff_t>();
    Require(parsed.m_vecViewOffset==expected&&expected>0,"Actual cached schema lost its eye offset");
    std::cout<<"Observed cached C_BaseModelEntity::m_vecViewOffset = 0x"<<std::hex<<expected<<std::dec<<'\n';
  }
  std::cout<<"Local geometry: inherited schema, standing/crouch eyes, failed/missing reads and above-target pitch regression passed\n";
  return 0;
}catch(const std::exception &e){std::cerr<<e.what()<<'\n';return 1;}
