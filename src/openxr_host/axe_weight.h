#pragma once
#include "../bridge/blvr_xr_pose_bridge.h"
#include <DirectXMath.h>
#include <algorithm>
#include <cmath>

namespace blvr_xr_host {
// Heft for the visible axe. The grip trails the controller by a small bounded
// amount that grows with speed. It is a pure exponential follow: it can never
// overshoot, oscillate or wobble. Attack detection always reads the raw
// controller, so weight never delays a hit.
struct AxeWeight {
    static constexpr float MaxAngle=.24f,MaxOffset=.03f;   // 14 degrees / 3 cm at full weight
    static constexpr float StopAngle=.70f,StopOffset=.10f; // while the blade bites
    static constexpr float RecoverSeconds=.12f;
    bool valid=false;
    float stop=0,recover=0;
    DirectX::XMFLOAT3 position{};
    DirectX::XMFLOAT4 rotation{0,0,0,1};

    void reset(){valid=false;stop=recover=0;}
    // A landed blow briefly holds the axe in place, then releases it.
    void impact(float strength) {
        if(valid&&stop<=0&&recover<=0)stop=.035f+.035f*std::clamp(strength,0.f,1.f);
    }
    void apply(blvr_xr_bridge::Pose& pose,float dt,float amount,bool bothHands) {
        using namespace DirectX;
        const XMVECTOR targetP=XMVectorSet(pose.position[0],pose.position[1],pose.position[2],0);
        const XMVECTOR targetQ=XMQuaternionNormalize(XMVectorSet(pose.orientation[0],pose.orientation[1],pose.orientation[2],pose.orientation[3]));
        const bool jumped=valid&&XMVectorGetX(XMVector3Length(targetP-XMLoadFloat3(&position)))>.5f;
        if(!(amount>0)||!valid||jumped||!(dt>0)||dt>=.10f) {
            XMStoreFloat3(&position,targetP);XMStoreFloat4(&rotation,targetQ);
            stop=recover=0;valid=amount>0;return;
        }
        // A second hand on the haft gives real leverage and much less drag.
        const float drag=amount*(bothHands?.45f:1.f);
        float angleLimit=MaxAngle*drag,offsetLimit=MaxOffset*drag;
        float angleTau=.050f*drag,offsetTau=.018f*drag;
        if(stop>0) {
            angleTau=offsetTau=.60f;angleLimit=StopAngle;offsetLimit=StopOffset;
            stop-=dt;if(stop<=0)recover=RecoverSeconds;
        } else if(recover>0) {
            recover-=dt;
            const float t=std::clamp(recover/RecoverSeconds,0.f,1.f);
            angleLimit+=(StopAngle-angleLimit)*t;offsetLimit+=(StopOffset-offsetLimit)*t;
        }
        XMVECTOR p=XMVectorLerp(XMLoadFloat3(&position),targetP,1-std::exp(-dt/offsetTau));
        XMVECTOR q=XMQuaternionSlerp(XMLoadFloat4(&rotation),targetQ,1-std::exp(-dt/angleTau));
        const float offset=XMVectorGetX(XMVector3Length(p-targetP));
        if(offset>offsetLimit)p=XMVectorLerp(targetP,p,offsetLimit/offset);
        const float cosine=std::fabs(XMVectorGetX(XMQuaternionDot(q,targetQ)));
        const float angle=2*std::acos(std::clamp(cosine,0.f,1.f));
        if(angle>angleLimit)q=XMQuaternionSlerp(targetQ,q,angleLimit/angle);
        q=XMQuaternionNormalize(q);
        XMStoreFloat3(&position,p);XMStoreFloat4(&rotation,q);
        for(int k=0;k<3;++k)pose.position[k]=XMVectorGetByIndex(p,k);
        for(int k=0;k<4;++k)pose.orientation[k]=XMVectorGetByIndex(q,k);
    }
};
}
