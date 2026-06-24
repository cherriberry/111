#ifndef RECTANGLE_LIGHT_H
#define RECTANGLE_LIGHT_H

#include "object3d.hpp"
#include <algorithm>
#include <cmath>

// Originality note: independently implemented rectangular area light geometry and sampling.
class RectangleLight : public Object3D {
public:
    RectangleLight(const Vector3f &center, const Vector3f &u, const Vector3f &v, Material *m, bool visible = true)
            : Object3D(m), center(center), edgeU(u), edgeV(v), normal(0, 1, 0), rectArea(0.0f),
              sampleMinU(-0.5f), sampleMaxU(0.5f), sampleMinV(-0.5f), sampleMaxV(0.5f),
              sampleArea(0.0f), visible(visible) {
        Vector3f cross = Vector3f::cross(edgeU, edgeV);
        rectArea = cross.length();
        normal = rectArea > 1e-8f ? cross / rectArea : Vector3f(0, 1, 0);
        sampleArea = rectArea;
    }

    void setSampleBounds(float minU, float maxU, float minV, float maxV) {
        sampleMinU = std::max(-0.5f, std::min(0.5f, minU));
        sampleMaxU = std::max(-0.5f, std::min(0.5f, maxU));
        sampleMinV = std::max(-0.5f, std::min(0.5f, minV));
        sampleMaxV = std::max(-0.5f, std::min(0.5f, maxV));
        if (sampleMinU > sampleMaxU) {
            std::swap(sampleMinU, sampleMaxU);
        }
        if (sampleMinV > sampleMaxV) {
            std::swap(sampleMinV, sampleMaxV);
        }
        float uRange = std::max(0.0f, sampleMaxU - sampleMinU);
        float vRange = std::max(0.0f, sampleMaxV - sampleMinV);
        sampleArea = rectArea * uRange * vRange;
        if (sampleArea <= 1e-8f) {
            sampleMinU = -0.5f;
            sampleMaxU = 0.5f;
            sampleMinV = -0.5f;
            sampleMaxV = 0.5f;
            sampleArea = rectArea;
        }
    }

    bool intersect(const Ray &r, Hit &h, float tmin) override {
        if (!visible) {
            return false;
        }
        float denom = Vector3f::dot(normal, r.getDirection());
        if (std::fabs(denom) < 1e-6f) {
            return false;
        }
        float t = Vector3f::dot(center - r.getOrigin(), normal) / denom;
        if (t < tmin || t > h.getT()) {
            return false;
        }

        Vector3f p = r.pointAtParameter(t) - center;
        float uu = Vector3f::dot(edgeU, edgeU);
        float vv = Vector3f::dot(edgeV, edgeV);
        if (uu < 1e-8f || vv < 1e-8f) {
            return false;
        }
        float a = Vector3f::dot(p, edgeU) / uu;
        float b = Vector3f::dot(p, edgeV) / vv;
        if (std::fabs(a) > 0.5f || std::fabs(b) > 0.5f) {
            return false;
        }

        Vector3f n = denom < 0.0f ? normal : -normal;
        h.set(t, material, n);
        return true;
    }

    float area() const override {
        return rectArea;
    }

    const Vector3f &getCenter() const { return center; }
    const Vector3f &getEdgeU() const { return edgeU; }
    const Vector3f &getEdgeV() const { return edgeV; }
    const Vector3f &getNormal() const { return normal; }
    float getSampleMinU() const { return sampleMinU; }
    float getSampleMaxU() const { return sampleMaxU; }
    float getSampleMinV() const { return sampleMinV; }
    float getSampleMaxV() const { return sampleMaxV; }
    float getSampleArea() const { return sampleArea; }
    bool isVisible() const { return visible; }

    SurfaceSample sampleSurface(std::mt19937 &rng) const override {
        SurfaceSample sample;
        if (sampleArea <= 0.0f || material == nullptr) {
            return sample;
        }
        std::uniform_real_distribution<float> dist(0.0f, 1.0f);
        float a = sampleMinU + (sampleMaxU - sampleMinU) * dist(rng);
        float b = sampleMinV + (sampleMaxV - sampleMinV) * dist(rng);
        sample.position = center + edgeU * a + edgeV * b;
        sample.normal = normal;
        sample.material = material;
        sample.pdfArea = 1.0f / sampleArea;
        sample.valid = true;
        return sample;
    }

private:
    Vector3f center;
    Vector3f edgeU;
    Vector3f edgeV;
    Vector3f normal;
    float rectArea;
    float sampleMinU;
    float sampleMaxU;
    float sampleMinV;
    float sampleMaxV;
    float sampleArea;
    bool visible;
};

#endif
