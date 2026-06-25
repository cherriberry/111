#ifndef CUDA_RENDERER_DATA_HPP
#define CUDA_RENDERER_DATA_HPP

struct CudaVec3 {
    float x;
    float y;
    float z;
};

struct CudaVec2 {
    float x;
    float y;
};

struct CudaMaterial {
    CudaVec3 diffuse;
    CudaVec3 specular;
    CudaVec3 emission;
    float ior;
    float roughness;
    float dispersion;
    int type;
    int texture;
    int normalMap;
};

struct CudaSphere {
    CudaVec3 center;
    float radius;
    int material;
};

struct CudaPlane {
    CudaVec3 normal;
    float offset;
    int material;
};

struct CudaDroplet {
    CudaVec3 center;
    float radius;
    float stretch;
    float thickness;
    int material;
    int preset;
    int profileOffset;
    int profileCount;
};

struct CudaTriangle {
    CudaVec3 a;
    CudaVec3 b;
    CudaVec3 c;
    CudaVec3 na;
    CudaVec3 nb;
    CudaVec3 nc;
    CudaVec2 ta;
    CudaVec2 tb;
    CudaVec2 tc;
    int material;
    int hasNormals;
    int hasTexCoords;
};

struct CudaBVHNode {
    CudaVec3 boundsMin;
    CudaVec3 boundsMax;
    int left;
    int right;
    int start;
    int count;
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
    float apertureRadius;
    float focusDistance;
};

struct CudaTexture {
    CudaVec3 *pixels;
    int width;
    int height;
};

struct CudaSceneData {
    CudaCamera camera;
    CudaVec3 background;
    CudaTexture environment;
    int environmentTexture;
    CudaMaterial *materials;
    int materialCount;
    CudaSphere *spheres;
    int sphereCount;
    CudaPlane *planes;
    int planeCount;
    CudaDroplet *droplets;
    int dropletCount;
    CudaVec2 *dropletProfiles;
    int dropletProfileCount;
    CudaTriangle *triangles;
    int triangleCount;
    CudaBVHNode *bvhNodes;
    int bvhNodeCount;
    int *triIndices;
    int triIndexCount;
    CudaRectLight *lights;
    int lightCount;
    CudaTexture *textures;
    int textureCount;
    int mode;
    int maxDepth;
    int neeSamples;
    float rrProb;
    int useMIS;
    int useCosWeighted;
    int useFresnel;
    int useDispersion;
    int useTextures;
    int useNormalMaps;
    int useGGXSampling;
    int useBVH;
    int useEnvironment;
};

bool launchCudaRender(const CudaSceneData &scene, int width, int height, int spp, int seed,
                      bool gammaCorrect, float fireflyClamp, CudaVec3 *hostPixels);

#endif
