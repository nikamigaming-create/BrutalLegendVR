#include "stage_guardian.h"
#include "roadie_room.h"
#include "stage_resources.h"
#include <cstring>

namespace blvr_xr_host {
using namespace DirectX;
using Microsoft::WRL::ComPtr;
namespace {
constexpr unsigned MaxBones=256;
struct Joint {XMFLOAT4 turn;XMFLOAT3 place;};
static_assert(sizeof(Joint)==28);
struct Clip {
    float rate=30;unsigned frames=0,bones=0;std::vector<Joint> joints;
    // Clips that move on hold their last frame; the two idles go round.
    XMMATRIX local(unsigned bone,float time,bool loop,XMVECTOR& turn) const {
        const float last=static_cast<float>(frames-1),at=loop?std::fmod(time*rate,last):(std::min)(time*rate,last);
        const auto from=static_cast<unsigned>(at),to=(std::min)(from+1,frames-1);const float part=at-static_cast<float>(from);
        const auto& a=joints[static_cast<size_t>(from)*bones+bone];const auto& b=joints[static_cast<size_t>(to)*bones+bone];
        turn=XMQuaternionSlerp(XMLoadFloat4(&a.turn),XMLoadFloat4(&b.turn),part);
        return XMMatrixTranslationFromVector(XMVectorLerp(XMLoadFloat3(&a.place),XMLoadFloat3(&b.place),part));
    }
};
bool looping(GuardianMind::Act act){return act==GuardianMind::Breathe||act==GuardianMind::Walk;}
XMMATRIX about(XMVECTOR pivot,XMMATRIX turn) {
    return XMMatrixTranslationFromVector(XMVectorNegate(pivot))*turn*XMMatrixTranslationFromVector(pivot);
}
}
struct StageGuardian::Body {
    // How a bone answers beyond its clip.
    enum Part : unsigned char { Plain, Waist, Neck, Head, Hair, Chain, Fringe, Glasses };
    struct Bone {int parent=-1;XMFLOAT4X4 inverse;Part part=Plain;XMFLOAT3 along{};}; // along: to its first child, at rest
    GuardianMind mind;
    ComPtr<ID3D11DeviceContext> context;ComPtr<ID3D11Buffer> palette;
    std::vector<Bone> bones;std::array<Clip,GuardianMind::Acts> clips;
    std::vector<ComPtr<ID3D11ShaderResourceView>> pictures;std::vector<ComPtr<ID3D11Buffer>> buffers;std::vector<StageMesh> meshes;
    std::vector<XMFLOAT4X4> model;
    XMFLOAT4X4 shadesInHand{},shadesFrom{};GuardianMind::Shades shadesBefore=GuardianMind::Shades::Worn;
    XMFLOAT3 shadesAt{0,100,0};
    float scale=1,clock=0;unsigned glasses=0;

    static Part partOf(const std::string& name) {
        if(name=="Spine1")return Waist;
        if(name=="Neck1")return Neck;
        if(name=="Head")return Head;
        if(name=="Sunglasses")return Glasses;
        if(name.empty()||name.back()!='1')return Plain;
        const auto holds=[&](const char* word){return name.find(word)!=std::string::npos;};
        return holds("Hair")?Hair:holds("Necklaces")?Chain:holds("Tassle")?Fringe:Plain;
    }
    static XMMATRIX tipped(float x,float z) { // lean the upright toward (x,z)
        const float angle=std::sqrt(x*x+z*z);
        return angle<.0001f?XMMatrixIdentity():XMMatrixRotationAxis(XMVectorSet(z,0,-x,0),angle);
    }
    static XMMATRIX hanging(XMVECTOR direction) { // the turn that lets it point straight down
        const XMVECTOR from=XMVector3Normalize(direction),down=XMVectorSet(0,-1,0,0),axis=XMVector3Cross(from,down);
        const float sine=XMVectorGetX(XMVector3Length(axis)),cosine=XMVectorGetX(XMVector3Dot(from,down));
        return sine<.001f?XMMatrixIdentity():XMMatrixRotationAxis(axis,std::atan2(sine,cosine));
    }
    void pose(const Sight& sight) {
        const auto& m=mind;const float mix=m.blend();
        const XMMATRIX room=XMMatrixScaling(scale,scale,scale)*XMMatrixRotationY(m.heading)*XMMatrixTranslation(m.x,0,m.z);
        // The lean is kept in room directions; turn it into his own.
        const float c=std::cos(m.heading),s=std::sin(m.heading);
        const auto own=[&](float x,float z){return XMFLOAT2{x*c-z*s,x*s+z*c};};
        const XMFLOAT2 lean=own(m.leanX,m.leanZ),lag=own(-m.leanSpeedX*.11f,-m.leanSpeedZ*.11f);
        const float gaze=m.act==GuardianMind::Walk?.4f:looping(m.act)?1.f:.55f;
        for(unsigned i=0;i<bones.size();++i) {
            const auto& bone=bones[i];
            XMVECTOR turn,turnBefore;XMMATRIX place=clips[m.act].local(i,m.time,looping(m.act),turn);
            if(mix<1) {
                const XMMATRIX placeBefore=clips[m.before].local(i,m.beforeTime,looping(m.before),turnBefore);
                turn=XMQuaternionSlerp(turnBefore,turn,smooth(mix));
                place.r[3]=XMVectorLerp(placeBefore.r[3],place.r[3],smooth(mix));
            }
            XMMATRIX world=XMMatrixRotationQuaternion(turn)*place;
            if(bone.parent>=0)world=world*XMLoadFloat4x4(&model[bone.parent]);
            const XMVECTOR pivot=world.r[3];
            if(bone.part==Waist)world=world*about(pivot,tipped(lean.x,lean.y));
            else if(bone.part==Neck)world=world*about(pivot,XMMatrixRotationX(m.gazePitch*.4f*gaze)*XMMatrixRotationY(m.gazeYaw*.4f*gaze));
            else if(bone.part==Head)world=world*about(pivot,XMMatrixRotationX(m.gazePitch*.6f*gaze)*XMMatrixRotationY(m.gazeYaw*.6f*gaze));
            else if(bone.part>=Hair&&bone.part<=Fringe) {
                // His clips leave loose things stiff. Fringe hangs from the arm
                // whatever the arm does; chains cannot swing into his chest.
                const float breeze=.022f*std::sin(clock*1.3f+static_cast<float>(i));
                if(bone.part==Fringe)world=world*about(pivot,hanging(XMVector3TransformNormal(XMLoadFloat3(&bone.along),world)));
                const float back=bone.part==Chain?-.02f:-.5f;
                world=world*about(pivot,tipped(-std::clamp(lag.x,-.5f,.5f)+breeze,-std::clamp(lag.y,back,.5f)+breeze*.6f));
            }
            XMStoreFloat4x4(&model[i],world);
        }
        carryShades(sight,room);
        std::array<XMFLOAT4X4,MaxBones> skin{};
        for(unsigned i=0;i<bones.size();++i)XMStoreFloat4x4(&skin[i],XMLoadFloat4x4(&bones[i].inverse)*XMLoadFloat4x4(&model[i]));
        context->UpdateSubresource(palette.Get(),0,nullptr,skin.data(),0,0);
        for(auto& mesh:meshes)XMStoreFloat4x4(&mesh.world,room);
    }
    void carryShades(const Sight& sight,XMMATRIX room) {
        using Shades=GuardianMind::Shades;
        const XMMATRIX toRoom=room,worn=XMLoadFloat4x4(&model[glasses])*toRoom;
        const XMMATRIX hand=XMLoadFloat4x4(&sight.hand[mind.holder]);
        XMMATRIX now=worn;
        if(mind.shades==Shades::Held) {
            if(shadesBefore!=Shades::Held)XMStoreFloat4x4(&shadesInHand,worn*XMMatrixInverse(nullptr,hand));
            // Grabbed from anywhere near, they settle between finger and thumb.
            XMMATRIX held=XMLoadFloat4x4(&shadesInHand);
            held.r[3]=XMVectorLerp(held.r[3],XMVectorSet(0,.01f,-.07f,1),smooth(mind.shadesTime/.25f));
            now=held*hand;XMStoreFloat4x4(&shadesFrom,now);
        } else if(mind.shades==Shades::Returning) {
            const float part=smooth(mind.shadesTime/GuardianMind::ShadesFly);const XMMATRIX from=XMLoadFloat4x4(&shadesFrom);
            for(int row=0;row<4;++row)now.r[row]=XMVectorLerp(from.r[row],worn.r[row],part);
        }
        shadesBefore=mind.shades;
        XMStoreFloat4x4(&model[glasses],now*XMMatrixInverse(nullptr,toRoom));
        XMStoreFloat3(&shadesAt,worn.r[3]);
    }
    static float smooth(float v){v=std::clamp(v,0.f,1.f);return v*v*(3-2*v);}
};

StageGuardian::StageGuardian():body_(std::make_unique<Body>()) {}
StageGuardian::~StageGuardian()=default;
bool StageGuardian::ready() const {return !body_->meshes.empty();}
XMFLOAT3 StageGuardian::shades() const {return body_->shadesAt;}
GuardianMind& StageGuardian::mind() {return body_->mind;}
const std::vector<StageMesh>& StageGuardian::meshes() const {return body_->meshes;}
ID3D11Buffer* StageGuardian::palette() const {return body_->palette.Get();}
void StageGuardian::update(float dt,Sight sight) {
    auto& b=*body_;if(!ready())return;
    sight.senses.shades=b.shadesAt;b.clock+=dt;b.mind.update(dt,sight.senses);b.pose(sight);
}
void StageGuardian::load(ID3D11Device* device,ID3D11DeviceContext* context,const std::filesystem::path& file,float scale) {
    auto loaded=std::make_unique<Body>();auto& b=*loaded;b.context=context;b.scale=scale;
    std::ifstream stream(file,std::ios::binary);char magic[8];takeBytes(stream,magic,8);
    if(std::memcmp(magic,"BLVGRD01",8))throw std::runtime_error("Guardian data version mismatch");
    const auto boneCount=take<unsigned>(stream),pictureCount=take<unsigned>(stream),surfaceCount=take<unsigned>(stream),clipCount=take<unsigned>(stream);
    if(!boneCount||boneCount>MaxBones||pictureCount>64||surfaceCount>64||clipCount!=GuardianMind::Acts)throw std::runtime_error("Guardian data is oversized");
    for(unsigned i=0;i<boneCount;++i) {
        char name[33]{};takeBytes(stream,name,32);Body::Bone bone;bone.parent=take<int>(stream);const auto rest=take<XMFLOAT4X4>(stream);
        if(bone.parent<-1||bone.parent>=static_cast<int>(i))throw std::runtime_error("Guardian skeleton is invalid");
        XMStoreFloat4x4(&bone.inverse,XMMatrixInverse(nullptr,XMLoadFloat4x4(&rest)));bone.part=Body::partOf(name);
        if(bone.parent>=0)if(auto& above=b.bones[static_cast<size_t>(bone.parent)];XMVector3Equal(XMLoadFloat3(&above.along),XMVectorZero()))
            XMStoreFloat3(&above.along,XMVector3TransformCoord(XMLoadFloat4x4(&rest).r[3],XMLoadFloat4x4(&above.inverse)));
        if(bone.part==Body::Glasses)b.glasses=i;
        b.bones.push_back(bone);
    }
    std::vector<Picture> pictures;for(unsigned i=0;i<pictureCount;++i)pictures.push_back(takePicture(stream));
    b.pictures.resize(pictureCount);
    const auto picture=[&](int index,bool srgb)->ID3D11ShaderResourceView* {
        if(index<0)return nullptr;
        const auto at=static_cast<size_t>(index);
        if(at>=pictures.size())throw std::runtime_error("Guardian surface is invalid");
        if(!b.pictures[at])b.pictures[at]=makeImage(device,context,pictures[at].width,pictures[at].height,pictures[at].pixels.data(),srgb);
        return b.pictures[at].Get();
    };
    for(unsigned i=0;i<surfaceCount;++i) {
        StageMesh mesh;mesh.skinned=true;
        const int diffuse=take<int>(stream),normal=take<int>(stream),gloss=take<int>(stream);
        mesh.texture=picture(diffuse,true);mesh.bump=picture(normal,false);mesh.gloss=picture(gloss,true);
        mesh.color=take<XMFLOAT4>(stream);mesh.shine=take<XMFLOAT3>(stream);
        const auto vertices=take<unsigned>(stream);mesh.count=take<unsigned>(stream);
        if(!vertices||vertices>100000||!mesh.count||mesh.count>600000||mesh.count%3)throw std::runtime_error("Guardian surface is invalid");
        std::vector<RoomVertex> v(vertices);std::vector<uint32_t> index(mesh.count);
        takeBytes(stream,v.data(),v.size()*sizeof(RoomVertex));takeBytes(stream,index.data(),index.size()*4);
        for(auto at:index)if(at>=vertices)throw std::runtime_error("Guardian triangle is invalid");
        for(const auto& vertex:v)for(auto joint:vertex.joints)if(joint>=boneCount)throw std::runtime_error("Guardian skin is invalid");
        b.buffers.push_back(makeBuffer(device,D3D11_BIND_VERTEX_BUFFER,v.data(),v.size()*sizeof(RoomVertex)));mesh.vertices=b.buffers.back().Get();
        b.buffers.push_back(makeBuffer(device,D3D11_BIND_INDEX_BUFFER,index.data(),index.size()*4));mesh.indices=b.buffers.back().Get();
        b.meshes.push_back(mesh);
    }
    for(unsigned i=0;i<clipCount;++i) {
        auto& clip=b.clips[i];clip.rate=take<float>(stream);clip.frames=take<unsigned>(stream);clip.bones=boneCount;
        if(!(clip.rate>1)||clip.frames<2||clip.frames>4000)throw std::runtime_error("Guardian clip is invalid");
        clip.joints.resize(static_cast<size_t>(clip.frames)*boneCount);takeBytes(stream,clip.joints.data(),clip.joints.size()*sizeof(Joint));
        b.mind.length[i]=static_cast<float>(clip.frames-1)/clip.rate;
    }
    b.model.resize(boneCount);b.palette=makeBuffer(device,D3D11_BIND_CONSTANT_BUFFER,nullptr,sizeof(XMFLOAT4X4)*MaxBones);
    body_=std::move(loaded);
}
}
