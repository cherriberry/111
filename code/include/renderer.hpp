#ifndef RENDERER_H
#define RENDERER_H

#include "scene_parser.hpp"
#include "image.hpp"
#include "object3d.hpp"
#include <random>
#include <string>
#include <vector>

enum class RenderMode {
    RAYCAST,
    WHITTED,
    PATH,
    PATH_NEE,
    BDPT
};

struct RenderOptions {
    RenderMode mode;
    int spp;
    int maxDepth;
    unsigned int seed;
    float rrProb;
    int neeSamples;
    float fireflyClamp;
    float apertureRadius;
    float focusDistance;
    bool openmp;
    bool postFilter;
    bool gammaCorrect;
    bool dispersion;
    bool jitter;
    bool cuda;
    bool mis;
    bool cosWeighted;
    bool fresnel;
    bool useBVH;
    bool useTextures;
    bool useNormalMaps;
    bool useGGXSampling;
    std::string environmentTexture;

    RenderOptions()
            : mode(RenderMode::WHITTED), spp(1), maxDepth(8), seed(1), rrProb(0.8f),
              neeSamples(4), fireflyClamp(0.0f), apertureRadius(0.0f), focusDistance(6.0f),
              openmp(false), postFilter(false), gammaCorrect(true), dispersion(true), jitter(true),
              cuda(false), mis(true), cosWeighted(true), fresnel(true), useBVH(true),
              useTextures(true), useNormalMaps(true), useGGXSampling(true), environmentTexture() {}
};

const char *renderModeName(RenderMode mode);

// Originality note: independently implemented renderer control flow, Whitted recursion,
// path tracing estimator, Russian roulette, and direct light sampling from course formulas.
class Renderer {
public:
    Renderer(SceneParser *scene, const RenderOptions &options);

    void render(Image &image);

private:
    struct BDPTVertex {
        Vector3f position;
        Vector3f normal;
        Vector3f prevDir;
        Vector3f beta;
        Vector3f surfaceColor;
        Material *material;
        bool delta;
        bool emissive;

        BDPTVertex()
                : position(Vector3f::ZERO), normal(Vector3f::ZERO), prevDir(Vector3f::ZERO),
                  beta(Vector3f::ZERO), surfaceColor(Vector3f::ZERO), material(nullptr),
                  delta(false), emissive(false) {}
    };

    Vector3f traceRaycast(const Ray &ray) const;
    Vector3f traceWhitted(const Ray &ray, int depth) const;
    Vector3f tracePath(const Ray &ray, int depth, std::mt19937 &rng,
                       bool lastBounceDelta, int spectralChannel = -1) const;
    Vector3f traceBDPT(const Ray &ray, std::mt19937 &rng) const;
    void generateCameraSubpath(const Ray &ray, std::mt19937 &rng,
                               std::vector<BDPTVertex> &vertices,
                               Vector3f *escapedRadiance) const;
    void generateLightSubpath(std::mt19937 &rng, std::vector<BDPTVertex> &vertices) const;

    Vector3f estimateDirectLight(const Vector3f &hitPoint, const Vector3f &normal,
                                 const Vector3f &wo, Material *material,
                                 const Vector3f &surfaceColor, std::mt19937 &rng) const;
    Vector3f connectToLight(const BDPTVertex &vertex, int cameraDepth,
                            std::mt19937 &rng) const;
    Vector3f connectVertices(const BDPTVertex &cameraVertex, int cameraDepth,
                             const BDPTVertex &lightVertex, int lightDepth) const;
    float bdptMISWeight(int cameraDepth, int lightDepth) const;
    Vector3f visibilityTransmittance(const Vector3f &origin, const Vector3f &direction,
                                     float maxDistance) const;
    bool occluded(const Vector3f &origin, const Vector3f &direction, float maxDistance) const;
    Vector3f offsetPoint(const Vector3f &p, const Vector3f &normal, const Vector3f &direction) const;
    Vector3f toneMap(const Vector3f &color) const;
    void postFilterImage(Image &image) const;

    SceneParser *scene;
    RenderOptions options;
    std::vector<Object3D *> emitters;
};

#endif
