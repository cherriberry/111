#ifndef CUDA_RENDERER_DATA_HPP
#define CUDA_RENDERER_DATA_HPP

struct CudaVec3 {
    float x;
    float y;
    float z;
};

struct CudaMaterial {
    CudaVec3 diffuse;
    CudaVec3 specular;
    CudaVec3 emission;
    int type;
};

struct CudaSphere {
    CudaVec3 center;
    float radius;
    int material;
};

struct CudaTriangle {
    CudaVec3 a;
    CudaVec3 b;
    CudaVec3 c;
    CudaVec3 na;
    CudaVec3 nb;
    CudaVec3 nc;
    int material;
    int hasNormals;
};

struct CudaRectLight {
    CudaVec3 center;
    CudaVec3 edgeU;
    CudaVec3 edgeV;
    CudaVec3 normal;
    CudaVec3 emission;
    float sampleMinU;
    float sampleMaxU;
    float sampleMinV;
    float sampleMaxV;
    float sampleArea;
};

struct CudaCamera {
    CudaVec3 center;
    CudaVec3 direction;
    CudaVec3 horizontal;
    CudaVec3 up;
    float angleY;
    int width;
    int height;
};

struct CudaSceneData {
    CudaCamera camera;
    CudaVec3 background;
    CudaMaterial *materials;
    int materialCount;
    CudaSphere *spheres;
    int sphereCount;
    CudaTriangle *triangles;
    int triangleCount;
    CudaRectLight *lights;
    int lightCount;
};

bool launchCudaRender(const CudaSceneData &scene, int width, int height, int spp, int seed,
                      bool gammaCorrect, float fireflyClamp, CudaVec3 *hostPixels);

#endif
