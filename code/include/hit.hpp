#ifndef HIT_H
#define HIT_H

#include <vecmath.h>
#include "Vector2f.h"
#include "ray.hpp"

class Material;

class Hit {
public:

    // constructors
    Hit() {
        material = nullptr;
        t = 1e38;
        texCoord = Vector2f::ZERO;
        hasTexCoord = false;
    }

    Hit(float _t, Material *m, const Vector3f &n) {
        t = _t;
        material = m;
        normal = n;
        texCoord = Vector2f::ZERO;
        hasTexCoord = false;
    }

    Hit(const Hit &h) {
        t = h.t;
        material = h.material;
        normal = h.normal;
        texCoord = h.texCoord;
        hasTexCoord = h.hasTexCoord;
    }

    // destructor
    ~Hit() = default;

    float getT() const {
        return t;
    }

    Material *getMaterial() const {
        return material;
    }

    const Vector3f &getNormal() const {
        return normal;
    }

    const Vector2f &getTexCoord() const {
        return texCoord;
    }

    bool getHasTexCoord() const {
        return hasTexCoord;
    }

    void set(float _t, Material *m, const Vector3f &n) {
        t = _t;
        material = m;
        normal = n;
    }

    void set(float _t, Material *m, const Vector3f &n, const Vector2f &uv) {
        t = _t;
        material = m;
        normal = n;
        texCoord = uv;
        hasTexCoord = true;
    }

private:
    float t;
    Material *material;
    Vector3f normal;
    Vector2f texCoord;
    bool hasTexCoord;

};

inline std::ostream &operator<<(std::ostream &os, const Hit &h) {
    os << "Hit <" << h.getT() << ", " << h.getNormal() << ">";
    return os;
}

#endif // HIT_H
