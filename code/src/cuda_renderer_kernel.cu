#include "cuda_renderer_data.hpp"

#include <cuda_runtime.h>
#include <cmath>
#include <iostream>

namespace {

__host__ __device__ CudaVec3 makeVec(float x, float y, float z) {
    CudaVec3 v{x, y, z};
    return v;
}

__host__ __device__ CudaVec3 operator+(const CudaVec3 &a, const CudaVec3 &b) {
    return makeVec(a.x + b.x, a.y + b.y, a.z + b.z);
}

__host__ __device__ CudaVec3 operator-(const CudaVec3 &a, const CudaVec3 &b) {
    return makeVec(a.x - b.x, a.y - b.y, a.z - b.z);
}

__host__ __device__ CudaVec3 operator-(const CudaVec3 &a) {
    return makeVec(-a.x, -a.y, -a.z);
}

__host__ __device__ CudaVec3 operator*(const CudaVec3 &a, float b) {
    return makeVec(a.x * b, a.y * b, a.z * b);
}

__host__ __device__ CudaVec3 operator*(const CudaVec3 &a, const CudaVec3 &b) {
    return makeVec(a.x * b.x, a.y * b.y, a.z * b.z);
}

__host__ __device__ CudaVec3 operator/(const CudaVec3 &a, float b) {
    return makeVec(a.x / b, a.y / b, a.z / b);
}

__host__ __device__ float dot(const CudaVec3 &a, const CudaVec3 &b) {
    return a.x * b.x + a.y * b.y + a.z * b.z;
}

__host__ __device__ CudaVec3 cross(const CudaVec3 &a, const CudaVec3 &b) {
    return makeVec(a.y * b.z - a.z * b.y,
                   a.z * b.x - a.x * b.z,
                   a.x * b.y - a.y * b.x);
}

__host__ __device__ float length(const CudaVec3 &a) {
    return sqrtf(dot(a, a));
}

__host__ __device__ CudaVec3 normalize(const CudaVec3 &a) {
    float len = length(a);
    if (len <= 1e-8f) {
        return makeVec(0.0f, 0.0f, 0.0f);
    }
    return a / len;
}

__host__ __device__ CudaVec3 clamp01(const CudaVec3 &v) {
    return makeVec(fminf(1.0f, fmaxf(0.0f, v.x)),
                   fminf(1.0f, fmaxf(0.0f, v.y)),
                   fminf(1.0f, fmaxf(0.0f, v.z)));
}

__device__ unsigned int hashSeed(unsigned int x) {
    x ^= x >> 17;
    x *= 0xed5ad4bbU;
    x ^= x >> 11;
    x *= 0xac4c1b51U;
    x ^= x >> 15;
    x *= 0x31848babU;
    x ^= x >> 14;
    return x;
}

__device__ float rand01(unsigned int &state) {
    state = 1664525U * state + 1013904223U;
    return float((state >> 8) & 0x00ffffffU) / float(0x01000000U);
}

struct HitData {
    float t;
    CudaVec3 normal;
    int material;
};

__device__ bool intersectSphere(const CudaSphere &sphere, const CudaVec3 &origin,
                                const CudaVec3 &dir, float tMin, HitData &hit) {
    CudaVec3 oc = origin - sphere.center;
    float a = dot(dir, dir);
    float b = 2.0f * dot(oc, dir);
    float c = dot(oc, oc) - sphere.radius * sphere.radius;
    float disc = b * b - 4.0f * a * c;
    if (disc < 0.0f) {
        return false;
    }
    float root = sqrtf(disc);
    float t = (-b - root) / (2.0f * a);
    if (t < tMin || t > hit.t) {
        t = (-b + root) / (2.0f * a);
    }
    if (t < tMin || t > hit.t) {
        return false;
    }
    CudaVec3 p = origin + dir * t;
    hit.t = t;
    hit.normal = normalize(p - sphere.center);
    if (dot(hit.normal, dir) > 0.0f) {
        hit.normal = -hit.normal;
    }
    hit.material = sphere.material;
    return true;
}

__device__ bool intersectTriangle(const CudaTriangle &tri, const CudaVec3 &origin,
                                  const CudaVec3 &dir, float tMin, HitData &hit) {
    CudaVec3 e1 = tri.b - tri.a;
    CudaVec3 e2 = tri.c - tri.a;
    CudaVec3 p = cross(dir, e2);
    float det = dot(e1, p);
    if (fabsf(det) < 1e-7f) {
        return false;
    }
    float invDet = 1.0f / det;
    CudaVec3 s = origin - tri.a;
    float u = dot(s, p) * invDet;
    if (u < -1e-6f || u > 1.0f + 1e-6f) {
        return false;
    }
    CudaVec3 q = cross(s, e1);
    float v = dot(dir, q) * invDet;
    if (v < -1e-6f || u + v > 1.0f + 1e-6f) {
        return false;
    }
    float t = dot(e2, q) * invDet;
    if (t < tMin || t > hit.t) {
        return false;
    }
    float w = 1.0f - u - v;
    CudaVec3 n = tri.hasNormals ? normalize(tri.na * w + tri.nb * u + tri.nc * v)
                                : normalize(cross(e1, e2));
    if (dot(n, dir) > 0.0f) {
        n = -n;
    }
    hit.t = t;
    hit.normal = n;
    hit.material = tri.material;
    return true;
}

__device__ bool intersectScene(const CudaSceneData scene, const CudaVec3 &origin,
                               const CudaVec3 &dir, float tMin, HitData &hit) {
    bool found = false;
    for (int i = 0; i < scene.sphereCount; ++i) {
        found |= intersectSphere(scene.spheres[i], origin, dir, tMin, hit);
    }
    for (int i = 0; i < scene.triangleCount; ++i) {
        found |= intersectTriangle(scene.triangles[i], origin, dir, tMin, hit);
    }
    return found;
}

__device__ bool occluded(const CudaSceneData scene, const CudaVec3 &origin,
                         const CudaVec3 &dir, float maxDistance) {
    HitData hit;
    hit.t = maxDistance;
    hit.material = -1;
    return intersectScene(scene, origin, dir, 1e-4f, hit);
}

__device__ CudaVec3 shadeDirect(const CudaSceneData scene, const CudaVec3 &origin,
                                const CudaVec3 &dir, unsigned int &rng) {
    HitData hit;
    hit.t = 1e30f;
    hit.material = -1;
    if (!intersectScene(scene, origin, dir, 1e-4f, hit)) {
        return scene.background;
    }

    if (hit.material < 0 || hit.material >= scene.materialCount) {
        return makeVec(0.0f, 0.0f, 0.0f);
    }
    const CudaMaterial &mat = scene.materials[hit.material];
    if (mat.emission.x > 0.0f || mat.emission.y > 0.0f || mat.emission.z > 0.0f) {
        return mat.emission;
    }

    CudaVec3 hitPoint = origin + dir * hit.t;
    CudaVec3 viewDir = normalize(-dir);
    CudaVec3 color = makeVec(0.0f, 0.0f, 0.0f);

    for (int li = 0; li < scene.lightCount; ++li) {
        const CudaRectLight &light = scene.lights[li];
        float au = light.sampleMinU + (light.sampleMaxU - light.sampleMinU) * rand01(rng);
        float av = light.sampleMinV + (light.sampleMaxV - light.sampleMinV) * rand01(rng);
        CudaVec3 lightPoint = light.center + light.edgeU * au + light.edgeV * av;
        CudaVec3 toLight = lightPoint - hitPoint;
        float dist2 = dot(toLight, toLight);
        if (dist2 <= 1e-8f || light.sampleArea <= 0.0f) {
            continue;
        }
        float dist = sqrtf(dist2);
        CudaVec3 wi = toLight / dist;
        float cosSurface = fmaxf(0.0f, dot(hit.normal, wi));
        float cosLight = fmaxf(0.0f, dot(normalize(light.normal), -wi));
        if (cosSurface <= 0.0f || cosLight <= 0.0f) {
            continue;
        }
        CudaVec3 shadowOrigin = hitPoint + hit.normal * (dot(hit.normal, wi) >= 0.0f ? 1e-4f : -1e-4f);
        if (occluded(scene, shadowOrigin, wi, fmaxf(0.0f, dist - 1e-3f))) {
            continue;
        }
        float lightPdf = dist2 / fmaxf(1e-6f, cosLight * light.sampleArea);
        CudaVec3 brdf = mat.diffuse * (1.0f / 3.1415926535f);
        if (mat.specular.x > 0.0f || mat.specular.y > 0.0f || mat.specular.z > 0.0f) {
            CudaVec3 halfDir = normalize(wi + viewDir);
            float spec = powf(fmaxf(0.0f, dot(hit.normal, halfDir)), 64.0f);
            brdf = brdf + mat.specular * spec;
        }
        color = color + light.emission * brdf * (cosSurface / fmaxf(1e-7f, lightPdf));
    }

    return color;
}

__device__ CudaVec3 generateRayDir(const CudaCamera &camera, float px, float py) {
    float angleX = camera.angleY * float(camera.width) / float(camera.height);
    float fx = tanf(angleX * 0.5f) * 2.0f / float(camera.width);
    float fy = tanf(camera.angleY * 0.5f) * 2.0f / float(camera.height);
    return normalize(camera.direction +
                     camera.horizontal * ((px - float(camera.width) * 0.5f) * fx) +
                     camera.up * ((py - float(camera.height) * 0.5f) * fy));
}

__global__ void renderKernel(CudaSceneData scene, int width, int height, int spp, int seed,
                             int gammaCorrect, float fireflyClamp, CudaVec3 *pixels) {
    int x = blockIdx.x * blockDim.x + threadIdx.x;
    int y = blockIdx.y * blockDim.y + threadIdx.y;
    if (x >= width || y >= height) {
        return;
    }

    unsigned int rng = hashSeed(seed ^ (y * width + x));
    CudaVec3 accum = makeVec(0.0f, 0.0f, 0.0f);
    for (int s = 0; s < spp; ++s) {
        float dx = spp == 1 ? 0.5f : rand01(rng);
        float dy = spp == 1 ? 0.5f : rand01(rng);
        CudaVec3 dir = generateRayDir(scene.camera, float(x) + dx, float(y) + dy);
        accum = accum + shadeDirect(scene, scene.camera.center, dir, rng);
    }
    CudaVec3 color = accum / float(spp);
    if (fireflyClamp > 0.0f) {
        color.x = fminf(color.x, fireflyClamp);
        color.y = fminf(color.y, fireflyClamp);
        color.z = fminf(color.z, fireflyClamp);
    }
    color.x = fmaxf(0.0f, color.x);
    color.y = fmaxf(0.0f, color.y);
    color.z = fmaxf(0.0f, color.z);
    if (gammaCorrect) {
        color.x = powf(color.x, 1.0f / 2.2f);
        color.y = powf(color.y, 1.0f / 2.2f);
        color.z = powf(color.z, 1.0f / 2.2f);
    }
    pixels[y * width + x] = clamp01(color);
}

template <typename T>
bool uploadArray(const T *host, int count, T **device) {
    *device = nullptr;
    if (count <= 0) {
        return true;
    }
    cudaError_t err = cudaMalloc(reinterpret_cast<void **>(device), sizeof(T) * count);
    if (err != cudaSuccess) {
        std::cerr << "cudaMalloc failed: " << cudaGetErrorString(err) << std::endl;
        return false;
    }
    err = cudaMemcpy(*device, host, sizeof(T) * count, cudaMemcpyHostToDevice);
    if (err != cudaSuccess) {
        std::cerr << "cudaMemcpy H2D failed: " << cudaGetErrorString(err) << std::endl;
        cudaFree(*device);
        *device = nullptr;
        return false;
    }
    return true;
}

} // namespace

bool launchCudaRender(const CudaSceneData &hostScene, int width, int height, int spp, int seed,
                      bool gammaCorrect, float fireflyClamp, CudaVec3 *hostPixels) {
    CudaSceneData deviceScene = hostScene;
    CudaVec3 *devicePixels = nullptr;

    if (!uploadArray(hostScene.materials, hostScene.materialCount, &deviceScene.materials) ||
        !uploadArray(hostScene.spheres, hostScene.sphereCount, &deviceScene.spheres) ||
        !uploadArray(hostScene.triangles, hostScene.triangleCount, &deviceScene.triangles) ||
        !uploadArray(hostScene.lights, hostScene.lightCount, &deviceScene.lights)) {
        cudaFree(deviceScene.materials);
        cudaFree(deviceScene.spheres);
        cudaFree(deviceScene.triangles);
        cudaFree(deviceScene.lights);
        return false;
    }

    cudaError_t err = cudaMalloc(reinterpret_cast<void **>(&devicePixels), sizeof(CudaVec3) * width * height);
    if (err != cudaSuccess) {
        std::cerr << "cudaMalloc pixels failed: " << cudaGetErrorString(err) << std::endl;
        cudaFree(deviceScene.materials);
        cudaFree(deviceScene.spheres);
        cudaFree(deviceScene.triangles);
        cudaFree(deviceScene.lights);
        return false;
    }

    dim3 block(16, 16);
    dim3 grid((width + block.x - 1) / block.x, (height + block.y - 1) / block.y);
    renderKernel<<<grid, block>>>(deviceScene, width, height, spp, seed,
                                  gammaCorrect ? 1 : 0, fireflyClamp, devicePixels);
    err = cudaGetLastError();
    if (err == cudaSuccess) {
        err = cudaDeviceSynchronize();
    }
    if (err != cudaSuccess) {
        std::cerr << "CUDA render failed: " << cudaGetErrorString(err) << std::endl;
        cudaFree(devicePixels);
        cudaFree(deviceScene.materials);
        cudaFree(deviceScene.spheres);
        cudaFree(deviceScene.triangles);
        cudaFree(deviceScene.lights);
        return false;
    }

    err = cudaMemcpy(hostPixels, devicePixels, sizeof(CudaVec3) * width * height, cudaMemcpyDeviceToHost);
    if (err != cudaSuccess) {
        std::cerr << "cudaMemcpy D2H failed: " << cudaGetErrorString(err) << std::endl;
    }

    cudaFree(devicePixels);
    cudaFree(deviceScene.materials);
    cudaFree(deviceScene.spheres);
    cudaFree(deviceScene.triangles);
    cudaFree(deviceScene.lights);
    return err == cudaSuccess;
}
