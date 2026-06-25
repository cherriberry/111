#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <cmath>
#include <algorithm>
#include <fstream>
#include <string>

#include "scene_parser.hpp"
#include "camera.hpp"
#include "light.hpp"
#include "material.hpp"
#include "object3d.hpp"
#include "group.hpp"
#include "mesh.hpp"
#include "sphere.hpp"
#include "plane.hpp"
#include "triangle.hpp"
#include "transform.hpp"
#include "rectangle_light.hpp"
#include "image.hpp"
#include "droplet.hpp"

#define DegreesToRadians(x) ((M_PI * x) / 180.0f)

namespace {
std::string directoryOf(const std::string &path) {
    size_t pos = path.find_last_of("/\\");
    if (pos == std::string::npos) {
        return "";
    }
    return path.substr(0, pos + 1);
}

std::string joinPath(const std::string &base, const std::string &path) {
    if (path.empty() || path[0] == '/' || (path.size() > 1 && path[1] == ':')) {
        return path;
    }
    return base + path;
}

bool fileExists(const std::string &path) {
    std::ifstream f(path.c_str());
    return f.good();
}

std::string resolveResourcePath(const std::string &sourceDir, const std::string &path) {
    if (path.empty() || path[0] == '/' || (path.size() > 1 && path[1] == ':')) {
        return path;
    }
    if (fileExists(path)) {
        return path;
    }
    std::string sceneRelative = joinPath(sourceDir, path);
    if (fileExists(sceneRelative)) {
        return sceneRelative;
    }
    std::string parentRelative = joinPath(sourceDir, "../" + path);
    if (fileExists(parentRelative)) {
        return parentRelative;
    }
    return sceneRelative;
}
}

SceneParser::SceneParser(const char *filename) {

    // initialize some reasonable default values
    group = nullptr;
    camera = nullptr;
    background_color = Vector3f(0.5, 0.5, 0.5);
    environment_texture.clear();
    source_directory = directoryOf(filename);
    num_lights = 0;
    lights = nullptr;
    num_materials = 0;
    materials = nullptr;
    current_material = nullptr;

    // parse the file
    assert(filename != nullptr);
    const char *ext = &filename[strlen(filename) - 4];

    if (strcmp(ext, ".txt") != 0) {
        printf("wrong file name extension\n");
        exit(0);
    }
    file = fopen(filename, "r");

    if (file == nullptr) {
        printf("cannot open scene file\n");
        exit(0);
    }
    parseFile();
    fclose(file);
    file = nullptr;

    if (num_lights == 0) {
        printf("WARNING:    No lights specified\n");
    }
}

SceneParser::~SceneParser() {

    delete group;
    delete camera;

    int i;
    for (i = 0; i < num_materials; i++) {
        delete materials[i];
    }
    delete[] materials;
    for (Material *material : owned_materials) {
        delete material;
    }
    for (i = 0; i < num_lights; i++) {
        delete lights[i];
    }
    delete[] lights;
}

// ====================================================================
// ====================================================================

void SceneParser::parseFile() {
    //
    // at the top level, the scene can have a camera, 
    // background color and a group of objects
    // (we add lights and other things in future assignments)
    //
    char token[MAX_PARSER_TOKEN_LENGTH];
    while (getToken(token)) {
        if (!strcmp(token, "PerspectiveCamera")) {
            parsePerspectiveCamera();
        } else if (!strcmp(token, "Background")) {
            parseBackground();
        } else if (!strcmp(token, "Lights")) {
            parseLights();
        } else if (!strcmp(token, "Materials")) {
            parseMaterials();
        } else if (!strcmp(token, "Group")) {
            group = parseGroup();
        } else {
            printf("Unknown token in parseFile: '%s'\n", token);
            exit(0);
        }
    }
}

// ====================================================================
// ====================================================================

void SceneParser::parsePerspectiveCamera() {
    char token[MAX_PARSER_TOKEN_LENGTH];
    // read in the camera parameters
    getToken(token);
    assert (!strcmp(token, "{"));
    getToken(token);
    assert (!strcmp(token, "center"));
    Vector3f center = readVector3f();
    getToken(token);
    assert (!strcmp(token, "direction"));
    Vector3f direction = readVector3f();
    getToken(token);
    assert (!strcmp(token, "up"));
    Vector3f up = readVector3f();
    getToken(token);
    assert (!strcmp(token, "angle"));
    float angle_degrees = readFloat();
    float angle_radians = DegreesToRadians(angle_degrees);
    getToken(token);
    assert (!strcmp(token, "width"));
    int width = readInt();
    getToken(token);
    assert (!strcmp(token, "height"));
    int height = readInt();
    getToken(token);
    assert (!strcmp(token, "}"));
    camera = new PerspectiveCamera(center, direction, up, width, height, angle_radians);
}

void SceneParser::parseBackground() {
    char token[MAX_PARSER_TOKEN_LENGTH];
    // read in the background color
    getToken(token);
    assert (!strcmp(token, "{"));
    while (true) {
        getToken(token);
        if (!strcmp(token, "}")) {
            break;
        } else if (!strcmp(token, "color")) {
            background_color = readVector3f();
        } else if (!strcmp(token, "texture") || !strcmp(token, "environment") || !strcmp(token, "envmap")) {
            char filename[MAX_PARSER_TOKEN_LENGTH];
            getToken(filename);
            environment_texture = resolveResourcePath(source_directory, filename);
        } else {
            printf("Unknown token in parseBackground: '%s'\n", token);
            assert(0);
        }
    }
}

// ====================================================================
// ====================================================================

void SceneParser::parseLights() {
    char token[MAX_PARSER_TOKEN_LENGTH];
    getToken(token);
    assert (!strcmp(token, "{"));
    // read in the number of objects
    getToken(token);
    assert (!strcmp(token, "numLights"));
    num_lights = readInt();
    lights = new Light *[num_lights];
    // read in the objects
    int count = 0;
    while (num_lights > count) {
        getToken(token);
        if (strcmp(token, "DirectionalLight") == 0) {
            lights[count] = parseDirectionalLight();
        } else if (strcmp(token, "PointLight") == 0) {
            lights[count] = parsePointLight();
        } else {
            printf("Unknown token in parseLight: '%s'\n", token);
            exit(0);
        }
        count++;
    }
    getToken(token);
    assert (!strcmp(token, "}"));
}

Light *SceneParser::parseDirectionalLight() {
    char token[MAX_PARSER_TOKEN_LENGTH];
    getToken(token);
    assert (!strcmp(token, "{"));
    getToken(token);
    assert (!strcmp(token, "direction"));
    Vector3f direction = readVector3f();
    getToken(token);
    assert (!strcmp(token, "color"));
    Vector3f color = readVector3f();
    getToken(token);
    assert (!strcmp(token, "}"));
    return new DirectionalLight(direction, color);
}

Light *SceneParser::parsePointLight() {
    char token[MAX_PARSER_TOKEN_LENGTH];
    getToken(token);
    assert (!strcmp(token, "{"));
    getToken(token);
    assert (!strcmp(token, "position"));
    Vector3f position = readVector3f();
    getToken(token);
    assert (!strcmp(token, "color"));
    Vector3f color = readVector3f();
    getToken(token);
    assert (!strcmp(token, "}"));
    return new PointLight(position, color);
}
// ====================================================================
// ====================================================================

void SceneParser::parseMaterials() {
    char token[MAX_PARSER_TOKEN_LENGTH];
    getToken(token);
    assert (!strcmp(token, "{"));
    // read in the number of objects
    getToken(token);
    assert (!strcmp(token, "numMaterials"));
    num_materials = readInt();
    materials = new Material *[num_materials];
    // read in the objects
    int count = 0;
    while (num_materials > count) {
        getToken(token);
        if (!strcmp(token, "Material") ||
            !strcmp(token, "PhongMaterial")) {
            materials[count] = parseMaterial();
        } else {
            printf("Unknown token in parseMaterial: '%s'\n", token);
            exit(0);
        }
        count++;
    }
    getToken(token);
    assert (!strcmp(token, "}"));
}


Material *SceneParser::parseMaterial() {
    char token[MAX_PARSER_TOKEN_LENGTH];
    char filename[MAX_PARSER_TOKEN_LENGTH];
    char normalFilename[MAX_PARSER_TOKEN_LENGTH];
    filename[0] = 0;
    normalFilename[0] = 0;
    Vector3f diffuseColor(1, 1, 1), specularColor(0, 0, 0);
    Vector3f emissionColor(0, 0, 0);
    float shininess = 0;
    float ior = 1.5f;
    float roughness = 0.35f;
    float dispersion = 0.0f;
    MaterialType type = MaterialType::DIFFUSE;
    getToken(token);
    assert (!strcmp(token, "{"));
    while (true) {
        getToken(token);
        if (strcmp(token, "type") == 0) {
            getToken(token);
            if (!strcmp(token, "diffuse") || !strcmp(token, "phong")) {
                type = MaterialType::DIFFUSE;
            } else if (!strcmp(token, "mirror")) {
                type = MaterialType::MIRROR;
            } else if (!strcmp(token, "glass")) {
                type = MaterialType::GLASS;
            } else if (!strcmp(token, "glossy")) {
                type = MaterialType::GLOSSY;
            } else if (!strcmp(token, "emissive")) {
                type = MaterialType::EMISSIVE;
            } else {
                printf("Unknown material type: '%s'\n", token);
                exit(0);
            }
        } else if (strcmp(token, "diffuseColor") == 0 || strcmp(token, "baseColor") == 0) {
            diffuseColor = readVector3f();
        } else if (strcmp(token, "specularColor") == 0) {
            specularColor = readVector3f();
        } else if (strcmp(token, "shininess") == 0) {
            shininess = readFloat();
        } else if (strcmp(token, "emission") == 0 || strcmp(token, "emissionColor") == 0) {
            emissionColor = readVector3f();
            type = MaterialType::EMISSIVE;
        } else if (strcmp(token, "ior") == 0) {
            ior = readFloat();
        } else if (strcmp(token, "roughness") == 0) {
            roughness = readFloat();
        } else if (strcmp(token, "dispersion") == 0) {
            dispersion = readFloat();
        } else if (strcmp(token, "texture") == 0) {
            getToken(filename);
        } else if (strcmp(token, "normalMap") == 0 || strcmp(token, "bumpMap") == 0) {
            getToken(normalFilename);
        } else {
            assert (!strcmp(token, "}"));
            break;
        }
    }
    auto *answer = new Material(diffuseColor, specularColor, shininess);
    answer->setType(type);
    answer->setEmission(emissionColor);
    answer->setIor(ior);
    answer->setRoughness(roughness);
    answer->setDispersion(dispersion);
    if (filename[0] != 0) {
        std::string path = resolveResourcePath(source_directory, filename);
        answer->setTexture(Image::LoadImage(path.c_str()));
    }
    if (normalFilename[0] != 0) {
        std::string path = resolveResourcePath(source_directory, normalFilename);
        answer->setNormalMap(Image::LoadImage(path.c_str()));
    }
    return answer;
}

// ====================================================================
// ====================================================================

Object3D *SceneParser::parseObject(char token[MAX_PARSER_TOKEN_LENGTH]) {
    Object3D *answer = nullptr;
    if (!strcmp(token, "Group")) {
        answer = (Object3D *) parseGroup();
    } else if (!strcmp(token, "Sphere")) {
        answer = (Object3D *) parseSphere();
    } else if (!strcmp(token, "Plane")) {
        answer = (Object3D *) parsePlane();
    } else if (!strcmp(token, "Triangle")) {
        answer = (Object3D *) parseTriangle();
    } else if (!strcmp(token, "TriangleMesh")) {
        answer = (Object3D *) parseTriangleMesh();
    } else if (!strcmp(token, "RectangleLight")) {
        answer = (Object3D *) parseRectangleLight();
    } else if (!strcmp(token, "Droplet")) {
        answer = (Object3D *) parseDroplet();
    } else if (!strcmp(token, "Transform")) {
        answer = (Object3D *) parseTransform();
    } else {
        printf("Unknown token in parseObject: '%s'\n", token);
        exit(0);
    }
    return answer;
}

// ====================================================================
// ====================================================================

Group *SceneParser::parseGroup() {
    //
    // each group starts with an integer that specifies
    // the number of objects in the group
    //
    // the material index sets the material of all objects which follow,
    // until the next material index (scoping for the materials is very
    // simple, and essentially ignores any tree hierarchy)
    //
    char token[MAX_PARSER_TOKEN_LENGTH];
    getToken(token);
    assert (!strcmp(token, "{"));

    // read in the number of objects
    getToken(token);
    assert (!strcmp(token, "numObjects"));
    int num_objects = readInt();

    auto *answer = new Group(num_objects);

    // read in the objects
    int count = 0;
    while (num_objects > count) {
        getToken(token);
        if (!strcmp(token, "MaterialIndex")) {
            // change the current material
            int index = readInt();
            assert (index >= 0 && index <= getNumMaterials());
            current_material = getMaterial(index);
        } else {
            Object3D *object = parseObject(token);
            assert (object != nullptr);
            answer->addObject(count, object);

            count++;
        }
    }
    getToken(token);
    assert (!strcmp(token, "}"));

    // return the group
    return answer;
}

// ====================================================================
// ====================================================================

Sphere *SceneParser::parseSphere() {
    char token[MAX_PARSER_TOKEN_LENGTH];
    getToken(token);
    assert (!strcmp(token, "{"));
    getToken(token);
    assert (!strcmp(token, "center"));
    Vector3f center = readVector3f();
    getToken(token);
    assert (!strcmp(token, "radius"));
    float radius = readFloat();
    getToken(token);
    assert (!strcmp(token, "}"));
    assert (current_material != nullptr);
    return new Sphere(center, radius, current_material);
}


Plane *SceneParser::parsePlane() {
    char token[MAX_PARSER_TOKEN_LENGTH];
    getToken(token);
    assert (!strcmp(token, "{"));
    getToken(token);
    assert (!strcmp(token, "normal"));
    Vector3f normal = readVector3f();
    getToken(token);
    assert (!strcmp(token, "offset"));
    float offset = readFloat();
    getToken(token);
    assert (!strcmp(token, "}"));
    assert (current_material != nullptr);
    return new Plane(normal, offset, current_material);
}


Triangle *SceneParser::parseTriangle() {
    char token[MAX_PARSER_TOKEN_LENGTH];
    getToken(token);
    assert (!strcmp(token, "{"));
    getToken(token);
    assert (!strcmp(token, "vertex0"));
    Vector3f v0 = readVector3f();
    getToken(token);
    assert (!strcmp(token, "vertex1"));
    Vector3f v1 = readVector3f();
    getToken(token);
    assert (!strcmp(token, "vertex2"));
    Vector3f v2 = readVector3f();
    getToken(token);
    assert (!strcmp(token, "}"));
    assert (current_material != nullptr);
    return new Triangle(v0, v1, v2, current_material);
}

RectangleLight *SceneParser::parseRectangleLight() {
    char token[MAX_PARSER_TOKEN_LENGTH];
    Vector3f center(0, 0, 0);
    Vector3f u(1, 0, 0);
    Vector3f v(0, 0, 1);
    Vector3f emission(8, 8, 8);
    bool visible = true;
    bool hasSampleBounds = false;
    float sampleMinU = -0.5f;
    float sampleMaxU = 0.5f;
    float sampleMinV = -0.5f;
    float sampleMaxV = 0.5f;
    getToken(token);
    assert (!strcmp(token, "{"));
    while (true) {
        getToken(token);
        if (!strcmp(token, "center")) {
            center = readVector3f();
        } else if (!strcmp(token, "u") || !strcmp(token, "edgeU")) {
            u = readVector3f();
        } else if (!strcmp(token, "v") || !strcmp(token, "edgeV")) {
            v = readVector3f();
        } else if (!strcmp(token, "emission") || !strcmp(token, "emissionColor") || !strcmp(token, "color")) {
            emission = readVector3f();
        } else if (!strcmp(token, "visible")) {
            visible = readInt() != 0;
        } else if (!strcmp(token, "sampleBounds")) {
            sampleMinU = readFloat();
            sampleMaxU = readFloat();
            sampleMinV = readFloat();
            sampleMaxV = readFloat();
            hasSampleBounds = true;
        } else {
            assert (!strcmp(token, "}"));
            break;
        }
    }
    auto *lightMaterial = new Material(Vector3f::ZERO);
    lightMaterial->setType(MaterialType::EMISSIVE);
    lightMaterial->setEmission(emission);
    owned_materials.push_back(lightMaterial);
    auto *light = new RectangleLight(center, u, v, lightMaterial, visible);
    if (hasSampleBounds) {
        light->setSampleBounds(sampleMinU, sampleMaxU, sampleMinV, sampleMaxV);
    }
    return light;
}

Droplet *SceneParser::parseDroplet() {
    char token[MAX_PARSER_TOKEN_LENGTH];
    Vector3f center(0, 0, 0);
    float radius = 1.0f;
    float stretch = 1.35f;
    float thickness = 0.0f;
    int preset = 0;
    std::vector<Vector2f> profile;
    getToken(token);
    assert (!strcmp(token, "{"));
    while (true) {
        getToken(token);
        if (!strcmp(token, "center")) {
            center = readVector3f();
        } else if (!strcmp(token, "radius")) {
            radius = readFloat();
        } else if (!strcmp(token, "stretch")) {
            stretch = readFloat();
        } else if (!strcmp(token, "thickness")) {
            thickness = std::max(0.0f, readFloat());
        } else if (!strcmp(token, "preset")) {
            getToken(token);
            if (!strcmp(token, "goblet") || !strcmp(token, "glass") || !strcmp(token, "cup")) {
                preset = 1;
            } else {
                preset = 0;
            }
        } else if (!strcmp(token, "BezierProfile") || !strcmp(token, "Profile")) {
            getToken(token);
            assert(!strcmp(token, "{"));
            getToken(token);
            assert(!strcmp(token, "numPoints"));
            int numPoints = readInt();
            profile.clear();
            profile.reserve(numPoints);
            for (int i = 0; i < numPoints; ++i) {
                getToken(token);
                if (!strcmp(token, "point") || !strcmp(token, "p")) {
                    float y = readFloat();
                    float rr = readFloat();
                    profile.push_back(Vector2f(y, rr));
                } else {
                    printf("Unknown token in BezierProfile: '%s'\n", token);
                    assert(0);
                }
            }
            getToken(token);
            assert(!strcmp(token, "}"));
        } else {
            assert (!strcmp(token, "}"));
            break;
        }
    }
    assert(current_material != nullptr);
    if (!profile.empty()) {
        return new Droplet(center, radius, stretch, current_material, preset, profile, thickness);
    }
    return new Droplet(center, radius, stretch, current_material, preset, thickness);
}

Mesh *SceneParser::parseTriangleMesh() {
    char token[MAX_PARSER_TOKEN_LENGTH];
    char filename[MAX_PARSER_TOKEN_LENGTH];
    std::vector<std::string> skipObjects;
    std::vector<std::string> skipMaterials;
    bool generateMissingVertexNormals = false;
    bool ignoreMaterials = false;
    filename[0] = 0;
    // get the filename
    getToken(token);
    assert (!strcmp(token, "{"));
    while (true) {
        getToken(token);
        if (!strcmp(token, "obj_file")) {
            getToken(filename);
        } else if (!strcmp(token, "skip_object")) {
            getToken(token);
            skipObjects.emplace_back(token);
        } else if (!strcmp(token, "skip_mtl") || !strcmp(token, "skip_material")) {
            getToken(token);
            skipMaterials.emplace_back(token);
        } else if (!strcmp(token, "generate_normals") || !strcmp(token, "smooth_normals")) {
            generateMissingVertexNormals = readInt() != 0;
        } else if (!strcmp(token, "ignore_mtl") || !strcmp(token, "ignore_materials")) {
            ignoreMaterials = readInt() != 0;
        } else {
            assert (!strcmp(token, "}"));
            break;
        }
    }
    const char *ext = &filename[strlen(filename) - 4];
    assert(!strcmp(ext, ".obj"));
    std::string path = resolveResourcePath(source_directory, filename);
    Mesh *answer = new Mesh(path.c_str(), current_material, skipObjects, skipMaterials,
                            generateMissingVertexNormals, ignoreMaterials);

    return answer;
}


Transform *SceneParser::parseTransform() {
    char token[MAX_PARSER_TOKEN_LENGTH];
    Matrix4f matrix = Matrix4f::identity();
    Object3D *object = nullptr;
    getToken(token);
    assert (!strcmp(token, "{"));
    // read in transformations: 
    // apply to the LEFT side of the current matrix (so the first
    // transform in the list is the last applied to the object)
    getToken(token);

    while (true) {
        if (!strcmp(token, "Scale")) {
            Vector3f s = readVector3f();
            matrix = matrix * Matrix4f::scaling(s[0], s[1], s[2]);
        } else if (!strcmp(token, "UniformScale")) {
            float s = readFloat();
            matrix = matrix * Matrix4f::uniformScaling(s);
        } else if (!strcmp(token, "Translate")) {
            matrix = matrix * Matrix4f::translation(readVector3f());
        } else if (!strcmp(token, "XRotate")) {
            matrix = matrix * Matrix4f::rotateX(DegreesToRadians(readFloat()));
        } else if (!strcmp(token, "YRotate")) {
            matrix = matrix * Matrix4f::rotateY(DegreesToRadians(readFloat()));
        } else if (!strcmp(token, "ZRotate")) {
            matrix = matrix * Matrix4f::rotateZ(DegreesToRadians(readFloat()));
        } else if (!strcmp(token, "Rotate")) {
            getToken(token);
            assert (!strcmp(token, "{"));
            Vector3f axis = readVector3f();
            float degrees = readFloat();
            float radians = DegreesToRadians(degrees);
            matrix = matrix * Matrix4f::rotation(axis, radians);
            getToken(token);
            assert (!strcmp(token, "}"));
        } else if (!strcmp(token, "Matrix4f")) {
            Matrix4f matrix2 = Matrix4f::identity();
            getToken(token);
            assert (!strcmp(token, "{"));
            for (int j = 0; j < 4; j++) {
                for (int i = 0; i < 4; i++) {
                    float v = readFloat();
                    matrix2(i, j) = v;
                }
            }
            getToken(token);
            assert (!strcmp(token, "}"));
            matrix = matrix2 * matrix;
        } else {
            // otherwise this must be an object,
            // and there are no more transformations
            object = parseObject(token);
            break;
        }
        getToken(token);
    }

    assert(object != nullptr);
    getToken(token);
    assert (!strcmp(token, "}"));
    return new Transform(matrix, object);
}

// ====================================================================
// ====================================================================

int SceneParser::getToken(char token[MAX_PARSER_TOKEN_LENGTH]) {
    // for simplicity, tokens must be separated by whitespace
    assert (file != nullptr);
    int success = fscanf(file, "%s ", token);
    if (success == EOF) {
        token[0] = '\0';
        return 0;
    }
    return 1;
}


Vector3f SceneParser::readVector3f() {
    float x, y, z;
    int count = fscanf(file, "%f %f %f", &x, &y, &z);
    if (count != 3) {
        printf("Error trying to read 3 floats to make a Vector3f\n");
        assert (0);
    }
    return Vector3f(x, y, z);
}


float SceneParser::readFloat() {
    float answer;
    int count = fscanf(file, "%f", &answer);
    if (count != 1) {
        printf("Error trying to read 1 float\n");
        assert (0);
    }
    return answer;
}


int SceneParser::readInt() {
    int answer;
    int count = fscanf(file, "%d", &answer);
    if (count != 1) {
        printf("Error trying to read 1 int\n");
        assert (0);
    }
    return answer;
}
