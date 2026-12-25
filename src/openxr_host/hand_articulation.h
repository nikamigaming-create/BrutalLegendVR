#pragma once
#include "../bridge/arm_posture.h"
#include <DirectXMath.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <limits>

namespace blvr_xr_host {
// How Eddie's hand bends. Each joint turns only the way a real one does: the
// knuckles swing and draw together, the other finger joints are hinges, and
// the thumb comes round from its base. A hand closes from wide open until each
// part of each finger meets the thing it holds.
//
// Everything is described for a left hand in its own palm: +X toward the thumb,
// +Y out of the back, -Z along the fingers, origin in mid-palm. The right hand
// is its mirror image.
class HandArticulation {
    using Vector=DirectX::XMVECTOR;
    using Matrix=DirectX::XMMATRIX;
    using Point=DirectX::XMFLOAT3;
public:
    static constexpr int Fingers=5,Joints=3;
    static constexpr const char* FingerNames[Fingers]{"Thumb","Index","Middle","Ring","Pinky"};
    static constexpr int Thumb=0,Index=1;
    static constexpr float Slant=blvr_rig::HandleSlant;

    // A rounded bar lying along the slant: no width or depth makes it a rod,
    // no length either makes it a ball.
    struct Held {Point centre;float halfLength,halfWidth,halfDepth,rounding;};
    static constexpr Held AxeHaft{{0,-.086f,-.016f},1,0,0,.053f};
    static constexpr Held GuitarNeck{{0,-.080f,-.012f},1,.0365f,.0195f,0};
    static constexpr Held ShifterKnob{{.012f,-blvr_rig::PalmDepth-.050f,-.030f},0,0,0,.050f};
    static constexpr Held WheelRim{{0,-blvr_rig::PalmDepth-.026f,-.030f},1,0,0,.026f};

    // How far each joint has travelled from open (0) to a fist (1).
    using Wrap=std::array<std::array<float,Joints>,Fingers>;
    struct Joint {Matrix reference,parent;};
    using Skeleton=std::array<std::array<Joint,Joints>,Fingers>;

    static float side(int hand) {return hand==0?1.f:-1.f;}

    void bind(int hand,Matrix palm,const Skeleton& skeleton) {
        using namespace DirectX;
        const Matrix palmTurn=turnOf(palm),toPalm=XMMatrixInverse(nullptr,palm);
        for(int f=0;f<Fingers;++f) {
            auto& finger=hands[hand][f];
            Vector at[Joints];
            for(int j=0;j<Joints;++j) {
                const auto& joint=skeleton[f][j];
                const Matrix local=joint.reference*XMMatrixInverse(nullptr,joint.parent);
                at[j]=joint.reference.r[3];
                XMStoreFloat4x4(&finger.before[j],turnOf(joint.reference)*XMMatrixTranspose(palmTurn));
                XMStoreFloat4x4(&finger.after[j],palmTurn*XMMatrixTranspose(turnOf(joint.parent)));
                XMStoreFloat3(&finger.offset[j],local.r[3]);
            }
            XMStoreFloat4x4(&finger.root,skeleton[f][0].parent*toPalm);
            const Vector end=at[2]+XMVector3Normalize(at[2]-at[1])*Build[f].tip;
            XMStoreFloat3(&finger.tip,XMVector3TransformCoord(end,XMMatrixInverse(nullptr,skeleton[f][2].reference)));
            const Vector along=XMVector3TransformNormal(at[1]-at[0],toPalm)*XMVectorSet(side(hand),1,1,0);
            setTravel(finger,f,along);
        }
    }

    // One joint relative to its parent: resting at 0, and at 1 closed around
    // what is held or, holding nothing, into a fist.
    Matrix joint(int hand,int f,int j,float amount,const Wrap* held) const {
        using namespace DirectX;
        const auto& finger=hands[hand][f];
        const Vector fist=XMLoadFloat3(&finger.fist[j]);
        const Vector closed=held?XMVectorLerp(XMLoadFloat3(&finger.open[j]),fist,(*held)[f][j]):fist;
        return posed(hand,finger,j,XMVectorLerp(XMLoadFloat3(&finger.rest[j]),closed,amount));
    }

    Wrap wrap(int hand,const Held& held) const {
        Wrap result{};
        for(int f=0;f<Fingers;++f) {
            constexpr int Steps=32;
            int resting=0; // joints before this one already have their contact
            for(int step=0;step<Steps&&resting<Joints;++step) {
                auto next=result[f];
                const auto advance=[&]{next=result[f];for(int j=resting;j<Joints;++j)next[j]+=1.f/Steps;};
                advance();
                const int touching=contact(hand,f,next,held);
                if(touching>=resting){resting=touching+1;advance();}
                result[f]=next;
            }
        }
        return result;
    }

    // The held thing's own frame in the palm: +Y runs along it toward the
    // thumb and `grip` is the point of it that sits in the hand.
    static Matrix inPalm(int hand,const Held& held,DirectX::FXMVECTOR grip) {
        using namespace DirectX;
        const float s=side(hand),across=std::cos(Slant),down=std::sin(Slant);
        Matrix result(XMVectorSet(0,s,0,0),XMVectorSet(s*across,0,-down,0),XMVectorSet(-s*down,0,-across,0),XMVectorSet(0,0,0,1));
        const Vector centre=XMVectorSet(s*held.centre.x,held.centre.y,held.centre.z,0);
        result.r[3]=XMVectorSetW(centre-XMVector3TransformNormal(grip,result),1);
        return result;
    }

    // How deep the furthest finger sinks into what it holds, in metres.
    float penetration(int hand,const Wrap& wrap,const Held& held) const {
        float deepest=0;
        for(int f=0;f<Fingers;++f)deepest=(std::max)(deepest,Build[f].radius-clearance(hand,f,wrap[f],held,0));
        return deepest;
    }
private:
    // Degrees past the modelled pose for the knuckle, middle and end joints;
    // then the fingertip's length and the finger's thickness.
    struct Finger {float rest[Joints],fist[Joints],tip,radius;};
    static constexpr Finger Build[Fingers]{
        {{0,9,9},{0,52,45},.050f,.024f},
        {{0,14,13},{62,72,62},.050f,.021f},
        {{12,14,11},{68,72,62},.054f,.023f},
        {{16,18,14},{70,72,62},.050f,.020f},
        {{22,18,14},{70,72,60},.036f,.016f}};
    // How much of the modelled spread closes up at rest and in a fist.
    static constexpr float Gather[]{.4f,.9f};
    // Flesh gives a little before a finger stops.
    static constexpr float Press=.85f;

    struct Travel {
        Point open[Joints],rest[Joints],fist[Joints],offset[Joints],tip;
        DirectX::XMFLOAT4X4 before[Joints],after[Joints],root;
    };
    std::array<std::array<Travel,Fingers>,2> hands{};

    static Matrix turnOf(Matrix m) {m.r[3]=DirectX::XMVectorSet(0,0,0,1);return m;}

    static void setTravel(Travel& finger,int f,DirectX::FXMVECTOR along) {
        using namespace DirectX;
        const Vector up=XMVectorSet(0,1,0,0);
        Vector hinge=XMVector3Normalize(XMVectorSet(-.32f,.50f,-.80f,0)),open=XMVectorZero(),rest=open,fist=open;
        if(f==Thumb) {
            // Out and under, loosely beside the fingers, folded over them.
            open=XMVectorSet(-56,0,8,0);rest=XMVectorSet(26,-7,-34,0);fist=XMVectorSet(0,-5,-46,0);
        } else {
            const Vector flat=XMVector3Normalize(XMVectorSetY(along,0));
            hinge=XMVector3Cross(up,flat);
            const float spread=XMConvertToDegrees(std::atan2(XMVectorGetX(flat),-XMVectorGetZ(flat)));
            rest=up*spread*Gather[0];fist=up*spread*Gather[1];
        }
        const auto store=[&](Point& out,Vector degrees){XMStoreFloat3(&out,degrees*(XM_PI/180));};
        for(int j=0;j<Joints;++j) {
            const Vector none=XMVectorZero();
            store(finger.open[j],j?none:open);
            store(finger.rest[j],hinge*Build[f].rest[j]+(j?none:rest));
            store(finger.fist[j],hinge*Build[f].fist[j]+(j?none:fist));
        }
    }
    static Matrix posed(int hand,const Travel& finger,int j,Vector turn) {
        using namespace DirectX;
        turn*=XMVectorSet(1,side(hand),side(hand),0);
        const float angle=XMVectorGetX(XMVector3Length(turn));
        Matrix result=XMLoadFloat4x4(&finger.before[j])*
            (angle>.0001f?XMMatrixRotationAxis(turn,angle):XMMatrixIdentity())*XMLoadFloat4x4(&finger.after[j]);
        result.r[3]=XMVectorSetW(XMLoadFloat3(&finger.offset[j]),1);
        return result;
    }
    static float distance(const Held& held,DirectX::FXMVECTOR point) {
        using namespace DirectX;
        const Vector from=point-XMLoadFloat3(&held.centre);
        const float across=std::cos(Slant),down=std::sin(Slant),x=XMVectorGetX(from),z=XMVectorGetZ(from);
        const Vector beyond=XMVectorAbs(XMVectorSet(x*across-z*down,XMVectorGetY(from),x*down+z*across,0))-
            XMVectorSet(held.halfLength,held.halfWidth,held.halfDepth,0);
        const float inside=(std::max)({XMVectorGetX(beyond),XMVectorGetY(beyond),XMVectorGetZ(beyond)});
        return XMVectorGetX(XMVector3Length(XMVectorMax(beyond,XMVectorZero())))+(std::min)(inside,0.f)-held.rounding;
    }
    // Visits the flesh of each finger bone from `first` on, tip-ward.
    template<class Visit> void along(int hand,int f,const std::array<float,Joints>& bend,int first,Visit visit) const {
        using namespace DirectX;
        const auto& finger=hands[hand][f];
        Matrix at=XMLoadFloat4x4(&finger.root);
        Vector ends[Joints+1];
        for(int j=0;j<Joints;++j) {
            at=posed(hand,finger,j,XMVectorLerp(XMLoadFloat3(&finger.open[j]),XMLoadFloat3(&finger.fist[j]),bend[j]))*at;
            ends[j]=at.r[3];
        }
        ends[Joints]=XMVector3TransformCoord(XMLoadFloat3(&finger.tip),at);
        for(int j=first;j<Joints;++j)for(float part:{.6f,1.f})
            visit(j,XMVectorLerp(ends[j],ends[j+1],part)*XMVectorSet(side(hand),1,1,0));
    }
    // The thumb's first bone is the heel of the palm, which always touches.
    int contact(int hand,int f,const std::array<float,Joints>& bend,const Held& held) const {
        int touching=-1;
        along(hand,f,bend,f==Thumb?1:0,[&](int j,Vector point) {
            if(distance(held,point)<Build[f].radius*Press)touching=j;
        });
        return touching;
    }
    float clearance(int hand,int f,const std::array<float,Joints>& bend,const Held& held,int first) const {
        float nearest=(std::numeric_limits<float>::max)();
        along(hand,f,bend,f==Thumb?1:first,[&](int,Vector point){nearest=(std::min)(nearest,distance(held,point));});
        return nearest;
    }
};
}
