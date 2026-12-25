#include "car_shifter.h"
#include "gear_shifter.h"
#include "render_snapshot.h"
#include "../diagnostics/log.h"
#include <DirectXMath.h>
#include <windows.h>
#include <atomic>
#include <cstring>

namespace BLVR {
namespace {
using namespace DirectX;
// The Deuce's own rig and mesh: the lever turns about its joint, and the knob
// is the ball at its tip. Metres in the car's bind space, +y up and +z ahead.
constexpr XMFLOAT3 Pivot{0,.502f,-.813f},Knob{-.023f,1.447f,-.404f};
constexpr uint64_t FreshMilliseconds=200;

GearShifter shifter;
float* editedBone=nullptr;
float savedBone[12];
uint64_t lastTick=0;
std::atomic<uint64_t> publishedTick{0};
std::atomic<bool> nitro{false},rightHandBusy{false};

int ShifterJoint(const uint8_t* skeletonResource) {
    static const uint8_t* resource=nullptr;
    static int joint=-1;
    if(skeletonResource==resource)return joint;
    joint=-1;
    const unsigned count=Read<unsigned>(skeletonResource,0x14);
    const auto* names=Read<const char*>(skeletonResource,8);
    const auto* identifiers=Read<const uint32_t*>(skeletonResource,0x18);
    if(names&&identifiers)for(unsigned i=0;i<count&&i<512&&joint<0;++i)
        if(std::strcmp(names+(identifiers[i*2]&0xffff),"Shifter")==0)joint=static_cast<int>(i);
    resource=skeletonResource;
    Log("Car shifter: joint=%d of %u",joint,count);
    return joint;
}
// How far a point has swung back around the pivot, in the lever's own plane.
float SwungBack(FXMVECTOR point) {
    const auto lean=[](float y,float z){return std::atan2(z-Pivot.z,y-Pivot.y);};
    return lean(Knob.y,Knob.z)-lean(XMVectorGetY(point),XMVectorGetZ(point));
}
}

ShifterGrip CarShifter_Begin(void* scene,void* car,const ShifterHand (&hands)[2],bool nitroButton) {
    CarShifter_End();
    ShifterGrip grip;
    if(!scene||!car)return grip;
    __try {
        const uintptr_t base=reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr));
        const auto* mesh=Read<uint8_t*>(car,0x38);
        const auto* skeleton=Read<uint8_t*>(car,0x24);
        if(!mesh||!skeleton||Read<uintptr_t>(mesh,0)!=base+0xa9796c||Read<uintptr_t>(skeleton,0)!=base+0xaf8b00)return grip;
        const auto* animation=Read<uint8_t*>(skeleton,0x24);
        const auto* resource=animation?Read<const uint8_t*>(animation,4):nullptr;
        const int joint=resource?ShifterJoint(resource):-1;
        const auto* snapshot=joint<0?nullptr:FindSnapshot(static_cast<uint8_t*>(scene),mesh,base);
        const auto* palette=snapshot?Read<const uint8_t*>(snapshot,0x134):nullptr;
        if(!palette||!Read<float*>(palette,0)||joint>=Read<uint16_t>(palette,4))return grip;
        float* bone=Read<float*>(palette,0)+joint*12;

        const XMMATRIX skin=XMLoadFloat3x4(reinterpret_cast<const XMFLOAT3X4*>(bone));
        const XMMATRIX bindToWorld=skin*XMLoadFloat4x4(reinterpret_cast<const XMFLOAT4X4*>(snapshot+0x70));
        XMVECTOR determinant;const XMMATRIX worldToBind=XMMatrixInverse(&determinant,bindToWorld);
        if(!(std::fabs(XMVectorGetX(determinant))>1e-6f))return grip;

        const XMMATRIX resting=XMMatrixRotationX(-shifter.angle());
        const XMVECTOR pivot=XMLoadFloat3(&Pivot),knob=XMLoadFloat3(&Knob);
        const XMVECTOR reachable=pivot+XMVector3TransformNormal(knob-pivot,resting);
        GearShifter::Hand reach[2];
        for(int k=0;k<2;++k)if(hands[k].tracked) {
            const XMVECTOR palm=XMVector3TransformCoord(XMVectorSet(hands[k].palm[0],hands[k].palm[1],hands[k].palm[2],1),worldToBind);
            reach[k]={hands[k].closed,XMVectorGetX(XMVector3Length(palm-reachable)),SwungBack(palm)};
        }
        const uint64_t now=GetTickCount64();
        shifter.update(reach,nitroButton,(std::min)(.1f,(now-lastTick)*.001f));
        lastTick=now;

        const XMMATRIX swing=XMMatrixTranslationFromVector(-pivot)*XMMatrixRotationX(-shifter.angle())*XMMatrixTranslationFromVector(pivot);
        std::memcpy(savedBone,bone,sizeof(savedBone));
        XMStoreFloat3x4(reinterpret_cast<XMFLOAT3X4*>(bone),swing*skin);
        editedBone=bone;
        grip.hand=shifter.holder();
        XMStoreFloat3(reinterpret_cast<XMFLOAT3*>(grip.knob),XMVector3TransformCoord(knob,swing*bindToWorld));
        nitro=shifter.engaged();rightHandBusy=grip.hand==1;publishedTick=now;
    } __except(EXCEPTION_EXECUTE_HANDLER) {CarShifter_End();return {};}
    return grip;
}
void CarShifter_End() {
    if(!editedBone)return;
    __try {std::memcpy(editedBone,savedBone,sizeof(savedBone));} __except(EXCEPTION_EXECUTE_HANDLER) {}
    editedBone=nullptr;
}
ShifterInput CarShifter_Input() {
    if(GetTickCount64()-publishedTick>FreshMilliseconds)return {};
    return {nitro,rightHandBusy};
}
}
