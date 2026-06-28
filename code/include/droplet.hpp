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
        float prevF = 0.0f;
        bool prevValid = fieldValue(o + d * prevT, prevF);
        const int steps = 96;
        for (int i = 1; i <= steps; ++i) {
            float t1 = i * maxT / float(steps);
            float f1 = 0.0f;
            bool f1Valid = fieldValue(o + d * t1, f1);
            if (!prevValid || !f1Valid || prevF * f1 > 0.0f) {
                prevT = t1;
                prevF = f1;
                prevValid = f1Valid;
                continue;
            }
            float t = refineFieldRoot(o, d, prevT, t1, prevF, f1);
            if (t > tmin && t < bestT) {
                Vector3f p = o + d * t;
                bestT = t;
                bestNormal = gradient(p).normalized();
                hit = true;
            }
            prevT = t1;
            prevF = f1;
            prevValid = f1Valid;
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

    static int solveUnitCubic(float a, float b, float c, float d, float roots[3]) {
        const float eps = 1e-7f;
        int count = 0;
        if (std::fabs(a) < eps) {
            if (std::fabs(b) < eps) {
                if (std::fabs(c) < eps) {
                    return std::fabs(d) < eps ? 1 : 0;
                }
                roots[count++] = -d / c;
                return count;
            }
            float disc = c * c - 4.0f * b * d;
            if (disc < -eps) {
                return 0;
            }
            disc = std::max(0.0f, disc);
            float s = std::sqrt(disc);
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
            float s = std::sqrt(disc);
            roots[count++] = std::cbrt(-halfQ + s) + std::cbrt(-halfQ - s) - offset;
        } else if (disc >= -eps) {
            float u = std::cbrt(-halfQ);
            roots[count++] = 2.0f * u - offset;
            roots[count++] = -u - offset;
        } else {
            float r = 2.0f * std::sqrt(std::max(0.0f, -p / 3.0f));
            float arg = (3.0f * q / (2.0f * p)) * std::sqrt(std::max(0.0f, -3.0f / p));
            arg = std::max(-1.0f, std::min(1.0f, arg));
            float theta = std::acos(arg) / 3.0f;
            roots[count++] = r * std::cos(theta) - offset;
            roots[count++] = r * std::cos(theta - 2.0f * float(M_PI) / 3.0f) - offset;
            roots[count++] = r * std::cos(theta - 4.0f * float(M_PI) / 3.0f) - offset;
        }
        return count;
    }

    static bool solveBezierY(const Vector2f &p0, const Vector2f &p1,
                             const Vector2f &p2, const Vector2f &p3,
                             float yy, float &tOut) {
        float a = -p0.x() + 3.0f * p1.x() - 3.0f * p2.x() + p3.x();
        float b = 3.0f * p0.x() - 6.0f * p1.x() + 3.0f * p2.x();
        float c = -3.0f * p0.x() + 3.0f * p1.x();
        float d = p0.x() - yy;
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
            t = std::max(0.0f, std::min(1.0f, t));
            float err = std::fabs(bezierPoint(p0, p1, p2, p3, t).x() - yy);
            if (err < bestError) {
                bestError = err;
                bestT = t;
                found = true;
            }
        }
        if (!found || bestError > 1e-3f) {
            return false;
        }
        tOut = bestT;
        return true;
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
            float t = 0.0f;
            if (!solveBezierY(p0, p1, p2, p3, yy, t)) {
                continue;
            }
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

    bool surfaceFieldValue(const Vector3f &p, float offset, float &value) const {
        float targetR = 0.0f;
        if (!surfaceRadius(p.y(), offset, &targetR)) {
            value = 0.0f;
            return false;
        }
        float r = std::sqrt(p.x() * p.x() + p.z() * p.z());
        value = r - targetR;
        return true;
    }

    float surfaceField(const Vector3f &p, float offset) const {
        float value = 0.0f;
        return surfaceFieldValue(p, offset, value) ? value : 1.0f;
    }

    Vector3f surfaceGradient(const Vector3f &p, float offset, float normalSign) const {
        float drdy = 0.0f;
        surfaceRadius(p.y(), offset, nullptr, &drdy);
        float r = std::sqrt(p.x() * p.x() + p.z() * p.z());
        Vector3f g = r < 1e-6f ? Vector3f(0, -drdy, 0)
                                : Vector3f(p.x() / r, -drdy, p.z() / r);
        return g * normalSign;
    }

    bool fieldValueAndDerivative(const Vector3f &p, const Vector3f &d,
                                 float &value, float &dfdt) const {
        float drdy = 0.0f;
        float targetR = localRadius(p.y(), &drdy);
        if (targetR < 0.0f) {
            value = 0.0f;
            dfdt = 0.0f;
            return false;
        }
        float r = std::sqrt(p.x() * p.x() + p.z() * p.z());
        value = r - targetR;
        float radialDerivative = r > 1e-6f ? (p.x() * d.x() + p.z() * d.z()) / r : 0.0f;
        dfdt = radialDerivative - drdy * d.y();
        return true;
    }

    bool surfaceFieldValueAndDerivative(const Vector3f &p, const Vector3f &d, float offset,
                                        float &value, float &dfdt) const {
        float drdy = 0.0f;
        float targetR = 0.0f;
        if (!surfaceRadius(p.y(), offset, &targetR, &drdy)) {
            value = 0.0f;
            dfdt = 0.0f;
            return false;
        }
        float r = std::sqrt(p.x() * p.x() + p.z() * p.z());
        value = r - targetR;
        float radialDerivative = r > 1e-6f ? (p.x() * d.x() + p.z() * d.z()) / r : 0.0f;
        dfdt = radialDerivative - drdy * d.y();
        return true;
    }

    static float secantCandidate(float a, float b, float fa, float fb) {
        float denom = fb - fa;
        if (std::fabs(denom) < 1e-8f) {
            return a + 0.61803398875f * (b - a);
        }
        return a - fa * (b - a) / denom;
    }

    static float clampToOpenInterval(float t, float a, float b) {
        float lo = std::min(a, b);
        float hi = std::max(a, b);
        float eps = std::max(1e-6f, (hi - lo) * 1e-4f);
        if (t <= lo + eps || t >= hi - eps) {
            return lo + 0.61803398875f * (hi - lo);
        }
        return t;
    }

    float refineFieldRoot(const Vector3f &o, const Vector3f &d,
                          float a, float b, float fa, float fb) const {
        float t = clampToOpenInterval(secantCandidate(a, b, fa, fb), a, b);
        for (int it = 0; it < 8; ++it) {
            float f = 0.0f;
            float dfdt = 0.0f;
            bool valid = fieldValueAndDerivative(o + d * t, d, f, dfdt);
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
            if (std::fabs(f) < 1e-5f) {
                break;
            }
            float next = std::fabs(dfdt) > 1e-7f ? t - f / dfdt : secantCandidate(a, b, fa, fb);
            if (next <= std::min(a, b) || next >= std::max(a, b)) {
                next = secantCandidate(a, b, fa, fb);
            }
            t = clampToOpenInterval(next, a, b);
        }
        return t;
    }

    float refineSurfaceRoot(const Vector3f &o, const Vector3f &d, float offset,
                            float a, float b, float fa, float fb) const {
        float t = clampToOpenInterval(secantCandidate(a, b, fa, fb), a, b);
        for (int it = 0; it < 8; ++it) {
            float f = 0.0f;
            float dfdt = 0.0f;
            bool valid = surfaceFieldValueAndDerivative(o + d * t, d, offset, f, dfdt);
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
            if (std::fabs(f) < 1e-5f) {
                break;
            }
            float next = std::fabs(dfdt) > 1e-7f ? t - f / dfdt : secantCandidate(a, b, fa, fb);
            if (next <= std::min(a, b) || next >= std::max(a, b)) {
                next = secantCandidate(a, b, fa, fb);
            }
            t = clampToOpenInterval(next, a, b);
        }
        return t;
    }

    bool intersectProfileSurface(const Vector3f &o, const Vector3f &d, float offset, float normalSign,
                                 float tmin, float maxT, float &bestT, Vector3f &bestNormal) const {
        bool hit = false;
        float prevT = tmin;
        float prevF = 0.0f;
        bool prevValid = surfaceFieldValue(o + d * prevT, offset, prevF);
        const int steps = 240;
        for (int i = 1; i <= steps; ++i) {
            float t1 = i * maxT / float(steps);
            float f1 = 0.0f;
            bool f1Valid = surfaceFieldValue(o + d * t1, offset, f1);
            if (prevValid && f1Valid && prevF * f1 <= 0.0f) {
                float t = refineSurfaceRoot(o, d, offset, prevT, t1, prevF, f1);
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
            prevValid = f1Valid;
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
        float value = 0.0f;
        return fieldValue(p, value) ? value : 1.0f;
    }

    bool fieldValue(const Vector3f &p, float &value) const {
        float targetR = localRadius(p.y());
        if (targetR < 0.0f) {
            value = 0.0f;
            return false;
        }
        float r = std::sqrt(p.x() * p.x() + p.z() * p.z());
        value = r - targetR;
        return true;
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
