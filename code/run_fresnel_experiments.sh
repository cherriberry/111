#!/usr/bin/env bash

set -euo pipefail

SCRIPT_DIR=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)
ROOT_DIR=$(cd "$SCRIPT_DIR/.." && pwd)
BUILD_DIR=${BUILD_DIR:-build_cuda}
BIN="$SCRIPT_DIR/$BUILD_DIR/PA1"
OUT_DIR="$ROOT_DIR/results/fresnel_experiments"
BMP_DIR="$OUT_DIR/_bmp"
LOG_DIR="$OUT_DIR/_logs"

WIDTH=${WIDTH:-1280}
HEIGHT=${HEIGHT:-960}
SPP=${SPP:-192}
MAX_DEPTH=${MAX_DEPTH:-12}
NEE_SAMPLES=${NEE_SAMPLES:-6}

mkdir -p "$OUT_DIR" "$BMP_DIR" "$LOG_DIR"

cmake --build "$SCRIPT_DIR/$BUILD_DIR" --target PA1 -j2

render() {
    local name=$1
    local scene=$2
    shift 2
    local bmp="$BMP_DIR/$name.bmp"
    local png="$OUT_DIR/$name.png"
    local log="$LOG_DIR/$name.log"

    echo "[render] $name"
    "$BIN" "$SCRIPT_DIR/$scene" "$bmp" \
        --cuda 1 --mode path_nee --width "$WIDTH" --height "$HEIGHT" \
        --spp "$SPP" --max-depth "$MAX_DEPTH" --nee-samples "$NEE_SAMPLES" \
        --firefly-clamp 8 --environment none "$@" > "$log" 2>&1

    python3 - "$bmp" "$png" <<'PY'
import sys
from PIL import Image
Image.open(sys.argv[1]).convert("RGB").save(sys.argv[2])
PY
}

render 01_same_scene_fresnel_off testcases/scene_cuda_feature_fresnel.txt --fresnel 0
render 01_same_scene_fresnel_on testcases/scene_cuda_feature_fresnel.txt --fresnel 1
render 02_water_left_glass_right testcases/scene_cuda_feature_fresnel_water_glass.txt --fresnel 1
render 03_grazing_angle_fresnel_off testcases/scene_cuda_feature_fresnel_grazing.txt --fresnel 0
render 03_grazing_angle_fresnel_on testcases/scene_cuda_feature_fresnel_grazing.txt --fresnel 1

python3 - "$OUT_DIR" <<'PY'
from pathlib import Path
from PIL import Image, ImageDraw, ImageFont, ImageStat
import math
import sys

out = Path(sys.argv[1])
font = ImageFont.load_default()

def label_panel(path, label):
    im = Image.open(path).convert("RGB")
    pad = 34
    canvas = Image.new("RGB", (im.width, im.height + pad), (18, 20, 24))
    canvas.paste(im, (0, pad))
    draw = ImageDraw.Draw(canvas)
    draw.text((14, 10), label, fill=(235, 238, 242), font=font)
    return canvas

def contact(name, panels):
    imgs = [label_panel(out / path, label) for path, label in panels]
    gap = 12
    w = sum(im.width for im in imgs) + gap * (len(imgs) - 1)
    h = max(im.height for im in imgs)
    canvas = Image.new("RGB", (w, h), (12, 14, 18))
    x = 0
    for im in imgs:
        canvas.paste(im, (x, 0))
        x += im.width + gap
    canvas.save(out / name)

contact("01_same_scene_fresnel_compare.png", [
    ("01_same_scene_fresnel_off.png", "Fresnel off"),
    ("01_same_scene_fresnel_on.png", "Fresnel on"),
])
contact("03_grazing_angle_fresnel_compare.png", [
    ("03_grazing_angle_fresnel_off.png", "Grazing experiment: Fresnel off"),
    ("03_grazing_angle_fresnel_on.png", "Grazing experiment: Fresnel on"),
])

def stats(path):
    im = Image.open(path).convert("RGB")
    st = ImageStat.Stat(im)
    return [round(v, 2) for v in st.mean]

def schlick(cos_theta, ior):
    r0 = ((1.0 - ior) / (1.0 + ior)) ** 2
    return r0 + (1.0 - r0) * ((1.0 - cos_theta) ** 5)

lines = []
lines.append("Fresnel experiment render manifest")
lines.append("")
for path in sorted(out.glob("0*.png")):
    if "compare" not in path.name:
        lines.append(f"{path.name}: mean_rgb={stats(path)}")
lines.append("")
lines.append("Schlick reflectance for glass ior=1.52.")
lines.append("Here theta_surface is the angle measured from the surface plane; theta_surface -> 0 deg means grazing incidence.")
for theta_surface in [0, 2, 5, 10, 20, 30, 60, 90]:
    cos_normal = math.sin(math.radians(theta_surface))
    lines.append(f"theta_surface={theta_surface:>2} deg, theta_normal={90-theta_surface:>2} deg, R={schlick(cos_normal, 1.52):.4f}")
(out / "manifest.txt").write_text("\n".join(lines) + "\n")
print(f"Wrote {out / 'manifest.txt'}")
PY

echo "Outputs written to $OUT_DIR"
