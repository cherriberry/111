#include "renderer.hpp"

#include "camera.hpp"
#include "group.hpp"
#include "light.hpp"
#include "material.hpp"

#include <algorithm>
#include <cmath>
#include <iostream>
#include <limits>
#include <vector>
#ifdef _OPENMP
#include <omp.h>
#endif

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
                float dx = samples == 1 ? 0.5f : dist(rng);
                float dy = samples == 1 ? 0.5f : dist(rng);
                Ray ray = camera->generateRay(Vector2f(x + dx, y + dy), rng,
                                              options.apertureRadius, options.focusDistance,
                                              options.shutterOpen, options.shutterClose);

                if (options.mode == RenderMode::RAYCAST) {
                    color += traceRaycast(ray);
                } else if (options.mode == RenderMode::WHITTED) {
                    color += traceWhitted(ray, 0);
                } else {
                    color += tracePath(ray, 0, rng, true);
                }
            }

            Vector3f pixelColor = color / float(samples);
            if (options.fireflyClamp > 0.0f) {
                pixelColor[0] = std::min(pixelColor[0], options.fireflyClamp);
                pixelColor[1] = std::min(pixelColor[1], options.fireflyClamp);
                pixelColor[2] = std::min(pixelColor[2], options.fireflyClamp);
            }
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
        return weight * traceWhitted(Ray(origin, reflected, ray.getTime()), depth + 1);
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
        return weight * traceWhitted(Ray(origin, direction, ray.getTime()), depth + 1);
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
    Vector3f normal = hit.getNormal().normalized();
    Vector3f wo = -ray.getDirection().normalized();
    Vector3f n = Material::faceForward(normal, wo);

    if (material->isEmissive()) {
        if (depth == 0 || lastBounceDelta || options.mode == RenderMode::PATH) {
            return material->getEmission();
        }
        return Vector3f::ZERO;
    }

    Vector3f radiance = Vector3f::ZERO;
    if (options.mode == RenderMode::PATH_NEE && !material->isDelta()) {
        radiance += estimateDirectLight(hitPoint, n, wo, material, rng);
    }

    if (material->getType() == MaterialType::GLASS && material->getDispersion() > 0.0f) {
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
            return tracePath(Ray(origin, dir, ray.getTime()), depth + 1, rng, true, spectralChannel);
        }
        Vector3f result = Vector3f::ZERO;
        for (int channel = 0; channel < 3; ++channel) {
            Vector3f dir;
            if (!Material::refract(ray.getDirection().normalized(), normal, iors[channel], dir)) {
                dir = Material::reflect(ray.getDirection().normalized(), normal);
            }
            dir.normalize();
            Vector3f origin = offsetPoint(hitPoint, n, dir);
            Vector3f incoming = tracePath(Ray(origin, dir, ray.getTime()), depth + 1, rng, true, channel);
            result[channel] = incoming[channel];
        }
        return result;
    }

    std::uniform_real_distribution<float> dist(0.0f, 1.0f);
    BSDFSample sample = material->sampleBSDF(wo, normal, rng, options.useBRDFSampling);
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
    Vector3f incoming = tracePath(Ray(origin, sample.direction, ray.getTime()), depth + 1, rng, sample.delta, spectralChannel);
    radiance += sample.weight * incoming / rr;
    return radiance;
}

Vector3f Renderer::estimateDirectLight(const Vector3f &hitPoint, const Vector3f &normal,
                                       const Vector3f &wo, Material *material,
                                       std::mt19937 &rng) const {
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
        float misWeight = 1.0f;
        if (options.useMIS) {
            float brdfPdf = material->pdfBRDF(wi, wo, normal);
            misWeight = lightPdf / (lightPdf + brdfPdf + 1e-7f);
        }
        Vector3f brdf = material->evaluateBRDF(wi, wo, normal);
        Vector3f emission = lightSample.material->getEmission();
        sum += emission * brdf * (cosSurface / (lightPdf + 1e-7f)) * misWeight;
    }
    return sum / float(sampleCount);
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
