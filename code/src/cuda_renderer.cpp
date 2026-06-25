#include "cuda_renderer.hpp"

#include "camera.hpp"
#include "cuda_renderer_data.hpp"
#include "droplet.hpp"
#include "group.hpp"
#include "material.hpp"
#include "mesh.hpp"
#include "plane.hpp"
#include "rectangle_light.hpp"
#include "sphere.hpp"
#include "transform.hpp"
#include "triangle.hpp"

#include <algorithm>
#include <cmath>
#include <iostream>
#include <unordered_map>
#include <vector>

namespace {

struct Bounds {
    Vector3f mn;
    Vector3f mx;

    Bounds() : mn(1e30f, 1e30f, 1e30f), mx(-1e30f, -1e30f, -1e30f) {}

    void expand(const Vector3f &p) {
        mn[0] = std::min(mn[0], p[0]);
        mn[1] = std::min(mn[1], p[1]);
        mn[2] = std::min(mn[2], p[2]);
        mx[0] = std::max(mx[0], p[0]);
        mx[1] = std::max(mx[1], p[1]);
        mx[2] = std::max(mx[2], p[2]);
    }

    void expand(const Bounds &b) {
        expand(b.mn);
        expand(b.mx);
    }
};

CudaVec3 toCuda(const Vector3f &v) {
    CudaVec3 out;
    out.x = v.x();
    out.y = v.y();
    out.z = v.z();
    return out;
}

CudaVec2 toCuda(const Vector2f &v) {
    CudaVec2 out;
    out.x = v.x();
    out.y = v.y();
    return out;
}

Vector3f transformNormalForExport(const Matrix4f &objectToWorld, const Vector3f &normal) {
    return transformDirection(objectToWorld.inverse().transposed(), normal).normalized();
}

int textureIndex(const Image *image, std::vector<CudaTexture> &textures,
                 std::vector<std::vector<CudaVec3>> &texturePixels,
                 std::unordered_map<const Image *, int> &indices) {
    if (image == nullptr) {
        return -1;
    }
    auto it = indices.find(image);
    if (it != indices.end()) {
        return it->second;
    }

    int index = static_cast<int>(textures.size());
    std::vector<CudaVec3> pixels;
    pixels.reserve(image->Width() * image->Height());
    for (int y = 0; y < image->Height(); ++y) {
        for (int x = 0; x < image->Width(); ++x) {
            pixels.push_back(toCuda(image->GetPixel(x, y)));
        }
    }

    CudaTexture tex;
    tex.pixels = nullptr;
    tex.width = image->Width();
    tex.height = image->Height();
    textures.push_back(tex);
    texturePixels.push_back(pixels);
    indices[image] = index;
    return index;
}

int materialIndex(Material *material, std::vector<CudaMaterial> &materials,
                  std::vector<CudaTexture> &textures,
                  std::vector<std::vector<CudaVec3>> &texturePixels,
                  std::unordered_map<const Image *, int> &textureIndices,
                  std::unordered_map<Material *, int> &indices) {
    auto it = indices.find(material);
    if (it != indices.end()) {
        return it->second;
    }

    CudaMaterial cudaMaterial;
    cudaMaterial.diffuse = toCuda(material != nullptr ? material->getDiffuseColor() : Vector3f(0.8f, 0.8f, 0.8f));
    cudaMaterial.specular = toCuda(material != nullptr ? material->getSpecularColor() : Vector3f::ZERO);
    cudaMaterial.emission = toCuda(material != nullptr ? material->getEmission() : Vector3f::ZERO);
    cudaMaterial.ior = material != nullptr ? material->getIor() : 1.5f;
    cudaMaterial.roughness = material != nullptr ? material->getRoughness() : 0.35f;
    cudaMaterial.dispersion = material != nullptr ? material->getDispersion() : 0.0f;
    cudaMaterial.type = material != nullptr ? static_cast<int>(material->getType()) : 0;
    cudaMaterial.texture = textureIndex(material != nullptr ? material->getTexture() : nullptr,
                                        textures, texturePixels, textureIndices);
    cudaMaterial.normalMap = textureIndex(material != nullptr ? material->getNormalMap() : nullptr,
                                          textures, texturePixels, textureIndices);
    int index = static_cast<int>(materials.size());
    materials.push_back(cudaMaterial);
    indices[material] = index;
    return index;
}

void addTriangle(const Vector3f &a, const Vector3f &b, const Vector3f &c,
                 const Vector3f &na, const Vector3f &nb, const Vector3f &nc,
                 const Vector2f &ta, const Vector2f &tb, const Vector2f &tc,
                 bool hasNormals, bool hasTexCoords, Material *material, const Matrix4f &objectToWorld,
                 std::vector<CudaTriangle> &triangles, std::vector<CudaMaterial> &materials,
                 std::vector<CudaTexture> &textures, std::vector<std::vector<CudaVec3>> &texturePixels,
                 std::unordered_map<const Image *, int> &textureIndices,
                 std::unordered_map<Material *, int> &materialIndices) {
    CudaTriangle tri;
    tri.a = toCuda(transformPoint(objectToWorld, a));
    tri.b = toCuda(transformPoint(objectToWorld, b));
    tri.c = toCuda(transformPoint(objectToWorld, c));
    Vector3f faceNormal = Vector3f::cross(b - a, c - a).normalized();
    tri.na = toCuda(transformNormalForExport(objectToWorld, hasNormals ? na : faceNormal));
    tri.nb = toCuda(transformNormalForExport(objectToWorld, hasNormals ? nb : faceNormal));
    tri.nc = toCuda(transformNormalForExport(objectToWorld, hasNormals ? nc : faceNormal));
    tri.ta = toCuda(ta);
    tri.tb = toCuda(tb);
    tri.tc = toCuda(tc);
    tri.material = materialIndex(material, materials, textures, texturePixels, textureIndices, materialIndices);
    tri.hasNormals = hasNormals ? 1 : 0;
    tri.hasTexCoords = hasTexCoords ? 1 : 0;
    triangles.push_back(tri);
}

void collectObject(Object3D *object, const Matrix4f &objectToWorld,
                   std::vector<CudaSphere> &spheres, std::vector<CudaPlane> &planes,
                   std::vector<CudaDroplet> &droplets, std::vector<CudaTriangle> &triangles,
                   std::vector<CudaVec2> &dropletProfiles,
                   std::vector<CudaRectLight> &lights, std::vector<CudaMaterial> &materials,
                   std::vector<CudaTexture> &textures, std::vector<std::vector<CudaVec3>> &texturePixels,
                   std::unordered_map<const Image *, int> &textureIndices,
                   std::unordered_map<Material *, int> &materialIndices) {
    if (object == nullptr) {
        return;
    }

    Group *group = dynamic_cast<Group *>(object);
    if (group != nullptr) {
        const std::vector<Object3D *> &objects = group->getObjects();
        for (Object3D *child : objects) {
            collectObject(child, objectToWorld, spheres, planes, droplets, triangles, dropletProfiles, lights,
                          materials, textures, texturePixels, textureIndices, materialIndices);
        }
        return;
    }

    Transform *transform = dynamic_cast<Transform *>(object);
    if (transform != nullptr) {
        collectObject(transform->getObject(), objectToWorld * transform->getObjectToWorld(),
                      spheres, planes, droplets, triangles, dropletProfiles, lights, materials, textures,
                      texturePixels, textureIndices, materialIndices);
        return;
    }

    Sphere *sphere = dynamic_cast<Sphere *>(object);
    if (sphere != nullptr) {
        Vector3f worldCenter = transformPoint(objectToWorld, sphere->getCenter());
        Vector3f radiusVector = transformDirection(objectToWorld, Vector3f(sphere->getRadius(), 0.0f, 0.0f));
        CudaSphere cudaSphere;
        cudaSphere.center = toCuda(worldCenter);
        cudaSphere.radius = radiusVector.length();
        cudaSphere.material = materialIndex(sphere->getMaterialPtr(), materials, textures, texturePixels,
                                            textureIndices, materialIndices);
        spheres.push_back(cudaSphere);
        return;
    }

    Plane *plane = dynamic_cast<Plane *>(object);
    if (plane != nullptr) {
        Vector3f n = transformNormalForExport(objectToWorld, plane->getNormalValue()).normalized();
        Vector3f p = transformPoint(objectToWorld, plane->getNormalValue() * plane->getOffset());
        CudaPlane cudaPlane;
        cudaPlane.normal = toCuda(n);
        cudaPlane.offset = Vector3f::dot(n, p);
        cudaPlane.material = materialIndex(plane->getMaterialPtr(), materials, textures, texturePixels,
                                           textureIndices, materialIndices);
        planes.push_back(cudaPlane);
        return;
    }

    Droplet *droplet = dynamic_cast<Droplet *>(object);
    if (droplet != nullptr) {
        Vector3f worldCenter = transformPoint(objectToWorld, droplet->getCenter());
        Vector3f radiusVector = transformDirection(objectToWorld, Vector3f(droplet->getRadius(), 0.0f, 0.0f));
        CudaDroplet cudaDroplet;
        cudaDroplet.center = toCuda(worldCenter);
        cudaDroplet.radius = radiusVector.length();
        cudaDroplet.stretch = droplet->getStretch();
        float radiusScale = droplet->getRadius() > 1e-6f ? cudaDroplet.radius / droplet->getRadius() : 1.0f;
        cudaDroplet.thickness = droplet->getThickness() * radiusScale;
        cudaDroplet.material = materialIndex(droplet->getMaterialPtr(), materials, textures, texturePixels,
                                             textureIndices, materialIndices);
        cudaDroplet.preset = droplet->getPreset();
        cudaDroplet.profileOffset = static_cast<int>(dropletProfiles.size());
        const std::vector<Vector2f> &profile = droplet->getProfile();
        cudaDroplet.profileCount = static_cast<int>(profile.size());
        for (const Vector2f &p : profile) {
            dropletProfiles.push_back(toCuda(p));
        }
        droplets.push_back(cudaDroplet);
        return;
    }

    RectangleLight *rect = dynamic_cast<RectangleLight *>(object);
    if (rect != nullptr) {
        CudaRectLight light;
        light.center = toCuda(transformPoint(objectToWorld, rect->getCenter()));
        light.edgeU = toCuda(transformDirection(objectToWorld, rect->getEdgeU()));
        light.edgeV = toCuda(transformDirection(objectToWorld, rect->getEdgeV()));
        Vector3f normal = Vector3f::cross(transformDirection(objectToWorld, rect->getEdgeU()),
                                          transformDirection(objectToWorld, rect->getEdgeV())).normalized();
        light.normal = toCuda(normal);
        light.emission = toCuda(rect->getMaterialPtr() != nullptr ? rect->getMaterialPtr()->getEmission() : Vector3f::ZERO);
        light.sampleMinU = rect->getSampleMinU();
        light.sampleMaxU = rect->getSampleMaxU();
        light.sampleMinV = rect->getSampleMinV();
        light.sampleMaxV = rect->getSampleMaxV();
        light.sampleArea = rect->getSampleArea();
        lights.push_back(light);

        if (rect->isVisible()) {
            addTriangle(rect->getCenter() - rect->getEdgeU() * 0.5f - rect->getEdgeV() * 0.5f,
                        rect->getCenter() + rect->getEdgeU() * 0.5f - rect->getEdgeV() * 0.5f,
                        rect->getCenter() + rect->getEdgeU() * 0.5f + rect->getEdgeV() * 0.5f,
                        rect->getNormal(), rect->getNormal(), rect->getNormal(),
                        Vector2f(0, 0), Vector2f(1, 0), Vector2f(1, 1),
                        true, true, rect->getMaterialPtr(), objectToWorld,
                        triangles, materials, textures, texturePixels, textureIndices, materialIndices);
            addTriangle(rect->getCenter() - rect->getEdgeU() * 0.5f - rect->getEdgeV() * 0.5f,
                        rect->getCenter() + rect->getEdgeU() * 0.5f + rect->getEdgeV() * 0.5f,
                        rect->getCenter() - rect->getEdgeU() * 0.5f + rect->getEdgeV() * 0.5f,
                        rect->getNormal(), rect->getNormal(), rect->getNormal(),
                        Vector2f(0, 0), Vector2f(1, 1), Vector2f(0, 1),
                        true, true, rect->getMaterialPtr(), objectToWorld,
                        triangles, materials, textures, texturePixels, textureIndices, materialIndices);
        }
        return;
    }

    Triangle *triangle = dynamic_cast<Triangle *>(object);
    if (triangle != nullptr) {
        addTriangle(triangle->getA(), triangle->getB(), triangle->getC(),
                    triangle->getNA(), triangle->getNB(), triangle->getNC(),
                    Vector2f::ZERO, Vector2f(1, 0), Vector2f(0, 1),
                    triangle->hasNormals(), false, triangle->getMaterialPtr(), objectToWorld,
                    triangles, materials, textures, texturePixels, textureIndices, materialIndices);
        return;
    }

    Mesh *mesh = dynamic_cast<Mesh *>(object);
    if (mesh != nullptr) {
        const std::vector<Material *> &meshMaterials = mesh->getMeshMaterials();
        for (const Mesh::TriangleIndex &triIndex : mesh->t) {
            Material *material = mesh->getMaterialPtr();
            if (triIndex.material >= 0 && triIndex.material < static_cast<int>(meshMaterials.size())) {
                material = meshMaterials[triIndex.material];
            }
            bool hasNormals = Mesh::useVertexNormals &&
                              triIndex.normal[0] >= 0 && triIndex.normal[1] >= 0 && triIndex.normal[2] >= 0 &&
                              triIndex.normal[0] < static_cast<int>(mesh->vn.size()) &&
                              triIndex.normal[1] < static_cast<int>(mesh->vn.size()) &&
                              triIndex.normal[2] < static_cast<int>(mesh->vn.size());
            bool hasTex = Mesh::useTexCoords &&
                          triIndex.tex[0] >= 0 && triIndex.tex[1] >= 0 && triIndex.tex[2] >= 0 &&
                          triIndex.tex[0] < static_cast<int>(mesh->vt.size()) &&
                          triIndex.tex[1] < static_cast<int>(mesh->vt.size()) &&
                          triIndex.tex[2] < static_cast<int>(mesh->vt.size());
            Vector3f faceNormal = Vector3f::cross(mesh->v[triIndex.x[1]] - mesh->v[triIndex.x[0]],
                                                  mesh->v[triIndex.x[2]] - mesh->v[triIndex.x[0]]).normalized();
            Vector3f na = hasNormals ? mesh->vn[triIndex.normal[0]] : faceNormal;
            Vector3f nb = hasNormals ? mesh->vn[triIndex.normal[1]] : faceNormal;
            Vector3f nc = hasNormals ? mesh->vn[triIndex.normal[2]] : faceNormal;
            Vector2f ta = hasTex ? mesh->vt[triIndex.tex[0]] : Vector2f::ZERO;
            Vector2f tb = hasTex ? mesh->vt[triIndex.tex[1]] : Vector2f(1, 0);
            Vector2f tc = hasTex ? mesh->vt[triIndex.tex[2]] : Vector2f(0, 1);
            addTriangle(mesh->v[triIndex.x[0]], mesh->v[triIndex.x[1]], mesh->v[triIndex.x[2]],
                        na, nb, nc, ta, tb, tc, hasNormals, hasTex, material, objectToWorld,
                        triangles, materials, textures, texturePixels, textureIndices, materialIndices);
        }
    }
}

Bounds triangleBounds(const CudaTriangle &tri) {
    Bounds b;
    b.expand(Vector3f(tri.a.x, tri.a.y, tri.a.z));
    b.expand(Vector3f(tri.b.x, tri.b.y, tri.b.z));
    b.expand(Vector3f(tri.c.x, tri.c.y, tri.c.z));
    return b;
}

Vector3f triangleCentroid(const CudaTriangle &tri) {
    return (Vector3f(tri.a.x, tri.a.y, tri.a.z) +
            Vector3f(tri.b.x, tri.b.y, tri.b.z) +
            Vector3f(tri.c.x, tri.c.y, tri.c.z)) / 3.0f;
}

int buildBVHRecursive(const std::vector<CudaTriangle> &triangles, std::vector<int> &indices,
                      std::vector<CudaBVHNode> &nodes, int start, int end) {
    Bounds bounds;
    for (int i = start; i < end; ++i) {
        bounds.expand(triangleBounds(triangles[indices[i]]));
    }

    CudaBVHNode node;
    node.boundsMin = toCuda(bounds.mn);
    node.boundsMax = toCuda(bounds.mx);
    node.left = -1;
    node.right = -1;
    node.start = start;
    node.count = end - start;
    int nodeId = static_cast<int>(nodes.size());
    nodes.push_back(node);

    int count = end - start;
    if (count <= 4) {
        return nodeId;
    }

    Bounds centroidBounds;
    for (int i = start; i < end; ++i) {
        centroidBounds.expand(triangleCentroid(triangles[indices[i]]));
    }
    Vector3f extent = centroidBounds.mx - centroidBounds.mn;
    int axis = 0;
    if (extent.y() > extent.x() && extent.y() > extent.z()) {
        axis = 1;
    } else if (extent.z() > extent.x()) {
        axis = 2;
    }
    int mid = (start + end) / 2;
    std::nth_element(indices.begin() + start, indices.begin() + mid, indices.begin() + end,
                     [&](int a, int b) {
                         return triangleCentroid(triangles[a])[axis] < triangleCentroid(triangles[b])[axis];
                     });
    int left = buildBVHRecursive(triangles, indices, nodes, start, mid);
    int right = buildBVHRecursive(triangles, indices, nodes, mid, end);
    nodes[nodeId].left = left;
    nodes[nodeId].right = right;
    nodes[nodeId].count = 0;
    return nodeId;
}

int modeToCuda(RenderMode mode) {
    switch (mode) {
        case RenderMode::RAYCAST:
            return 0;
        case RenderMode::WHITTED:
            return 1;
        case RenderMode::PATH:
            return 2;
        case RenderMode::PATH_NEE:
            return 3;
        case RenderMode::BDPT:
            return 4;
    }
    return 3;
}

} // namespace

bool renderCuda(SceneParser *scene, const RenderOptions &options, Image &image) {
    if (scene == nullptr || scene->getCamera() == nullptr) {
        return false;
    }

    auto *perspective = dynamic_cast<PerspectiveCamera *>(scene->getCamera());
    if (perspective == nullptr) {
        std::cerr << "CUDA renderer currently supports PerspectiveCamera only." << std::endl;
        return false;
    }

    std::vector<CudaMaterial> materials;
    std::vector<CudaSphere> spheres;
    std::vector<CudaPlane> planes;
    std::vector<CudaDroplet> droplets;
    std::vector<CudaVec2> dropletProfiles;
    std::vector<CudaTriangle> triangles;
    std::vector<CudaRectLight> lights;
    std::vector<CudaTexture> textures;
    std::vector<std::vector<CudaVec3>> texturePixels;
    std::unordered_map<const Image *, int> textureIndices;
    std::unordered_map<Material *, int> materialIndices;

    collectObject(scene->getGroup(), Matrix4f::identity(), spheres, planes, droplets, triangles,
                  dropletProfiles, lights,
                  materials, textures, texturePixels, textureIndices, materialIndices);
    if (materials.empty()) {
        materialIndex(nullptr, materials, textures, texturePixels, textureIndices, materialIndices);
    }

    Image *environmentImage = nullptr;
    const char *sceneEnvironment = scene->getEnvironmentTextureName();
    bool forceNoEnvironment = options.environmentTexture == "none" ||
                              options.environmentTexture == "off" ||
                              options.environmentTexture == "0";
    std::string environmentName = forceNoEnvironment
                                  ? ""
                                  : (options.environmentTexture.empty()
                                     ? (sceneEnvironment != nullptr ? sceneEnvironment : "")
                                     : options.environmentTexture);
    int environmentIndex = -1;
    if (!environmentName.empty()) {
        environmentImage = Image::LoadImage(environmentName.c_str());
        if (environmentImage == nullptr) {
            std::cerr << "Could not load environment texture: " << environmentName << std::endl;
            return false;
        }
        environmentIndex = textureIndex(environmentImage, textures, texturePixels, textureIndices);
    }
    for (int i = 0; i < static_cast<int>(textures.size()); ++i) {
        textures[i].pixels = texturePixels[i].empty() ? nullptr : texturePixels[i].data();
    }

    std::vector<int> triIndices(triangles.size());
    for (int i = 0; i < static_cast<int>(triIndices.size()); ++i) {
        triIndices[i] = i;
    }
    std::vector<CudaBVHNode> bvhNodes;
    if (!triIndices.empty()) {
        buildBVHRecursive(triangles, triIndices, bvhNodes, 0, static_cast<int>(triIndices.size()));
    }

    CudaSceneData cudaScene;
    cudaScene.camera.center = toCuda(perspective->getCenter());
    cudaScene.camera.direction = toCuda(perspective->getDirection());
    cudaScene.camera.horizontal = toCuda(perspective->getHorizontal());
    cudaScene.camera.up = toCuda(perspective->getUp());
    cudaScene.camera.angleY = perspective->getAngleY();
    cudaScene.camera.width = image.Width();
    cudaScene.camera.height = image.Height();
    cudaScene.camera.apertureRadius = options.apertureRadius;
    cudaScene.camera.focusDistance = options.focusDistance;
    cudaScene.background = toCuda(scene->getBackgroundColor());
    cudaScene.environment = CudaTexture{nullptr, 0, 0};
    cudaScene.environmentTexture = environmentIndex;
    cudaScene.materials = materials.data();
    cudaScene.materialCount = static_cast<int>(materials.size());
    cudaScene.spheres = spheres.data();
    cudaScene.sphereCount = static_cast<int>(spheres.size());
    cudaScene.planes = planes.data();
    cudaScene.planeCount = static_cast<int>(planes.size());
    cudaScene.droplets = droplets.data();
    cudaScene.dropletCount = static_cast<int>(droplets.size());
    cudaScene.dropletProfiles = dropletProfiles.data();
    cudaScene.dropletProfileCount = static_cast<int>(dropletProfiles.size());
    cudaScene.triangles = triangles.data();
    cudaScene.triangleCount = static_cast<int>(triangles.size());
    cudaScene.bvhNodes = bvhNodes.data();
    cudaScene.bvhNodeCount = static_cast<int>(bvhNodes.size());
    cudaScene.triIndices = triIndices.data();
    cudaScene.triIndexCount = static_cast<int>(triIndices.size());
    cudaScene.lights = lights.data();
    cudaScene.lightCount = static_cast<int>(lights.size());
    cudaScene.textures = textures.data();
    cudaScene.textureCount = static_cast<int>(textures.size());
    cudaScene.mode = modeToCuda(options.mode);
    cudaScene.maxDepth = options.maxDepth;
    cudaScene.neeSamples = options.neeSamples;
    cudaScene.rrProb = options.rrProb;
    cudaScene.useMIS = options.mis ? 1 : 0;
    cudaScene.useCosWeighted = options.cosWeighted ? 1 : 0;
    cudaScene.useFresnel = options.fresnel ? 1 : 0;
    cudaScene.useDispersion = options.dispersion ? 1 : 0;
    cudaScene.useTextures = options.useTextures ? 1 : 0;
    cudaScene.useNormalMaps = options.useNormalMaps ? 1 : 0;
    cudaScene.useGGXSampling = options.useGGXSampling ? 1 : 0;
    cudaScene.useBVH = options.useBVH ? 1 : 0;
    cudaScene.useEnvironment = environmentIndex >= 0 ? 1 : 0;

    std::vector<CudaVec3> pixels(image.Width() * image.Height());
    bool ok = launchCudaRender(cudaScene, image.Width(), image.Height(), std::max(1, options.spp),
                               static_cast<int>(options.seed), options.gammaCorrect,
                               options.fireflyClamp, pixels.data());
    delete environmentImage;
    if (!ok) {
        return false;
    }

    for (int y = 0; y < image.Height(); ++y) {
        for (int x = 0; x < image.Width(); ++x) {
            CudaVec3 p = pixels[y * image.Width() + x];
            image.SetPixel(x, y, Vector3f(p.x, p.y, p.z));
        }
    }
    return true;
}
