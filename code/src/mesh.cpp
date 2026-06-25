#include "mesh.hpp"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iostream>
#include <sstream>

bool Mesh::useBVH = true;
bool Mesh::useVertexNormals = true;
bool Mesh::useTexCoords = true;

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

std::string directoryOf(const std::string &path) {
    size_t pos = path.find_last_of("/\\");
    if (pos == std::string::npos) {
        return "";
    }
    return path.substr(0, pos + 1);
}

std::string joinPath(const std::string &base, const std::string &path) {
    if (path.empty()) {
        return base;
    }
    if (!base.empty() || path[0] == '/' || (path.size() > 1 && path[1] == ':')) {
        if (path[0] == '/' || (path.size() > 1 && path[1] == ':')) {
            return path;
        }
        return base + path;
    }
    return path;
}

std::string normalizeTexturePath(std::string path) {
    std::replace(path.begin(), path.end(), '\\', '/');
    return path;
}

std::string lowerCopy(std::string text) {
    for (char &ch : text) {
        ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
    }
    return text;
}

bool hasSupportedImageExtension(const std::string &filename) {
    std::string lower = lowerCopy(filename);
    return lower.size() >= 4 &&
           (lower.substr(lower.size() - 4) == ".ppm" ||
            lower.substr(lower.size() - 4) == ".tga" ||
            lower.substr(lower.size() - 4) == ".png" ||
            lower.substr(lower.size() - 4) == ".jpg" ||
            (lower.size() >= 5 && lower.substr(lower.size() - 5) == ".jpeg"));
}

bool isLikelyMirror(const std::string &name, const Vector3f &ks, float ns) {
    std::string lower = lowerCopy(name);
    return lower.find("mirror") != std::string::npos ||
           lower.find("stainless") != std::string::npos ||
           (ks.x() > 0.75f && ks.y() > 0.75f && ks.z() > 0.75f && ns > 512.0f);
}

bool isLikelyGlossy(const Vector3f &ks) {
    return ks.squaredLength() > 0.02f;
}

bool containsName(const std::vector<std::string> &names, const std::string &name) {
    return std::find(names.begin(), names.end(), name) != names.end();
}
}

bool Mesh::intersect(const Ray &r, Hit &h, float tmin) {
    if (useBVH && !bvhNodes.empty()) {
        return intersectNode(0, r, h, tmin);
    }

    bool result = false;
    for (int triId = 0; triId < (int) t.size(); ++triId) {
        Triangle triangle = makeTriangle(triId);
        result |= triangle.intersect(r, h, tmin);
    }
    return result;
}

Mesh::Mesh(const char *filename, Material *material)
        : Mesh(filename, material, std::vector<std::string>(), std::vector<std::string>(), false, false) {}

Mesh::Mesh(const char *filename, Material *material, const std::vector<std::string> &skipObjects,
           const std::vector<std::string> &skipMaterials,
           bool generateMissingVertexNormals,
           bool ignoreMaterials) : Object3D(material),
                                   skipObjectNames(skipObjects),
                                   skipMaterialNames(skipMaterials) {
    if (material != nullptr) {
        materialNameToIndex["__default__"] = static_cast<int>(meshMaterials.size());
        meshMaterials.push_back(material);
    }
    std::ifstream f(filename);
    if (!f.is_open()) {
        std::cout << "Cannot open " << filename << "\n";
        return;
    }

    std::string line;
    int currentMaterial = materialNameToIndex.count("__default__") ? materialNameToIndex["__default__"] : -1;
    std::string currentMaterialName;
    bool skipCurrentObject = false;
    bool skipCurrentMaterial = false;
    while (std::getline(f, line)) {
        if (line.empty() || line[0] == '#') {
            continue;
        }
        std::stringstream ss(line);
        std::string tok;
        ss >> tok;
        if (tok == "mtllib") {
            std::string mtlFilename;
            ss >> mtlFilename;
            if (!ignoreMaterials && !mtlFilename.empty()) {
                loadMaterialLibrary(filename, mtlFilename);
            }
        } else if (tok == "usemtl") {
            std::string materialName;
            ss >> materialName;
            currentMaterialName = materialName;
            skipCurrentMaterial = containsName(skipMaterialNames, materialName);
            currentMaterial = ignoreMaterials
                              ? (materialNameToIndex.count("__default__") ? materialNameToIndex["__default__"] : -1)
                              : materialIndexForName(materialName);
        } else if (tok == "o" || tok == "g") {
            std::string objectName;
            std::getline(ss, objectName);
            if (!objectName.empty() && objectName[0] == ' ') {
                objectName.erase(0, objectName.find_first_not_of(' '));
            }
            skipCurrentObject = containsName(skipObjectNames, objectName);
        } else if (tok == "v") {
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
            if (skipCurrentObject || skipCurrentMaterial) {
                continue;
            }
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
                tri.material = currentMaterial;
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
    if (generateMissingVertexNormals && vn.empty()) {
        generateVertexNormals();
    }
    buildBVH();
}

Mesh::~Mesh() {
    for (Material *m : meshMaterials) {
        if (m != material) {
            delete m;
        }
    }
}

int Mesh::materialIndexForName(const std::string &name) {
    auto it = materialNameToIndex.find(name);
    if (it != materialNameToIndex.end()) {
        return it->second;
    }
    int fallback = materialNameToIndex.count("__default__") ? materialNameToIndex["__default__"] : -1;
    materialNameToIndex[name] = fallback;
    return fallback;
}

void Mesh::loadMaterialLibrary(const std::string &objFilename, const std::string &mtlFilename) {
    std::string objDir = directoryOf(objFilename);
    std::string mtlPath = joinPath(objDir, mtlFilename);
    std::ifstream mtl(mtlPath);
    if (!mtl.is_open()) {
        std::cout << "Cannot open " << mtlPath << "\n";
        return;
    }

    struct MtlState {
        std::string name;
        Vector3f kd{0.8f, 0.8f, 0.8f};
        Vector3f ks{0.0f, 0.0f, 0.0f};
        Vector3f ke{0.0f, 0.0f, 0.0f};
        float ns = 0.0f;
        std::string mapKd;
        std::string normalMap;
    };

    auto flush = [&](const MtlState &state) {
        if (state.name.empty()) {
            return;
        }
        auto *m = new Material(state.kd, state.ks, state.ns);
        if (state.ke.squaredLength() > 0.0f) {
            m->setType(MaterialType::EMISSIVE);
            m->setEmission(state.ke);
        } else if (isLikelyMirror(state.name, state.ks, state.ns)) {
            m->setType(MaterialType::MIRROR);
        } else if (isLikelyGlossy(state.ks)) {
            m->setType(MaterialType::GLOSSY);
            float roughness = std::max(0.08f, std::min(0.85f, 1.0f / std::sqrt(std::max(1.0f, state.ns))));
            m->setRoughness(roughness);
        } else {
            m->setType(MaterialType::DIFFUSE);
        }

        if (!state.mapKd.empty()) {
            std::string texturePath = joinPath(objDir, normalizeTexturePath(state.mapKd));
            if (hasSupportedImageExtension(texturePath)) {
                m->setTexture(Image::LoadImage(texturePath.c_str()));
            }
        }
        if (!state.normalMap.empty()) {
            std::string normalPath = joinPath(objDir, normalizeTexturePath(state.normalMap));
            if (hasSupportedImageExtension(normalPath)) {
                m->setNormalMap(Image::LoadImage(normalPath.c_str()));
            }
        }

        int index = static_cast<int>(meshMaterials.size());
        meshMaterials.push_back(m);
        materialNameToIndex[state.name] = index;
    };

    MtlState current;
    std::string line;
    while (std::getline(mtl, line)) {
        if (line.empty() || line[0] == '#') {
            continue;
        }
        std::stringstream ss(line);
        std::string tok;
        ss >> tok;
        if (tok == "newmtl") {
            flush(current);
            current = MtlState();
            ss >> current.name;
        } else if (tok == "Kd") {
            ss >> current.kd[0] >> current.kd[1] >> current.kd[2];
        } else if (tok == "Ks") {
            ss >> current.ks[0] >> current.ks[1] >> current.ks[2];
        } else if (tok == "Ke") {
            ss >> current.ke[0] >> current.ke[1] >> current.ke[2];
        } else if (tok == "Ns") {
            ss >> current.ns;
        } else if (tok == "map_Kd") {
            ss >> current.mapKd;
        } else if (tok == "map_Bump" || tok == "map_bump" || tok == "bump" ||
                   tok == "map_Kn" || tok == "norm" || tok == "normalMap") {
            ss >> current.normalMap;
        }
    }
    flush(current);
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

void Mesh::generateVertexNormals() {
    vn.assign(v.size(), Vector3f::ZERO);
    for (const TriangleIndex &triIndex : t) {
        if (triIndex.x[0] < 0 || triIndex.x[1] < 0 || triIndex.x[2] < 0 ||
            triIndex.x[0] >= static_cast<int>(v.size()) ||
            triIndex.x[1] >= static_cast<int>(v.size()) ||
            triIndex.x[2] >= static_cast<int>(v.size())) {
            continue;
        }
        Vector3f a = v[triIndex.x[1]] - v[triIndex.x[0]];
        Vector3f b = v[triIndex.x[2]] - v[triIndex.x[0]];
        Vector3f areaNormal = Vector3f::cross(a, b);
        if (areaNormal.squaredLength() <= 1e-12f) {
            continue;
        }
        for (int i = 0; i < 3; ++i) {
            vn[triIndex.x[i]] += areaNormal;
        }
    }
    for (Vector3f &normal : vn) {
        normal = normal.squaredLength() > 1e-12f ? normal.normalized() : Vector3f(0, 1, 0);
    }
    for (TriangleIndex &triIndex : t) {
        for (int i = 0; i < 3; ++i) {
            triIndex.normal[i] = triIndex.x[i];
        }
    }
}

Triangle Mesh::makeTriangle(int triId) const {
    const TriangleIndex &triIndex = t[triId];
    Material *triangleMaterial = material;
    if (triIndex.material >= 0 && triIndex.material < static_cast<int>(meshMaterials.size())) {
        triangleMaterial = meshMaterials[triIndex.material];
    }
    Vector3f ns[3];
    Vector2f ts[3];
    bool hasNormals = true;
    bool hasTex = true;
    for (int i = 0; i < 3; ++i) {
        if (useVertexNormals && triIndex.normal[i] >= 0 && triIndex.normal[i] < static_cast<int>(vn.size())) {
            ns[i] = vn[triIndex.normal[i]];
        } else {
            ns[i] = n[triId];
            hasNormals = false;
        }
        if (useTexCoords && triIndex.tex[i] >= 0 && triIndex.tex[i] < static_cast<int>(vt.size())) {
            ts[i] = vt[triIndex.tex[i]];
        } else {
            ts[i] = Vector2f::ZERO;
            hasTex = false;
        }
    }
    if (hasNormals || hasTex) {
        return Triangle(v[triIndex[0]], v[triIndex[1]], v[triIndex[2]],
                        ns[0], ns[1], ns[2], ts[0], ts[1], ts[2], triangleMaterial);
    }
    Triangle triangle(v[triIndex[0]], v[triIndex[1]], v[triIndex[2]], triangleMaterial);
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

    int leftChild = buildBVHRecursive(start, mid);
    int rightChild = buildBVHRecursive(mid, end);
    bvhNodes[nodeId].left = leftChild;
    bvhNodes[nodeId].right = rightChild;
    return nodeId;
}

bool Mesh::intersectBounds(const Bounds &b, const Ray &r, float tmin, float tmax) const {
    for (int axis = 0; axis < 3; ++axis) {
        float mn = b.mn[axis];
        float mx = b.mx[axis];
        if (std::fabs(mx - mn) < 1e-5f) {
            mn -= 1e-4f;
            mx += 1e-4f;
        }

        float dir = r.getDirection()[axis];
        float origin = r.getOrigin()[axis];
        if (std::fabs(dir) < 1e-8f) {
            if (origin < mn || origin > mx) {
                return false;
            }
            continue;
        }

        float invD = 1.0f / dir;
        float t0 = (mn - origin) * invD;
        float t1 = (mx - origin) * invD;
        if (invD < 0.0f) {
            std::swap(t0, t1);
        }
        tmin = std::max(tmin, t0);
        tmax = std::min(tmax, t1);
        if (tmax < tmin) {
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
