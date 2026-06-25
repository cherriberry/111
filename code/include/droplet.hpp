#ifndef DROPLET_H
#define DROPLET_H

#include "object3d.hpp"
#include <algorithm>
#include <cmath>
#include <vector>

// Originality note: independently implemented surface-of-revolution water drop.
class Droplet : public Object3D {
public:
    Droplet(const Vector3f &center, float radius, float stretch, Material *material, int preset = 0)
            : Droplet(center, radius, stretch, material, preset, defaultProfile(preset)) {}

    Droplet(const Vector3f &center, float radius, float stretch, Material *material, int preset,
            const std::vector<Vector2f> &profile)
            : Object3D(material), center(center), radius(radius), stretch(stretch), preset(preset),
              profile(profile.empty() ? defaultProfile(preset) : profile) {}

    const Vector3f &getCenter() const {
        return center;
    }

    float getRadius() const {
        return radius;
    }

    float getStretch() const {
        return stretch;
    }

    int getPreset() const {
        return preset;
    }

    const std::vector<Vector2f> &getProfile() const {
        return profile;
    }

    bool intersect(const Ray &r, Hit &h, float tmin) override {
        Vector3f o = r.getOrigin() - center;
        Vector3f d = r.getDirection();
        d.normalize();

        float bestT = h.getT();
        bool hit = false;
        Vector3f bestNormal;
        float bound = 1.25f * radius * std::max(1.0f, stretch);
        float maxT = std::min(h.getT(), o.length() + bound);
        float prevT = tmin;
        float prevF = field(o + d * prevT);
        const int steps = 96;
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
    static std::vector<Vector2f> defaultProfile(int preset) {
        std::vector<Vector2f> p;
        if (preset == 1) {
            // Piecewise cubic Bezier profile: (normalized y, normalized radius).
            // Segments share endpoints and are revolved around the y axis.
            p.push_back(Vector2f(-1.00f, 0.18f));
            p.push_back(Vector2f(-0.86f, 0.08f));
            p.push_back(Vector2f(-0.64f, 0.08f));
            p.push_back(Vector2f(-0.46f, 0.20f));
            p.push_back(Vector2f(-0.22f, 0.52f));
            p.push_back(Vector2f(0.30f, 0.78f));
            p.push_back(Vector2f(1.00f, 0.58f));
        } else {
            p.push_back(Vector2f(-0.98f, 0.12f));
            p.push_back(Vector2f(-0.86f, 0.52f));
            p.push_back(Vector2f(-0.54f, 0.88f));
            p.push_back(Vector2f(-0.12f, 0.78f));
            p.push_back(Vector2f(0.24f, 0.66f));
            p.push_back(Vector2f(0.78f, 0.24f));
            p.push_back(Vector2f(1.00f, 0.02f));
        }
        return p;
    }

    bool usesBezierProfile() const {
        return profile.size() >= 4 && ((profile.size() - 1) % 3 == 0);
    }

    static Vector2f bezierPoint(const Vector2f &p0, const Vector2f &p1,
                                const Vector2f &p2, const Vector2f &p3, float t) {
        float u = 1.0f - t;
        return p0 * (u * u * u) + p1 * (3.0f * u * u * t) +
               p2 * (3.0f * u * t * t) + p3 * (t * t * t);
    }

    static Vector2f bezierDerivative(const Vector2f &p0, const Vector2f &p1,
                                     const Vector2f &p2, const Vector2f &p3, float t) {
        float u = 1.0f - t;
        return (p1 - p0) * (3.0f * u * u) +
               (p2 - p1) * (6.0f * u * t) +
               (p3 - p2) * (3.0f * t * t);
    }

    float bezierRadius(float yy, float *drdy) const {
        for (size_t i = 0; i + 3 < profile.size(); i += 3) {
            const Vector2f &p0 = profile[i];
            const Vector2f &p1 = profile[i + 1];
            const Vector2f &p2 = profile[i + 2];
            const Vector2f &p3 = profile[i + 3];
            float minY = std::min(p0.x(), p3.x()) - 1e-5f;
            float maxY = std::max(p0.x(), p3.x()) + 1e-5f;
            if (yy < minY || yy > maxY) {
                continue;
            }
            float lo = 0.0f;
            float hi = 1.0f;
            bool increasing = p3.x() >= p0.x();
            for (int it = 0; it < 24; ++it) {
                float mid = 0.5f * (lo + hi);
                float y = bezierPoint(p0, p1, p2, p3, mid).x();
                if ((y < yy) == increasing) {
                    lo = mid;
                } else {
                    hi = mid;
                }
            }
            float t = 0.5f * (lo + hi);
            Vector2f point = bezierPoint(p0, p1, p2, p3, t);
            Vector2f deriv = bezierDerivative(p0, p1, p2, p3, t);
            if (drdy != nullptr) {
                *drdy = std::fabs(deriv.x()) > 1e-6f ? (deriv.y() / deriv.x()) / stretch : 0.0f;
            }
            return radius * std::max(0.0f, point.y());
        }
        if (drdy != nullptr) {
            *drdy = 0.0f;
        }
        return -1.0f;
    }

    float localRadius(float y, float *drdy = nullptr) const {
        float yy = y / (radius * stretch);
        if (usesBezierProfile()) {
            return bezierRadius(yy, drdy);
        }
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
    int preset;
    std::vector<Vector2f> profile;
};

#endif
