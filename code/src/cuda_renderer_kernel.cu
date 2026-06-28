#include "cuda_renderer_data.hpp"

#include <cuda_runtime.h>
#include <cmath>
#include <iostream>
#include <vector>

namespace {

const float kPi = 3.14159265358979323846f;
const float kEps = 1e-4f;

__host__ __device__ CudaVec3 makeVec(float x, float y, float z) {
    CudaVec3 v{x, y, z};
    return v;
}

__host__ __device__ CudaVec2 makeVec2(float x, float y) {
    CudaVec2 v{x, y};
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

__host__ __device__ CudaVec3 operator*(float b, const CudaVec3 &a) {
    return a * b;
}

__host__ __device__ CudaVec3 operator*(const CudaVec3 &a, const CudaVec3 &b) {
    return makeVec(a.x * b.x, a.y * b.y, a.z * b.z);
}

__host__ __device__ CudaVec3 operator/(const CudaVec3 &a, float b) {
    return makeVec(a.x / b, a.y / b, a.z / b);
}

__host__ __device__ CudaVec2 operator+(const CudaVec2 &a, const CudaVec2 &b) {
    return makeVec2(a.x + b.x, a.y + b.y);
}

__host__ __device__ CudaVec2 operator-(const CudaVec2 &a, const CudaVec2 &b) {
    return makeVec2(a.x - b.x, a.y - b.y);
}

__host__ __device__ CudaVec2 operator*(const CudaVec2 &a, float b) {
    return makeVec2(a.x * b, a.y * b);
}

__host__ __device__ float dot(const CudaVec3 &a, const CudaVec3 &b) {
    return a.x * b.x + a.y * b.y + a.z * b.z;
}

__host__ __device__ CudaVec3 cross(const CudaVec3 &a, const CudaVec3 &b) {
    return makeVec(a.y * b.z - a.z * b.y,
                   a.z * b.x - a.x * b.z,
                   a.x * b.y - a.y * b.x);
}

__host__ __device__ float length2(const CudaVec3 &a) {
    return dot(a, a);
}

__host__ __device__ float length(const CudaVec3 &a) {
    return sqrtf(length2(a));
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

__host__ __device__ CudaVec3 clampFireflyContribution(const CudaVec3 &v, float clampValue) {
    if (clampValue <= 0.0f) {
        return v;
    }
    float m = fmaxf(v.x, fmaxf(v.y, v.z));
    if (m <= clampValue) {
        return v;
    }
    float scale = clampValue / fmaxf(m, 1e-6f);
    return v * scale;
}

__host__ __device__ float maxComponent(const CudaVec3 &v) {
    return fmaxf(v.x, fmaxf(v.y, v.z));
}

__host__ __device__ CudaVec3 faceForward(const CudaVec3 &normal, const CudaVec3 &wo) {
    return dot(normal, wo) < 0.0f ? -normal : normal;
}

__host__ __device__ CudaVec3 reflect(const CudaVec3 &incident, const CudaVec3 &normal) {
    return incident - normal * (2.0f * dot(incident, normal));
}

__host__ __device__ bool refract(const CudaVec3 &incident, const CudaVec3 &normal,
                                 float materialIor, CudaVec3 &refracted, float *etaOut = nullptr) {
    CudaVec3 n = normal;
    float cosi = fmaxf(-1.0f, fminf(1.0f, dot(incident, n)));
    float etai = 1.0f;
    float etat = materialIor;
    if (cosi > 0.0f) {
        float tmp = etai;
        etai = etat;
        etat = tmp;
        n = -n;
    } else {
        cosi = -cosi;
    }
    float eta = etai / etat;
    float k = 1.0f - eta * eta * (1.0f - cosi * cosi);
    if (etaOut != nullptr) {
        *etaOut = eta;
    }
    if (k < 0.0f) {
        return false;
    }
    refracted = normalize(incident * eta + n * (eta * cosi - sqrtf(k)));
    return true;
}

__host__ __device__ float fresnelSchlick(float cosTheta, float ior) {
    float r0 = (1.0f - ior) / (1.0f + ior);
    r0 *= r0;
    return r0 + (1.0f - r0) * powf(fmaxf(0.0f, 1.0f - cosTheta), 5.0f);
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
    CudaVec2 uv;
    int material;
    int hasUv;
};

struct BSDFSample {
    CudaVec3 direction;
    CudaVec3 weight;
    float pdf;
    int valid;
    int delta;
};

__device__ int pickSpectralChannel(unsigned int &rng) {
    float r = rand01(rng);
    if (r < 1.0f / 3.0f) {
        return 0;
    }
    if (r < 2.0f / 3.0f) {
        return 1;
    }
    return 2;
}

struct BDPTVertex {
    CudaVec3 position;
    CudaVec3 normal;
    CudaVec3 prevDir;
    CudaVec3 beta;
    CudaVec3 surfaceColor;
    CudaMaterial material;
    int valid;
    int delta;
    int emissive;
};

__device__ CudaVec3 tangentToWorld(const CudaVec3 &normal, float x, float y, float z) {
    CudaVec3 n = normalize(normal);
    CudaVec3 helper = fabsf(n.x) > 0.9f ? makeVec(0.0f, 1.0f, 0.0f) : makeVec(1.0f, 0.0f, 0.0f);
    CudaVec3 tangent = normalize(cross(helper, n));
    CudaVec3 bitangent = normalize(cross(n, tangent));
    return normalize(tangent * x + bitangent * y + n * z);
}

__device__ CudaVec3 uniformSampleHemisphere(const CudaVec3 &normal, unsigned int &rng) {
    float r1 = rand01(rng);
    float r2 = rand01(rng);
    float phi = 2.0f * kPi * r1;
    float z = r2;
    float r = sqrtf(fmaxf(0.0f, 1.0f - z * z));
    return tangentToWorld(normal, r * cosf(phi), r * sinf(phi), z);
}

__device__ CudaVec3 cosineSampleHemisphere(const CudaVec3 &normal, unsigned int &rng) {
    float r1 = rand01(rng);
    float r2 = rand01(rng);
    float r = sqrtf(r1);
    float phi = 2.0f * kPi * r2;
    float x = r * cosf(phi);
    float y = r * sinf(phi);
    float z = sqrtf(fmaxf(0.0f, 1.0f - r1));
    return tangentToWorld(normal, x, y, z);
}

__device__ CudaVec3 sampleTexture(const CudaSceneData &scene, int textureId, const CudaVec2 &uv) {
    if (textureId < 0 || textureId >= scene.textureCount) {
        return makeVec(1.0f, 1.0f, 1.0f);
    }
    CudaTexture tex = scene.textures[textureId];
    if (tex.pixels == nullptr || tex.width <= 0 || tex.height <= 0) {
        return makeVec(1.0f, 1.0f, 1.0f);
    }
    float u = uv.x - floorf(uv.x);
    float v = uv.y - floorf(uv.y);
    float x = u * float(tex.width - 1);
    float y = (1.0f - v) * float(tex.height - 1);
    int x0 = max(0, min(tex.width - 1, int(floorf(x))));
    int y0 = max(0, min(tex.height - 1, int(floorf(y))));
    int x1 = min(tex.width - 1, x0 + 1);
    int y1 = min(tex.height - 1, y0 + 1);
    float tx = x - float(x0);
    float ty = y - float(y0);
    CudaVec3 c00 = tex.pixels[y0 * tex.width + x0];
    CudaVec3 c10 = tex.pixels[y0 * tex.width + x1];
    CudaVec3 c01 = tex.pixels[y1 * tex.width + x0];
    CudaVec3 c11 = tex.pixels[y1 * tex.width + x1];
    CudaVec3 a = c00 * (1.0f - tx) + c10 * tx;
    CudaVec3 b = c01 * (1.0f - tx) + c11 * tx;
    return a * (1.0f - ty) + b * ty;
}

__device__ CudaVec3 environmentColor(const CudaSceneData &scene, const CudaVec3 &dir) {
    if (!scene.useEnvironment || scene.environmentTexture < 0) {
        return scene.background;
    }
    CudaVec3 d = normalize(dir);
    float u = 0.5f + atan2f(d.z, d.x) / (2.0f * kPi);
    float v = 0.5f - asinf(fmaxf(-1.0f, fminf(1.0f, d.y))) / kPi;
    return sampleTexture(scene, scene.environmentTexture, makeVec2(u, v));
}

__device__ CudaVec3 materialDiffuseAt(const CudaSceneData &scene, const CudaMaterial &mat, const HitData &hit) {
    if (!scene.useTextures || mat.texture < 0 || !hit.hasUv) {
        return mat.diffuse;
    }
    return sampleTexture(scene, mat.texture, hit.uv) * mat.diffuse;
}

__device__ CudaVec3 materialNormalAt(const CudaSceneData &scene, const CudaMaterial &mat, const HitData &hit) {
    if (!scene.useNormalMaps || mat.normalMap < 0 || !hit.hasUv) {
        return hit.normal;
    }
    CudaVec3 mapped = sampleTexture(scene, mat.normalMap, hit.uv) * 2.0f - makeVec(1.0f, 1.0f, 1.0f);
    return tangentToWorld(hit.normal, mapped.x, mapped.y, mapped.z);
}

__device__ CudaVec3 materialEmissionAt(const CudaSceneData &scene, const CudaMaterial &mat, const HitData &hit) {
    if (!scene.useTextures || mat.texture < 0 || !hit.hasUv) {
        return mat.emission;
    }
    return mat.emission * mat.diffuse * sampleTexture(scene, mat.texture, hit.uv);
}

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
    CudaVec3 outward = normalize(p - sphere.center);
    hit.t = t;
    hit.normal = outward;
    hit.material = sphere.material;
    hit.uv = makeVec2(0.5f + atan2f(outward.z, outward.x) / (2.0f * kPi),
                      0.5f - asinf(fmaxf(-1.0f, fminf(1.0f, outward.y))) / kPi);
    hit.hasUv = 1;
    return true;
}

__device__ bool intersectPlane(const CudaPlane &plane, const CudaVec3 &origin,
                               const CudaVec3 &dir, float tMin, HitData &hit) {
    CudaVec3 n = normalize(plane.normal);
    float denom = dot(n, dir);
    if (fabsf(denom) < 1e-6f) {
        return false;
    }
    float t = (plane.offset - dot(origin, n)) / denom;
    if (t < tMin || t > hit.t) {
        return false;
    }
    CudaVec3 p = origin + dir * t;
    hit.t = t;
    hit.normal = denom < 0.0f ? n : -n;
    hit.material = plane.material;
    hit.uv = makeVec2(p.x * 0.25f, p.z * 0.25f);
    hit.hasUv = 1;
    return true;
}

__device__ CudaVec2 bezierPoint2(const CudaVec2 &p0, const CudaVec2 &p1,
                                 const CudaVec2 &p2, const CudaVec2 &p3, float t) {
    float u = 1.0f - t;
    return p0 * (u * u * u) + p1 * (3.0f * u * u * t) +
           p2 * (3.0f * u * t * t) + p3 * (t * t * t);
}

__device__ CudaVec2 bezierDerivative2(const CudaVec2 &p0, const CudaVec2 &p1,
                                      const CudaVec2 &p2, const CudaVec2 &p3, float t) {
    float u = 1.0f - t;
    return (p1 - p0) * (3.0f * u * u) +
           (p2 - p1) * (6.0f * u * t) +
           (p3 - p2) * (3.0f * t * t);
}

__device__ int solveUnitCubic(float a, float b, float c, float d, float roots[3]) {
    const float eps = 1e-7f;
    int count = 0;
    if (fabsf(a) < eps) {
        if (fabsf(b) < eps) {
            if (fabsf(c) < eps) {
                if (fabsf(d) < eps) {
                    roots[count++] = 0.0f;
                }
                return count;
            }
            roots[count++] = -d / c;
            return count;
        }
        float disc = c * c - 4.0f * b * d;
        if (disc < -eps) {
            return 0;
        }
        disc = fmaxf(0.0f, disc);
        float s = sqrtf(disc);
        roots[count++] = (-c - s) / (2.0f * b);
        if (s > eps) {
            roots[count++] = (-c + s) / (2.0f * b);
        }
        return count;
    }

    float invA = 1.0f / a;
    float ba = b * invA;
    float ca = c * invA;
    float da = d * invA;
    float p = ca - ba * ba / 3.0f;
    float q = 2.0f * ba * ba * ba / 27.0f - ba * ca / 3.0f + da;
    float halfQ = 0.5f * q;
    float disc = halfQ * halfQ + p * p * p / 27.0f;
    float offset = ba / 3.0f;

    if (disc > eps) {
        float s = sqrtf(disc);
        roots[count++] = cbrtf(-halfQ + s) + cbrtf(-halfQ - s) - offset;
    } else if (disc >= -eps) {
        float u = cbrtf(-halfQ);
        roots[count++] = 2.0f * u - offset;
        roots[count++] = -u - offset;
    } else {
        float r = 2.0f * sqrtf(fmaxf(0.0f, -p / 3.0f));
        float arg = (3.0f * q / (2.0f * p)) * sqrtf(fmaxf(0.0f, -3.0f / p));
        arg = fmaxf(-1.0f, fminf(1.0f, arg));
        float theta = acosf(arg) / 3.0f;
        roots[count++] = r * cosf(theta) - offset;
        roots[count++] = r * cosf(theta - 2.0f * kPi / 3.0f) - offset;
        roots[count++] = r * cosf(theta - 4.0f * kPi / 3.0f) - offset;
    }
    return count;
}

__device__ bool solveBezierY(const CudaVec2 &p0, const CudaVec2 &p1,
                             const CudaVec2 &p2, const CudaVec2 &p3,
                             float yy, float *tOut) {
    float a = -p0.x + 3.0f * p1.x - 3.0f * p2.x + p3.x;
    float b = 3.0f * p0.x - 6.0f * p1.x + 3.0f * p2.x;
    float c = -3.0f * p0.x + 3.0f * p1.x;
    float d = p0.x - yy;
    float roots[3] = {0.0f, 0.0f, 0.0f};
    int count = solveUnitCubic(a, b, c, d, roots);

    bool found = false;
    float bestT = 0.0f;
    float bestError = 1e30f;
    for (int i = 0; i < count; ++i) {
        float t = roots[i];
        if (t < -1e-5f || t > 1.0f + 1e-5f) {
            continue;
        }
        t = fmaxf(0.0f, fminf(1.0f, t));
        float err = fabsf(bezierPoint2(p0, p1, p2, p3, t).x - yy);
        if (err < bestError) {
            bestError = err;
            bestT = t;
            found = true;
        }
    }
    if (!found || bestError > 1e-3f) {
        return false;
    }
    *tOut = bestT;
    return true;
}

__device__ float dropletBezierRadius(const CudaSceneData scene, const CudaDroplet &drop,
                                     float yy, float *drdy) {
    if (drop.profileOffset < 0 || drop.profileCount < 4 ||
        drop.profileOffset + drop.profileCount > scene.dropletProfileCount ||
        ((drop.profileCount - 1) % 3) != 0) {
        if (drdy != nullptr) {
            *drdy = 0.0f;
        }
        return -1.0f;
    }
    for (int i = 0; i + 3 < drop.profileCount; i += 3) {
        CudaVec2 p0 = scene.dropletProfiles[drop.profileOffset + i];
        CudaVec2 p1 = scene.dropletProfiles[drop.profileOffset + i + 1];
        CudaVec2 p2 = scene.dropletProfiles[drop.profileOffset + i + 2];
        CudaVec2 p3 = scene.dropletProfiles[drop.profileOffset + i + 3];
        float minY = fminf(p0.x, p3.x) - 1e-5f;
        float maxY = fmaxf(p0.x, p3.x) + 1e-5f;
        if (yy < minY || yy > maxY) {
            continue;
        }
        float t = 0.0f;
        if (!solveBezierY(p0, p1, p2, p3, yy, &t)) {
            continue;
        }
        CudaVec2 point = bezierPoint2(p0, p1, p2, p3, t);
        CudaVec2 deriv = bezierDerivative2(p0, p1, p2, p3, t);
        if (drdy != nullptr) {
            *drdy = fabsf(deriv.x) > 1e-6f ? (deriv.y / deriv.x) / drop.stretch : 0.0f;
        }
        return drop.radius * fmaxf(0.0f, point.y);
    }
    if (drdy != nullptr) {
        *drdy = 0.0f;
    }
    return -1.0f;
}

__device__ float dropletLocalRadius(const CudaSceneData scene, const CudaDroplet &drop, float y, float *drdy) {
    float yy = y / (drop.radius * drop.stretch);
    if (drop.profileCount >= 4 && ((drop.profileCount - 1) % 3) == 0) {
        return dropletBezierRadius(scene, drop, yy, drdy);
    }
    const float ysDrop[8] = {-0.95f, -0.78f, -0.35f, 0.08f, 0.44f, 0.76f, 1.00f, 1.00f};
    const float rsDrop[8] = {0.18f, 0.58f, 0.82f, 0.70f, 0.46f, 0.20f, 0.00f, 0.00f};
    const float ysGoblet[8] = {-1.00f, -0.72f, -0.54f, -0.38f, -0.08f, 0.44f, 0.86f, 1.00f};
    const float rsGoblet[8] = {0.10f, 0.12f, 0.24f, 0.56f, 0.72f, 0.62f, 0.72f, 0.58f};
    const float *ys = drop.preset == 1 ? ysGoblet : ysDrop;
    const float *rs = drop.preset == 1 ? rsGoblet : rsDrop;
    if (yy < ys[0] || yy > ys[7]) {
        if (drdy != nullptr) {
            *drdy = 0.0f;
        }
        return -1.0f;
    }
    for (int i = 0; i < 7; ++i) {
        if (yy >= ys[i] && yy <= ys[i + 1]) {
            float span = fmaxf(1e-6f, ys[i + 1] - ys[i]);
            float t = (yy - ys[i]) / span;
            if (drdy != nullptr) {
                *drdy = (rs[i + 1] - rs[i]) / span / drop.stretch;
            }
            return drop.radius * ((1.0f - t) * rs[i] + t * rs[i + 1]);
        }
    }
    return -1.0f;
}

__device__ bool dropletFieldValue(const CudaSceneData scene, const CudaDroplet &drop,
                                  const CudaVec3 &p, float *value) {
    float target = dropletLocalRadius(scene, drop, p.y, nullptr);
    if (target < 0.0f) {
        if (value != nullptr) {
            *value = 0.0f;
        }
        return false;
    }
    float r = sqrtf(p.x * p.x + p.z * p.z);
    if (value != nullptr) {
        *value = r - target;
    }
    return true;
}

__device__ float dropletField(const CudaSceneData scene, const CudaDroplet &drop, const CudaVec3 &p) {
    float value = 0.0f;
    return dropletFieldValue(scene, drop, p, &value) ? value : 1.0f;
}

__device__ CudaVec3 dropletGradient(const CudaSceneData scene, const CudaDroplet &drop, const CudaVec3 &p) {
    float drdy = 0.0f;
    dropletLocalRadius(scene, drop, p.y, &drdy);
    float r = sqrtf(p.x * p.x + p.z * p.z);
    if (r < 1e-6f) {
        return makeVec(0.0f, -drdy, 0.0f);
    }
    return normalize(makeVec(p.x / r, -drdy, p.z / r));
}

__device__ void dropletProfileYBounds(const CudaSceneData scene, const CudaDroplet &drop,
                                      float *yMin, float *yMax) {
    float mn = -1.0f;
    float mx = 1.0f;
    if (drop.profileOffset >= 0 && drop.profileCount > 0 &&
        drop.profileOffset + drop.profileCount <= scene.dropletProfileCount) {
        mn = scene.dropletProfiles[drop.profileOffset].x;
        mx = mn;
        for (int i = 1; i < drop.profileCount; ++i) {
            float y = scene.dropletProfiles[drop.profileOffset + i].x;
            mn = fminf(mn, y);
            mx = fmaxf(mx, y);
        }
    }
    *yMin = mn * drop.radius * drop.stretch;
    *yMax = mx * drop.radius * drop.stretch;
}

__device__ bool dropletSurfaceRadius(const CudaSceneData scene, const CudaDroplet &drop, float y,
                                     float offset, float *surfaceR, float *drdy) {
    float slope = 0.0f;
    float outerR = dropletLocalRadius(scene, drop, y, &slope);
    if (outerR < 0.0f) {
        if (drdy != nullptr) {
            *drdy = 0.0f;
        }
        return false;
    }
    float r = outerR - offset;
    if (r <= 1e-5f) {
        if (drdy != nullptr) {
            *drdy = 0.0f;
        }
        return false;
    }
    if (surfaceR != nullptr) {
        *surfaceR = r;
    }
    if (drdy != nullptr) {
        *drdy = slope;
    }
    return true;
}

__device__ bool dropletSurfaceFieldValue(const CudaSceneData scene, const CudaDroplet &drop,
                                         const CudaVec3 &p, float offset, float *value) {
    float targetR = 0.0f;
    if (!dropletSurfaceRadius(scene, drop, p.y, offset, &targetR, nullptr)) {
        if (value != nullptr) {
            *value = 0.0f;
        }
        return false;
    }
    float r = sqrtf(p.x * p.x + p.z * p.z);
    if (value != nullptr) {
        *value = r - targetR;
    }
    return true;
}

__device__ float dropletSurfaceField(const CudaSceneData scene, const CudaDroplet &drop,
                                     const CudaVec3 &p, float offset) {
    float value = 0.0f;
    return dropletSurfaceFieldValue(scene, drop, p, offset, &value) ? value : 1.0f;
}

__device__ CudaVec3 dropletSurfaceGradient(const CudaSceneData scene, const CudaDroplet &drop,
                                           const CudaVec3 &p, float offset, float normalSign) {
    float drdy = 0.0f;
    dropletSurfaceRadius(scene, drop, p.y, offset, nullptr, &drdy);
    float r = sqrtf(p.x * p.x + p.z * p.z);
    CudaVec3 g = r < 1e-6f ? makeVec(0.0f, -drdy, 0.0f)
                           : makeVec(p.x / r, -drdy, p.z / r);
    return normalize(g * normalSign);
}

__device__ bool dropletFieldValueAndDerivative(const CudaSceneData scene, const CudaDroplet &drop,
                                               const CudaVec3 &p, const CudaVec3 &d,
                                               float *value, float *dfdt) {
    float drdy = 0.0f;
    float targetR = dropletLocalRadius(scene, drop, p.y, &drdy);
    if (targetR < 0.0f) {
        *value = 0.0f;
        *dfdt = 0.0f;
        return false;
    }
    float r = sqrtf(p.x * p.x + p.z * p.z);
    *value = r - targetR;
    float radialDerivative = r > 1e-6f ? (p.x * d.x + p.z * d.z) / r : 0.0f;
    *dfdt = radialDerivative - drdy * d.y;
    return true;
}

__device__ bool dropletSurfaceFieldValueAndDerivative(const CudaSceneData scene, const CudaDroplet &drop,
                                                      const CudaVec3 &p, const CudaVec3 &d, float offset,
                                                      float *value, float *dfdt) {
    float drdy = 0.0f;
    float targetR = 0.0f;
    if (!dropletSurfaceRadius(scene, drop, p.y, offset, &targetR, &drdy)) {
        *value = 0.0f;
        *dfdt = 0.0f;
        return false;
    }
    float r = sqrtf(p.x * p.x + p.z * p.z);
    *value = r - targetR;
    float radialDerivative = r > 1e-6f ? (p.x * d.x + p.z * d.z) / r : 0.0f;
    *dfdt = radialDerivative - drdy * d.y;
    return true;
}

__device__ float secantCandidate(float a, float b, float fa, float fb) {
    float denom = fb - fa;
    if (fabsf(denom) < 1e-8f) {
        return a + 0.61803398875f * (b - a);
    }
    return a - fa * (b - a) / denom;
}

__device__ float clampToOpenInterval(float t, float a, float b) {
    float lo = fminf(a, b);
    float hi = fmaxf(a, b);
    float eps = fmaxf(1e-6f, (hi - lo) * 1e-4f);
    if (t <= lo + eps || t >= hi - eps) {
        return lo + 0.61803398875f * (hi - lo);
    }
    return t;
}

__device__ float refineDropletFieldRoot(const CudaSceneData scene, const CudaDroplet &drop,
                                        const CudaVec3 &o, const CudaVec3 &d,
                                        float a, float b, float fa, float fb) {
    float t = clampToOpenInterval(secantCandidate(a, b, fa, fb), a, b);
    for (int it = 0; it < 8; ++it) {
        float f = 0.0f;
        float dfdt = 0.0f;
        bool valid = dropletFieldValueAndDerivative(scene, drop, o + d * t, d, &f, &dfdt);
        if (!valid) {
            t = clampToOpenInterval(secantCandidate(a, b, fa, fb), a, b);
            continue;
        }
        if (fa * f <= 0.0f) {
            b = t;
            fb = f;
        } else {
            a = t;
            fa = f;
        }
        if (fabsf(f) < 1e-5f) {
            break;
        }
        float next = fabsf(dfdt) > 1e-7f ? t - f / dfdt : secantCandidate(a, b, fa, fb);
        if (next <= fminf(a, b) || next >= fmaxf(a, b)) {
            next = secantCandidate(a, b, fa, fb);
        }
        t = clampToOpenInterval(next, a, b);
    }
    return t;
}

__device__ float refineDropletSurfaceRoot(const CudaSceneData scene, const CudaDroplet &drop,
                                          const CudaVec3 &o, const CudaVec3 &d, float offset,
                                          float a, float b, float fa, float fb) {
    float t = clampToOpenInterval(secantCandidate(a, b, fa, fb), a, b);
    for (int it = 0; it < 8; ++it) {
        float f = 0.0f;
        float dfdt = 0.0f;
        bool valid = dropletSurfaceFieldValueAndDerivative(scene, drop, o + d * t, d, offset, &f, &dfdt);
        if (!valid) {
            t = clampToOpenInterval(secantCandidate(a, b, fa, fb), a, b);
            continue;
        }
        if (fa * f <= 0.0f) {
            b = t;
            fb = f;
        } else {
            a = t;
            fa = f;
        }
        if (fabsf(f) < 1e-5f) {
            break;
        }
        float next = fabsf(dfdt) > 1e-7f ? t - f / dfdt : secantCandidate(a, b, fa, fb);
        if (next <= fminf(a, b) || next >= fmaxf(a, b)) {
            next = secantCandidate(a, b, fa, fb);
        }
        t = clampToOpenInterval(next, a, b);
    }
    return t;
}

__device__ bool intersectDropletProfileSurface(const CudaSceneData scene, const CudaDroplet &drop,
                                               const CudaVec3 &o, const CudaVec3 &d,
                                               float offset, float normalSign, float tMin, float maxT,
                                               float *bestT, CudaVec3 *bestNormal) {
    bool found = false;
    float prevT = tMin;
    float prevF = 0.0f;
    bool prevValid = dropletSurfaceFieldValue(scene, drop, o + d * prevT, offset, &prevF);
    const int steps = 240;
    for (int i = 1; i <= steps; ++i) {
        float t1 = float(i) * maxT / float(steps);
        float f1 = 0.0f;
        bool f1Valid = dropletSurfaceFieldValue(scene, drop, o + d * t1, offset, &f1);
        if (prevValid && f1Valid && prevF * f1 <= 0.0f) {
            float t = refineDropletSurfaceRoot(scene, drop, o, d, offset, prevT, t1, prevF, f1);
            CudaVec3 p = o + d * t;
            float yMin = 0.0f;
            float yMax = 0.0f;
            dropletProfileYBounds(scene, drop, &yMin, &yMax);
            if (t > tMin && t < *bestT && p.y >= yMin - 1e-4f && p.y <= yMax + 1e-4f) {
                *bestT = t;
                *bestNormal = dropletSurfaceGradient(scene, drop, p, offset, normalSign);
                found = true;
            }
        }
        prevT = t1;
        prevF = f1;
        prevValid = f1Valid;
    }
    return found;
}

__device__ bool intersectDropletCap(const CudaSceneData scene, const CudaDroplet &drop,
                                    const CudaVec3 &o, const CudaVec3 &d, float y,
                                    const CudaVec3 &normal, float tMin,
                                    float *bestT, CudaVec3 *bestNormal) {
    if (fabsf(d.y) < 1e-6f) {
        return false;
    }
    float t = (y - o.y) / d.y;
    if (t <= tMin || t >= *bestT) {
        return false;
    }
    CudaVec3 p = o + d * t;
    float outerR = 0.0f;
    if (!dropletSurfaceRadius(scene, drop, y, 0.0f, &outerR, nullptr)) {
        return false;
    }
    float innerR = 0.0f;
    bool hasInner = dropletSurfaceRadius(scene, drop, y, drop.thickness, &innerR, nullptr);
    float rr = sqrtf(p.x * p.x + p.z * p.z);
    if (rr > outerR + 1e-4f || (hasInner && rr < innerR - 1e-4f)) {
        return false;
    }
    *bestT = t;
    *bestNormal = normal;
    return true;
}

__device__ bool intersectDropletShell(const CudaSceneData scene, const CudaDroplet &drop,
                                      const CudaVec3 &origin, const CudaVec3 &dir,
                                      float tMin, HitData &hit) {
    CudaVec3 o = origin - drop.center;
    CudaVec3 d = normalize(dir);
    float maxT = fminf(hit.t, length(o) + 1.25f * (drop.radius + drop.thickness) * fmaxf(1.0f, drop.stretch));
    bool found = false;
    float bestT = hit.t;
    CudaVec3 bestNormal = makeVec(0.0f, 1.0f, 0.0f);

    found |= intersectDropletProfileSurface(scene, drop, o, d, 0.0f, 1.0f, tMin, maxT,
                                            &bestT, &bestNormal);
    found |= intersectDropletProfileSurface(scene, drop, o, d, drop.thickness, -1.0f, tMin, maxT,
                                            &bestT, &bestNormal);

    float yMin = 0.0f;
    float yMax = 0.0f;
    dropletProfileYBounds(scene, drop, &yMin, &yMax);
    found |= intersectDropletCap(scene, drop, o, d, yMax, makeVec(0.0f, 1.0f, 0.0f), tMin,
                                 &bestT, &bestNormal);
    found |= intersectDropletCap(scene, drop, o, d, yMin, makeVec(0.0f, -1.0f, 0.0f), tMin,
                                 &bestT, &bestNormal);

    if (!found) {
        return false;
    }
    CudaVec3 local = normalize(o + d * bestT);
    hit.t = bestT;
    hit.normal = normalize(bestNormal);
    hit.material = drop.material;
    hit.uv = makeVec2(0.5f + atan2f(local.z, local.x) / (2.0f * kPi),
                      0.5f - asinf(fmaxf(-1.0f, fminf(1.0f, local.y))) / kPi);
    hit.hasUv = 1;
    return true;
}

__device__ bool intersectDroplet(const CudaSceneData scene, const CudaDroplet &drop, const CudaVec3 &origin,
                                 const CudaVec3 &dir, float tMin, HitData &hit) {
    if (drop.thickness > 0.0f) {
        return intersectDropletShell(scene, drop, origin, dir, tMin, hit);
    }

    CudaVec3 o = origin - drop.center;
    CudaVec3 d = normalize(dir);
    float maxT = fminf(hit.t, length(o) + 1.25f * drop.radius * fmaxf(1.0f, drop.stretch));
    float prevT = tMin;
    float prevF = 0.0f;
    bool prevValid = dropletFieldValue(scene, drop, o + d * prevT, &prevF);
    bool found = false;
    float bestT = hit.t;
    CudaVec3 bestNormal = makeVec(0.0f, 1.0f, 0.0f);
    const int steps = 240;
    for (int i = 1; i <= steps; ++i) {
        float t1 = float(i) * maxT / float(steps);
        float f1 = 0.0f;
        bool f1Valid = dropletFieldValue(scene, drop, o + d * t1, &f1);
        if (prevValid && f1Valid && prevF * f1 <= 0.0f) {
            float t = refineDropletFieldRoot(scene, drop, o, d, prevT, t1, prevF, f1);
            if (t > tMin && t < bestT) {
                CudaVec3 p = o + d * t;
                bestT = t;
                bestNormal = dropletGradient(scene, drop, p);
                found = true;
            }
        }
        prevT = t1;
        prevF = f1;
        prevValid = f1Valid;
    }
    if (!found) {
        return false;
    }
    CudaVec3 local = normalize(o + d * bestT);
    hit.t = bestT;
    hit.normal = bestNormal;
    hit.material = drop.material;
    hit.uv = makeVec2(0.5f + atan2f(local.z, local.x) / (2.0f * kPi),
                      0.5f - asinf(fmaxf(-1.0f, fminf(1.0f, local.y))) / kPi);
    hit.hasUv = 1;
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
    hit.t = t;
    hit.normal = n;
    hit.material = tri.material;
    hit.uv = tri.hasTexCoords ? tri.ta * w + tri.tb * u + tri.tc * v : makeVec2(0.0f, 0.0f);
    hit.hasUv = tri.hasTexCoords;
    return true;
}

__device__ bool intersectBounds(const CudaBVHNode &node, const CudaVec3 &origin,
                                const CudaVec3 &dir, float tMin, float tMax) {
    float o[3] = {origin.x, origin.y, origin.z};
    float d[3] = {dir.x, dir.y, dir.z};
    float mn[3] = {node.boundsMin.x, node.boundsMin.y, node.boundsMin.z};
    float mx[3] = {node.boundsMax.x, node.boundsMax.y, node.boundsMax.z};
    for (int axis = 0; axis < 3; ++axis) {
        if (fabsf(d[axis]) < 1e-8f) {
            if (o[axis] < mn[axis] || o[axis] > mx[axis]) {
                return false;
            }
            continue;
        }
        float invD = 1.0f / d[axis];
        float t0 = (mn[axis] - o[axis]) * invD;
        float t1 = (mx[axis] - o[axis]) * invD;
        if (invD < 0.0f) {
            float tmp = t0;
            t0 = t1;
            t1 = tmp;
        }
        tMin = fmaxf(tMin, t0);
        tMax = fminf(tMax, t1);
        if (tMax < tMin) {
            return false;
        }
    }
    return true;
}

__device__ bool intersectTrianglesBVH(const CudaSceneData scene, const CudaVec3 &origin,
                                      const CudaVec3 &dir, float tMin, HitData &hit) {
    if (!scene.useBVH || scene.bvhNodeCount <= 0 || scene.triIndexCount <= 0) {
        bool found = false;
        for (int i = 0; i < scene.triangleCount; ++i) {
            found |= intersectTriangle(scene.triangles[i], origin, dir, tMin, hit);
        }
        return found;
    }
    int stack[64];
    int top = 0;
    stack[top++] = 0;
    bool found = false;
    while (top > 0) {
        int nodeId = stack[--top];
        if (nodeId < 0 || nodeId >= scene.bvhNodeCount) {
            continue;
        }
        CudaBVHNode node = scene.bvhNodes[nodeId];
        if (!intersectBounds(node, origin, dir, tMin, hit.t)) {
            continue;
        }
        if (node.left < 0 && node.right < 0) {
            for (int i = 0; i < node.count; ++i) {
                int triId = scene.triIndices[node.start + i];
                found |= intersectTriangle(scene.triangles[triId], origin, dir, tMin, hit);
            }
        } else {
            if (top + 2 < 64) {
                stack[top++] = node.left;
                stack[top++] = node.right;
            }
        }
    }
    return found;
}

__device__ bool intersectScene(const CudaSceneData scene, const CudaVec3 &origin,
                               const CudaVec3 &dir, float tMin, HitData &hit) {
    bool found = false;
    for (int i = 0; i < scene.sphereCount; ++i) {
        found |= intersectSphere(scene.spheres[i], origin, dir, tMin, hit);
    }
    for (int i = 0; i < scene.planeCount; ++i) {
        found |= intersectPlane(scene.planes[i], origin, dir, tMin, hit);
    }
    for (int i = 0; i < scene.dropletCount; ++i) {
        found |= intersectDroplet(scene, scene.droplets[i], origin, dir, tMin, hit);
    }
    found |= intersectTrianglesBVH(scene, origin, dir, tMin, hit);
    return found;
}

__device__ CudaVec3 offsetPoint(const CudaVec3 &p, const CudaVec3 &normal, const CudaVec3 &direction) {
    float sign = dot(normal, direction) >= 0.0f ? 1.0f : -1.0f;
    return p + normal * (kEps * sign);
}

__device__ bool occluded(const CudaSceneData scene, const CudaVec3 &origin,
                         const CudaVec3 &dir, float maxDistance) {
    HitData hit;
    hit.t = maxDistance;
    hit.material = -1;
    hit.hasUv = 0;
    return intersectScene(scene, origin, dir, kEps, hit);
}

__device__ CudaVec3 visibilityTransmittance(const CudaSceneData scene, const CudaVec3 &origin,
                                            const CudaVec3 &dir, float maxDistance) {
    CudaVec3 throughput = makeVec(1.0f, 1.0f, 1.0f);
    CudaVec3 rayOrigin = origin;
    CudaVec3 rayDir = normalize(dir);
    float traveled = 0.0f;
    for (int bounce = 0; bounce < 8; ++bounce) {
        HitData hit;
        hit.t = maxDistance - traveled;
        hit.material = -1;
        hit.hasUv = 0;
        if (!intersectScene(scene, rayOrigin, rayDir, kEps, hit)) {
            return throughput;
        }
        if (traveled + hit.t >= maxDistance) {
            return throughput;
        }
        if (hit.material < 0 || hit.material >= scene.materialCount) {
            return makeVec(0.0f, 0.0f, 0.0f);
        }
        CudaMaterial mat = scene.materials[hit.material];
        if (mat.type != 2) {
            return makeVec(0.0f, 0.0f, 0.0f);
        }
        CudaVec3 tint = length2(mat.specular) > 0.0f ? mat.specular : makeVec(1.0f, 1.0f, 1.0f);
        throughput = throughput * tint;
        CudaVec3 p = rayOrigin + rayDir * hit.t;
        traveled += hit.t;
        rayOrigin = p + rayDir * (10.0f * kEps);
    }
    return throughput;
}

__device__ CudaVec3 evaluateBRDF(const CudaMaterial &mat, const CudaVec3 &wi, const CudaVec3 &wo,
                                 const CudaVec3 &normal, const CudaVec3 &surfaceColor) {
    if (length2(wi) < 1e-8f || length2(wo) < 1e-8f) {
        return makeVec(0.0f, 0.0f, 0.0f);
    }
    CudaVec3 n = faceForward(normalize(normal), wo);
    float cosI = dot(n, normalize(wi));
    if (cosI <= 0.0f) {
        return makeVec(0.0f, 0.0f, 0.0f);
    }
    if (mat.type == 0) {
        return surfaceColor / kPi;
    }
    if (mat.type == 3) {
        CudaVec3 v = normalize(wo);
        CudaVec3 l = normalize(wi);
        CudaVec3 h = v + l;
        if (length2(h) < 1e-8f) {
            return makeVec(0.0f, 0.0f, 0.0f);
        }
        h = normalize(h);
        float ndotl = fmaxf(0.0f, dot(n, l));
        float ndotv = fmaxf(0.0f, dot(n, v));
        float ndoth = fmaxf(0.0f, dot(n, h));
        float vdoth = fmaxf(0.0f, dot(v, h));
        if (ndotl <= 0.0f || ndotv <= 0.0f) {
            return makeVec(0.0f, 0.0f, 0.0f);
        }
        float rough = fmaxf(0.02f, mat.roughness);
        float alpha = rough * rough;
        float alpha2 = alpha * alpha;
        float denom = ndoth * ndoth * (alpha2 - 1.0f) + 1.0f;
        float D = alpha2 / (kPi * denom * denom + 1e-7f);
        float k = (rough + 1.0f);
        k = (k * k) / 8.0f;
        float Gv = ndotv / (ndotv * (1.0f - k) + k + 1e-7f);
        float Gl = ndotl / (ndotl * (1.0f - k) + k + 1e-7f);
        CudaVec3 F0 = length2(mat.specular) > 1e-8f ? mat.specular : makeVec(0.04f, 0.04f, 0.04f);
        CudaVec3 F = F0 + (makeVec(1.0f, 1.0f, 1.0f) - F0) * powf(1.0f - vdoth, 5.0f);
        CudaVec3 spec = F * (D * Gv * Gl / (4.0f * ndotv * ndotl + 1e-7f));
        return surfaceColor / kPi + spec;
    }
    return makeVec(0.0f, 0.0f, 0.0f);
}

__device__ float pdfBRDF(const CudaMaterial &mat, const CudaVec3 &wi, const CudaVec3 &wo,
                         const CudaVec3 &normal, int useCosWeighted, int useGGXSampling) {
    CudaVec3 n = faceForward(normalize(normal), wo);
    float cosI = fmaxf(0.0f, dot(n, normalize(wi)));
    if (cosI <= 0.0f) {
        return 0.0f;
    }
    if (mat.type == 0) {
        return useCosWeighted ? cosI / kPi : 1.0f / (2.0f * kPi);
    }
    if (mat.type == 3) {
        if (!useGGXSampling) {
            return 1.0f / (2.0f * kPi);
        }
        CudaVec3 v = normalize(wo);
        CudaVec3 l = normalize(wi);
        CudaVec3 h = v + l;
        if (length2(h) < 1e-8f) {
            return 0.0f;
        }
        h = normalize(h);
        float ndoth = fmaxf(0.0f, dot(n, h));
        float vdoth = fmaxf(1e-6f, dot(v, h));
        float rough = fmaxf(0.02f, mat.roughness);
        float alpha = rough * rough;
        float alpha2 = alpha * alpha;
        float denom = ndoth * ndoth * (alpha2 - 1.0f) + 1.0f;
        float D = alpha2 / (kPi * denom * denom + 1e-7f);
        return D * ndoth / (4.0f * vdoth);
    }
    return 0.0f;
}

__device__ CudaVec3 sampleGGXReflection(const CudaMaterial &mat, const CudaVec3 &wo,
                                        const CudaVec3 &normal, unsigned int &rng) {
    CudaVec3 n = normalize(normal);
    CudaVec3 helper = fabsf(n.x) > 0.9f ? makeVec(0.0f, 1.0f, 0.0f) : makeVec(1.0f, 0.0f, 0.0f);
    CudaVec3 tangent = normalize(cross(helper, n));
    CudaVec3 bitangent = normalize(cross(n, tangent));
    for (int attempt = 0; attempt < 8; ++attempt) {
        float u1 = fmaxf(1e-6f, rand01(rng));
        float u2 = rand01(rng);
        float alpha = fmaxf(0.02f, mat.roughness);
        alpha *= alpha;
        float tan2Theta = alpha * alpha * u1 / fmaxf(1e-6f, 1.0f - u1);
        float cosTheta = 1.0f / sqrtf(1.0f + tan2Theta);
        float sinTheta = sqrtf(fmaxf(0.0f, 1.0f - cosTheta * cosTheta));
        float phi = 2.0f * kPi * u2;
        CudaVec3 h = normalize(tangent * (sinTheta * cosf(phi)) +
                               bitangent * (sinTheta * sinf(phi)) +
                               n * cosTheta);
        CudaVec3 reflected = normalize(reflect(-normalize(wo), h));
        if (dot(reflected, n) > 0.0f) {
            return reflected;
        }
    }
    return makeVec(0.0f, 0.0f, 0.0f);
}

__device__ BSDFSample sampleBSDF(const CudaSceneData &scene, const CudaMaterial &mat,
                                 const CudaVec3 &wo, const CudaVec3 &rawNormal,
                                 const CudaVec3 &surfaceColor, unsigned int &rng,
                                 int &spectralChannel) {
    BSDFSample sample;
    sample.direction = makeVec(0.0f, 0.0f, 0.0f);
    sample.weight = makeVec(0.0f, 0.0f, 0.0f);
    sample.pdf = 0.0f;
    sample.valid = 0;
    sample.delta = 0;
    CudaVec3 n = faceForward(normalize(rawNormal), wo);
    if (mat.type == 1) {
        sample.direction = normalize(reflect(-normalize(wo), n));
        sample.weight = length2(mat.specular) > 0.0f ? mat.specular : mat.diffuse;
        sample.pdf = 1.0f;
        sample.valid = 1;
        sample.delta = 1;
        return sample;
    }
    if (mat.type == 2) {
        CudaVec3 channelMask = makeVec(1.0f, 1.0f, 1.0f);
        float ior = mat.ior;
        if (scene.useDispersion && mat.dispersion > 0.0f) {
            bool selectedNow = false;
            if (spectralChannel < 0 || spectralChannel > 2) {
                spectralChannel = pickSpectralChannel(rng);
                selectedNow = true;
            }
            float channelScale = selectedNow ? 3.0f : 1.0f;
            if (spectralChannel == 0) {
                ior = mat.ior + mat.dispersion;
                channelMask = makeVec(channelScale, 0.0f, 0.0f);
            } else if (spectralChannel == 1) {
                ior = mat.ior;
                channelMask = makeVec(0.0f, channelScale, 0.0f);
            } else {
                ior = fmaxf(1.01f, mat.ior - mat.dispersion);
                channelMask = makeVec(0.0f, 0.0f, channelScale);
            }
        }
        CudaVec3 reflected = normalize(reflect(-normalize(wo), rawNormal));
        CudaVec3 refracted;
        bool canRefract = refract(-normalize(wo), rawNormal, ior, refracted);
        if (!canRefract) {
            sample.direction = reflected;
        } else if (scene.useFresnel) {
            float cosTheta = fabsf(dot(normalize(wo), normalize(rawNormal)));
            float kr = fresnelSchlick(cosTheta, ior);
            sample.direction = rand01(rng) < kr ? reflected : refracted;
        } else {
            sample.direction = refracted;
        }
        sample.weight = (length2(mat.specular) > 0.0f ? mat.specular : makeVec(1.0f, 1.0f, 1.0f)) * channelMask;
        sample.pdf = 1.0f;
        sample.valid = 1;
        sample.delta = 1;
        return sample;
    }
    if (mat.type == 0) {
        sample.direction = scene.useCosWeighted ? cosineSampleHemisphere(n, rng) : uniformSampleHemisphere(n, rng);
    } else if (mat.type == 3) {
        sample.direction = scene.useGGXSampling ? sampleGGXReflection(mat, wo, n, rng)
                                                : uniformSampleHemisphere(n, rng);
    }
    if (length2(sample.direction) < 1e-8f) {
        return sample;
    }
    sample.pdf = pdfBRDF(mat, sample.direction, wo, n, scene.useCosWeighted, scene.useGGXSampling);
    if (sample.pdf <= 1e-7f) {
        return sample;
    }
    float cosI = fmaxf(0.0f, dot(n, sample.direction));
    sample.weight = evaluateBRDF(mat, sample.direction, wo, n, surfaceColor) * (cosI / sample.pdf);
    sample.valid = 1;
    sample.delta = 0;
    return sample;
}

__device__ CudaVec3 estimateDirectLight(const CudaSceneData scene, const CudaVec3 &hitPoint,
                                        const CudaVec3 &normal, const CudaVec3 &wo,
                                        const CudaMaterial &mat, const CudaVec3 &surfaceColor,
                                        unsigned int &rng) {
    if (scene.lightCount <= 0) {
        return makeVec(0.0f, 0.0f, 0.0f);
    }
    CudaVec3 sum = makeVec(0.0f, 0.0f, 0.0f);
    int count = max(1, scene.neeSamples);
    for (int i = 0; i < count; ++i) {
        int li = min(scene.lightCount - 1, int(rand01(rng) * scene.lightCount));
        CudaRectLight light = scene.lights[li];
        if (light.sampleArea <= 0.0f) {
            continue;
        }
        float au = light.sampleMinU + (light.sampleMaxU - light.sampleMinU) * rand01(rng);
        float av = light.sampleMinV + (light.sampleMaxV - light.sampleMinV) * rand01(rng);
        CudaVec3 lightPoint = light.center + light.edgeU * au + light.edgeV * av;
        CudaVec3 toLight = lightPoint - hitPoint;
        float dist2 = length2(toLight);
        if (dist2 <= 1e-8f) {
            continue;
        }
        float dist = sqrtf(dist2);
        CudaVec3 wi = toLight / dist;
        float cosSurface = fmaxf(0.0f, dot(normal, wi));
        float cosLight = fmaxf(0.0f, dot(normalize(light.normal), -wi));
        if (cosSurface <= 0.0f || cosLight <= 0.0f) {
            continue;
        }
        CudaVec3 tr = visibilityTransmittance(scene, offsetPoint(hitPoint, normal, wi), wi,
                                              fmaxf(0.0f, dist - 10.0f * kEps));
        if (length2(tr) <= 1e-8f) {
            continue;
        }
        float selectPdf = 1.0f / float(scene.lightCount);
        float lightPdf = selectPdf * dist2 / fmaxf(1e-6f, cosLight * light.sampleArea);
        float weight = 1.0f;
        if (scene.useMIS) {
            float bsdfPdf = pdfBRDF(mat, wi, wo, normal, scene.useCosWeighted, scene.useGGXSampling);
            weight = (lightPdf * lightPdf) / (lightPdf * lightPdf + bsdfPdf * bsdfPdf + 1e-7f);
        }
        CudaVec3 brdf = evaluateBRDF(mat, wi, wo, normal, surfaceColor);
        sum = sum + tr * light.emission * brdf * (cosSurface * weight / (lightPdf + 1e-7f));
    }
    return sum / float(count);
}

__device__ BDPTVertex makeInvalidVertex() {
    BDPTVertex v;
    v.position = makeVec(0.0f, 0.0f, 0.0f);
    v.normal = makeVec(0.0f, 1.0f, 0.0f);
    v.prevDir = makeVec(0.0f, 0.0f, 1.0f);
    v.beta = makeVec(0.0f, 0.0f, 0.0f);
    v.surfaceColor = makeVec(0.0f, 0.0f, 0.0f);
    v.material = CudaMaterial{makeVec(0.0f, 0.0f, 0.0f), makeVec(0.0f, 0.0f, 0.0f),
                              makeVec(0.0f, 0.0f, 0.0f), 1.5f, 0.35f, 0.0f, 0, -1, -1};
    v.valid = 0;
    v.delta = 0;
    v.emissive = 0;
    return v;
}

__device__ int generateCameraSubpath(const CudaSceneData scene, CudaVec3 origin, CudaVec3 dir,
                                     unsigned int &rng, BDPTVertex *vertices, int maxVertices,
                                     CudaVec3 *escapedRadiance) {
    CudaVec3 beta = makeVec(1.0f, 1.0f, 1.0f);
    int spectralChannel = -1;
    if (escapedRadiance != nullptr) {
        *escapedRadiance = makeVec(0.0f, 0.0f, 0.0f);
    }
    int count = 0;
    for (int depth = 0; depth < scene.maxDepth && count < maxVertices; ++depth) {
        HitData hit;
        hit.t = 1e30f;
        hit.material = -1;
        hit.hasUv = 0;
        if (!intersectScene(scene, origin, dir, kEps, hit)) {
            if (escapedRadiance != nullptr && (count == 0 || vertices[count - 1].delta)) {
                *escapedRadiance = *escapedRadiance + beta * environmentColor(scene, dir);
            }
            break;
        }
        if (hit.material < 0 || hit.material >= scene.materialCount) {
            break;
        }
        CudaMaterial mat = scene.materials[hit.material];
        CudaVec3 hitPoint = origin + dir * hit.t;
        CudaVec3 wo = normalize(-dir);
        CudaVec3 normal = materialNormalAt(scene, mat, hit);
        CudaVec3 n = faceForward(normal, wo);
        CudaVec3 surfaceColor = materialDiffuseAt(scene, mat, hit);

        BDPTVertex vertex = makeInvalidVertex();
        vertex.position = hitPoint;
        vertex.normal = n;
        vertex.prevDir = wo;
        vertex.beta = beta;
        vertex.surfaceColor = surfaceColor;
        vertex.material = mat;
        vertex.valid = 1;
        vertex.delta = (mat.type == 1 || mat.type == 2) ? 1 : 0;
        vertex.emissive = length2(mat.emission) > 0.0f ? 1 : 0;
        vertices[count++] = vertex;
        if (vertex.emissive) {
            break;
        }

        BSDFSample sample = sampleBSDF(scene, mat, wo, normal, surfaceColor, rng, spectralChannel);
        if (!sample.valid || length2(sample.weight) <= 1e-8f) {
            break;
        }
        beta = beta * sample.weight;
        if (depth >= 3) {
            float rr = scene.rrProb > 0.0f ? scene.rrProb : maxComponent(beta);
            rr = fmaxf(0.05f, fminf(0.95f, rr));
            if (rand01(rng) > rr) {
                break;
            }
            beta = beta / rr;
        }
        origin = offsetPoint(hitPoint, n, sample.direction);
        dir = normalize(sample.direction);
    }
    return count;
}

__device__ int generateLightSubpath(const CudaSceneData scene, unsigned int &rng,
                                    BDPTVertex *vertices, int maxVertices) {
    if (scene.lightCount <= 0 || maxVertices <= 0) {
        return 0;
    }
    int spectralChannel = -1;
    int li = min(scene.lightCount - 1, int(rand01(rng) * scene.lightCount));
    CudaRectLight light = scene.lights[li];
    if (light.sampleArea <= 0.0f) {
        return 0;
    }
    float au = light.sampleMinU + (light.sampleMaxU - light.sampleMinU) * rand01(rng);
    float av = light.sampleMinV + (light.sampleMaxV - light.sampleMinV) * rand01(rng);
    CudaVec3 lightPoint = light.center + light.edgeU * au + light.edgeV * av;
    CudaVec3 n = normalize(light.normal);
    CudaVec3 dir = scene.useCosWeighted ? cosineSampleHemisphere(n, rng) : uniformSampleHemisphere(n, rng);
    float dirPdf = scene.useCosWeighted ? fmaxf(0.0f, dot(n, dir)) / kPi : 1.0f / (2.0f * kPi);
    float selectPdf = 1.0f / float(scene.lightCount);
    float cosLight = fmaxf(0.0f, dot(n, dir));
    if (cosLight <= 0.0f || dirPdf <= 1e-7f) {
        return 0;
    }
    CudaVec3 beta = light.emission * (cosLight / (selectPdf * light.sampleArea * dirPdf + 1e-7f));
    CudaVec3 origin = offsetPoint(lightPoint, n, dir);

    int count = 0;
    for (int depth = 0; depth + 1 < scene.maxDepth && count < maxVertices; ++depth) {
        HitData hit;
        hit.t = 1e30f;
        hit.material = -1;
        hit.hasUv = 0;
        if (!intersectScene(scene, origin, dir, kEps, hit)) {
            break;
        }
        if (hit.material < 0 || hit.material >= scene.materialCount) {
            break;
        }
        CudaMaterial mat = scene.materials[hit.material];
        CudaVec3 hitPoint = origin + dir * hit.t;
        CudaVec3 wo = normalize(-dir);
        CudaVec3 normal = materialNormalAt(scene, mat, hit);
        CudaVec3 oriented = faceForward(normal, wo);
        CudaVec3 surfaceColor = materialDiffuseAt(scene, mat, hit);

        BDPTVertex vertex = makeInvalidVertex();
        vertex.position = hitPoint;
        vertex.normal = oriented;
        vertex.prevDir = wo;
        vertex.beta = beta;
        vertex.surfaceColor = surfaceColor;
        vertex.material = mat;
        vertex.valid = 1;
        vertex.delta = (mat.type == 1 || mat.type == 2) ? 1 : 0;
        vertex.emissive = length2(mat.emission) > 0.0f ? 1 : 0;
        vertices[count++] = vertex;
        if (vertex.emissive) {
            break;
        }

        BSDFSample sample = sampleBSDF(scene, mat, wo, normal, surfaceColor, rng, spectralChannel);
        if (!sample.valid || length2(sample.weight) <= 1e-8f) {
            break;
        }
        beta = beta * sample.weight;
        if (depth >= 3) {
            float rr = scene.rrProb > 0.0f ? scene.rrProb : maxComponent(beta);
            rr = fmaxf(0.05f, fminf(0.95f, rr));
            if (rand01(rng) > rr) {
                break;
            }
            beta = beta / rr;
        }
        origin = offsetPoint(hitPoint, oriented, sample.direction);
        dir = normalize(sample.direction);
    }
    return count;
}

__device__ CudaVec3 connectBDPTVertices(const CudaSceneData scene, const BDPTVertex &cameraVertex,
                                        int cameraDepth, const BDPTVertex &lightVertex, int lightDepth) {
    if (!cameraVertex.valid || !lightVertex.valid || cameraVertex.delta || lightVertex.delta ||
        cameraVertex.emissive || lightVertex.emissive) {
        return makeVec(0.0f, 0.0f, 0.0f);
    }
    CudaVec3 link = lightVertex.position - cameraVertex.position;
    float distance2 = length2(link);
    if (distance2 <= 1e-8f) {
        return makeVec(0.0f, 0.0f, 0.0f);
    }
    float distance = sqrtf(distance2);
    CudaVec3 wiCamera = link / distance;
    CudaVec3 wiLight = -wiCamera;
    float cosCamera = fmaxf(0.0f, dot(cameraVertex.normal, wiCamera));
    float cosLight = fmaxf(0.0f, dot(lightVertex.normal, wiLight));
    if (cosCamera <= 0.0f || cosLight <= 0.0f) {
        return makeVec(0.0f, 0.0f, 0.0f);
    }
    CudaVec3 tr = visibilityTransmittance(scene, offsetPoint(cameraVertex.position, cameraVertex.normal, wiCamera),
                                          wiCamera, fmaxf(0.0f, distance - 10.0f * kEps));
    if (length2(tr) <= 1e-8f) {
        return makeVec(0.0f, 0.0f, 0.0f);
    }
    CudaVec3 cameraBrdf = evaluateBRDF(cameraVertex.material, wiCamera, cameraVertex.prevDir,
                                       cameraVertex.normal, cameraVertex.surfaceColor);
    CudaVec3 lightBrdf = evaluateBRDF(lightVertex.material, wiLight, lightVertex.prevDir,
                                      lightVertex.normal, lightVertex.surfaceColor);
    float strategies = float(max(1, 1 + cameraDepth + lightDepth));
    float geometry = (cosCamera * cosLight) / fmaxf(1e-6f, distance2);
    return cameraVertex.beta * lightVertex.beta * tr * cameraBrdf * lightBrdf * (geometry / strategies);
}

__device__ CudaVec3 connectBDPTToLight(const CudaSceneData scene, const BDPTVertex &vertex,
                                       int cameraDepth, unsigned int &rng) {
    if (!vertex.valid || vertex.delta || vertex.emissive) {
        return makeVec(0.0f, 0.0f, 0.0f);
    }
    return vertex.beta * estimateDirectLight(scene, vertex.position, vertex.normal, vertex.prevDir,
                                             vertex.material, vertex.surfaceColor, rng) *
           (1.0f / float(max(1, cameraDepth + 1)));
}

__device__ CudaVec3 tracePath(const CudaSceneData scene, CudaVec3 origin, CudaVec3 dir,
                              unsigned int &rng, int forceNEE) {
    CudaVec3 radiance = makeVec(0.0f, 0.0f, 0.0f);
    CudaVec3 throughput = makeVec(1.0f, 1.0f, 1.0f);
    int lastDelta = 1;
    int spectralChannel = -1;
    for (int depth = 0; depth < scene.maxDepth; ++depth) {
        HitData hit;
        hit.t = 1e30f;
        hit.material = -1;
        hit.hasUv = 0;
        if (!intersectScene(scene, origin, dir, kEps, hit)) {
            radiance = radiance + throughput * environmentColor(scene, dir);
            break;
        }
        if (hit.material < 0 || hit.material >= scene.materialCount) {
            break;
        }
        CudaMaterial mat = scene.materials[hit.material];
        CudaVec3 hitPoint = origin + dir * hit.t;
        CudaVec3 wo = normalize(-dir);
        CudaVec3 normal = materialNormalAt(scene, mat, hit);
        CudaVec3 n = faceForward(normal, wo);
        CudaVec3 surfaceColor = materialDiffuseAt(scene, mat, hit);
        if (length2(mat.emission) > 0.0f) {
            if (depth == 0 || lastDelta || scene.mode == 2) {
                radiance = radiance + throughput * materialEmissionAt(scene, mat, hit);
            }
            break;
        }
        if ((scene.mode == 3 || forceNEE) && mat.type != 1 && mat.type != 2) {
            radiance = radiance + throughput * estimateDirectLight(scene, hitPoint, n, wo, mat, surfaceColor, rng);
        }
        BSDFSample sample = sampleBSDF(scene, mat, wo, normal, surfaceColor, rng, spectralChannel);
        if (!sample.valid || length2(sample.weight) <= 1e-8f) {
            break;
        }
        if (scene.useMIS && !sample.delta && scene.mode == 3) {
            HitData lightHit;
            lightHit.t = 1e30f;
            lightHit.material = -1;
            lightHit.hasUv = 0;
            CudaVec3 shadowOrigin = offsetPoint(hitPoint, n, sample.direction);
            if (intersectScene(scene, shadowOrigin, sample.direction, kEps, lightHit) &&
                lightHit.material >= 0 && lightHit.material < scene.materialCount) {
                CudaMaterial lightMat = scene.materials[lightHit.material];
                if (length2(lightMat.emission) > 0.0f) {
                    float bsdfPdf = sample.pdf;
                    float lightPdf = 0.0f;
                    CudaVec3 lp = shadowOrigin + sample.direction * lightHit.t;
                    for (int li = 0; li < scene.lightCount; ++li) {
                        CudaRectLight light = scene.lights[li];
                        float area = light.sampleArea;
                        if (area <= 0.0f) {
                            continue;
                        }
                        float cosLight = fmaxf(0.0f, dot(normalize(light.normal), -sample.direction));
                        float d2 = length2(lp - hitPoint);
                        lightPdf += (1.0f / float(scene.lightCount)) * d2 / fmaxf(1e-6f, cosLight * area);
                    }
                    float w = (bsdfPdf * bsdfPdf) / (bsdfPdf * bsdfPdf + lightPdf * lightPdf + 1e-7f);
                    float cosI = fmaxf(0.0f, dot(n, sample.direction));
                    CudaVec3 brdf = evaluateBRDF(mat, sample.direction, wo, n, surfaceColor);
                    radiance = radiance + throughput * materialEmissionAt(scene, lightMat, lightHit) * brdf *
                               (cosI * w / (bsdfPdf + 1e-7f));
                }
            }
        }
        throughput = throughput * sample.weight;
        lastDelta = sample.delta;
        if (depth >= 3) {
            float rr = scene.rrProb > 0.0f ? scene.rrProb : maxComponent(throughput);
            rr = fmaxf(0.05f, fminf(0.95f, rr));
            if (rand01(rng) > rr) {
                break;
            }
            throughput = throughput / rr;
        }
        origin = offsetPoint(hitPoint, n, sample.direction);
        dir = normalize(sample.direction);
    }
    return radiance;
}

__device__ CudaVec3 traceWhitted(const CudaSceneData scene, CudaVec3 origin, CudaVec3 dir,
                                 unsigned int &rng) {
    CudaVec3 throughput = makeVec(1.0f, 1.0f, 1.0f);
    int spectralChannel = -1;
    for (int depth = 0; depth < scene.maxDepth; ++depth) {
        HitData hit;
        hit.t = 1e30f;
        hit.material = -1;
        hit.hasUv = 0;
        if (!intersectScene(scene, origin, dir, kEps, hit)) {
            return throughput * environmentColor(scene, dir);
        }
        CudaMaterial mat = scene.materials[hit.material];
        CudaVec3 hitPoint = origin + dir * hit.t;
        CudaVec3 wo = normalize(-dir);
        CudaVec3 normal = materialNormalAt(scene, mat, hit);
        CudaVec3 n = faceForward(normal, wo);
        CudaVec3 surfaceColor = materialDiffuseAt(scene, mat, hit);
        if (length2(mat.emission) > 0.0f) {
            return throughput * materialEmissionAt(scene, mat, hit);
        }
        if (mat.type == 1 || mat.type == 2) {
            BSDFSample sample = sampleBSDF(scene, mat, wo, normal, surfaceColor, rng, spectralChannel);
            if (!sample.valid) {
                return makeVec(0.0f, 0.0f, 0.0f);
            }
            throughput = throughput * sample.weight;
            origin = offsetPoint(hitPoint, n, sample.direction);
            dir = sample.direction;
            continue;
        }
        return throughput * estimateDirectLight(scene, hitPoint, n, wo, mat, surfaceColor, rng);
    }
    return makeVec(0.0f, 0.0f, 0.0f);
}

__device__ CudaVec3 traceBDPTApprox(const CudaSceneData scene, CudaVec3 origin, CudaVec3 dir,
                                    unsigned int &rng) {
    const int kMaxVertices = 8;
    BDPTVertex cameraPath[kMaxVertices];
    BDPTVertex lightPath[kMaxVertices];
    for (int i = 0; i < kMaxVertices; ++i) {
        cameraPath[i] = makeInvalidVertex();
        lightPath[i] = makeInvalidVertex();
    }
    CudaVec3 escapedRadiance = makeVec(0.0f, 0.0f, 0.0f);
    int cameraCount = generateCameraSubpath(scene, origin, dir, rng, cameraPath, kMaxVertices, &escapedRadiance);
    if (cameraCount <= 0) {
        return environmentColor(scene, dir);
    }
    CudaVec3 radiance = escapedRadiance;
    for (int ci = 0; ci < cameraCount; ++ci) {
        if (cameraPath[ci].emissive && (ci == 0 || cameraPath[ci - 1].delta)) {
            radiance = radiance + cameraPath[ci].beta * cameraPath[ci].material.emission;
        }
    }
    for (int ci = 0; ci < cameraCount; ++ci) {
        radiance = radiance + connectBDPTToLight(scene, cameraPath[ci], ci + 1, rng);
    }

    int lightPathCount = max(1, scene.neeSamples);
    CudaVec3 connected = makeVec(0.0f, 0.0f, 0.0f);
    for (int lp = 0; lp < lightPathCount; ++lp) {
        int lightCount = generateLightSubpath(scene, rng, lightPath, kMaxVertices);
        for (int ci = 0; ci < cameraCount; ++ci) {
            for (int li = 0; li < lightCount; ++li) {
                connected = connected + connectBDPTVertices(scene, cameraPath[ci], ci + 1,
                                                            lightPath[li], li + 1);
            }
        }
    }
    return radiance + connected / float(lightPathCount);
}

__device__ CudaVec3 generateRayDir(const CudaCamera &camera, float px, float py) {
    float angleX = camera.angleY * float(camera.width) / float(camera.height);
    float fx = tanf(angleX * 0.5f) * 2.0f / float(camera.width);
    float fy = tanf(camera.angleY * 0.5f) * 2.0f / float(camera.height);
    return normalize(camera.direction +
                     camera.horizontal * ((px - float(camera.width) * 0.5f) * fx) +
                     camera.up * ((py - float(camera.height) * 0.5f) * fy));
}

__device__ void generateCameraRay(const CudaCamera &camera, float px, float py,
                                  unsigned int &rng, CudaVec3 &origin, CudaVec3 &dir) {
    origin = camera.center;
    dir = generateRayDir(camera, px, py);
    if (camera.apertureRadius <= 0.0f || camera.focusDistance <= 0.0f) {
        return;
    }

    float r = camera.apertureRadius * sqrtf(rand01(rng));
    float theta = 2.0f * kPi * rand01(rng);
    CudaVec3 lensOffset = camera.horizontal * (r * cosf(theta)) +
                          camera.up * (r * sinf(theta));
    CudaVec3 focusPoint = camera.center + dir * camera.focusDistance;
    origin = camera.center + lensOffset;
    dir = normalize(focusPoint - origin);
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
        CudaVec3 origin;
        CudaVec3 dir;
        generateCameraRay(scene.camera, float(x) + dx, float(y) + dy, rng, origin, dir);
        CudaVec3 c;
        if (scene.mode == 0 || scene.mode == 1) {
            c = traceWhitted(scene, origin, dir, rng);
        } else if (scene.mode == 4) {
            c = traceBDPTApprox(scene, origin, dir, rng);
        } else {
            c = tracePath(scene, origin, dir, rng, 0);
        }
        accum = accum + clampFireflyContribution(c, fireflyClamp);
    }
    CudaVec3 color = accum / float(spp);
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

void freeScene(CudaSceneData &deviceScene) {
    if (deviceScene.textures != nullptr) {
        std::vector<CudaTexture> hostTextures(deviceScene.textureCount);
        cudaMemcpy(hostTextures.data(), deviceScene.textures, sizeof(CudaTexture) * deviceScene.textureCount,
                   cudaMemcpyDeviceToHost);
        for (int i = 0; i < deviceScene.textureCount; ++i) {
            cudaFree(hostTextures[i].pixels);
        }
    }
    cudaFree(deviceScene.materials);
    cudaFree(deviceScene.spheres);
    cudaFree(deviceScene.planes);
    cudaFree(deviceScene.droplets);
    cudaFree(deviceScene.dropletProfiles);
    cudaFree(deviceScene.triangles);
    cudaFree(deviceScene.bvhNodes);
    cudaFree(deviceScene.triIndices);
    cudaFree(deviceScene.lights);
    cudaFree(deviceScene.textures);
}

} // namespace

bool launchCudaRender(const CudaSceneData &hostScene, int width, int height, int spp, int seed,
                      bool gammaCorrect, float fireflyClamp, CudaVec3 *hostPixels) {
    CudaSceneData deviceScene = hostScene;
    deviceScene.materials = nullptr;
    deviceScene.spheres = nullptr;
    deviceScene.planes = nullptr;
    deviceScene.droplets = nullptr;
    deviceScene.dropletProfiles = nullptr;
    deviceScene.triangles = nullptr;
    deviceScene.bvhNodes = nullptr;
    deviceScene.triIndices = nullptr;
    deviceScene.lights = nullptr;
    deviceScene.textures = nullptr;
    deviceScene.environment.pixels = nullptr;
    CudaVec3 *devicePixels = nullptr;

    std::vector<CudaTexture> uploadedTextures;
    uploadedTextures.reserve(hostScene.textureCount);
    for (int i = 0; i < hostScene.textureCount; ++i) {
        CudaTexture tex = hostScene.textures[i];
        CudaTexture deviceTex = tex;
        deviceTex.pixels = nullptr;
        int pixelCount = tex.width * tex.height;
        if (pixelCount > 0 && tex.pixels != nullptr) {
            if (!uploadArray(tex.pixels, pixelCount, &deviceTex.pixels)) {
                return false;
            }
        }
        uploadedTextures.push_back(deviceTex);
    }

    if (!uploadArray(hostScene.materials, hostScene.materialCount, &deviceScene.materials) ||
        !uploadArray(hostScene.spheres, hostScene.sphereCount, &deviceScene.spheres) ||
        !uploadArray(hostScene.planes, hostScene.planeCount, &deviceScene.planes) ||
        !uploadArray(hostScene.droplets, hostScene.dropletCount, &deviceScene.droplets) ||
        !uploadArray(hostScene.dropletProfiles, hostScene.dropletProfileCount, &deviceScene.dropletProfiles) ||
        !uploadArray(hostScene.triangles, hostScene.triangleCount, &deviceScene.triangles) ||
        !uploadArray(hostScene.bvhNodes, hostScene.bvhNodeCount, &deviceScene.bvhNodes) ||
        !uploadArray(hostScene.triIndices, hostScene.triIndexCount, &deviceScene.triIndices) ||
        !uploadArray(hostScene.lights, hostScene.lightCount, &deviceScene.lights) ||
        !uploadArray(uploadedTextures.data(), static_cast<int>(uploadedTextures.size()), &deviceScene.textures)) {
        freeScene(deviceScene);
        return false;
    }
    deviceScene.dropletProfileCount = hostScene.dropletProfileCount;
    deviceScene.textureCount = static_cast<int>(uploadedTextures.size());
    deviceScene.environment.pixels = nullptr;

    cudaError_t err = cudaMalloc(reinterpret_cast<void **>(&devicePixels), sizeof(CudaVec3) * width * height);
    if (err != cudaSuccess) {
        std::cerr << "cudaMalloc pixels failed: " << cudaGetErrorString(err) << std::endl;
        freeScene(deviceScene);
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
        freeScene(deviceScene);
        return false;
    }

    err = cudaMemcpy(hostPixels, devicePixels, sizeof(CudaVec3) * width * height, cudaMemcpyDeviceToHost);
    if (err != cudaSuccess) {
        std::cerr << "cudaMemcpy D2H failed: " << cudaGetErrorString(err) << std::endl;
    }

    cudaFree(devicePixels);
    freeScene(deviceScene);
    return err == cudaSuccess;
}
