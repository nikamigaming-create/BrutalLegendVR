#include "car_controls.h"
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
constexpr float KnobRadius=.05f;
constexpr XMFLOAT3 RimCentre{.320f,1.266f,-.470f},RimAxis{0,.402f,-.916f};
constexpr float RimRadius=.25f,RimThickness=.026f;
constexpr uint64_t FreshMilliseconds=200;

GearShifter shifter;
float* editedBone=nullptr;
float savedBone[12];
uint64_t lastTick=0;
std::atomic<uint64_t> publishedTick{0};
std::atomic<bool> nitro{false},rightHandBusy{false};

// The left hand's hold on the wheel. The point it took stays under it, so the
// hand rides round as the wheel turns, until the arm can no longer follow.
class RimHold {
public:
    static constexpr float Reach=.17f,Slip=.42f;
    CarHold update(const CarHand& hand,FXMMATRIX wheelToWorld) {
        const bool closing=hand.closed&&!closed_;
        closed_=hand.closed;
        if(!hand.tracked||!hand.closed){held_=false;return {};}
        const XMVECTOR palm=XMVectorSet(hand.palm[0],hand.palm[1],hand.palm[2],1);
        const XMVECTOR centre=XMLoadFloat3(&RimCentre),axis=XMLoadFloat3(&RimAxis);
        if(closing) {
            const XMVECTOR out=XMVector3TransformCoord(palm,XMMatrixInverse(nullptr,wheelToWorld))-centre;
            const XMVECTOR nearest=centre+XMVector3Normalize(out-axis*XMVector3Dot(out,axis))*RimRadius;
            held_=Distance(palm,XMVector3TransformCoord(nearest,wheelToWorld))<Reach;
            XMStoreFloat3(&taken_,nearest);
        }
        const XMVECTOR taken=XMLoadFloat3(&taken_),at=XMVector3TransformCoord(taken,wheelToWorld);
        held_=held_&&Distance(palm,at)<Slip;
        CarHold hold;hold.held=held_;hold.radius=RimThickness;
        XMStoreFloat3(reinterpret_cast<XMFLOAT3*>(hold.at),at);
        XMStoreFloat3(reinterpret_cast<XMFLOAT3*>(hold.along),XMVector3TransformNormal(XMVector3Cross(axis,taken-centre),wheelToWorld));
        return hold;
    }
private:
    static float Distance(FXMVECTOR a,FXMVECTOR b) {return XMVectorGetX(XMVector3Length(a-b));}
    bool closed_=false,held_=false;
    XMFLOAT3 taken_{};
};
RimHold rim;

struct CarJoints {int shifter=-1,wheel=-1;};
CarJoints FindJoints(const uint8_t* skeletonResource) {
    static const uint8_t* resource=nullptr;
    static CarJoints joints;
    if(skeletonResource==resource)return joints;
    joints={};
    const unsigned count=Read<unsigned>(skeletonResource,0x14);
    const auto* names=Read<const char*>(skeletonResource,8);
    const auto* identifiers=Read<const uint32_t*>(skeletonResource,0x18);
    if(names&&identifiers)for(unsigned i=0;i<count&&i<512;++i) {
        const char* name=names+(identifiers[i*2]&0xffff);
        if(std::strcmp(name,"Shifter")==0)joints.shifter=static_cast<int>(i);
        else if(std::strcmp(name,"SteeringWheel")==0)joints.wheel=static_cast<int>(i);
    }
    resource=skeletonResource;
    Log("Car controls: shifter joint=%d wheel joint=%d of %u",joints.shifter,joints.wheel,count);
    return joints;
}
// How far a point has swung back around the pivot, in the lever's own plane.
float SwungBack(FXMVECTOR point) {
    const auto lean=[](float y,float z){return std::atan2(z-Pivot.z,y-Pivot.y);};
    return lean(Knob.y,Knob.z)-lean(XMVectorGetY(point),XMVectorGetZ(point));
}
}

CarHolds CarControls_Begin(void* scene,void* car,const CarHand (&hands)[2],bool nitroButton) {
    CarControls_End();
    CarHolds holds;
    if(!scene||!car)return holds;
    __try {
        const uintptr_t base=reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr));
        const auto* mesh=Read<uint8_t*>(car,0x38);
        const auto* skeleton=Read<uint8_t*>(car,0x24);
        if(!mesh||!skeleton||Read<uintptr_t>(mesh,0)!=base+0xa9796c||Read<uintptr_t>(skeleton,0)!=base+0xaf8b00)return holds;
        const auto* animation=Read<uint8_t*>(skeleton,0x24);
        const auto* resource=animation?Read<const uint8_t*>(animation,4):nullptr;
        const CarJoints joints=resource?FindJoints(resource):CarJoints{};
        const auto* snapshot=joints.shifter<0?nullptr:FindSnapshot(static_cast<uint8_t*>(scene),mesh,base);
        const auto* palette=snapshot?Read<const uint8_t*>(snapshot,0x134):nullptr;
        if(!palette||!Read<float*>(palette,0)||(std::max)(joints.shifter,joints.wheel)>=Read<uint16_t>(palette,4))return holds;
        float* bones=Read<float*>(palette,0);
        float* bone=bones+joints.shifter*12;
        const auto skinOf=[&](int joint){return XMLoadFloat3x4(reinterpret_cast<const XMFLOAT3X4*>(bones+joint*12));};

        const XMMATRIX world=XMLoadFloat4x4(reinterpret_cast<const XMFLOAT4X4*>(snapshot+0x70));
        const XMMATRIX skin=skinOf(joints.shifter),bindToWorld=skin*world;
        XMVECTOR determinant;const XMMATRIX worldToBind=XMMatrixInverse(&determinant,bindToWorld);
        if(!(std::fabs(XMVectorGetX(determinant))>1e-6f))return holds;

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
        if(joints.wheel>=0)holds.hand[0]=rim.update(hands[0],skinOf(joints.wheel)*world);
        if(shifter.held()) {
            CarHold& hold=holds.hand[shifter.holder()];hold={};
            hold.held=true;hold.radius=KnobRadius;
            XMStoreFloat3(reinterpret_cast<XMFLOAT3*>(hold.at),XMVector3TransformCoord(knob,swing*bindToWorld));
        }
        nitro=shifter.engaged();rightHandBusy=shifter.holder()==1;publishedTick=now;
    } __except(EXCEPTION_EXECUTE_HANDLER) {CarControls_End();return {};}
    return holds;
}
void CarControls_End() {
    if(!editedBone)return;
    __try {std::memcpy(editedBone,savedBone,sizeof(savedBone));} __except(EXCEPTION_EXECUTE_HANDLER) {}
    editedBone=nullptr;
}
CarInput CarControls_Input() {
    if(GetTickCount64()-publishedTick>FreshMilliseconds)return {};
    return {nitro,rightHandBusy};
}
}
