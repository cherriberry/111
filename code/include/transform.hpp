#ifndef TRANSFORM_H
#define TRANSFORM_H

#include <vecmath.h>
#include "object3d.hpp"

// transforms a 3D point using a matrix, returning a 3D point
static Vector3f transformPoint(const Matrix4f &mat, const Vector3f &point) {
    return (mat * Vector4f(point, 1)).xyz();
}

// transform a 3D direction using a matrix, returning a direction
static Vector3f transformDirection(const Matrix4f &mat, const Vector3f &dir) {
    return (mat * Vector4f(dir, 0)).xyz();
}

class Transform : public Object3D {
public:
    Transform() {}

    Transform(const Matrix4f &m, Object3D *obj) : o(obj) {
        transform = m.inverse();
    }

    ~Transform() {
    }

    Object3D *getObject() const {
        return o;
    }

    Matrix4f getObjectToWorld() const {
        return transform.inverse();
    }

    virtual bool intersect(const Ray &r, Hit &h, float tmin) {
        Vector3f trSource = transformPoint(transform, r.getOrigin());
        Vector3f trDirection = transformDirection(transform, r.getDirection());
        Ray tr(trSource, trDirection);
        Hit localHit;
        bool inter = o->intersect(tr, localHit, tmin);
        if (inter) {
            Vector3f localPoint = tr.pointAtParameter(localHit.getT());
            Vector3f worldPoint = transformPoint(transform.inverse(), localPoint);
            float worldT = Vector3f::dot(worldPoint - r.getOrigin(), r.getDirection()) /
                           std::max(1e-8f, r.getDirection().squaredLength());
            if (worldT < tmin || worldT > h.getT()) {
                return false;
            }
            Vector3f worldNormal = transformDirection(transform.transposed(), localHit.getNormal()).normalized();
            if (localHit.getHasTexCoord()) {
                h.set(worldT, localHit.getMaterial(), worldNormal, localHit.getTexCoord());
            } else {
                h.set(worldT, localHit.getMaterial(), worldNormal);
            }
        }
        return inter;
    }

protected:
    Object3D *o; //un-transformed object
    Matrix4f transform;
};

#endif //TRANSFORM_H
