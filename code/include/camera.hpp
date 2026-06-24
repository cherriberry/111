#ifndef CAMERA_H
#define CAMERA_H

#include "ray.hpp"
#include <vecmath.h>
#include <float.h>
#include <cmath>
#include <random>


class Camera {
public:
    Camera(const Vector3f &center, const Vector3f &direction, const Vector3f &up, int imgW, int imgH) {
        this->center = center;
        this->direction = direction.normalized();
        this->horizontal = Vector3f::cross(this->direction, up).normalized();
        this->up = Vector3f::cross(this->horizontal, this->direction);
        this->width = imgW;
        this->height = imgH;
    }

    // Generate rays for each screen-space coordinate
    virtual Ray generateRay(const Vector2f &point) = 0;
    virtual Ray generateRay(const Vector2f &point, std::mt19937 &rng,
                            float apertureRadius, float focusDistance) {
        (void) rng;
        (void) apertureRadius;
        (void) focusDistance;
        return generateRay(point);
    }
    virtual ~Camera() = default;

    int getWidth() const { return width; }
    int getHeight() const { return height; }
    const Vector3f &getCenter() const { return center; }
    const Vector3f &getDirection() const { return direction; }
    const Vector3f &getUp() const { return up; }
    const Vector3f &getHorizontal() const { return horizontal; }

    virtual void setResolution(int imgW, int imgH) {
        width = imgW;
        height = imgH;
    }

protected:
    // Extrinsic parameters
    Vector3f center;
    Vector3f direction;
    Vector3f up;
    Vector3f horizontal;
    // Intrinsic parameters
    int width;
    int height;
};

// TODO: Implement Perspective camera
// You can add new functions or variables whenever needed.
class PerspectiveCamera : public Camera {
private:
    float angle_y, angle_x; // field of view in radian
    float fx, fy; // how much one pixel represents.
    //
public:
    PerspectiveCamera(const Vector3f &center, const Vector3f &direction,
            const Vector3f &up, int imgW, int imgH, float angle) : Camera(center, direction, up, imgW, imgH) {
        // angle is in radian.
        this->angle_y = angle;
        this->angle_x = angle * imgW / imgH;
    }

    float getAngleY() const {
        return angle_y;
    }

    
    void setResolution(int imgW, int imgH) override {
        Camera::setResolution(imgW, imgH);
        this->angle_x = angle_y * float(imgW) / float(imgH);
    }

    Ray generateRay(const Vector2f &point) override {
        fx = tan(angle_x / 2) * 2 / width;
        fy = tan(angle_y / 2) * 2 / height;
        Vector3f ray_dir = rayDirection(point);
        return Ray(center, ray_dir.normalized());
    }

    Ray generateRay(const Vector2f &point, std::mt19937 &rng,
                    float apertureRadius, float focusDistance) override {
        std::uniform_real_distribution<float> dist(0.0f, 1.0f);
        Vector3f ray_dir = rayDirection(point).normalized();
        if (apertureRadius <= 0.0f) {
            return Ray(center, ray_dir);
        }

        float r = apertureRadius * std::sqrt(dist(rng));
        float theta = 2.0f * float(M_PI) * dist(rng);
        Vector3f lensOffset = horizontal * (r * std::cos(theta)) + up * (r * std::sin(theta));
        Vector3f focusPoint = center + ray_dir * focusDistance;
        Vector3f origin = center + lensOffset;
        return Ray(origin, (focusPoint - origin).normalized());
    }

private:
    Vector3f rayDirection(const Vector2f &point) {
        fx = tan(angle_x / 2) * 2 / width;
        fy = tan(angle_y / 2) * 2 / height;
        return direction + horizontal * (point.x() - width / 2) * fx + up * (point.y() - height / 2) * fy;
    }
};
#endif //CAMERA_H
