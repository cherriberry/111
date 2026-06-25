#!/usr/bin/env bash

set -euo pipefail

SCRIPT_DIR=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)
cd "$SCRIPT_DIR"

BUILD_DIR=${BUILD_DIR:-build_cuda}
WIDTH=${WIDTH:-1280}
HEIGHT=${HEIGHT:-960}
SPP=${SPP:-256}
SMOKE_SPP=${SMOKE_SPP:-32}

cmake --build "$BUILD_DIR" --target PA1 -j2
mkdir -p ../results/cuda_features

BIN="$BUILD_DIR/PA1"
ENV="../background.png"

run_render() {
    local scene=$1
    local out=$2
    shift 2
    "$BIN" "$scene" "$out" --cuda 1 --width "$WIDTH" --height "$HEIGHT" --spp "$SPP" "$@"
}

run_render testcases/scene_cuda_feature_fresnel.txt ../results/cuda_features/fresnel.bmp \
    --mode path_nee --max-depth 10 --nee-samples 6 --firefly-clamp 8 --environment none --fresnel 1

run_render testcases/scene_cuda_feature_fresnel.txt ../results/cuda_features/fresnel_off_compare.bmp \
    --mode path_nee --max-depth 10 --nee-samples 6 --firefly-clamp 8 --environment none --fresnel 0

run_render testcases/scene_cuda_feature_cosine_compare.txt ../results/cuda_features/cos_weighted.bmp \
    --mode path --max-depth 10 --nee-samples 1 --firefly-clamp 10 --cos-weighted 1 --mis 0 --spp 96

run_render testcases/scene_cuda_feature_cosine_compare.txt ../results/cuda_features/cos_uniform_compare.bmp \
    --mode path --max-depth 10 --nee-samples 1 --firefly-clamp 10 --cos-weighted 0 --mis 0 --spp 96

run_render testcases/scene_cuda_feature_sampling.txt ../results/cuda_features/mis.bmp \
    --mode path_nee --max-depth 8 --nee-samples 4 --firefly-clamp 8 --cos-weighted 1 --mis 1

run_render testcases/scene_cuda_feature_sampling.txt ../results/cuda_features/mis_off_compare.bmp \
    --mode path_nee --max-depth 8 --nee-samples 4 --firefly-clamp 8 --cos-weighted 1 --mis 0

run_render testcases/scene_cuda_feature_param_surface.txt ../results/cuda_features/param_surface.bmp \
    --mode path_nee --max-depth 9 --nee-samples 6 --firefly-clamp 8 --environment "$ENV"

run_render testcases/scene_cuda_feature_environment.txt ../results/cuda_features/environment_mapping.bmp \
    --mode path_nee --max-depth 9 --nee-samples 6 --firefly-clamp 8 --environment "$ENV"

run_render testcases/scene_cuda_feature_environment.txt ../results/cuda_features/environment_off_compare.bmp \
    --mode path_nee --max-depth 9 --nee-samples 6 --firefly-clamp 8 --environment none

run_render testcases/scene_cuda_feature_dispersion.txt ../results/cuda_features/dispersion_on_compare.bmp \
    --mode path_nee --max-depth 14 --nee-samples 8 --firefly-clamp 10 --environment none --dispersion 1 --fresnel 1

run_render testcases/scene_cuda_feature_dispersion.txt ../results/cuda_features/dispersion_off_compare.bmp \
    --mode path_nee --max-depth 14 --nee-samples 8 --firefly-clamp 10 --environment none --dispersion 0 --fresnel 1

run_render testcases/scene_path_area_light.txt ../results/cuda_features/bdpt.bmp \
    --mode bdpt --max-depth 8 --nee-samples 4 --firefly-clamp 8 --environment "$ENV"

"$BIN" testcases/scene_bathroom_bdpt_env_window.txt ../results/cuda_features/bathroom_bdpt_preview.bmp \
    --cuda 1 --mode bdpt --width 512 --height 360 --spp "$SMOKE_SPP" --max-depth 6 --nee-samples 3 --firefly-clamp 8 --environment "$ENV"

run_render testcases/scene_cuda_final_showcase.txt ../results/cuda_features/final_showcase.bmp \
    --mode path_nee --max-depth 14 --nee-samples 8 --firefly-clamp 5 --environment "$ENV" --fresnel 1 --dispersion 1

"$BIN" testcases/scene_cuda_final_showcase.txt ../results/cuda_features/dof_off_compare.bmp \
    --cuda 1 --mode path_nee --width 640 --height 480 --spp 96 --max-depth 9 --nee-samples 6 \
    --firefly-clamp 5 --environment "$ENV" --fresnel 1 --dispersion 1 --aperture 0 --focus 6.1

"$BIN" testcases/scene_cuda_final_showcase.txt ../results/cuda_features/dof_on_compare.bmp \
    --cuda 1 --mode path_nee --width 640 --height 480 --spp 96 --max-depth 9 --nee-samples 6 \
    --firefly-clamp 5 --environment "$ENV" --fresnel 1 --dispersion 1 --aperture 0.10 --focus 6.1

python3 - <<'PY'
from PIL import Image, ImageStat
from pathlib import Path

for path in sorted(Path("../results/cuda_features").glob("*.bmp")):
    im = Image.open(path).convert("RGB")
    st = ImageStat.Stat(im)
    pix = list(im.getdata())
    total = len(pix)
    bright = sum(1 for p in pix if max(p) >= 250) / total
    dark = sum(1 for p in pix if max(p) <= 4) / total
    print(f"{path.name}: size={im.size} mean={[round(v, 2) for v in st.mean]} bright={bright:.4f} dark={dark:.4f}")
PY
