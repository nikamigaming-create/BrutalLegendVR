#include "first_person_geometry.h"
#include "player_view_rig.h"
#include "../diagnostics/log.h"
#include "../diagnostics/shader_dump.h"
#include <MinHook.h>
#include <wrl/client.h>
#include <vector>
#include <fstream>
#include <cstring>
#include <cstdint>
namespace BLVR { namespace {
using Microsoft::WRL::ComPtr;
#pragma pack(push,1)
struct RecordHeader {uint32_t vbBytes,ibBytes,topology;uint64_t vbHash,ibHash;uint32_t newVbBytes,newIbBytes,neckPalette;};
#pragma pack(pop)
static_assert(sizeof(RecordHeader)==40);
struct Record {RecordHeader header{};std::vector<uint8_t> vertices;std::vector<uint16_t> indices;};
std::vector<Record> records;
uint64_t skeletonSignature=0;
struct Cached {
 ComPtr<IDirect3DVertexBuffer9> sourceVb,replacementVb;
 ComPtr<IDirect3DIndexBuffer9> sourceIb,replacementIb;
 UINT offset=0,vertices=0,start=0,primitives=0;INT base=0;D3DPRIMITIVETYPE type{};
 bool matched=false;UINT outputVertices=0,outputPrimitives=0;
 UINT neckPalette=0xffffffffu;
};
std::vector<Cached> cache;
struct ShaderLayout {ComPtr<IDirect3DVertexShader9> shader;bool supported=false;};
std::vector<ShaderLayout> shaderLayouts;
bool NeckPaletteLayout(IDirect3DDevice9* device) {
 ComPtr<IDirect3DVertexShader9> shader;
 if(FAILED(device->GetVertexShader(&shader))||!shader)return false;
 for(const auto& entry:shaderLayouts)if(entry.shader.Get()==shader.Get())return entry.supported;
 UINT bytes=0;bool supported=false;
 if(SUCCEEDED(shader->GetFunction(nullptr,&bytes))&&bytes&&bytes<1024*1024) {
  std::vector<uint8_t> code(bytes);
  if(SUCCEEDED(shader->GetFunction(code.data(),&bytes))) {
   uint64_t hash=14695981039346656037ull;for(auto b:code)hash=(hash^b)*1099511628211ull;
   // Inspected retail colour, auxiliary and depth variants: 32 model-space
   // 3x4 skin matrices at c12..c107. Unknown shaders keep the safe fallback.
   supported=hash==0xe8f79118a225533dull||hash==0xe0285fb13aab37feull||hash==0x9e3d9c0b687d7bb2ull;
  }
 }
 if(shaderLayouts.size()<64)shaderLayouts.push_back({shader,supported});
 return supported;
}
thread_local bool ownedDraw=false;
using Render=uintptr_t(__thiscall*)(void*,void*,void*,void*);
Render originalRender=nullptr,originalDepth=nullptr;
using Auxiliary=uintptr_t(__thiscall*)(void*,void*,void*);
Auxiliary originalAuxiliary=nullptr;
uintptr_t __fastcall HookRender(void* snapshot,void*,void* renderer,void* scene,void* parameters) {
 const bool prior=ownedDraw;ownedDraw=PlayerViewRig_IsEditedSnapshot(snapshot);
 uintptr_t result=0;
 __try {result=originalRender(snapshot,renderer,scene,parameters);}
 __finally {ownedDraw=prior;}
 return result;
}
uintptr_t __fastcall HookDepth(void* snapshot,void*,void* renderer,void* scene,void* parameters) {
 const bool prior=ownedDraw;ownedDraw=PlayerViewRig_IsEditedSnapshot(snapshot);
 uintptr_t result=0;
 __try {result=originalDepth(snapshot,renderer,scene,parameters);}
 __finally {ownedDraw=prior;}
 return result;
}
uintptr_t __fastcall HookAuxiliary(void* snapshot,void*,void* renderer,void* parameters) {
 const bool prior=ownedDraw;ownedDraw=PlayerViewRig_IsEditedSnapshot(snapshot);
 uintptr_t result=0;
 __try {result=originalAuxiliary(snapshot,renderer,parameters);}
 __finally {ownedDraw=prior;}
 return result;
}
uint64_t Hash(const void* bytes,size_t count) {
 uint64_t h=14695981039346656037ull;const auto* p=static_cast<const uint8_t*>(bytes);
 for(size_t i=0;i<count;++i)h=(h^p[i])*1099511628211ull;
 return h;
}
bool Load() {
 wchar_t path[32768]{};if(!GetEnvironmentVariableW(L"BLVR_FIRST_PERSON_GEOMETRY",path,32768))return false;
 std::ifstream input(path,std::ios::binary);char magic[8]{};uint32_t count=0;
 input.read(magic,8);input.read(reinterpret_cast<char*>(&count),4);
 uint64_t signature=0;input.read(reinterpret_cast<char*>(&signature),8);
 if(!input||std::memcmp(magic,"BLVCAP03",8)||!count||count>256||!signature)return false;
 std::vector<Record> loaded;
 for(uint32_t i=0;i<count;++i) {
  Record r;input.read(reinterpret_cast<char*>(&r.header),sizeof(r.header));const auto& h=r.header;
  if(!input||!h.vbBytes||h.vbBytes>8*1024*1024||h.vbBytes%48||!h.ibBytes||h.ibBytes>2*1024*1024||h.ibBytes%2||
    (h.topology!=2&&h.topology!=3)||h.newVbBytes>8*1024*1024||h.newVbBytes%48||h.newIbBytes>2*1024*1024||h.newIbBytes%6||
    (h.neckPalette!=0xffffffffu&&h.neckPalette>=32))return false;
  r.vertices.resize(h.newVbBytes);r.indices.resize(h.newIbBytes/2);
  if(h.newVbBytes)input.read(reinterpret_cast<char*>(r.vertices.data()),h.newVbBytes);
  if(h.newIbBytes)input.read(reinterpret_cast<char*>(r.indices.data()),h.newIbBytes);
  if(!input)return false;
  for(auto index:r.indices)if(index>=(h.newVbBytes?h.newVbBytes:h.vbBytes)/48)return false;
  loaded.push_back(std::move(r));
 }
 if(input.peek()!=std::ifstream::traits_type::eof())return false;
 records=std::move(loaded);skeletonSignature=signature;return true;
}
}
bool FirstPersonGeometry_Init() {
 if(!Load())return false;
 const auto base=reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr));
 // The same edited snapshot is used in colour, depth and auxiliary passes.
 // Replacing colour alone leaves the old silhouette in the depth buffer.
 const uint8_t colour[]{0x55,0x8b,0xec,0x51,0x57,0x8b,0xf9,0x8b,0x87,0xc8,0,0,0};
 const uint8_t depth[]{0x55,0x8b,0xec,0x8b,0xc1,0x8b,0x88,0xc8,0,0,0};
 const uint8_t auxiliary[]{0x55,0x8b,0xec,0x83,0xe4,0xf8,0x83,0xec,0x24};
 struct Site {uintptr_t rva;const uint8_t* bytes;size_t size;void* hook;void** original;};
 const Site sites[]{
  {0x333e80,colour,sizeof(colour),reinterpret_cast<void*>(&HookRender),reinterpret_cast<void**>(&originalRender)},
  {0x333f30,depth,sizeof(depth),reinterpret_cast<void*>(&HookDepth),reinterpret_cast<void**>(&originalDepth)},
  {0x333f70,auxiliary,sizeof(auxiliary),reinterpret_cast<void*>(&HookAuxiliary),reinterpret_cast<void**>(&originalAuxiliary)}};
 for(const auto& site:sites)if(std::memcmp(reinterpret_cast<void*>(base+site.rva),site.bytes,site.size)) {records.clear();return false;}
 unsigned created=0,enabled=0;
 for(const auto& site:sites) {
  auto* target=reinterpret_cast<void*>(base+site.rva);
  if(MH_CreateHook(target,site.hook,site.original)!=MH_OK)break;
  ++created;
  if(MH_EnableHook(target)!=MH_OK)break;
  ++enabled;
 }
 if(enabled!=3||!originalRender||!originalDepth||!originalAuxiliary) {
  for(unsigned i=0;i<created;++i) {auto* target=reinterpret_cast<void*>(base+sites[i].rva);MH_DisableHook(target);MH_RemoveHook(target);}
  records.clear();return false;
 }
 PlayerViewRig_SetNeckGeometrySignature(skeletonSignature);
 Log("First-person geometry: %u owned mesh records, exact player snapshot scope",unsigned(records.size()));return true;
}
void FirstPersonGeometry_Reset() {cache.clear();shaderLayouts.clear();}
bool FirstPersonGeometry_Draw(IDirect3DDevice9* device,D3DPRIMITIVETYPE type,INT base,UINT minimum,UINT vertices,UINT start,UINT primitives,NativeIndexedDraw draw,HRESULT& result) {
 if(!ownedDraw||records.empty()||minimum||base<0||!vertices||vertices>65535||!primitives||primitives>100000||
    (type!=D3DPT_TRIANGLELIST&&type!=D3DPT_TRIANGLESTRIP))return false;
 ComPtr<IDirect3DVertexBuffer9> vb;ComPtr<IDirect3DIndexBuffer9> ib;UINT offset=0,stride=0;
 if(FAILED(device->GetStreamSource(0,&vb,&offset,&stride))||stride!=48||!vb||FAILED(device->GetIndices(&ib))||!ib)return false;
 Cached* found=nullptr;
 for(auto& c:cache)if(c.sourceVb.Get()==vb.Get()&&c.sourceIb.Get()==ib.Get()&&c.offset==offset&&c.base==base&&c.vertices==vertices&&c.start==start&&c.primitives==primitives&&c.type==type) {found=&c;break;}
 if(!found) {
  if(cache.size()>=128)return false;
  Cached c;c.sourceVb=vb;c.sourceIb=ib;c.offset=offset;c.base=base;c.vertices=vertices;c.start=start;c.primitives=primitives;c.type=type;
  D3DVERTEXBUFFER_DESC vd{};D3DINDEXBUFFER_DESC id{};vb->GetDesc(&vd);ib->GetDesc(&id);
  const UINT vbBytes=vertices*48,indexCount=type==D3DPT_TRIANGLELIST?primitives*3:primitives+2,ibBytes=indexCount*2;
  const uint64_t vbOffset=uint64_t(offset)+uint64_t(base)*48,ibOffset=uint64_t(start)*2;
  if(id.Format==D3DFMT_INDEX16&&!(vd.Usage&D3DUSAGE_DYNAMIC)&&vbOffset+vbBytes<=vd.Size&&ibOffset+ibBytes<=id.Size) {
   bool candidate=false;for(const auto& r:records)candidate|=r.header.vbBytes==vbBytes&&r.header.ibBytes==ibBytes&&r.header.topology==(type==D3DPT_TRIANGLELIST?2u:3u);
   void* v=nullptr;void* i=nullptr;
   if(candidate&&SUCCEEDED(vb->Lock(static_cast<UINT>(vbOffset),vbBytes,&v,D3DLOCK_READONLY))) {
    const uint64_t vh=Hash(v,vbBytes);vb->Unlock();
    if(SUCCEEDED(ib->Lock(static_cast<UINT>(ibOffset),ibBytes,&i,D3DLOCK_READONLY))) {
     const uint64_t ih=Hash(i,ibBytes);ib->Unlock();
     for(const auto& r:records)if(r.header.vbBytes==vbBytes&&r.header.ibBytes==ibBytes&&r.header.vbHash==vh&&r.header.ibHash==ih) {
      static bool declarationLogged=false;
      if(!declarationLogged) {
       ComPtr<IDirect3DVertexDeclaration9> declaration;
       if(SUCCEEDED(device->GetVertexDeclaration(&declaration))&&declaration) {
        D3DVERTEXELEMENT9 elements[MAXD3DDECLLENGTH+1]{};UINT count=MAXD3DDECLLENGTH+1;
        if(SUCCEEDED(declaration->GetDeclaration(elements,&count))) {
         for(UINT e=0;e<count&&e<MAXD3DDECLLENGTH;++e)
          Log("First-person vertex declaration: stream=%u offset=%u type=%u usage=%u index=%u",
           elements[e].Stream,elements[e].Offset,elements[e].Type,elements[e].Usage,elements[e].UsageIndex);
         declarationLogged=true;
        }
       }
      }
      c.matched=true;c.outputVertices=static_cast<UINT>(r.vertices.size()/48);c.outputPrimitives=static_cast<UINT>(r.indices.size()/3);
      c.neckPalette=r.header.neckPalette;
      if(!r.indices.empty()) {
       if(r.vertices.empty()||FAILED(device->CreateVertexBuffer(static_cast<UINT>(r.vertices.size()),D3DUSAGE_WRITEONLY,0,D3DPOOL_DEFAULT,&c.replacementVb,nullptr))||
         FAILED(device->CreateIndexBuffer(static_cast<UINT>(r.indices.size()*2),D3DUSAGE_WRITEONLY,D3DFMT_INDEX16,D3DPOOL_DEFAULT,&c.replacementIb,nullptr))) {c.matched=false;break;}
       if(FAILED(c.replacementVb->Lock(0,0,&v,0))) {c.matched=false;break;}
       std::memcpy(v,r.vertices.data(),r.vertices.size());c.replacementVb->Unlock();
       if(FAILED(c.replacementIb->Lock(0,0,&i,0))) {c.matched=false;break;}
       std::memcpy(i,r.indices.data(),r.indices.size()*2);c.replacementIb->Unlock();
      }
      Log("First-person geometry matched vertices=%u primitives=%u -> %u, closed collar=%d",vertices,primitives,c.outputPrimitives,!r.vertices.empty());break;
     }
    }
   }
  }
  cache.push_back(std::move(c));found=&cache.back();
 }
 if(!found->matched)return false;
 // Bounded, private inspection of the shaders actually bound to this owned
 // mesh. Other materials and actors never enter this diagnostic.
 static const bool inspect=[] {char path[MAX_PATH]{};return GetEnvironmentVariableA("BLVR_GEOMETRY_SHADER_DUMP_DIR",path,sizeof(path))!=0;}();
 if(inspect&&vertices==1785) {
  static IDirect3DVertexShader9* seen[8]{};static unsigned count=0;
  ComPtr<IDirect3DVertexShader9> vs;device->GetVertexShader(&vs);
  bool known=false;for(unsigned i=0;i<count;++i)known|=seen[i]==vs.Get();
  if(vs&&!known&&count<8) {
   seen[count++]=vs.Get();DumpShader(vs.Get(),"fp-vs","BLVR_GEOMETRY_SHADER_DUMP_DIR");
   ComPtr<IDirect3DPixelShader9> ps;device->GetPixelShader(&ps);
   DumpShader(ps.Get(),"fp-ps","BLVR_GEOMETRY_SHADER_DUMP_DIR");
  }
 }
 if(!found->outputPrimitives) {result=D3D_OK;return true;}
 float neck[12]{},savedNeck[12]{};
 const bool neckDraw=found->neckPalette!=0xffffffffu;
 const UINT neckRegister=12+3*found->neckPalette;
 if(neckDraw&&(!PlayerViewRig_ReadNeckSkin(skeletonSignature,neck)||!NeckPaletteLayout(device)||
    FAILED(device->GetVertexShaderConstantF(neckRegister,savedNeck,3))))return false;
 if(FAILED(device->SetStreamSource(0,found->replacementVb.Get(),0,48)))return false;
 if(FAILED(device->SetIndices(found->replacementIb.Get()))) {device->SetStreamSource(0,vb.Get(),offset,48);return false;}
 if(neckDraw&&FAILED(device->SetVertexShaderConstantF(neckRegister,neck,3))) {
  device->SetIndices(ib.Get());device->SetStreamSource(0,vb.Get(),offset,48);return false;
 }
 result=draw(device,D3DPT_TRIANGLELIST,0,0,found->outputVertices,0,found->outputPrimitives);
 if(neckDraw)device->SetVertexShaderConstantF(neckRegister,savedNeck,3);
 device->SetIndices(ib.Get());device->SetStreamSource(0,vb.Get(),offset,48);return true;
}
}
