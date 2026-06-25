#ifndef MATERIAL_H
#define MATERIAL_H

#include <algorithm>
#include <cassert>
#include <cmath>
#include <random>
#include <vecmath.h>

#include "ray.hpp"
#include "hit.hpp"
#include "image.hpp"
#include <iostream>

struct BSDFSample {
    Vector3f direction;
    Vector3f weight;
    float pdf;
    bool valid;
    bool delta;

    BSDFSample() : direction(Vector3f::ZERO), weight(Vector3f::ZERO), pdf(0), valid(false), delta(false) {}
};

enum class MaterialType {
    DIFFUSE,
    MIRROR,
    GLASS,
    GLOSSY,
    EMISSIVE
};

// Originality note: this material interface and the sampling code are independently implemented
// from the course rendering equation and Whitted ray tracing formulas.
class Material {
public:
    static bool useTextures;
    static bool useNormalMaps;
    static bool useGGXSampling;

    explicit Material(const Vector3f &d_color, const Vector3f &s_color = Vector3f::ZERO, float s = 0) :
            diffuseColor(d_color), specularColor(s_color), emissionColor(Vector3f::ZERO),
            texture(nullptr), normalMap(nullptr), shininess(s), ior(1.5f), roughness(0.35f),
            dispersion(0.0f), type(MaterialType::DIFFUSE) {

    }

    virtual ~Material() {
        delete texture;
        delete normalMap;
    }

    virtual Vector3f getDiffuseColor() const {
        return diffuseColor;
    }

    MaterialType getType() const {
        return type;
    }

    void setType(MaterialType t) {
        type = t;
    }

    void setEmission(const Vector3f &e) {
        emissionColor = e;
    }

    Vector3f getEmission() const {
        return emissionColor;
    }

    bool isEmissive() const {
        return emissionColor.squaredLength() > 0;
    }

    void setIor(float value) {
        ior = value;
    }

    float getIor() const {
        return ior;
    }

    void setRoughness(float value) {
        roughness = std::max(0.02f, value);
    }

    float getRoughness() const {
        return roughness;
    }

    void setDispersion(float value) {
        dispersion = std::max(0.0f, value);
    }

    float getDispersion() const {
        return dispersion;
    }

    void setSpecularColor(const Vector3f &value) {
        specularColor = value;
    }

    Vector3f getSpecularColor() const {
        return specularColor;
    }

    void setTexture(Image *img) {
        texture = img;
    }

    void setNormalMap(Image *img) {
        normalMap = img;
    }

    const Image *getTexture() const {
        return texture;
    }

    const Image *getNormalMap() const {
        return normalMap;
    }

    bool isDelta() const {
        return type == MaterialType::MIRROR || type == MaterialType::GLASS;
    }

    Vector3f Shade(const Ray &ray, const Hit &hit,
                   const Vector3f &dirToLight, const Vector3f &lightColor) {
        Vector3f shaded = Vector3f::ZERO;

        Vector3f N = shadeNormal(hit).normalized();
        Vector3f L = dirToLight.normalized();

        float dot_n_l = Vector3f::dot(N, L);
        float diffuse = std::max(0.0f, dot_n_l);
        shaded += diffuseAt(hit) * diffuse * lightColor;

        float specular = 0.0f;
        if (dot_n_l > 1e-6f) {
            Vector3f R = (2.0f * dot_n_l * N - L).normalized();
            Vector3f d_r_w = -ray.getDirection().normalized();
            specular = std::max(0.0f, Vector3f::dot(d_r_w, R));
        }
        shaded += specularColor * std::pow(specular, shininess) * lightColor;
        return shaded;
    }

    Vector3f evaluateBRDF(const Vector3f &wi, const Vector3f &wo, const Vector3f &normal) const {
        return evaluateBRDF(wi, wo, normal, diffuseColor);
    }

    Vector3f evaluateBRDF(const Vector3f &wi, const Vector3f &wo, const Vector3f &normal,
                          const Vector3f &surfaceColor) const {
        if (wi.squaredLength() < 1e-8f || wo.squaredLength() < 1e-8f) {
            return Vector3f::ZERO;
        }
        Vector3f n = faceForward(normal.normalized(), wo);
        float cos_i = Vector3f::dot(n, wi.normalized());
        if (cos_i <= 0) {
            return Vector3f::ZERO;
        }

        if (type == MaterialType::DIFFUSE) {
            return surfaceColor / float(M_PI);
        }
        if (type == MaterialType::GLOSSY) {
            Vector3f v = wo.normalized();
            Vector3f l = wi.normalized();
            Vector3f h = (v + l);
            if (h.squaredLength() < 1e-8f) {
                return Vector3f::ZERO;
            }
            h.normalize();

            float ndotl = std::max(0.0f, Vector3f::dot(n, l));
            float ndotv = std::max(0.0f, Vector3f::dot(n, v));
            float ndoth = std::max(0.0f, Vector3f::dot(n, h));
            float vdoth = std::max(0.0f, Vector3f::dot(v, h));
            if (ndotl <= 0 || ndotv <= 0) {
                return Vector3f::ZERO;
            }

            float alpha = roughness * roughness;
            float alpha2 = alpha * alpha;
            float denom = ndoth * ndoth * (alpha2 - 1.0f) + 1.0f;
            float D = alpha2 / (float(M_PI) * denom * denom + 1e-7f);

            float k = (roughness + 1.0f);
            k = (k * k) / 8.0f;
            float Gv = ndotv / (ndotv * (1.0f - k) + k + 1e-7f);
            float Gl = ndotl / (ndotl * (1.0f - k) + k + 1e-7f);
            float G = Gv * Gl;

            Vector3f F0 = specularColor;
            if (F0.squaredLength() < 1e-8f) {
                F0 = Vector3f(0.04f, 0.04f, 0.04f);
            }
            Vector3f F = F0 + (Vector3f(1.0f, 1.0f, 1.0f) - F0) * std::pow(1.0f - vdoth, 5.0f);
            Vector3f spec = F * (D * G / (4.0f * ndotv * ndotl + 1e-7f));
            Vector3f diff = surfaceColor / float(M_PI);
            return diff + spec;
        }

        return Vector3f::ZERO;
    }

    Vector3f diffuseAt(const Hit &hit) const {
        if (!useTextures || texture == nullptr || !hit.getHasTexCoord()) {
            return diffuseColor;
        }
        return sampleImage(texture, hit.getTexCoord());
    }

    Vector3f shadeNormal(const Hit &hit) const {
        if (!useNormalMaps || normalMap == nullptr || !hit.getHasTexCoord()) {
            return hit.getNormal();
        }
        Vector3f mapped = sampleImage(normalMap, hit.getTexCoord()) * 2.0f - Vector3f(1, 1, 1);
        Vector3f n = hit.getNormal().normalized();
        Vector3f helper = std::fabs(n.x()) > 0.9f ? Vector3f(0, 1, 0) : Vector3f(1, 0, 0);
        Vector3f tangent = Vector3f::cross(helper, n).normalized();
        Vector3f bitangent = Vector3f::cross(n, tangent).normalized();
        return (tangent * mapped.x() + bitangent * mapped.y() + n * mapped.z()).normalized();
    }

    float pdfBRDF(const Vector3f &wi, const Vector3f &wo, const Vector3f &normal) const {
        if (wi.squaredLength() < 1e-8f || wo.squaredLength() < 1e-8f) {
            return 0.0f;
        }
        Vector3f n = faceForward(normal.normalized(), wo);
        float cos_i = std::max(0.0f, Vector3f::dot(n, wi.normalized()));
        if (cos_i <= 0.0f) {
            return 0.0f;
        }
        if (type == MaterialType::DIFFUSE) {
            return 1.0f / (2.0f * float(M_PI));
        }
        if (type == MaterialType::GLOSSY) {
            Vector3f v = wo.normalized();
            Vector3f l = wi.normalized();
            Vector3f h = (v + l);
            if (h.squaredLength() < 1e-8f) {
                return 0.0f;
            }
            h.normalize();
            float ndoth = std::max(0.0f, Vector3f::dot(n, h));
            float vdoth = std::max(1e-6f, Vector3f::dot(v, h));
            float alpha = roughness * roughness;
            float alpha2 = alpha * alpha;
            float denom = ndoth * ndoth * (alpha2 - 1.0f) + 1.0f;
            float D = alpha2 / (float(M_PI) * denom * denom + 1e-7f);
            return D * ndoth / (4.0f * vdoth);
        }
        return 0.0f;
    }

    BSDFSample sampleBSDF(const Vector3f &wo, const Vector3f &normal, const Vector3f &surfaceColor,
                          std::mt19937 &rng) const {
        BSDFSample sample;
        Vector3f rawNormal = normal.normalized();
        Vector3f n = faceForward(rawNormal, wo);
        if (type == MaterialType::MIRROR) {
            sample.direction = reflect(-wo.normalized(), n).normalized();
            sample.weight = specularColor.squaredLength() > 0 ? specularColor : diffuseColor;
            sample.pdf = 1.0f;
            sample.valid = true;
            sample.delta = true;
            return sample;
        }
        if (type == MaterialType::GLASS) {
            Vector3f wi;
            if (refract(-wo.normalized(), rawNormal, ior, wi)) {
                sample.direction = wi.normalized();
            } else {
                sample.direction = reflect(-wo.normalized(), rawNormal).normalized();
            }
            sample.weight = specularColor.squaredLength() > 0 ? specularColor : Vector3f(1.0f, 1.0f, 1.0f);
            sample.pdf = 1.0f;
            sample.valid = true;
            sample.delta = true;
            return sample;
        }
        if (type == MaterialType::DIFFUSE) {
            sample.direction = uniformSampleHemisphere(n, rng);
            sample.pdf = useGGXSampling ? pdfBRDF(sample.direction, wo, n) : 1.0f / (2.0f * float(M_PI));
            if (sample.pdf <= 1e-7f) {
                return sample;
            }
            float cos_i = std::max(0.0f, Vector3f::dot(n, sample.direction));
            sample.weight = evaluateBRDF(sample.direction, wo, n, surfaceColor) * (cos_i / sample.pdf);
            sample.valid = true;
            sample.delta = false;
            return sample;
        }
        if (type == MaterialType::GLOSSY) {
            sample.direction = useGGXSampling ? sampleGGXReflection(wo, n, rng) : uniformSampleHemisphere(n, rng);
            if (sample.direction.squaredLength() < 1e-8f) {
                return sample;
            }
            sample.pdf = useGGXSampling ? pdfBRDF(sample.direction, wo, n) : 1.0f / (2.0f * float(M_PI));
            if (sample.pdf <= 1e-7f) {
                return sample;
            }
            float cos_i = std::max(0.0f, Vector3f::dot(n, sample.direction));
            sample.weight = evaluateBRDF(sample.direction, wo, n, surfaceColor) * (cos_i / sample.pdf);
            sample.valid = true;
            sample.delta = false;
            return sample;
        }
        return sample;
    }

    static Vector3f reflect(const Vector3f &incident, const Vector3f &normal) {
        return incident - 2.0f * Vector3f::dot(incident, normal) * normal;
    }

    static bool refract(const Vector3f &incident, const Vector3f &normal, float materialIor, Vector3f &refracted) {
        Vector3f n = normal;
        float cosi = std::max(-1.0f, std::min(1.0f, Vector3f::dot(incident, n)));
        float etai = 1.0f;
        float etat = materialIor;
        if (cosi > 0.0f) {
            std::swap(etai, etat);
            n = -n;
        } else {
            cosi = -cosi;
        }
        float eta = etai / etat;
        float k = 1.0f - eta * eta * (1.0f - cosi * cosi);
        if (k < 0.0f) {
            return false;
        }
        refracted = eta * incident + (eta * cosi - std::sqrt(k)) * n;
        return true;
    }

    static Vector3f faceForward(const Vector3f &normal, const Vector3f &wo) {
        return Vector3f::dot(normal, wo) < 0 ? -normal : normal;
    }

    static Vector3f uniformSampleHemisphere(const Vector3f &normal, std::mt19937 &rng) {
        std::uniform_real_distribution<float> dist(0.0f, 1.0f);
        float r1 = dist(rng);
        float r2 = dist(rng);
        float phi = 2.0f * float(M_PI) * r1;
        float z = r2;
        float r = std::sqrt(std::max(0.0f, 1.0f - z * z));
        float x = r * std::cos(phi);
        float y = r * std::sin(phi);

        Vector3f n = normal.normalized();
        Vector3f helper = std::fabs(n.x()) > 0.9f ? Vector3f(0, 1, 0) : Vector3f(1, 0, 0);
        Vector3f tangent = Vector3f::cross(helper, n).normalized();
        Vector3f bitangent = Vector3f::cross(n, tangent).normalized();
        return (tangent * x + bitangent * y + n * z).normalized();
    }

    Vector3f sampleGGXReflection(const Vector3f &wo, const Vector3f &normal, std::mt19937 &rng) const {
        std::uniform_real_distribution<float> dist(0.0f, 1.0f);
        Vector3f n = normal.normalized();
        Vector3f helper = std::fabs(n.x()) > 0.9f ? Vector3f(0, 1, 0) : Vector3f(1, 0, 0);
        Vector3f tangent = Vector3f::cross(helper, n).normalized();
        Vector3f bitangent = Vector3f::cross(n, tangent).normalized();
        for (int attempt = 0; attempt < 8; ++attempt) {
            float u1 = std::max(1e-6f, dist(rng));
            float u2 = dist(rng);
            float alpha = roughness * roughness;
            float tan2Theta = alpha * alpha * u1 / std::max(1e-6f, 1.0f - u1);
            float cosTheta = 1.0f / std::sqrt(1.0f + tan2Theta);
            float sinTheta = std::sqrt(std::max(0.0f, 1.0f - cosTheta * cosTheta));
            float phi = 2.0f * float(M_PI) * u2;

            Vector3f h = (tangent * (sinTheta * std::cos(phi)) +
                          bitangent * (sinTheta * std::sin(phi)) +
                          n * cosTheta).normalized();
            Vector3f incident = -wo.normalized();
            Vector3f reflected = reflect(incident, h).normalized();
            if (Vector3f::dot(reflected, n) > 0.0f) {
                return reflected;
            }
        }
        return Vector3f::ZERO;
    }

protected:
    Vector3f diffuseColor;//kd
    Vector3f specularColor;//ks
    Vector3f emissionColor;
    Image *texture;
    Image *normalMap;
    float shininess;//s
    float ior;
    float roughness;
    float dispersion;
    MaterialType type;

private:
    static Vector3f sampleImage(const Image *image, const Vector2f &uv) {
        if (image == nullptr) {
            return Vector3f(1, 1, 1);
        }
        float u = uv.x() - std::floor(uv.x());
        float v = uv.y() - std::floor(uv.y());
        int x = std::max(0, std::min(image->Width() - 1, int(u * image->Width())));
        int y = std::max(0, std::min(image->Height() - 1, int((1.0f - v) * image->Height())));
        return image->GetPixel(x, y);
    }
};


#endif // MATERIAL_H
