#include "mesh.hpp"

#include <algorithm>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <sstream>

namespace {
int fixIndex(int idx, int count) {
    if (idx > 0) {
        return idx - 1;
    }
    if (idx < 0) {
        return count + idx;
    }
    return -1;
}

void parseFaceVertex(const std::string &token, int &v, int &vt, int &vn, int vCount, int vtCount, int vnCount) {
    v = vt = vn = -1;
    std::stringstream ss(token);
    std::string part;
    int field = 0;
    while (std::getline(ss, part, '/')) {
        int value = part.empty() ? 0 : std::atoi(part.c_str());
        if (field == 0) {
            v = fixIndex(value, vCount);
        } else if (field == 1) {
            vt = fixIndex(value, vtCount);
        } else if (field == 2) {
            vn = fixIndex(value, vnCount);
        }
        ++field;
    }
}
}

bool Mesh::intersect(const Ray &r, Hit &h, float tmin) {
    if (!bvhNodes.empty()) {
        return intersectNode(0, r, h, tmin);
    }

    bool result = false;
    for (int triId = 0; triId < (int) t.size(); ++triId) {
        Triangle triangle = makeTriangle(triId);
        result |= triangle.intersect(r, h, tmin);
    }
    return result;
}

Mesh::Mesh(const char *filename, Material *material) : Object3D(material) {
    std::ifstream f(filename);
    if (!f.is_open()) {
        std::cout << "Cannot open " << filename << "\n";
        return;
    }

    std::string line;
    while (std::getline(f, line)) {
        if (line.empty() || line[0] == '#') {
            continue;
        }
        std::stringstream ss(line);
        std::string tok;
        ss >> tok;
        if (tok == "v") {
            Vector3f vec;
            ss >> vec[0] >> vec[1] >> vec[2];
            v.push_back(vec);
        } else if (tok == "vt") {
            Vector2f texcoord;
            ss >> texcoord[0] >> texcoord[1];
            vt.push_back(texcoord);
        } else if (tok == "vn") {
            Vector3f normal;
            ss >> normal[0] >> normal[1] >> normal[2];
            vn.push_back(normal.normalized());
        } else if (tok == "f") {
            std::vector<TriangleIndex> faceTris;
            std::vector<int> vs;
            std::vector<int> vts;
            std::vector<int> vns;
            std::string fv;
            while (ss >> fv) {
                int vi, ti, ni;
                parseFaceVertex(fv, vi, ti, ni, static_cast<int>(v.size()), static_cast<int>(vt.size()), static_cast<int>(vn.size()));
                vs.push_back(vi);
                vts.push_back(ti);
                vns.push_back(ni);
            }
            if (vs.size() < 3) {
                continue;
            }
            for (size_t i = 1; i + 1 < vs.size(); ++i) {
                TriangleIndex tri;
                int ids[3] = {0, static_cast<int>(i), static_cast<int>(i + 1)};
                for (int k = 0; k < 3; ++k) {
                    tri.x[k] = vs[ids[k]];
                    tri.tex[k] = vts[ids[k]];
                    tri.normal[k] = vns[ids[k]];
                }
                t.push_back(tri);
            }
        }
    }

    computeNormal();
    buildBVH();
}

void Mesh::computeNormal() {
    n.resize(t.size());
    for (int triId = 0; triId < (int) t.size(); ++triId) {
        TriangleIndex &triIndex = t[triId];
        Vector3f a = v[triIndex[1]] - v[triIndex[0]];
        Vector3f b = v[triIndex[2]] - v[triIndex[0]];
        Vector3f normal = Vector3f::cross(a, b);
        n[triId] = normal.squaredLength() > 1e-12f ? normal.normalized() : Vector3f(0, 1, 0);
    }
}

Triangle Mesh::makeTriangle(int triId) const {
    const TriangleIndex &triIndex = t[triId];
    Vector3f ns[3];
    Vector2f ts[3];
    bool hasNormals = true;
    bool hasTex = true;
    for (int i = 0; i < 3; ++i) {
        if (triIndex.normal[i] >= 0 && triIndex.normal[i] < static_cast<int>(vn.size())) {
            ns[i] = vn[triIndex.normal[i]];
        } else {
            ns[i] = n[triId];
            hasNormals = false;
        }
        if (triIndex.tex[i] >= 0 && triIndex.tex[i] < static_cast<int>(vt.size())) {
            ts[i] = vt[triIndex.tex[i]];
        } else {
            ts[i] = Vector2f::ZERO;
            hasTex = false;
        }
    }
    if (hasNormals || hasTex) {
        return Triangle(v[triIndex[0]], v[triIndex[1]], v[triIndex[2]],
                        ns[0], ns[1], ns[2], ts[0], ts[1], ts[2], material);
    }
    Triangle triangle(v[triIndex[0]], v[triIndex[1]], v[triIndex[2]], material);
    triangle.normal = n[triId];
    return triangle;
}

Mesh::Bounds Mesh::triangleBounds(int triId) const {
    Bounds b;
    const TriangleIndex &idx = t[triId];
    b.expand(v[idx.x[0]]);
    b.expand(v[idx.x[1]]);
    b.expand(v[idx.x[2]]);
    return b;
}

Vector3f Mesh::triangleCentroid(int triId) const {
    const TriangleIndex &idx = t[triId];
    return (v[idx.x[0]] + v[idx.x[1]] + v[idx.x[2]]) / 3.0f;
}

void Mesh::buildBVH() {
    triOrder.resize(t.size());
    for (int i = 0; i < static_cast<int>(t.size()); ++i) {
        triOrder[i] = i;
    }
    bvhNodes.clear();
    if (!triOrder.empty()) {
        buildBVHRecursive(0, static_cast<int>(triOrder.size()));
    }
}

int Mesh::buildBVHRecursive(int start, int end) {
    BVHNode node;
    for (int i = start; i < end; ++i) {
        node.bounds.expand(triangleBounds(triOrder[i]));
    }

    int nodeId = static_cast<int>(bvhNodes.size());
    bvhNodes.push_back(node);
    int count = end - start;
    if (count <= 4) {
        bvhNodes[nodeId].start = start;
        bvhNodes[nodeId].count = count;
        return nodeId;
    }

    Bounds centroidBounds;
    for (int i = start; i < end; ++i) {
        centroidBounds.expand(triangleCentroid(triOrder[i]));
    }
    Vector3f extent = centroidBounds.mx - centroidBounds.mn;
    int axis = 0;
    if (extent.y() > extent.x() && extent.y() > extent.z()) {
        axis = 1;
    } else if (extent.z() > extent.x()) {
        axis = 2;
    }
    int mid = (start + end) / 2;
    std::nth_element(triOrder.begin() + start, triOrder.begin() + mid, triOrder.begin() + end,
                     [this, axis](int a, int b) {
                         return triangleCentroid(a)[axis] < triangleCentroid(b)[axis];
                     });

    bvhNodes[nodeId].left = buildBVHRecursive(start, mid);
    bvhNodes[nodeId].right = buildBVHRecursive(mid, end);
    return nodeId;
}

bool Mesh::intersectBounds(const Bounds &b, const Ray &r, float tmin, float tmax) const {
    for (int axis = 0; axis < 3; ++axis) {
        float invD = 1.0f / r.getDirection()[axis];
        float t0 = (b.mn[axis] - r.getOrigin()[axis]) * invD;
        float t1 = (b.mx[axis] - r.getOrigin()[axis]) * invD;
        if (invD < 0.0f) {
            std::swap(t0, t1);
        }
        tmin = std::max(tmin, t0);
        tmax = std::min(tmax, t1);
        if (tmax <= tmin) {
            return false;
        }
    }
    return true;
}

bool Mesh::intersectNode(int nodeId, const Ray &r, Hit &h, float tmin) const {
    const BVHNode &node = bvhNodes[nodeId];
    if (!intersectBounds(node.bounds, r, tmin, h.getT())) {
        return false;
    }
    bool hit = false;
    if (node.leaf()) {
        for (int i = 0; i < node.count; ++i) {
            Triangle triangle = makeTriangle(triOrder[node.start + i]);
            hit |= triangle.intersect(r, h, tmin);
        }
        return hit;
    }
    hit |= intersectNode(node.left, r, h, tmin);
    hit |= intersectNode(node.right, r, h, tmin);
    return hit;
}
