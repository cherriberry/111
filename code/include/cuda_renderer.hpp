#ifndef CUDA_RENDERER_HPP
#define CUDA_RENDERER_HPP

#include "image.hpp"
#include "renderer.hpp"
#include "scene_parser.hpp"

bool renderCuda(SceneParser *scene, const RenderOptions &options, Image &image);

#endif
