#include "../src/camera/head_neck_ik.h"
#include <cstdio>
#include <cstdlib>
using namespace DirectX;
static void Check(bool pass,const char* what) {if(!pass){std::fprintf(stderr,"FAIL: %s\n",what);std::exit(1);}}
static float Distance(FXMVECTOR a,FXMVECTOR b) {return XMVectorGetX(XMVector3Length(a-b));}
int main() {
    // Synthetic anatomical chain; no retail asset data. Exercise standing,
    // a tilted car seat, room-scale offsets, near-vertical pitch and roll.
    const XMVECTOR collar=XMVectorSet(0,1.45f,-.07f,1),neck=XMVectorSet(0,1.56f,-.05f,1);
    const XMVECTOR head=XMVectorSet(0,1.64f,-.01f,1),eye=XMVectorSet(0,1.72f,.07f,1);
    unsigned poses=0;
    for(int seat=0;seat<2;++seat)for(int yaw=-3;yaw<=3;++yaw)for(int pitch=-100;pitch<=100;++pitch)for(int roll=-1;roll<=1;++roll) {
        const float scale=.895f;
        XMMATRIX torso=XMMatrixScaling(scale,scale,scale)*XMMatrixRotationZ(seat*.12f)*
            XMMatrixRotationY(yaw*.8f+XM_PI)*XMMatrixTranslation(.2f,-seat*.4f,.1f);
        const XMMATRIX eyes=XMMatrixRotationRollPitchYaw(pitch*XM_PI/180, yaw*.8f,roll*.3f)*
            XMMatrixTranslation(.2f,1.7f-seat*.4f,.1f);
        BLVR::HeadNeckSolution solve;
        Check(BLVR::SolveHeadNeck(collar,neck,head,eye,torso,eyes,solve),"finite tracked solve");
        Check(Distance(XMVector3TransformCoord(eye,solve.head),eyes.r[3])<.00001f,"eye anchor does not move with avatar flexion");
        const XMVECTOR c=XMVector3TransformCoord(collar,solve.collar),n=XMVector3TransformCoord(neck,solve.neck);
        const XMVECTOR h=XMVector3TransformCoord(head,solve.head);
        Check(std::fabs(Distance(c,n)-Distance(collar,neck)*scale)<.00001f,"lower neck length preserved");
        Check(std::fabs(Distance(n,h)-Distance(neck,head)*scale)<.00001f,"upper neck length preserved");
        Check(solve.headToTorsoRadians<=65.001f*XM_PI/180,"avatar cervical bend bounded independently of gaze");
        XMVECTOR cs,cq,ct,ns,nq,nt,hs,hq,ht;
        Check(XMMatrixDecompose(&cs,&cq,&ct,solve.collar)&&XMMatrixDecompose(&ns,&nq,&nt,solve.neck)&&
            XMMatrixDecompose(&hs,&hq,&ht,solve.head),"articulated matrices remain rigid");
        const auto angle=[](FXMVECTOR a,FXMVECTOR b) {return 2*std::acos(std::clamp(std::fabs(XMVectorGetX(XMVector4Dot(a,b))),0.f,1.f));};
        Check(angle(cq,hq)<65.01f*XM_PI/180,"measured head-to-collar rotation obeys flexion limit");
        Check(angle(nq,hq)<32.51f*XM_PI/180,"head flexion split across both cervical joints");
        for(const auto* m:{&solve.collar,&solve.neck,&solve.head})
            Check(std::isfinite(XMVectorGetX(XMMatrixDeterminant(*m))),"finite bone transform");
        ++poses;
    }
    std::printf("PASS: %u standing/seated neck poses; fixed eyes, cervical lengths, bend limit\n",poses);
}
