#include "skin_image.h"
#include <vector>

namespace Features::Detail {
namespace {
constexpr uintptr_t kMaxAddress=0x00007FFFFFFFFFFF;
template <typename T> bool Read(SkinMemory &m, uintptr_t address, T &out) {
  return address >= 0x10000 && address <= kMaxAddress - sizeof(T) + 1 &&
      m.Read(address,&out,sizeof(out));
}
bool Range(const SkinImage &i, uint32_t rva, size_t size) {
  return size && rva < i.size && size <= i.size-rva;
}
bool Header(SkinMemory &m,uintptr_t base,IMAGE_NT_HEADERS64 &nt) {
  IMAGE_DOS_HEADER dos{};
  return Read(m,base,dos) && dos.e_magic==IMAGE_DOS_SIGNATURE &&
      dos.e_lfanew>=static_cast<LONG>(sizeof(dos)) && dos.e_lfanew<=0x100000 &&
      base<=kMaxAddress-0x100000-sizeof(nt) && Read(m,base+dos.e_lfanew,nt) &&
      nt.Signature==IMAGE_NT_SIGNATURE && nt.FileHeader.Machine==IMAGE_FILE_MACHINE_AMD64 &&
      nt.OptionalHeader.Magic==IMAGE_NT_OPTIONAL_HDR64_MAGIC &&
      nt.OptionalHeader.NumberOfRvaAndSizes>IMAGE_DIRECTORY_ENTRY_EXPORT;
}
}
bool ReadSkinImage(SkinMemory &m,uintptr_t base,SkinImage &out) {
  out={}; IMAGE_NT_HEADERS64 nt{};
  if (!Header(m,base,nt) || nt.OptionalHeader.SizeOfImage<4096 ||
      nt.OptionalHeader.SizeOfImage>0x10000000 ||
       base>kMaxAddress-nt.OptionalHeader.SizeOfImage) return false;
  out={base,nt.FileHeader.TimeDateStamp,nt.OptionalHeader.SizeOfImage}; return true;
}
uintptr_t FindSkinExport(SkinMemory &m,const SkinImage &i,std::string_view name) {
  if (name.empty() || name.size()>128) return 0;
  SkinImage current;
  IMAGE_NT_HEADERS64 nt{};
  if (!ReadSkinImage(m,i.base,current) || current.size!=i.size || current.stamp!=i.stamp || !Header(m,i.base,nt)) return 0;
  const auto dir=nt.OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_EXPORT];
  IMAGE_EXPORT_DIRECTORY exports{};
  if (!Range(i,dir.VirtualAddress,dir.Size) || dir.Size<sizeof(exports) ||
      !Read(m,i.base+dir.VirtualAddress,exports) || !exports.NumberOfNames ||
      exports.NumberOfNames>16384 || !exports.NumberOfFunctions || exports.NumberOfFunctions>16384 ||
      !Range(i,exports.AddressOfNames,exports.NumberOfNames*4ull) ||
      !Range(i,exports.AddressOfNameOrdinals,exports.NumberOfNames*2ull) ||
      !Range(i,exports.AddressOfFunctions,exports.NumberOfFunctions*4ull)) return 0;
  std::vector<uint32_t> names(exports.NumberOfNames),functions(exports.NumberOfFunctions);
  std::vector<uint16_t> ordinals(exports.NumberOfNames);
  if (!m.Read(i.base+exports.AddressOfNames,names.data(),names.size()*4) ||
      !m.Read(i.base+exports.AddressOfNameOrdinals,ordinals.data(),ordinals.size()*2) ||
      !m.Read(i.base+exports.AddressOfFunctions,functions.data(),functions.size()*4)) return 0;
  uintptr_t result=0;
  for (size_t n=0;n<names.size();++n) {
    bool match=true;
    for (size_t c=0;c<=name.size();++c) {
      char value=0;
      if (!Range(i,names[n],c+1) || !Read(m,i.base+names[n]+c,value)) return 0;
      if (value!=(c==name.size()?'\0':name[c])) { match=false;break; }
    }
    if (!match) continue;
    if (ordinals[n]>=functions.size()) return 0;
    const auto rva=functions[ordinals[n]];
    if (!Range(i,rva,1) || (rva>=dir.VirtualAddress && rva-dir.VirtualAddress<dir.Size) || result) return 0;
    result=i.base+rva;
  }
  return result;
}
} // namespace Features::Detail
