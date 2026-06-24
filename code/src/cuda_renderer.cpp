#include "cuda_renderer.hpp"

#include "camera.hpp"
#include "cuda_renderer_data.hpp"
#include "group.hpp"
#include "material.hpp"
#include "mesh.hpp"
#include "rectangle_light.hpp"
#include "sphere.hpp"
#include "transform.hpp"
#include "triangle.hpp"

#include <iostream>
#include <unordered_map>
#include <vector>

namespace {

CudaVec3 toCuda(const Vector3f &v) {
    CudaVec3 out;
    out.x = v.x();
    out.y = v.y();
    out.z = v.z();
    return out;
}

Vector3f transformNormalForExport(const Matrix4f &objectToWorld, const Vector3f &normal) {
    return transformDirection(objectToWorld.inverse().transposed(), normal).normalized();
}

int materialIndex(Material *material, std::vector<CudaMaterial> &materials,
                  std::unordered_map<Material *, int> &indices) {
    auto it = indices.find(material);
    if (it != indices.end()) {
        return it->second;
    }

    CudaMaterial cudaMaterial;
    cudaMaterial.diffuse = toCuda(material != nullptr ? material->getDiffuseColor() : Vector3f(0.8f, 0.8f, 0.8f));
    cudaMaterial.specular = toCuda(material != nullptr ? material->getSpecularColor() : Vector3f::ZERO);
    cudaMaterial.emission = toCuda(material != nullptr ? material->getEmission() : Vector3f::ZERO);
    cudaMaterial.type = material != nullptr ? static_cast<int>(material->getType()) : 0;
    int index = static_cast<int>(materials.size());
    materials.push_back(cudaMaterial);
    indices[material] = index;
    return index;
}

void addTriangle(const Vector3f &a, const Vector3f &b, const Vector3f &c,
                 const Vector3f &na, const Vector3f &nb, const Vector3f &nc,
                 bool hasNormals, Material *material, const Matrix4f &objectToWorld,
                 std::vector<CudaTriangle> &triangles, std::vector<CudaMaterial> &materials,
                 std::unordered_map<Material *, int> &materialIndices) {
    CudaTriangle tri;
    tri.a = toCuda(transformPoint(objectToWorld, a));
    tri.b = toCuda(transformPoint(objectToWorld, b));
    tri.c = toCuda(transformPoint(objectToWorld, c));
    Vector3f faceNormal = Vector3f::cross(b - a, c - a).normalized();
    tri.na = toCuda(transformNormalForExport(objectToWorld, hasNormals ? na : faceNormal));
    tri.nb = toCuda(transformNormalForExport(objectToWorld, hasNormals ? nb : faceNormal));
    tri.nc = toCuda(transformNormalForExport(objectToWorld, hasNormals ? nc : faceNormal));
    tri.material = materialIndex(material, materials, materialIndices);
    tri.hasNormals = hasNormals ? 1 : 0;
    triangles.push_back(tri);
}

void collectObject(Object3D *object, const Matrix4f &objectToWorld,
                   std::vector<CudaSphere> &spheres, std::vector<CudaTriangle> &triangles,
                   std::vector<CudaRectLight> &lights, std::vector<CudaMaterial> &materials,
                   std::unordered_map<Material *, int> &materialIndices) {
    if (object == nullptr) {
        return;
    }

    Group *group = dynamic_cast<Group *>(object);
    if (group != nullptr) {
        const std::vector<Object3D *> &objects = group->getObjects();
        for (Object3D *child : objects) {
            collectObject(child, objectToWorld, spheres, triangles, lights, materials, materialIndices);
        }
        return;
    }

    Transform *transform = dynamic_cast<Transform *>(object);
    if (transform != nullptr) {
        collectObject(transform->getObject(), objectToWorld * transform->getObjectToWorld(),
                      spheres, triangles, lights, materials, materialIndices);
        return;
    }

    Sphere *sphere = dynamic_cast<Sphere *>(object);
    if (sphere != nullptr) {
        Vector3f worldCenter = transformPoint(objectToWorld, sphere->getCenter());
        Vector3f radiusVector = transformDirection(objectToWorld, Vector3f(sphere->getRadius(), 0.0f, 0.0f));
        CudaSphere cudaSphere;
        cudaSphere.center = toCuda(worldCenter);
        cudaSphere.radius = radiusVector.length();
        cudaSphere.material = materialIndex(sphere->getMaterialPtr(), materials, materialIndices);
        spheres.push_back(cudaSphere);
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
        return;
    }

    Triangle *triangle = dynamic_cast<Triangle *>(object);
    if (triangle != nullptr) {
        addTriangle(triangle->getA(), triangle->getB(), triangle->getC(),
                    triangle->getNA(), triangle->getNB(), triangle->getNC(),
                    triangle->hasNormals(), triangle->getMaterialPtr(), objectToWorld,
                    triangles, materials, materialIndices);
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
            Vector3f faceNormal = Vector3f::cross(mesh->v[triIndex.x[1]] - mesh->v[triIndex.x[0]],
                                                  mesh->v[triIndex.x[2]] - mesh->v[triIndex.x[0]]).normalized();
            Vector3f na = hasNormals ? mesh->vn[triIndex.normal[0]] : faceNormal;
            Vector3f nb = hasNormals ? mesh->vn[triIndex.normal[1]] : faceNormal;
            Vector3f nc = hasNormals ? mesh->vn[triIndex.normal[2]] : faceNormal;
            addTriangle(mesh->v[triIndex.x[0]], mesh->v[triIndex.x[1]], mesh->v[triIndex.x[2]],
                        na, nb, nc, hasNormals, material, objectToWorld,
                        triangles, materials, materialIndices);
        }
    }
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
    std::vector<CudaTriangle> triangles;
    std::vector<CudaRectLight> lights;
    std::unordered_map<Material *, int> materialIndices;

    collectObject(scene->getGroup(), Matrix4f::identity(), spheres, triangles, lights, materials, materialIndices);
    if (materials.empty()) {
        materialIndex(nullptr, materials, materialIndices);
    }

    CudaSceneData cudaScene;
    cudaScene.camera.center = toCuda(perspective->getCenter());
    cudaScene.camera.direction = toCuda(perspective->getDirection());
    cudaScene.camera.horizontal = toCuda(perspective->getHorizontal());
    cudaScene.camera.up = toCuda(perspective->getUp());
    cudaScene.camera.angleY = perspective->getAngleY();
    cudaScene.camera.width = image.Width();
    cudaScene.camera.height = image.Height();
    cudaScene.background = toCuda(scene->getBackgroundColor());
    cudaScene.materials = materials.data();
    cudaScene.materialCount = static_cast<int>(materials.size());
    cudaScene.spheres = spheres.data();
    cudaScene.sphereCount = static_cast<int>(spheres.size());
    cudaScene.triangles = triangles.data();
    cudaScene.triangleCount = static_cast<int>(triangles.size());
    cudaScene.lights = lights.data();
    cudaScene.lightCount = static_cast<int>(lights.size());

    std::vector<CudaVec3> pixels(image.Width() * image.Height());
    bool ok = launchCudaRender(cudaScene, image.Width(), image.Height(), std::max(1, options.spp),
                               static_cast<int>(options.seed), options.gammaCorrect,
                               options.fireflyClamp, pixels.data());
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
