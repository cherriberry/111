#ifndef DROPLET_H
#define DROPLET_H

#include "object3d.hpp"
#include <algorithm>
#include <cmath>
#include <vector>

// Originality note: independently implemented surface-of-revolution water drop.
class Droplet : public Object3D {
public:
    Droplet(const Vector3f &center, float radius, float stretch, Material *material, int preset = 0,
            float thickness = 0.0f)
            : Droplet(center, radius, stretch, material, preset, defaultProfile(preset), thickness) {}

    Droplet(const Vector3f &center, float radius, float stretch, Material *material, int preset,
            const std::vector<Vector2f> &profile, float thickness = 0.0f)
            : Object3D(material), center(center), radius(radius), stretch(stretch), preset(preset),
              profile(profile.empty() ? defaultProfile(preset) : profile),
              thickness(std::max(0.0f, thickness)) {}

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

    float getThickness() const {
        return thickness;
    }

    bool intersect(const Ray &r, Hit &h, float tmin) override {
        if (thickness > 0.0f) {
            return intersectShell(r, h, tmin);
        }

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

    bool surfaceRadius(float y, float offset, float *surfaceR, float *drdy = nullptr) const {
        float slope = 0.0f;
        float outerR = localRadius(y, &slope);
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

    float surfaceField(const Vector3f &p, float offset) const {
        float targetR = 0.0f;
        if (!surfaceRadius(p.y(), offset, &targetR)) {
            return 1.0f;
        }
        float r = std::sqrt(p.x() * p.x() + p.z() * p.z());
        return r - targetR;
    }

    Vector3f surfaceGradient(const Vector3f &p, float offset, float normalSign) const {
        float drdy = 0.0f;
        surfaceRadius(p.y(), offset, nullptr, &drdy);
        float r = std::sqrt(p.x() * p.x() + p.z() * p.z());
        Vector3f g = r < 1e-6f ? Vector3f(0, -drdy, 0)
                                : Vector3f(p.x() / r, -drdy, p.z() / r);
        return g * normalSign;
    }

    bool intersectProfileSurface(const Vector3f &o, const Vector3f &d, float offset, float normalSign,
                                 float tmin, float maxT, float &bestT, Vector3f &bestNormal) const {
        bool hit = false;
        float prevT = tmin;
        float prevF = surfaceField(o + d * prevT, offset);
        const int steps = 240;
        for (int i = 1; i <= steps; ++i) {
            float t1 = i * maxT / float(steps);
            float f1 = surfaceField(o + d * t1, offset);
            if (prevF * f1 <= 0.0f) {
                float a = prevT;
                float b = t1;
                float fa = prevF;
                for (int it = 0; it < 24; ++it) {
                    float m = 0.5f * (a + b);
                    float fm = surfaceField(o + d * m, offset);
                    if (fa * fm <= 0.0f) {
                        b = m;
                    } else {
                        a = m;
                        fa = fm;
                    }
                }
                float t = 0.5f * (a + b);
                Vector3f p = o + d * t;
                float yMin;
                float yMax;
                profileYBounds(yMin, yMax);
                if (t > tmin && t < bestT && p.y() >= yMin - 1e-4f && p.y() <= yMax + 1e-4f) {
                    bestT = t;
                    bestNormal = surfaceGradient(p, offset, normalSign).normalized();
                    hit = true;
                }
            }
            prevT = t1;
            prevF = f1;
        }
        return hit;
    }

    bool intersectCap(const Vector3f &o, const Vector3f &d, float y, const Vector3f &normal,
                      float tmin, float &bestT, Vector3f &bestNormal) const {
        if (std::fabs(d.y()) < 1e-6f) {
            return false;
        }
        float t = (y - o.y()) / d.y();
        if (t <= tmin || t >= bestT) {
            return false;
        }
        Vector3f p = o + d * t;
        float outerR = 0.0f;
        if (!surfaceRadius(y, 0.0f, &outerR)) {
            return false;
        }
        float innerR = 0.0f;
        bool hasInner = surfaceRadius(y, thickness, &innerR);
        float rr = std::sqrt(p.x() * p.x() + p.z() * p.z());
        if (rr > outerR + 1e-4f || (hasInner && rr < innerR - 1e-4f)) {
            return false;
        }
        bestT = t;
        bestNormal = normal;
        return true;
    }

    bool intersectShell(const Ray &r, Hit &h, float tmin) const {
        Vector3f o = r.getOrigin() - center;
        Vector3f d = r.getDirection();
        d.normalize();

        float bestT = h.getT();
        Vector3f bestNormal;
        float bound = 1.25f * (radius + thickness) * std::max(1.0f, stretch);
        float maxT = std::min(h.getT(), o.length() + bound);
        bool hit = false;

        hit |= intersectProfileSurface(o, d, 0.0f, 1.0f, tmin, maxT, bestT, bestNormal);
        hit |= intersectProfileSurface(o, d, thickness, -1.0f, tmin, maxT, bestT, bestNormal);

        float yMin;
        float yMax;
        profileYBounds(yMin, yMax);
        hit |= intersectCap(o, d, yMax, Vector3f(0, 1, 0), tmin, bestT, bestNormal);
        hit |= intersectCap(o, d, yMin, Vector3f(0, -1, 0), tmin, bestT, bestNormal);

        if (hit) {
            h.set(bestT, material, bestNormal.normalized(), dropletUV(o + d * bestT));
        }
        return hit;
    }

    void profileYBounds(float &yMin, float &yMax) const {
        yMin = profile.empty() ? -1.0f : profile.front().x();
        yMax = yMin;
        for (const Vector2f &p : profile) {
            yMin = std::min(yMin, p.x());
            yMax = std::max(yMax, p.x());
        }
        yMin *= radius * stretch;
        yMax *= radius * stretch;
    }

    float field(const Vector3f &p) const {
        if (thickness > 0.0f) {
            return shellField(p);
        }
        float targetR = localRadius(p.y());
        if (targetR < 0.0f) {
            return 1.0f;
        }
        float r = std::sqrt(p.x() * p.x() + p.z() * p.z());
        return r - targetR;
    }

    float shellField(const Vector3f &p) const {
        float yMin;
        float yMax;
        profileYBounds(yMin, yMax);
        float y = std::max(yMin, std::min(yMax, p.y()));
        float targetR = localRadius(y);
        if (targetR < 0.0f) {
            return 1.0f;
        }
        float innerR = std::max(0.0f, targetR - thickness);
        float r = std::sqrt(p.x() * p.x() + p.z() * p.z());
        float outsideOuter = r - targetR;
        float insideInner = innerR - r;
        float below = yMin - p.y();
        float above = p.y() - yMax;
        return std::max(std::max(outsideOuter, insideInner), std::max(below, above));
    }

    Vector3f gradient(const Vector3f &p) const {
        if (thickness > 0.0f) {
            return shellGradient(p);
        }
        float drdy = 0.0f;
        localRadius(p.y(), &drdy);
        float r = std::sqrt(p.x() * p.x() + p.z() * p.z());
        if (r < 1e-6f) {
            return Vector3f(0, -drdy, 0);
        }
        return Vector3f(p.x() / r, -drdy, p.z() / r);
    }

    Vector3f shellGradient(const Vector3f &p) const {
        float yMin;
        float yMax;
        profileYBounds(yMin, yMax);
        float y = std::max(yMin, std::min(yMax, p.y()));
        float drdy = 0.0f;
        float targetR = localRadius(y, &drdy);
        float innerR = std::max(0.0f, targetR - thickness);
        float innerDrdy = targetR > thickness ? drdy : 0.0f;
        float r = std::sqrt(p.x() * p.x() + p.z() * p.z());

        float outsideOuter = r - targetR;
        float insideInner = innerR - r;
        float below = yMin - p.y();
        float above = p.y() - yMax;
        float boundary = std::max(std::max(outsideOuter, insideInner), std::max(below, above));

        if (above >= boundary - 1e-5f && above >= outsideOuter && above >= insideInner) {
            return Vector3f(0, 1, 0);
        }
        if (below >= boundary - 1e-5f && below >= outsideOuter && below >= insideInner) {
            return Vector3f(0, -1, 0);
        }
        if (r < 1e-6f) {
            return Vector3f(0, insideInner >= outsideOuter ? innerDrdy : -drdy, 0);
        }
        if (insideInner >= outsideOuter) {
            return Vector3f(-p.x() / r, innerDrdy, -p.z() / r);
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
    float thickness;
};

#endif
