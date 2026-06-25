#ifndef MESH_H
#define MESH_H

#include <algorithm>
#include <vector>
#include <string>
#include <unordered_map>
#include "object3d.hpp"
#include "triangle.hpp"
#include "Vector2f.h"
#include "Vector3f.h"


class Mesh : public Object3D {

public:
    static bool useBVH;
    static bool useVertexNormals;
    static bool useTexCoords;

    Mesh(const char *filename, Material *m);
    Mesh(const char *filename, Material *m, const std::vector<std::string> &skipObjects,
         const std::vector<std::string> &skipMaterials, bool generateMissingVertexNormals = false,
         bool ignoreMaterials = false);
    ~Mesh() override;

    struct TriangleIndex {
        TriangleIndex() {
            x[0] = 0; x[1] = 0; x[2] = 0;
            tex[0] = tex[1] = tex[2] = -1;
            normal[0] = normal[1] = normal[2] = -1;
            material = -1;
        }
        int &operator[](const int i) { return x[i]; }
        const int &operator[](const int i) const { return x[i]; }
        // By Computer Graphics convention, counterclockwise winding is front face
        int x[3]{};
        int tex[3]{};
        int normal[3]{};
        int material;
    };

    std::vector<Vector3f> v;
    std::vector<TriangleIndex> t;
    std::vector<Vector3f> n;
    std::vector<Vector2f> vt;
    std::vector<Vector3f> vn;
    bool intersect(const Ray &r, Hit &h, float tmin) override;

    const std::vector<Material *> &getMeshMaterials() const {
        return meshMaterials;
    }

private:
    struct Bounds {
        Vector3f mn;
        Vector3f mx;

        Bounds() : mn(1e30f, 1e30f, 1e30f), mx(-1e30f, -1e30f, -1e30f) {}
        void expand(const Vector3f &p) {
            mn[0] = std::min(mn[0], p[0]);
            mn[1] = std::min(mn[1], p[1]);
            mn[2] = std::min(mn[2], p[2]);
            mx[0] = std::max(mx[0], p[0]);
            mx[1] = std::max(mx[1], p[1]);
            mx[2] = std::max(mx[2], p[2]);
        }
        void expand(const Bounds &b) {
            expand(b.mn);
            expand(b.mx);
        }
    };

    struct BVHNode {
        Bounds bounds;
        int left;
        int right;
        int start;
        int count;
        BVHNode() : left(-1), right(-1), start(0), count(0) {}
        bool leaf() const { return left < 0 && right < 0; }
    };

    // Normal can be used for light estimation
    void computeNormal();
    void generateVertexNormals();
    void buildBVH();
    int buildBVHRecursive(int start, int end);
    bool intersectNode(int nodeId, const Ray &r, Hit &h, float tmin) const;
    bool intersectBounds(const Bounds &b, const Ray &r, float tmin, float tmax) const;
    Triangle makeTriangle(int triId) const;
    Bounds triangleBounds(int triId) const;
    Vector3f triangleCentroid(int triId) const;
    int materialIndexForName(const std::string &name);
    void loadMaterialLibrary(const std::string &objFilename, const std::string &mtlFilename);

    std::vector<int> triOrder;
    std::vector<BVHNode> bvhNodes;
    std::vector<Material *> meshMaterials;
    std::unordered_map<std::string, int> materialNameToIndex;
    std::vector<std::string> skipObjectNames;
    std::vector<std::string> skipMaterialNames;
};

#endif
