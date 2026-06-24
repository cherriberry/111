#ifndef SPHERE_H
#define SPHERE_H

#include "object3d.hpp"
#include <vecmath.h>
#include <cmath>

// TODO: Implement functions and add more fields as necessary

class Sphere : public Object3D {
public:
    Sphere() {
        // unit ball at the center
        center = Vector3f::ZERO;
        radius = 1.0f;
    }

    Sphere(const Vector3f &center, float radius, Material *material) : Object3D(material) {
        // 
        this->center = center;
        this->radius = radius;
        this->material = material;
    }

    ~Sphere() override = default;

    const Vector3f &getCenter() const {
        return center;
    }

    float getRadius() const {
        return radius;
    }

    bool intersect(const Ray &r, Hit &h, float tmin) override {
        Vector3f dir = r.getDirection();
        float dir_len = dir.length();
        if (dir_len < 1e-8f) {
            return false;
        }
        Vector3f dir_unit = dir / dir_len;

        Vector3f l = center - r.getOrigin();
        float t_poly = Vector3f::dot(l, dir_unit);
        bool is_origin_outside = Vector3f::dot(l, l) > radius * radius;
        if (t_poly < 0 && is_origin_outside)
            return false;
        
        float center_to_ray_dist = sqrt(Vector3f::dot(l, l) - t_poly * t_poly);
        if (center_to_ray_dist > radius)
            return false;
        
        float t_to_sphere = sqrt(radius * radius - center_to_ray_dist * center_to_ray_dist);
        if (is_origin_outside) {
            float t = (t_poly - t_to_sphere) / dir_len;
            if (t < tmin || t > h.getT())
                return false;
            Vector3f n = (r.pointAtParameter(t) - center).normalized();
            h.set(t, material, n, sphereUV(n));
        } else {
            float t = (t_poly + t_to_sphere) / dir_len;
            if (t < tmin || t > h.getT())
                return false;
            Vector3f n = (r.pointAtParameter(t) - center).normalized();
            h.set(t, material, n, sphereUV(n));
        }
        return true;
    }

protected:
    Vector2f sphereUV(const Vector3f &n) const {
        float u = 0.5f + std::atan2(n.z(), n.x()) / (2.0f * float(M_PI));
        float v = 0.5f - std::asin(n.y()) / float(M_PI);
        return Vector2f(u, v);
    }

    Vector3f center;
    float radius;
    Material *material;
};


#endif
