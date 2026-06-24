#ifndef DROPLET_H
#define DROPLET_H

#include "object3d.hpp"
#include <algorithm>
#include <cmath>
#include <vector>

// Originality note: independently implemented surface-of-revolution water drop.
class Droplet : public Object3D {
public:
    Droplet(const Vector3f &center, float radius, float stretch, Material *material)
            : Object3D(material), center(center), radius(radius), stretch(stretch) {
        // (y, r) profile in normalized coordinates, revolved around y axis.
        profile.push_back(Vector2f(-0.95f, 0.18f));
        profile.push_back(Vector2f(-0.78f, 0.58f));
        profile.push_back(Vector2f(-0.35f, 0.82f));
        profile.push_back(Vector2f(0.08f, 0.70f));
        profile.push_back(Vector2f(0.44f, 0.46f));
        profile.push_back(Vector2f(0.76f, 0.20f));
        profile.push_back(Vector2f(1.00f, 0.00f));
    }

    bool intersect(const Ray &r, Hit &h, float tmin) override {
        Vector3f o = r.getOrigin() - center;
        Vector3f d = r.getDirection();
        d.normalize();

        float bestT = h.getT();
        bool hit = false;
        Vector3f bestNormal;
        float maxT = 6.0f * radius * std::max(1.0f, stretch);
        float prevT = tmin;
        float prevF = field(o + d * prevT);
        const int steps = 72;
        for (int i = 1; i <= steps; ++i) {
            float t1 = i * maxT / float(steps);
            float f1 = field(o + d * t1);
            if (prevF * f1 > 0.0f) {
                prevT = t1;
                prevF = f1;
                continue;
            }
            float a = prevT;
            float b = t1;
            float fa = prevF;
            for (int it = 0; it < 18; ++it) {
                float m = 0.5f * (a + b);
                float fm = field(o + d * m);
                if (fa * fm <= 0.0f) {
                    b = m;
                } else {
                    a = m;
                    fa = fm;
                }
            }
            float t = 0.5f * (a + b);
            if (t > tmin && t < bestT) {
                Vector3f p = o + d * t;
                bestT = t;
                bestNormal = gradient(p).normalized();
                hit = true;
            }
            prevT = t1;
            prevF = f1;
        }

        if (hit) {
            h.set(bestT, material, bestNormal, dropletUV(o + d * bestT));
        }
        return hit;
    }

private:
    float localRadius(float y, float *drdy = nullptr) const {
        float yy = y / (radius * stretch);
        if (yy < profile.front().x() || yy > profile.back().x()) {
            if (drdy != nullptr) {
                *drdy = 0.0f;
            }
            return -1.0f;
        }
        for (size_t i = 0; i + 1 < profile.size(); ++i) {
            float y0 = profile[i].x();
            float y1 = profile[i + 1].x();
            if (yy >= y0 && yy <= y1) {
                float t = (yy - y0) / std::max(1e-6f, y1 - y0);
                float r0 = profile[i].y();
                float r1 = profile[i + 1].y();
                if (drdy != nullptr) {
                    *drdy = (r1 - r0) / std::max(1e-6f, y1 - y0) / stretch;
                }
                return radius * ((1.0f - t) * r0 + t * r1);
            }
        }
        return -1.0f;
    }

    float field(const Vector3f &p) const {
        float targetR = localRadius(p.y());
        if (targetR < 0.0f) {
            return 1.0f;
        }
        float r = std::sqrt(p.x() * p.x() + p.z() * p.z());
        return r - targetR;
    }

    Vector3f gradient(const Vector3f &p) const {
        float drdy = 0.0f;
        localRadius(p.y(), &drdy);
        float r = std::sqrt(p.x() * p.x() + p.z() * p.z());
        if (r < 1e-6f) {
            return Vector3f(0, -drdy, 0);
        }
        return Vector3f(p.x() / r, -drdy, p.z() / r);
    }

    Vector2f dropletUV(const Vector3f &p) const {
        Vector3f n = p.normalized();
        float u = 0.5f + std::atan2(n.z(), n.x()) / (2.0f * float(M_PI));
        float v = 0.5f - std::asin(std::max(-1.0f, std::min(1.0f, n.y()))) / float(M_PI);
        return Vector2f(u, v);
    }

    Vector3f center;
    float radius;
    float stretch;
    std::vector<Vector2f> profile;
};

#endif
