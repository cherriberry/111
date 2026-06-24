#ifndef GROUP_H
#define GROUP_H


#include "object3d.hpp"
#include "ray.hpp"
#include "hit.hpp"
#include <iostream>
#include <vector>


// TODO: Implement Group - add data structure to store a list of Object*
class Group : public Object3D {

public:

    Group() {

    }

    explicit Group (int num_objects) {
        objects.resize(num_objects, nullptr);

    }

    ~Group() override {

    }

    bool intersect(const Ray &r, Hit &h, float tmin) override {
        bool isIntersected = false;
        for (Object3D *obj : objects) {
            if (obj != nullptr) {
                isIntersected |= obj->intersect(r, h, tmin);
            }
        }
        return isIntersected;
    }

    void addObject(int index, Object3D *obj) {
        if (index < 0) {
            std::cerr << "Error: Index out of bounds in addObject" << std::endl;
            return;
        }
        if (index >= objects.size()) {
            objects.resize(index + 1, nullptr);
        }
        objects[index] = obj;
    }

    int getGroupSize() {
        return static_cast<int>(objects.size());
    }

    const std::vector<Object3D *> &getObjects() const {
        return objects;
    }

    void collectEmitters(std::vector<Object3D *> &emitters) const {
        for (Object3D *obj : objects) {
            if (obj == nullptr) {
                continue;
            }
            Group *group = dynamic_cast<Group *>(obj);
            if (group != nullptr) {
                group->collectEmitters(emitters);
            } else if (obj->isEmitter() && obj->area() > 0.0f) {
                emitters.push_back(obj);
            }
        }
    }

private:
    std::vector <Object3D*> objects;
};

#endif
	
