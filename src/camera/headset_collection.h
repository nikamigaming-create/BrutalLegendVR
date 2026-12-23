#pragma once
#include "tracked_basis.h"
#include <cstring>

namespace BLVR {
struct CollectionCameraMatrices {
    float world[16], view[16], rotation[16], inverseRotation[16];
    float translation[16], inverseTranslation[16];
    float viewProjection[16], relativeViewProjection[16];
};
inline void CollectionMultiply(const float a[16],const float b[16],float output[16]) {
    for(int r=0;r<4;++r)for(int c=0;c<4;++c) {
        double value=0;
        for(int k=0;k<4;++k)value+=double(a[r*4+k])*b[k*4+c];
        output[r*4+c]=static_cast<float>(value);
    }
}
// Full-world and camera-relative consumers must describe the same viewpoint.
// Construct everything before publication so invalid poses leave output intact.
inline bool BuildCollectionCamera(const float eye[3],const float rotation[16],
                                 const float projection[16],CollectionCameraMatrices& output) {
    for(int k=0;k<3;++k)if(!std::isfinite(eye[k]))return false;
    for(int k=0;k<16;++k)if(!std::isfinite(rotation[k])||!std::isfinite(projection[k]))return false;
    if(rotation[3]!=0||rotation[7]!=0||rotation[11]!=0||rotation[15]!=1||
       rotation[12]!=0||rotation[13]!=0||rotation[14]!=0)return false;
    CollectionCameraMatrices next{};
    std::memcpy(next.rotation,rotation,sizeof(next.rotation));
    std::memcpy(next.world,rotation,sizeof(next.world));
    for(int k=0;k<3;++k)next.world[12+k]=eye[k];
    if(!InvertCameraMatrix(next.world,next.view)||!InvertCameraMatrix(rotation,next.inverseRotation))return false;
    for(int k=0;k<4;++k)next.translation[k*4+k]=next.inverseTranslation[k*4+k]=1;
    for(int k=0;k<3;++k){next.translation[12+k]=eye[k];next.inverseTranslation[12+k]=-eye[k];}
    CollectionMultiply(next.view,projection,next.viewProjection);
    CollectionMultiply(next.inverseRotation,projection,next.relativeViewProjection);
    output=next;return true;
}
}
