#include "renderer.hpp"

#include "camera.hpp"
#include "cuda_renderer.hpp"
#include "group.hpp"
#include "light.hpp"
#include "material.hpp"

#include <algorithm>
#include <cmath>
#include <iostream>
#include <limits>
#include <random>
#include <vector>
#ifdef _OPENMP
#include <omp.h>
#endif

bool Material::useTextures = true;
bool Material::useNormalMaps = true;
bool Material::useGGXSampling = true;

namespace {
const float kEps = 1e-4f;

float maxComponent(const Vector3f &v) {
    return std::max(v.x(), std::max(v.y(), v.z()));
}

Vector3f clamp01(const Vector3f &v) {
    return Vector3f(std::max(0.0f, std::min(1.0f, v.x())),
                    std::max(0.0f, std::min(1.0f, v.y())),
                    std::max(0.0f, std::min(1.0f, v.z())));
}

Vector3f clampFireflyContribution(const Vector3f &v, float clampValue) {
    if (clampValue <= 0.0f) {
        return v;
    }
    return Vector3f(std::min(v.x(), clampValue),
                    std::min(v.y(), clampValue),
                    std::min(v.z(), clampValue));
}
}

const char *renderModeName(RenderMode mode) {
    switch (mode) {
        case RenderMode::RAYCAST:
            return "raycast";
        case RenderMode::WHITTED:
            return "whitted";
        case RenderMode::PATH:
            return "path";
        case RenderMode::PATH_NEE:
            return "path_nee";
        case RenderMode::BDPT:
            return "bdpt";
    }
    return "unknown";
}

Renderer::Renderer(SceneParser *scene, const RenderOptions &options) : scene(scene), options(options) {
    Group *group = scene->getGroup();
    if (group != nullptr) {
        group->collectEmitters(emitters);
    }
}

void Renderer::render(Image &image) {
    if (options.cuda) {
        if (renderCuda(scene, options, image)) {
            if (options.postFilter) {
                postFilterImage(image);
            }
            return;
        }
        std::cerr << "CUDA renderer failed or did not support this scene; falling back to CPU." << std::endl;
    }

    Camera *camera = scene->getCamera();
    std::uniform_real_distribution<float> dist(0.0f, 1.0f);

    int height = camera->getHeight();
    int width = camera->getWidth();
#pragma omp parallel for schedule(dynamic) if(options.openmp)
    for (int y = 0; y < height; ++y) {
        for (int x = 0; x < width; ++x) {
            Vector3f color = Vector3f::ZERO;
            int samples = options.mode == RenderMode::RAYCAST || options.mode == RenderMode::WHITTED
                          ? std::max(1, options.spp)
                          : std::max(1, options.spp);

            for (int s = 0; s < samples; ++s) {
                std::mt19937 rng(options.seed + y * width * samples + x * samples + s);
                float dx = (samples == 1 || !options.jitter) ? 0.5f : dist(rng);
                float dy = (samples == 1 || !options.jitter) ? 0.5f : dist(rng);
                Ray ray = camera->generateRay(Vector2f(x + dx, y + dy), rng,
                                              options.apertureRadius, options.focusDistance);

                Vector3f sampleColor;
                if (options.mode == RenderMode::RAYCAST) {
                    sampleColor = traceRaycast(ray);
                } else if (options.mode == RenderMode::WHITTED) {
                    sampleColor = traceWhitted(ray, 0);
                } else if (options.mode == RenderMode::BDPT) {
                    sampleColor = traceBDPT(ray, rng);
                } else {
                    sampleColor = tracePath(ray, 0, rng, true);
                }
                color += clampFireflyContribution(sampleColor, options.fireflyClamp);
            }

            Vector3f pixelColor = color / float(samples);
            image.SetPixel(x, y, toneMap(pixelColor));
        }
    }
    if (options.postFilter) {
        postFilterImage(image);
    }
}

Vector3f Renderer::traceRaycast(const Ray &ray) const {
    Hit hit;
    if (!scene->getGroup()->intersect(ray, hit, 0.0f)) {
        return scene->getBackgroundColor();
    }

    Vector3f hitPoint = ray.pointAtParameter(hit.getT());
    Vector3f color = Vector3f::ZERO;
    for (int li = 0; li < scene->getNumLights(); ++li) {
        Vector3f L;
        Vector3f lightColor;
        scene->getLight(li)->getIllumination(hitPoint, L, lightColor);
        color += hit.getMaterial()->Shade(ray, hit, L, lightColor);
    }
    if (hit.getMaterial()->isEmissive()) {
        color += hit.getMaterial()->getEmission();
    }
    return color;
}

Vector3f Renderer::traceWhitted(const Ray &ray, int depth) const {
    if (depth >= options.maxDepth) {
        return Vector3f::ZERO;
    }

    Hit hit;
    if (!scene->getGroup()->intersect(ray, hit, kEps)) {
        return scene->getBackgroundColor();
    }

    Material *material = hit.getMaterial();
    Vector3f hitPoint = ray.pointAtParameter(hit.getT());
    Vector3f normal = hit.getNormal().normalized();
    Vector3f wo = -ray.getDirection().normalized();

    if (material->isEmissive()) {
        return material->getEmission();
    }

    if (material->getType() == MaterialType::MIRROR) {
        Vector3f n = Material::faceForward(normal, wo);
        Vector3f reflected = Material::reflect(ray.getDirection().normalized(), n).normalized();
        Vector3f origin = offsetPoint(hitPoint, n, reflected);
        Vector3f weight = material->getSpecularColor().squaredLength() > 0
                          ? material->getSpecularColor()
                          : material->getDiffuseColor();
        return weight * traceWhitted(Ray(origin, reflected), depth + 1);
    }

    if (material->getType() == MaterialType::GLASS) {
        Vector3f n = Material::faceForward(normal, wo);
        Vector3f direction;
        if (!Material::refract(ray.getDirection().normalized(), normal, material->getIor(), direction)) {
            direction = Material::reflect(ray.getDirection().normalized(), normal);
        }
        direction.normalize();
        Vector3f origin = offsetPoint(hitPoint, n, direction);
        Vector3f weight = material->getSpecularColor().squaredLength() > 0
                          ? material->getSpecularColor()
                          : Vector3f(1.0f, 1.0f, 1.0f);
        return weight * traceWhitted(Ray(origin, direction), depth + 1);
    }

    Vector3f color = Vector3f::ZERO;
    for (int li = 0; li < scene->getNumLights(); ++li) {
        Vector3f L;
        Vector3f lightColor;
        float distanceToLight;
        scene->getLight(li)->getIllumination(hitPoint, L, lightColor, distanceToLight);
        Vector3f n = Material::faceForward(normal, wo);
        Vector3f origin = offsetPoint(hitPoint, n, L);
        float shadowDistance = std::isinf(distanceToLight)
                               ? distanceToLight
                               : std::max(0.0f, distanceToLight - 10.0f * kEps);
        if (!occluded(origin, L.normalized(), shadowDistance)) {
            Hit oriented(hit.getT(), material, n);
            color += material->Shade(ray, oriented, L, lightColor);
        }
    }
    return color;
}

Vector3f Renderer::tracePath(const Ray &ray, int depth, std::mt19937 &rng,
                             bool lastBounceDelta, int spectralChannel) const {
    if (depth >= options.maxDepth) {
        return Vector3f::ZERO;
    }

    Hit hit;
    if (!scene->getGroup()->intersect(ray, hit, kEps)) {
        return scene->getBackgroundColor();
    }

    Material *material = hit.getMaterial();
    Vector3f hitPoint = ray.pointAtParameter(hit.getT());
    Vector3f normal = material->shadeNormal(hit).normalized();
    Vector3f wo = -ray.getDirection().normalized();
    Vector3f n = Material::faceForward(normal, wo);
    Vector3f surfaceColor = material->diffuseAt(hit);

    if (material->isEmissive()) {
        if (depth == 0 || lastBounceDelta || options.mode == RenderMode::PATH) {
            return material->getEmission();
        }
        return Vector3f::ZERO;
    }

    Vector3f radiance = Vector3f::ZERO;
    if (options.mode == RenderMode::PATH_NEE && !material->isDelta()) {
        radiance += estimateDirectLight(hitPoint, n, wo, material, surfaceColor, rng);
    }

    if (options.dispersion && material->getType() == MaterialType::GLASS && material->getDispersion() > 0.0f) {
        float baseIor = material->getIor();
        float d = material->getDispersion();
        float iors[3] = {baseIor + d, baseIor, std::max(1.01f, baseIor - d)};
        if (spectralChannel >= 0) {
            Vector3f dir;
            if (!Material::refract(ray.getDirection().normalized(), normal, iors[spectralChannel], dir)) {
                dir = Material::reflect(ray.getDirection().normalized(), normal);
            }
            dir.normalize();
            Vector3f origin = offsetPoint(hitPoint, n, dir);
            return tracePath(Ray(origin, dir), depth + 1, rng, true, spectralChannel);
        }
        Vector3f result = Vector3f::ZERO;
        for (int channel = 0; channel < 3; ++channel) {
            Vector3f dir;
            if (!Material::refract(ray.getDirection().normalized(), normal, iors[channel], dir)) {
                dir = Material::reflect(ray.getDirection().normalized(), normal);
            }
            dir.normalize();
            Vector3f origin = offsetPoint(hitPoint, n, dir);
            Vector3f incoming = tracePath(Ray(origin, dir), depth + 1, rng, true, channel);
            result[channel] = incoming[channel];
        }
        return result;
    }

    std::uniform_real_distribution<float> dist(0.0f, 1.0f);
    BSDFSample sample = material->sampleBSDF(wo, normal, surfaceColor, rng);
    if (!sample.valid || sample.weight.squaredLength() <= 0.0f) {
        return radiance;
    }

    float rr = 1.0f;
    if (depth >= 3) {
        rr = std::max(0.05f, std::min(0.95f, options.rrProb > 0.0f ? options.rrProb : maxComponent(sample.weight)));
        if (dist(rng) > rr) {
            return radiance;
        }
    }

    Vector3f origin = offsetPoint(hitPoint, n, sample.direction);
    Vector3f incoming = tracePath(Ray(origin, sample.direction), depth + 1, rng, sample.delta, spectralChannel);
    radiance += sample.weight * incoming / rr;
    return radiance;
}

Vector3f Renderer::traceBDPT(const Ray &ray, std::mt19937 &rng) const {
    if (emitters.empty()) {
        return tracePath(ray, 0, rng, true);
    }

    std::vector<BDPTVertex> cameraPath;
    Vector3f escapedRadiance = Vector3f::ZERO;
    generateCameraSubpath(ray, rng, cameraPath, &escapedRadiance);
    if (cameraPath.empty()) {
        return scene->getBackgroundColor();
    }

    Vector3f radiance = escapedRadiance;
    for (int ci = 0; ci < static_cast<int>(cameraPath.size()); ++ci) {
        if (cameraPath[ci].emissive && cameraPath[ci].material != nullptr &&
            (ci == 0 || cameraPath[ci - 1].delta)) {
            radiance += cameraPath[ci].beta * cameraPath[ci].material->getEmission();
        }
    }

    for (int ci = 0; ci < static_cast<int>(cameraPath.size()); ++ci) {
        const BDPTVertex &cv = cameraPath[ci];
        if (cv.material == nullptr || cv.delta || cv.emissive) {
            continue;
        }
        radiance += connectToLight(cv, ci + 1, rng);
    }

    int lightPathCount = std::max(1, options.neeSamples);
    Vector3f lightConnections = Vector3f::ZERO;
    for (int lp = 0; lp < lightPathCount; ++lp) {
        std::vector<BDPTVertex> lightPath;
        generateLightSubpath(rng, lightPath);
        for (int ci = 0; ci < static_cast<int>(cameraPath.size()); ++ci) {
            const BDPTVertex &cv = cameraPath[ci];
            if (cv.material == nullptr || cv.delta || cv.emissive) {
                continue;
            }
            for (int li = 0; li < static_cast<int>(lightPath.size()); ++li) {
                const BDPTVertex &lv = lightPath[li];
                if (lv.material == nullptr || lv.delta || lv.emissive) {
                    continue;
                }
                lightConnections += connectVertices(cv, ci + 1, lv, li + 1);
            }
        }
    }
    return radiance + lightConnections / float(lightPathCount);
}

void Renderer::generateCameraSubpath(const Ray &ray, std::mt19937 &rng,
                                     std::vector<BDPTVertex> &vertices,
                                     Vector3f *escapedRadiance) const {
    vertices.clear();
    Ray current = ray;
    Vector3f beta(1.0f, 1.0f, 1.0f);
    std::uniform_real_distribution<float> dist(0.0f, 1.0f);
    if (escapedRadiance != nullptr) {
        *escapedRadiance = Vector3f::ZERO;
    }

    for (int depth = 0; depth < options.maxDepth; ++depth) {
        Hit hit;
        if (!scene->getGroup()->intersect(current, hit, kEps)) {
            if (escapedRadiance != nullptr && (vertices.empty() || vertices.back().delta)) {
                *escapedRadiance += beta * scene->getBackgroundColor();
            }
            break;
        }

        Material *material = hit.getMaterial();
        Vector3f hitPoint = current.pointAtParameter(hit.getT());
        Vector3f wo = -current.getDirection().normalized();
        Vector3f normal = material->shadeNormal(hit).normalized();
        Vector3f n = Material::faceForward(normal, wo);
        Vector3f surfaceColor = material->diffuseAt(hit);

        BDPTVertex vertex;
        vertex.position = hitPoint;
        vertex.normal = n;
        vertex.prevDir = wo;
        vertex.beta = beta;
        vertex.surfaceColor = surfaceColor;
        vertex.material = material;
        vertex.delta = material->isDelta();
        vertex.emissive = material->isEmissive();
        vertices.push_back(vertex);

        if (material->isEmissive()) {
            break;
        }

        BSDFSample sample = material->sampleBSDF(wo, normal, surfaceColor, rng);
        if (!sample.valid || sample.weight.squaredLength() <= 0.0f) {
            break;
        }

        beta = beta * sample.weight;
        float rr = 1.0f;
        if (depth >= 3) {
            rr = std::max(0.05f, std::min(0.95f, options.rrProb > 0.0f ? options.rrProb : maxComponent(beta)));
            if (dist(rng) > rr) {
                break;
            }
            beta = beta / rr;
        }

        Vector3f origin = offsetPoint(hitPoint, n, sample.direction);
        current = Ray(origin, sample.direction.normalized());
    }
}

void Renderer::generateLightSubpath(std::mt19937 &rng, std::vector<BDPTVertex> &vertices) const {
    vertices.clear();
    if (emitters.empty()) {
        return;
    }

    std::uniform_real_distribution<float> dist(0.0f, 1.0f);
    std::uniform_int_distribution<int> emitterDist(0, static_cast<int>(emitters.size()) - 1);
    Object3D *emitter = emitters[emitterDist(rng)];
    SurfaceSample lightSample = emitter->sampleSurface(rng);
    if (!lightSample.valid || lightSample.pdfArea <= 0.0f || lightSample.material == nullptr) {
        return;
    }

    float selectPdf = 1.0f / static_cast<float>(emitters.size());
    Vector3f n = lightSample.normal.normalized();
    Vector3f dir = Material::uniformSampleHemisphere(n, rng);
    float dirPdf = 1.0f / (2.0f * float(M_PI));
    float cosLight = std::max(0.0f, Vector3f::dot(n, dir));
    if (cosLight <= 0.0f) {
        return;
    }

    Vector3f beta = lightSample.material->getEmission() * (cosLight / (lightSample.pdfArea * selectPdf * dirPdf + 1e-7f));
    Ray current(offsetPoint(lightSample.position, n, dir), dir);

    for (int depth = 0; depth + 1 < options.maxDepth; ++depth) {
        Hit hit;
        if (!scene->getGroup()->intersect(current, hit, kEps)) {
            break;
        }

        Material *material = hit.getMaterial();
        Vector3f hitPoint = current.pointAtParameter(hit.getT());
        Vector3f wo = -current.getDirection().normalized();
        Vector3f normal = material->shadeNormal(hit).normalized();
        Vector3f orientedNormal = Material::faceForward(normal, wo);
        Vector3f surfaceColor = material->diffuseAt(hit);

        BDPTVertex vertex;
        vertex.position = hitPoint;
        vertex.normal = orientedNormal;
        vertex.prevDir = wo;
        vertex.beta = beta;
        vertex.surfaceColor = surfaceColor;
        vertex.material = material;
        vertex.delta = material->isDelta();
        vertex.emissive = material->isEmissive();
        vertices.push_back(vertex);

        if (material->isEmissive()) {
            break;
        }

        BSDFSample sample = material->sampleBSDF(wo, normal, surfaceColor, rng);
        if (!sample.valid || sample.weight.squaredLength() <= 0.0f) {
            break;
        }

        beta = beta * sample.weight;
        float rr = 1.0f;
        if (depth >= 3) {
            rr = std::max(0.05f, std::min(0.95f, options.rrProb > 0.0f ? options.rrProb : maxComponent(beta)));
            if (dist(rng) > rr) {
                break;
            }
            beta = beta / rr;
        }

        Vector3f origin = offsetPoint(hitPoint, orientedNormal, sample.direction);
        current = Ray(origin, sample.direction.normalized());
    }
}

Vector3f Renderer::estimateDirectLight(const Vector3f &hitPoint, const Vector3f &normal,
                                       const Vector3f &wo, Material *material,
                                       const Vector3f &surfaceColor, std::mt19937 &rng) const {
    if (emitters.empty()) {
        return Vector3f::ZERO;
    }

    Vector3f sum = Vector3f::ZERO;
    int sampleCount = std::max(1, options.neeSamples);
    std::uniform_int_distribution<int> emitterDist(0, static_cast<int>(emitters.size()) - 1);
    for (int i = 0; i < sampleCount; ++i) {
        Object3D *emitter = emitters[emitterDist(rng)];
        SurfaceSample lightSample = emitter->sampleSurface(rng);
        if (!lightSample.valid || lightSample.pdfArea <= 0.0f || lightSample.material == nullptr) {
            continue;
        }

        Vector3f toLight = lightSample.position - hitPoint;
        float distance2 = toLight.squaredLength();
        if (distance2 <= 1e-8f) {
            continue;
        }
        float distance = std::sqrt(distance2);
        Vector3f wi = toLight / distance;
        float cosSurface = std::max(0.0f, Vector3f::dot(normal, wi));
        float cosLight = std::max(0.0f, Vector3f::dot(lightSample.normal.normalized(), -wi));
        if (cosSurface <= 0.0f || cosLight <= 0.0f) {
            continue;
        }

        Vector3f origin = offsetPoint(hitPoint, normal, wi);
        if (occluded(origin, wi, std::max(0.0f, distance - 10.0f * kEps))) {
            continue;
        }

        float selectPdf = 1.0f / static_cast<float>(emitters.size());
        float lightPdf = lightSample.pdfArea * selectPdf * distance2 / std::max(1e-6f, cosLight);
        Vector3f brdf = material->evaluateBRDF(wi, wo, normal, surfaceColor);
        Vector3f emission = lightSample.material->getEmission();
        sum += emission * brdf * (cosSurface / (lightPdf + 1e-7f));
    }
    return sum / float(sampleCount);
}

Vector3f Renderer::connectToLight(const BDPTVertex &vertex, int cameraDepth,
                                  std::mt19937 &rng) const {
    if (emitters.empty() || vertex.material == nullptr) {
        return Vector3f::ZERO;
    }

    Vector3f sum = Vector3f::ZERO;
    int sampleCount = std::max(1, options.neeSamples);
    std::uniform_int_distribution<int> emitterDist(0, static_cast<int>(emitters.size()) - 1);
    for (int i = 0; i < sampleCount; ++i) {
        Object3D *emitter = emitters[emitterDist(rng)];
        SurfaceSample lightSample = emitter->sampleSurface(rng);
        if (!lightSample.valid || lightSample.pdfArea <= 0.0f || lightSample.material == nullptr) {
            continue;
        }

        Vector3f toLight = lightSample.position - vertex.position;
        float distance2 = toLight.squaredLength();
        if (distance2 <= 1e-8f) {
            continue;
        }
        float distance = std::sqrt(distance2);
        Vector3f wi = toLight / distance;
        float cosSurface = std::max(0.0f, Vector3f::dot(vertex.normal, wi));
        float cosLight = std::max(0.0f, Vector3f::dot(lightSample.normal.normalized(), -wi));
        if (cosSurface <= 0.0f || cosLight <= 0.0f) {
            continue;
        }

        Vector3f origin = offsetPoint(vertex.position, vertex.normal, wi);
        Vector3f tr = visibilityTransmittance(origin, wi, std::max(0.0f, distance - 10.0f * kEps));
        if (tr.squaredLength() <= 1e-8f) {
            continue;
        }

        float selectPdf = 1.0f / static_cast<float>(emitters.size());
        float lightPdf = lightSample.pdfArea * selectPdf * distance2 / std::max(1e-6f, cosLight);
        Vector3f brdf = vertex.material->evaluateBRDF(wi, vertex.prevDir, vertex.normal, vertex.surfaceColor);
        Vector3f emission = lightSample.material->getEmission();
        sum += vertex.beta * tr * emission * brdf * (cosSurface / (lightPdf + 1e-7f)) *
               bdptMISWeight(cameraDepth, 0);
    }
    return sum / float(sampleCount);
}

Vector3f Renderer::connectVertices(const BDPTVertex &cameraVertex, int cameraDepth,
                                   const BDPTVertex &lightVertex, int lightDepth) const {
    if (cameraVertex.material == nullptr || lightVertex.material == nullptr) {
        return Vector3f::ZERO;
    }

    Vector3f link = lightVertex.position - cameraVertex.position;
    float distance2 = link.squaredLength();
    if (distance2 <= 1e-8f) {
        return Vector3f::ZERO;
    }
    float distance = std::sqrt(distance2);
    Vector3f wiCamera = link / distance;
    Vector3f wiLight = -wiCamera;

    float cosCamera = std::max(0.0f, Vector3f::dot(cameraVertex.normal, wiCamera));
    float cosLight = std::max(0.0f, Vector3f::dot(lightVertex.normal, wiLight));
    if (cosCamera <= 0.0f || cosLight <= 0.0f) {
        return Vector3f::ZERO;
    }

    Vector3f origin = offsetPoint(cameraVertex.position, cameraVertex.normal, wiCamera);
    Vector3f tr = visibilityTransmittance(origin, wiCamera, std::max(0.0f, distance - 10.0f * kEps));
    if (tr.squaredLength() <= 1e-8f) {
        return Vector3f::ZERO;
    }

    Vector3f cameraBrdf = cameraVertex.material->evaluateBRDF(wiCamera, cameraVertex.prevDir,
                                                              cameraVertex.normal,
                                                              cameraVertex.surfaceColor);
    Vector3f lightBrdf = lightVertex.material->evaluateBRDF(wiLight, lightVertex.prevDir,
                                                            lightVertex.normal,
                                                            lightVertex.surfaceColor);
    if (cameraBrdf.squaredLength() <= 1e-8f || lightBrdf.squaredLength() <= 1e-8f) {
        return Vector3f::ZERO;
    }

    float geometry = (cosCamera * cosLight) / std::max(1e-6f, distance2);
    return cameraVertex.beta * lightVertex.beta * tr * cameraBrdf * lightBrdf *
           (geometry * bdptMISWeight(cameraDepth, lightDepth));
}

float Renderer::bdptMISWeight(int cameraDepth, int lightDepth) const {
    int strategies = 1 + std::max(0, cameraDepth) + std::max(0, lightDepth);
    return 1.0f / static_cast<float>(std::max(1, strategies));
}

Vector3f Renderer::visibilityTransmittance(const Vector3f &origin, const Vector3f &direction,
                                           float maxDistance) const {
    Vector3f throughput(1.0f, 1.0f, 1.0f);
    Vector3f rayOrigin = origin;
    Vector3f rayDir = direction.normalized();
    float traveled = 0.0f;

    for (int bounce = 0; bounce < 8; ++bounce) {
        Hit shadowHit;
        if (!scene->getGroup()->intersect(Ray(rayOrigin, rayDir), shadowHit, kEps)) {
            return throughput;
        }

        if (!std::isinf(maxDistance) && traveled + shadowHit.getT() >= maxDistance) {
            return throughput;
        }

        Material *material = shadowHit.getMaterial();
        if (material == nullptr || material->getType() != MaterialType::GLASS) {
            return Vector3f::ZERO;
        }

        Vector3f tint = material->getSpecularColor().squaredLength() > 0.0f
                        ? material->getSpecularColor()
                        : Vector3f(1.0f, 1.0f, 1.0f);
        throughput = throughput * tint;
        if (throughput.squaredLength() <= 1e-8f) {
            return Vector3f::ZERO;
        }

        Vector3f hitPoint = rayOrigin + rayDir * shadowHit.getT();
        traveled += shadowHit.getT();
        rayOrigin = hitPoint + rayDir * (10.0f * kEps);
    }

    return throughput;
}

bool Renderer::occluded(const Vector3f &origin, const Vector3f &direction, float maxDistance) const {
    Hit shadowHit;
    if (!scene->getGroup()->intersect(Ray(origin, direction.normalized()), shadowHit, kEps)) {
        return false;
    }
    if (std::isinf(maxDistance)) {
        return true;
    }
    return shadowHit.getT() < maxDistance;
}

Vector3f Renderer::offsetPoint(const Vector3f &p, const Vector3f &normal, const Vector3f &direction) const {
    float sign = Vector3f::dot(normal, direction) >= 0.0f ? 1.0f : -1.0f;
    return p + normal * (kEps * sign);
}

Vector3f Renderer::toneMap(const Vector3f &color) const {
    Vector3f mapped = color;
    mapped[0] = std::max(0.0f, mapped[0]);
    mapped[1] = std::max(0.0f, mapped[1]);
    mapped[2] = std::max(0.0f, mapped[2]);
    if (options.gammaCorrect) {
        mapped[0] = std::pow(mapped[0], 1.0f / 2.2f);
        mapped[1] = std::pow(mapped[1], 1.0f / 2.2f);
        mapped[2] = std::pow(mapped[2], 1.0f / 2.2f);
    }
    return clamp01(mapped);
}

void Renderer::postFilterImage(Image &image) const {
    std::vector<Vector3f> copy;
    copy.reserve(image.Width() * image.Height());
    for (int y = 0; y < image.Height(); ++y) {
        for (int x = 0; x < image.Width(); ++x) {
            copy.push_back(image.GetPixel(x, y));
        }
    }

    for (int y = 1; y + 1 < image.Height(); ++y) {
        for (int x = 1; x + 1 < image.Width(); ++x) {
            float luminance[9];
            Vector3f colors[9];
            int idx = 0;
            for (int dy = -1; dy <= 1; ++dy) {
                for (int dx = -1; dx <= 1; ++dx) {
                    Vector3f c = copy[(y + dy) * image.Width() + (x + dx)];
                    colors[idx] = c;
                    luminance[idx] = 0.2126f * c.x() + 0.7152f * c.y() + 0.0722f * c.z();
                    ++idx;
                }
            }
            std::sort(luminance, luminance + 9);
            float medianLum = luminance[4];
            Vector3f center = copy[y * image.Width() + x];
            float centerLum = 0.2126f * center.x() + 0.7152f * center.y() + 0.0722f * center.z();
            if (centerLum > std::max(0.38f, medianLum * 1.9f)) {
                Vector3f avg = Vector3f::ZERO;
                int count = 0;
                for (int i = 0; i < 9; ++i) {
                    float lum = 0.2126f * colors[i].x() + 0.7152f * colors[i].y() + 0.0722f * colors[i].z();
                    if (lum <= centerLum && lum <= medianLum * 2.2f + 0.08f) {
                        avg += colors[i];
                        ++count;
                    }
                }
                if (count > 0) {
                    image.SetPixel(x, y, avg / float(count));
                }
            }
        }
    }
}
