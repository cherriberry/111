#ifndef OBJECT3D_H
#define OBJECT3D_H

#include "ray.hpp"
#include "hit.hpp"
#include "material.hpp"
#include <random>

struct SurfaceSample {
    Vector3f position;
    Vector3f normal;
    Material *material;
    float pdfArea;
    bool valid;

    SurfaceSample() : position(Vector3f::ZERO), normal(Vector3f::ZERO), material(nullptr), pdfArea(0), valid(false) {}
};

// Base class for all 3d entities.
class Object3D {
public:
    Object3D() : material(nullptr) {}

    virtual ~Object3D() = default;

    explicit Object3D(Material *material) {
        this->material = material;
    }

    // Intersect Ray with this object. If hit, store information in hit structure.
    virtual bool intersect(const Ray &r, Hit &h, float tmin) = 0;

    virtual bool isEmitter() const {
        return material != nullptr && material->isEmissive();
    }

    virtual float area() const {
        return 0.0f;
    }

    virtual SurfaceSample sampleSurface(std::mt19937 &) const {
        return SurfaceSample();
    }

    Material *getMaterialPtr() const {
        return material;
    }
protected:

    Material *material;
};

#endif

