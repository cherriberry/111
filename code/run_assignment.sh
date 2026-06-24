#!/usr/bin/env bash

set -e

cmake -B build_render
cmake --build build_render

mkdir -p ../results

build_render/PA1 testcases/scene_path_area_light.txt ../results/whitted.bmp --mode whitted --width 1280 --height 720 --spp 1 --max-depth 8 --nee-samples 1 --openmp 1 --post-filter 0
build_render/PA1 testcases/scene_path_area_light.txt ../results/path_no_nee.bmp --mode path --width 1280 --height 720 --spp 64 --max-depth 8 --nee-samples 1 --openmp 1 --post-filter 0
build_render/PA1 testcases/scene_path_area_light.txt ../results/path_nee.bmp --mode path_nee --width 1280 --height 720 --spp 64 --max-depth 12 --nee-samples 4 --firefly-clamp 4 --openmp 1 --post-filter 1
build_render/PA1 testcases/scene_path_area_light.txt ../results/glossy.bmp --mode path_nee --width 1280 --height 720 --spp 64 --max-depth 8 --nee-samples 4 --firefly-clamp 8 --openmp 1 --post-filter 0
