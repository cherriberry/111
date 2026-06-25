#include <cassert>
#include <cstdio>
#include <cstdlib>
#include <iostream>

#include "scene_parser.hpp"
#include "image.hpp"
#include "camera.hpp"
#include "group.hpp"
#include "light.hpp"
#include "renderer.hpp"
#include "material.hpp"
#include "mesh.hpp"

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

        if (contains(outputFile, "brdf_compare") || contains(inputFile, "scene_brdf_roughness_compare")) {
        options.mode = RenderMode::PATH_NEE;
        options.spp = 128;
        options.maxDepth = 8;
        options.seed = 13;
        options.neeSamples = 8;
        options.fireflyClamp = 8.0f;
        options.openmp = true;
        options.postFilter = false;
        return options;
    }


    return options;
}


void printUsage() {
    cout << "Usage: ./PA1 <input scene file> <output bmp file> [options]" << endl;
    cout << "Options:" << endl;
    cout << "  --mode raycast|whitted|path|path_nee|bdpt" << endl;
    cout << "  --width <pixels> --height <pixels>" << endl;
    cout << "  --spp <samples> --max-depth <bounces> --seed <value>" << endl;
    cout << "  --nee-samples <samples> --firefly-clamp <value>" << endl;
    cout << "  --openmp 0|1 --post-filter 0|1 --gamma 0|1" << endl;
    cout << "  --cuda 0|1" << endl;
    cout << "  --bvh 0|1 --mesh-uv 0|1 --mesh-normals 0|1" << endl;
    cout << "  --textures 0|1 --normal-maps 0|1 --dispersion 0|1" << endl;
    cout << "  --jitter 0|1 --ggx-sampling 0|1 --mis 0|1 --cos-weighted 0|1 --fresnel 0|1" << endl;
    cout << "  --environment <image>" << endl;
}

bool parseMode(const string &value, RenderMode &mode) {
    if (value == "raycast") {
        mode = RenderMode::RAYCAST;
    } else if (value == "whitted") {
        mode = RenderMode::WHITTED;
    } else if (value == "path" || value == "path_no_nee") {
        mode = RenderMode::PATH;
    } else if (value == "path_nee" || value == "nee") {
        mode = RenderMode::PATH_NEE;
    } else if (value == "bdpt") {
        mode = RenderMode::BDPT;
    } else {
        return false;
    }
    return true;
}

bool parseBool(const string &value) {
    return value == "1" || value == "true" || value == "on" || value == "yes";
}

}

int main(int argc, char *argv[]) {
    if (argc < 3) {
        printUsage();
        return 1;
    }
    string inputFile = argv[1];
    string outputFile = argv[2];

    RenderOptions options = makeInternalRenderOptions(inputFile, outputFile);
    bool useBVH = true;
    bool useMeshUV = true;
    bool useMeshNormals = true;
    bool useTextures = true;
    bool useNormalMaps = true;
    bool useGGXSampling = true;
    int overrideWidth = 0;
    int overrideHeight = 0;

    for (int i = 3; i < argc; ++i) {
        string key = argv[i];
        if (key == "--help" || key == "-h") {
            printUsage();
            return 0;
        }
        if (i + 1 >= argc) {
            cout << "Missing value for option: " << key << endl;
            return 1;
        }
        string value = argv[++i];
        if (key == "--mode") {
            if (!parseMode(value, options.mode)) {
                cout << "Unknown render mode: " << value << endl;
                return 1;
            }
        } else if (key == "--width") {
            overrideWidth = atoi(value.c_str());
        } else if (key == "--height") {
            overrideHeight = atoi(value.c_str());
        } else if (key == "--spp") {
            options.spp = atoi(value.c_str());
        } else if (key == "--max-depth") {
            options.maxDepth = atoi(value.c_str());
        } else if (key == "--seed") {
            options.seed = static_cast<unsigned int>(strtoul(value.c_str(), nullptr, 10));
        } else if (key == "--rr-prob") {
            options.rrProb = static_cast<float>(atof(value.c_str()));
        } else if (key == "--nee-samples") {
            options.neeSamples = atoi(value.c_str());
        } else if (key == "--firefly-clamp") {
            options.fireflyClamp = static_cast<float>(atof(value.c_str()));
        } else if (key == "--aperture") {
            options.apertureRadius = static_cast<float>(atof(value.c_str()));
        } else if (key == "--focus") {
            options.focusDistance = static_cast<float>(atof(value.c_str()));
        }else if (key == "--openmp") {
            options.openmp = parseBool(value);
        } else if (key == "--cuda") {
            options.cuda = parseBool(value);
        } else if (key == "--mis") {
            options.mis = parseBool(value);
        } else if (key == "--cos-weighted") {
            options.cosWeighted = parseBool(value);
        } else if (key == "--fresnel") {
            options.fresnel = parseBool(value);
        } else if (key == "--environment" || key == "--envmap") {
            options.environmentTexture = value;
        } else if (key == "--post-filter") {
            options.postFilter = parseBool(value);
        } else if (key == "--gamma") {
            options.gammaCorrect = parseBool(value);
        } else if (key == "--bvh") {
            useBVH = parseBool(value);
        } else if (key == "--mesh-uv") {
            useMeshUV = parseBool(value);
        } else if (key == "--mesh-normals") {
            useMeshNormals = parseBool(value);
        } else if (key == "--textures") {
            useTextures = parseBool(value);
        } else if (key == "--normal-maps") {
            useNormalMaps = parseBool(value);
        } else if (key == "--dispersion") {
            options.dispersion = parseBool(value);
        } else if (key == "--jitter") {
            options.jitter = parseBool(value);
        } else if (key == "--ggx-sampling" || key == "--brdf-sampling") {
            useGGXSampling = parseBool(value);
        } else {
            cout << "Unknown option: " << key << endl;
            return 1;
        }
    }

    if (options.spp < 1 || options.maxDepth < 1 || options.neeSamples < 1) {
        cout << "spp, max-depth, and nee-samples must be positive." << endl;
        return 1;
    }

    Mesh::useBVH = useBVH;
    Mesh::useTexCoords = useMeshUV;
    Mesh::useVertexNormals = useMeshNormals;
    Material::useTextures = useTextures;
    Material::useNormalMaps = useNormalMaps;
    Material::useGGXSampling = useGGXSampling;
    options.useBVH = useBVH;
    options.useTextures = useTextures;
    options.useNormalMaps = useNormalMaps;
    options.useGGXSampling = useGGXSampling;

    SceneParser sceneParser(inputFile.c_str());
    Camera *camera = sceneParser.getCamera();
    if ((overrideWidth > 0) != (overrideHeight > 0)) {
        cout << "Both --width and --height must be specified together." << endl;
        return 1;
    }
    if (overrideWidth > 0 && overrideHeight > 0) {
        camera->setResolution(overrideWidth, overrideHeight);
    }

    Image *image = new Image(camera->getWidth(), camera->getHeight());
    image->SetAllPixels(Vector3f::ZERO);

    cout << "Rendering mode=" << renderModeName(options.mode)
         << " resolution=" << camera->getWidth() << "x" << camera->getHeight()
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
