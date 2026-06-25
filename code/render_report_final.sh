#!/usr/bin/env bash

set -euo pipefail

SCRIPT_DIR=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)
ROOT_DIR=$(cd "$SCRIPT_DIR/.." && pwd)
BUILD_DIR=${BUILD_DIR:-build_cuda}
BIN="$SCRIPT_DIR/$BUILD_DIR/PA1"
OUT_DIR="$ROOT_DIR/results/report_final_png"
BMP_DIR="$OUT_DIR/_bmp"
LOG_DIR="$OUT_DIR/_logs"
ENV="$ROOT_DIR/background.png"

mkdir -p "$OUT_DIR" "$BMP_DIR" "$LOG_DIR"

cmake --build "$SCRIPT_DIR/$BUILD_DIR" --target PA1 -j2

render() {
    local name=$1
    local scene=$2
    shift 2
    local bmp="$BMP_DIR/$name.bmp"
    local png="$OUT_DIR/$name.png"
    local log="$LOG_DIR/$name.log"
    local time_log="$LOG_DIR/$name.time"

    if [[ -s "$png" ]]; then
        echo "[skip] $name"
        return
    fi

    echo "[render] $name"
    local start end elapsed
    start=$(date +%s)
    "$BIN" "$SCRIPT_DIR/$scene" "$bmp" "$@" > "$log" 2>&1
    end=$(date +%s)
    elapsed=$((end - start))
    printf 'elapsed_seconds=%s\n' "$elapsed" > "$time_log"
    python3 - "$bmp" "$png" <<'PY'
import sys
from PIL import Image
Image.open(sys.argv[1]).convert("RGB").save(sys.argv[2])
PY
}

COMMON_2K=(--cuda 1 --width 2048 --height 1152 --spp 256)
COMMON_4K=(--cuda 1 --width 3840 --height 2160 --spp 512)

render whitted_raytracing testcases/scene_path_area_light.txt \
    --cuda 1 --mode whitted --width 2048 --height 1152 --spp 256 \
    --max-depth 8 --nee-samples 1 --post-filter 0

render path_no_nee testcases/scene_path_area_light.txt \
    --cuda 1 --mode path --width 2048 --height 1152 --spp 256 \
    --max-depth 8 --nee-samples 1 --firefly-clamp 0 --environment none

render path_nee testcases/scene_path_area_light.txt \
    "${COMMON_2K[@]}" --mode path_nee --max-depth 12 --nee-samples 6 \
    --firefly-clamp 5 --environment none

render glossy testcases/scene_glossy.txt \
    "${COMMON_2K[@]}" --mode path_nee --max-depth 8 --nee-samples 6 \
    --firefly-clamp 8 --environment none

render normal_interp_off testcases/scene_cuda_feature_normal_interp.txt \
    "${COMMON_2K[@]}" --mode path_nee --max-depth 8 --nee-samples 6 \
    --firefly-clamp 8 --mesh-normals 0 --environment none

render normal_interp_on testcases/scene_cuda_feature_normal_interp.txt \
    "${COMMON_2K[@]}" --mode path_nee --max-depth 8 --nee-samples 6 \
    --firefly-clamp 8 --mesh-normals 1 --environment none

render bvh_off testcases/scene_cuda_feature_normal_interp.txt \
    "${COMMON_2K[@]}" --mode path_nee --max-depth 8 --nee-samples 6 \
    --firefly-clamp 8 --bvh 0 --environment none

render bvh_on testcases/scene_cuda_feature_normal_interp.txt \
    "${COMMON_2K[@]}" --mode path_nee --max-depth 8 --nee-samples 6 \
    --firefly-clamp 8 --bvh 1 --environment none

render param_surface testcases/scene_cuda_feature_param_surface.txt \
    "${COMMON_2K[@]}" --mode path_nee --max-depth 9 --nee-samples 6 \
    --firefly-clamp 8 --environment "$ENV"

render texture_off testcases/scene_bonus_mesh_texture_normal.txt \
    "${COMMON_2K[@]}" --mode path_nee --max-depth 8 --nee-samples 6 \
    --firefly-clamp 8 --textures 0 --normal-maps 0 --environment none

render texture_on testcases/scene_bonus_mesh_texture_normal.txt \
    "${COMMON_2K[@]}" --mode path_nee --max-depth 8 --nee-samples 6 \
    --firefly-clamp 8 --textures 1 --normal-maps 0 --environment none

render normal_map_off testcases/scene_bonus_mesh_texture_normal.txt \
    "${COMMON_2K[@]}" --mode path_nee --max-depth 8 --nee-samples 6 \
    --firefly-clamp 8 --textures 1 --normal-maps 0 --environment none

render normal_map_on testcases/scene_bonus_mesh_texture_normal.txt \
    "${COMMON_2K[@]}" --mode path_nee --max-depth 8 --nee-samples 6 \
    --firefly-clamp 8 --textures 1 --normal-maps 1 --environment none

render fresnel_off testcases/scene_cuda_feature_fresnel.txt \
    "${COMMON_2K[@]}" --mode path_nee --max-depth 10 --nee-samples 6 \
    --firefly-clamp 8 --environment none --fresnel 0

render fresnel_on testcases/scene_cuda_feature_fresnel.txt \
    "${COMMON_2K[@]}" --mode path_nee --max-depth 10 --nee-samples 6 \
    --firefly-clamp 8 --environment none --fresnel 1

render dispersion_off testcases/scene_cuda_feature_dispersion.txt \
    "${COMMON_2K[@]}" --mode path_nee --max-depth 14 --nee-samples 8 \
    --firefly-clamp 10 --environment none --dispersion 0 --fresnel 1

render dispersion_on testcases/scene_cuda_feature_dispersion.txt \
    "${COMMON_2K[@]}" --mode path_nee --max-depth 14 --nee-samples 8 \
    --firefly-clamp 10 --environment none --dispersion 1 --fresnel 1

render environment_off testcases/scene_cuda_feature_environment.txt \
    "${COMMON_2K[@]}" --mode path_nee --max-depth 9 --nee-samples 6 \
    --firefly-clamp 8 --environment none

render environment_metal testcases/scene_cuda_feature_environment.txt \
    "${COMMON_2K[@]}" --mode path_nee --max-depth 9 --nee-samples 6 \
    --firefly-clamp 8 --environment "$ENV"

render aa_jitter_off testcases/scene_path_area_light.txt \
    "${COMMON_2K[@]}" --mode path_nee --max-depth 8 --nee-samples 6 \
    --firefly-clamp 5 --jitter 0 --environment none

render aa_jitter_on testcases/scene_path_area_light.txt \
    "${COMMON_2K[@]}" --mode path_nee --max-depth 8 --nee-samples 6 \
    --firefly-clamp 5 --jitter 1 --environment none

render cos_uniform testcases/scene_cuda_feature_cosine_compare.txt \
    "${COMMON_2K[@]}" --mode path --max-depth 10 --nee-samples 1 \
    --firefly-clamp 12 --cos-weighted 0 --mis 0 --environment none

render cos_weighted testcases/scene_cuda_feature_cosine_compare.txt \
    "${COMMON_2K[@]}" --mode path --max-depth 10 --nee-samples 1 \
    --firefly-clamp 12 --cos-weighted 1 --mis 0 --environment none

render brdf_sampling_off testcases/scene_cuda_feature_glossy_brdf.txt \
    "${COMMON_2K[@]}" --mode path_nee --max-depth 8 --nee-samples 6 \
    --firefly-clamp 8 --ggx-sampling 0 --environment none

render brdf_sampling_on testcases/scene_cuda_feature_glossy_brdf.txt \
    "${COMMON_2K[@]}" --mode path_nee --max-depth 8 --nee-samples 6 \
    --firefly-clamp 8 --ggx-sampling 1 --environment none

render mis_off testcases/scene_cuda_feature_sampling.txt \
    "${COMMON_2K[@]}" --mode path_nee --max-depth 8 --nee-samples 4 \
    --firefly-clamp 8 --cos-weighted 1 --mis 0 --environment none

render mis_on testcases/scene_cuda_feature_sampling.txt \
    "${COMMON_2K[@]}" --mode path_nee --max-depth 8 --nee-samples 4 \
    --firefly-clamp 8 --cos-weighted 1 --mis 1 --environment none

render gamma_off testcases/scene_path_area_light.txt \
    "${COMMON_2K[@]}" --mode path_nee --max-depth 8 --nee-samples 6 \
    --firefly-clamp 5 --gamma 0 --environment none

render gamma_on testcases/scene_path_area_light.txt \
    "${COMMON_2K[@]}" --mode path_nee --max-depth 8 --nee-samples 6 \
    --firefly-clamp 5 --gamma 1 --environment none

render dof_off testcases/scene_cuda_final_showcase.txt \
    "${COMMON_2K[@]}" --mode path_nee --max-depth 9 --nee-samples 6 \
    --firefly-clamp 6 --environment "$ENV" --fresnel 1 --dispersion 1 \
    --aperture 0 --focus 6.1

render dof_on testcases/scene_cuda_final_showcase.txt \
    "${COMMON_2K[@]}" --mode path_nee --max-depth 9 --nee-samples 6 \
    --firefly-clamp 6 --environment "$ENV" --fresnel 1 --dispersion 1 \
    --aperture 0.10 --focus 6.1

render path_compare testcases/scene_path_area_light.txt \
    "${COMMON_2K[@]}" --mode path_nee --max-depth 8 --nee-samples 4 \
    --firefly-clamp 8 --environment "$ENV"

render bdpt_compare testcases/scene_path_area_light.txt \
    "${COMMON_2K[@]}" --mode bdpt --max-depth 8 --nee-samples 4 \
    --firefly-clamp 8 --environment "$ENV"

render cpu_openmp testcases/scene_cuda_feature_sampling.txt \
    --cuda 0 --mode path_nee --width 2048 --height 1152 --spp 256 \
    --max-depth 8 --nee-samples 4 --firefly-clamp 8 --openmp 1 --environment none

render cuda_on testcases/scene_cuda_feature_sampling.txt \
    "${COMMON_2K[@]}" --mode path_nee --max-depth 8 --nee-samples 4 \
    --firefly-clamp 8 --environment none

render bathroom_open_window testcases/scene_bathroom_bdpt_open_window.txt \
    "${COMMON_4K[@]}" --mode bdpt --max-depth 8 --nee-samples 4 \
    --firefly-clamp 8 --environment none --fresnel 0 --dispersion 0

render bathroom_stained_glass testcases/scene_bathroom_bdpt_open_window_colored.txt \
    "${COMMON_4K[@]}" --mode bdpt --max-depth 8 --nee-samples 4 \
    --firefly-clamp 8 --environment none --fresnel 0 --dispersion 0

render final_showcase testcases/scene_cuda_final_showcase.txt \
    "${COMMON_4K[@]}" --mode path_nee --max-depth 14 --nee-samples 8 \
    --firefly-clamp 6 --environment "$ENV" --fresnel 1 --dispersion 1 \
    --aperture 0 --focus 6.1

python3 - "$OUT_DIR" <<'PY'
from pathlib import Path
from PIL import Image, ImageStat
out = Path(__import__("sys").argv[1])
rows = []
for path in sorted(out.glob("*.png")):
    im = Image.open(path).convert("RGB")
    st = ImageStat.Stat(im)
    pix = list(im.getdata())
    total = len(pix)
    bright = sum(1 for p in pix if max(p) >= 250) / total
    dark = sum(1 for p in pix if max(p) <= 4) / total
    rows.append((path.name, im.size, st.mean, bright, dark))
with (out / "manifest.txt").open("w") as f:
    for name, size, mean, bright, dark in rows:
        f.write(f"{name} size={size[0]}x{size[1]} mean={[round(v,2) for v in mean]} bright={bright:.5f} dark={dark:.5f}\n")
print(f"Wrote {out / 'manifest.txt'}")
PY
