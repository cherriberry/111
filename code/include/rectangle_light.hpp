#ifndef RECTANGLE_LIGHT_H
#define RECTANGLE_LIGHT_H

#include "object3d.hpp"
#include <algorithm>
#include <cmath>

// Originality note: independently implemented rectangular area light geometry and sampling.
class RectangleLight : public Object3D {
public:
    RectangleLight(const Vector3f &center, const Vector3f &u, const Vector3f &v, Material *m, bool visible = true)
            : Object3D(m), center(center), edgeU(u), edgeV(v), visible(visible) {
        Vector3f cross = Vector3f::cross(edgeU, edgeV);
        rectArea = cross.length();
        normal = rectArea > 1e-8f ? cross / rectArea : Vector3f(0, 1, 0);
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

    SurfaceSample sampleSurface(std::mt19937 &rng) const override {
        SurfaceSample sample;
        if (rectArea <= 0.0f || material == nullptr) {
            return sample;
        }
        std::uniform_real_distribution<float> dist(0.0f, 1.0f);
        float a = dist(rng) - 0.5f;
        float b = dist(rng) - 0.5f;
        sample.position = center + edgeU * a + edgeV * b;
        sample.normal = normal;
        sample.material = material;
        sample.pdfArea = 1.0f / rectArea;
        sample.valid = true;
        return sample;
    }

private:
    Vector3f center;
    Vector3f edgeU;
    Vector3f edgeV;
    Vector3f normal;
    float rectArea;
    bool visible;
};

#endif
