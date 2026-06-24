#include <cassert>
#include <cstdio>
#include <iostream>

#include "scene_parser.hpp"
#include "image.hpp"
#include "camera.hpp"
#include "group.hpp"
#include "light.hpp"
#include "renderer.hpp"

#include <string>

using namespace std;

namespace {

bool contains(const string &text, const string &needle) {
    return text.find(needle) != string::npos;
}

RenderOptions makeInternalRenderOptions(const string &inputFile, const string &outputFile) {
    RenderOptions options;

    // Default assignment render: high-quality path tracing with NEE.
    options.mode = RenderMode::PATH_NEE;
    options.spp = 256;
    options.maxDepth = 12;
    options.seed = 81;
    options.rrProb = 0.8f;
    options.neeSamples = 12;
    options.fireflyClamp = 4.0f;
    options.apertureRadius = 0.0f;
    options.focusDistance = 6.0f;
    options.shutterOpen = 0.0f;
    options.shutterClose = 0.0f;
    options.useMIS = true;
    options.useBRDFSampling = true;
    options.openmp = true;
    options.postFilter = true;
    options.gammaCorrect = true;

    // Original PA1 scenes are kept in the one-bounce compatibility path.
    if (contains(inputFile, "scene01_") || contains(inputFile, "scene02_") ||
        contains(inputFile, "scene03_") || contains(inputFile, "scene04_") ||
        contains(inputFile, "scene05_") || contains(inputFile, "scene06_") ||
        contains(inputFile, "scene07_")) {
        options.mode = RenderMode::RAYCAST;
        options.spp = 1;
        options.maxDepth = 1;
        options.seed = 1;
        options.neeSamples = 1;
        options.fireflyClamp = 0.0f;
        options.openmp = false;
        options.postFilter = false;
        return options;
    }

    if (contains(outputFile, "whitted") || contains(inputFile, "scene_whitted")) {
        options.mode = RenderMode::WHITTED;
        options.spp = 1;
        options.maxDepth = 8;
        options.seed = 1;
        options.neeSamples = 1;
        options.fireflyClamp = 0.0f;
        options.openmp = false;
        options.postFilter = false;
        return options;
    }

    if (contains(outputFile, "path_no_nee")) {
        options.mode = RenderMode::PATH;
        options.spp = 64;
        options.maxDepth = 8;
        options.seed = 7;
        options.neeSamples = 1;
        options.fireflyClamp = 0.0f;
        options.openmp = true;
        options.postFilter = false;
        return options;
    }

    if (contains(outputFile, "glossy") || contains(inputFile, "scene_glossy")) {
        options.mode = RenderMode::PATH_NEE;
        options.spp = 256;
        options.maxDepth = 8;
        options.seed = 11;
        options.neeSamples = 8;
        options.fireflyClamp = 8.0f;
        options.openmp = true;
        options.postFilter = false;
        return options;
    }

    return options;
}

}

int main(int argc, char *argv[]) {
    if (argc != 3) {
        cout << "Usage: ./PA1 <input scene file> <output bmp/tga file>" << endl;
        cout << "All rendering parameters are fixed inside code/src/main.cpp." << endl;
        return 1;
    }
    string inputFile = argv[1];
    string outputFile = argv[2];  // only bmp is allowed.

    RenderOptions options = makeInternalRenderOptions(inputFile, outputFile);

    SceneParser sceneParser(inputFile.c_str());
    Camera *camera = sceneParser.getCamera();
    Image *image = new Image(camera->getWidth(), camera->getHeight());
    image->SetAllPixels(Vector3f::ZERO);

    cout << "Rendering mode=" << renderModeName(options.mode)
         << " spp=" << options.spp
         << " maxDepth=" << options.maxDepth
         << " neeSamples=" << options.neeSamples
         << " aperture=" << options.apertureRadius
         << " focus=" << options.focusDistance << endl;
    Renderer renderer(&sceneParser, options);
    renderer.render(*image);
    
    image->SaveImage(outputFile.c_str());
    delete image;
    cout << "Saved " << outputFile << endl;
    return 0;
}

