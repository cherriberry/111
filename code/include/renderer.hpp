#ifndef RENDERER_H
#define RENDERER_H

#include "scene_parser.hpp"
#include "image.hpp"
#include "object3d.hpp"
#include <random>
#include <vector>

enum class RenderMode {
    RAYCAST,
    WHITTED,
    PATH,
    PATH_NEE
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
    float shutterOpen;
    float shutterClose;
    bool useMIS;
    bool useBRDFSampling;
    bool openmp;
    bool postFilter;
    bool gammaCorrect;

    RenderOptions()
            : mode(RenderMode::WHITTED), spp(1), maxDepth(8), seed(1), rrProb(0.8f),
              neeSamples(4), fireflyClamp(0.0f), apertureRadius(0.0f), focusDistance(6.0f),
              shutterOpen(0.0f), shutterClose(0.0f), useMIS(true), useBRDFSampling(true),
              openmp(false), postFilter(false), gammaCorrect(true) {}
};

const char *renderModeName(RenderMode mode);

// Originality note: independently implemented renderer control flow, Whitted recursion,
// path tracing estimator, Russian roulette, and direct light sampling from course formulas.
class Renderer {
public:
    Renderer(SceneParser *scene, const RenderOptions &options);

    void render(Image &image);

private:
    Vector3f traceRaycast(const Ray &ray) const;
    Vector3f traceWhitted(const Ray &ray, int depth) const;
    Vector3f tracePath(const Ray &ray, int depth, std::mt19937 &rng,
                       bool lastBounceDelta, int spectralChannel = -1) const;

    Vector3f estimateDirectLight(const Vector3f &hitPoint, const Vector3f &normal,
                                 const Vector3f &wo, Material *material,
                                 std::mt19937 &rng) const;
    bool occluded(const Vector3f &origin, const Vector3f &direction, float maxDistance) const;
    Vector3f offsetPoint(const Vector3f &p, const Vector3f &normal, const Vector3f &direction) const;
    Vector3f toneMap(const Vector3f &color) const;
    void postFilterImage(Image &image) const;

    SceneParser *scene;
    RenderOptions options;
    std::vector<Object3D *> emitters;
};

#endif
