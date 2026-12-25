#pragma once
#include <DirectXMath.h>
#include <cmath>

namespace blvr_rig {
// A handle lies across the palm at a slant, from under the index finger to the
// heel of the hand, which leaves the wrist straight. Radians.
constexpr float HandleSlant=.349f;
// Flesh between the middle of the hand and whatever its fingers close on.
constexpr float PalmDepth=.032f;

// How far a wrist gets from its shoulder. An arm never locks out dead straight:
// the last degrees gain a finger's width and fold the skin behind the elbow.
inline float ArmReach(float upper,float lower) {
    constexpr float Unlocked=.90631f; // cos 25 degrees
    return std::sqrt(upper*upper+lower*lower+2*upper*lower*Unlocked);
}
// Which way an elbow points, in the body's frame: down and out as it hangs, and
// swung behind the palm so the forearm runs on from the hand instead of the
// wrist folding to meet it. `heel` runs from the fingers to the wrist.
inline DirectX::XMVECTOR ElbowPole(int hand,DirectX::FXMVECTOR heel) {
    using namespace DirectX;
    return XMVectorSet(hand==0?.65f:-.65f,-.5f,-.25f,0)+XMVector3Normalize(heel)*.6f;
}
// Turns an arm bone to a new direction while its elbow keeps bending about its
// own hinge. Pointing the bone alone would let the upper and lower arm roll
// against each other and fold the skin between them.
inline DirectX::XMMATRIX TurnOnHinge(DirectX::FXMVECTOR from,DirectX::FXMVECTOR fromHinge,DirectX::FXMVECTOR to,DirectX::GXMVECTOR toHinge) {
    using namespace DirectX;
    const auto frame=[](FXMVECTOR bone,FXMVECTOR hinge) {
        const XMVECTOR x=XMVector3Normalize(bone),z=XMVector3Normalize(XMVector3Cross(x,hinge));
        return XMMATRIX(x,XMVector3Cross(z,x),z,XMVectorSet(0,0,0,1));
    };
    return XMMatrixTranspose(frame(from,fromHinge))*frame(to,toHinge);
}
}
