#pragma once
#include <DirectXMath.h>
#include <algorithm>
#include <cmath>

namespace BLVR {
// Row vectors, model metres, +Y up/+Z avatar forward. The tracked eye frame
// looks down -Z. The caller owns its source-pose join; this solve never edits
// that frame or its camera. All outputs are bind-model -> posed-model skins.
struct HeadNeckSolution {
    DirectX::XMMATRIX collar, neck, head;
    float headToTorsoRadians = 0;
};
inline bool SolveHeadNeck(DirectX::FXMVECTOR collarBind, DirectX::FXMVECTOR neckBind,
                         DirectX::FXMVECTOR headBind, DirectX::GXMVECTOR eyeBind,
                         DirectX::CXMMATRIX torsoSkin, DirectX::CXMMATRIX eyeToModel,
                         HeadNeckSolution& out) {
    using namespace DirectX;
    const auto finite=[](FXMVECTOR v) {return !XMVector4IsNaN(v)&&!XMVector4IsInfinite(v);};
    if(!finite(collarBind)||!finite(neckBind)||!finite(headBind)||!finite(eyeBind))return false;
    for(unsigned row=0;row<4;++row)if(!finite(torsoSkin.r[row])||!finite(eyeToModel.r[row]))return false;
    XMVECTOR scale,bodyQ,translation,eyeScale,eyeQ,eyeTranslation;
    if(!XMMatrixDecompose(&scale,&bodyQ,&translation,torsoSkin)||
       !XMMatrixDecompose(&eyeScale,&eyeQ,&eyeTranslation,eyeToModel))return false;
    const float s=XMVectorGetX(scale);
    if(!std::isfinite(s)||s<.1f||s>10.f||!finite(bodyQ)||!finite(eyeQ)||
       std::fabs(XMVectorGetY(scale)-s)>.001f||std::fabs(XMVectorGetZ(scale)-s)>.001f)return false;
    const XMMATRIX headRotation=XMMatrixRotationY(XM_PI)*XMMatrixRotationQuaternion(eyeQ);
    XMVECTOR headQ=XMQuaternionRotationMatrix(headRotation);
    bodyQ=XMQuaternionNormalize(bodyQ);
    const float dot=std::clamp(std::fabs(XMVectorGetX(XMVector4Dot(bodyQ,headQ))),0.f,1.f);
    const float angle=2*std::acos(dot);
    // Avatar flexion has a limit; tracked gaze does not. Additional bend is
    // taken by the upper torso. Split the remaining rotation across the two
    // cervical joints instead of bending a rigid collar around the eye point.
    constexpr float maxNeckBend=65.f*XM_PI/180.f;
    const float torsoShare=angle>maxNeckBend?(angle-maxNeckBend)/angle:0.f;
    const XMVECTOR torsoQ=XMQuaternionSlerp(bodyQ,headQ,torsoShare);
    const XMVECTOR neckQ=XMQuaternionSlerp(torsoQ,headQ,.5f);
    const XMMATRIX h=XMMatrixScaling(s,s,s)*headRotation;
    const XMMATRIX n=XMMatrixScaling(s,s,s)*XMMatrixRotationQuaternion(neckQ);
    const XMMATRIX t=XMMatrixScaling(s,s,s)*XMMatrixRotationQuaternion(torsoQ);
    const XMVECTOR head=eyeTranslation-XMVector3TransformNormal(eyeBind-headBind,h);
    const XMVECTOR neck=head-XMVector3TransformNormal(headBind-neckBind,n);
    const XMVECTOR collar=neck-XMVector3TransformNormal(neckBind-collarBind,t);
    out.head=h*XMMatrixTranslationFromVector(head-XMVector3TransformNormal(headBind,h));
    out.neck=n*XMMatrixTranslationFromVector(neck-XMVector3TransformNormal(neckBind,n));
    out.collar=t*XMMatrixTranslationFromVector(collar-XMVector3TransformNormal(collarBind,t));
    out.headToTorsoRadians=(std::min)(angle,maxNeckBend);
    return true;
}
}
