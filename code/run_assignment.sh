#!/usr/bin/env bash

set -e

cmake -B build_pa1copy
cmake --build build_pa1copy

mkdir -p ../results

build_pa1copy/PA1 testcases/scene_path_area_light.txt ../results/whitted.bmp
build_pa1copy/PA1 testcases/scene_path_area_light.txt ../results/path_no_nee.bmp
build_pa1copy/PA1 testcases/scene_path_area_light.txt ../results/path_nee.bmp
build_pa1copy/PA1 testcases/scene_glossy.txt ../results/glossy.bmp
