#!/usr/bin/env bash

set -euo pipefail

SCRIPT_DIR=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)
ROOT_DIR=$(cd "$SCRIPT_DIR/.." && pwd)
BUILD_DIR=${BUILD_DIR:-build_cuda}
BIN="$SCRIPT_DIR/$BUILD_DIR/PA1"
OUT_DIR="$ROOT_DIR/results/fresnel_camera_angles"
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
    local bmp="$BMP_DIR/$name.bmp"
    local png="$OUT_DIR/$name.png"
    local log="$LOG_DIR/$name.log"

    echo "[render] $name"
    "$BIN" "$SCRIPT_DIR/$scene" "$bmp" \
        --cuda 1 --mode path_nee --width "$WIDTH" --height "$HEIGHT" \
        --spp "$SPP" --max-depth "$MAX_DEPTH" --nee-samples "$NEE_SAMPLES" \
        --firefly-clamp 8 --environment none --fresnel 1 > "$log" 2>&1

    python3 - "$bmp" "$png" <<'PY'
import sys
from PIL import Image
Image.open(sys.argv[1]).convert("RGB").save(sys.argv[2])
PY
}

render 01_camera_normal_incidence testcases/scene_cuda_feature_fresnel_camera_angle_01_normal.txt
render 02_camera_oblique_incidence testcases/scene_cuda_feature_fresnel_camera_angle_02_oblique.txt
render 03_camera_grazing_incidence testcases/scene_cuda_feature_fresnel_camera_angle_03_grazing.txt

python3 - "$OUT_DIR" <<'PY'
from pathlib import Path
from PIL import Image, ImageDraw, ImageFont, ImageStat
import math
import sys

out = Path(sys.argv[1])
font = ImageFont.load_default()

panels = [
    ("01_camera_normal_incidence.png", "camera A: front view"),
    ("02_camera_oblique_incidence.png", "camera B: oblique view"),
    ("03_camera_grazing_incidence.png", "camera C: stronger oblique view"),
]

pad = 38
gap = 12
images = []
for filename, label in panels:
    im = Image.open(out / filename).convert("RGB")
    canvas = Image.new("RGB", (im.width, im.height + pad), (18, 20, 24))
    canvas.paste(im, (0, pad))
    draw = ImageDraw.Draw(canvas)
    draw.text((14, 12), label, fill=(235, 238, 242), font=font)
    images.append(canvas)

contact = Image.new("RGB", (sum(i.width for i in images) + gap * 2, max(i.height for i in images)), (12, 14, 18))
x = 0
for im in images:
    contact.paste(im, (x, 0))
    x += im.width + gap
contact.save(out / "camera_angle_contact.png")

def stats(path):
    im = Image.open(path).convert("RGB")
    stat = ImageStat.Stat(im)
    pix = list(im.getdata())
    total = len(pix)
    bright = sum(1 for p in pix if max(p) >= 245) / total
    return [round(v, 2) for v in stat.mean], bright

def schlick(theta_normal_deg, ior=1.52):
    cos_theta = math.cos(math.radians(theta_normal_deg))
    r0 = ((1.0 - ior) / (1.0 + ior)) ** 2
    return r0 + (1.0 - r0) * ((1.0 - cos_theta) ** 5)

lines = [
    "Camera-angle Fresnel experiment",
    "",
    "All renders use the same geometry, materials, lights and render options.",
    "Only PerspectiveCamera center/direction changes. Fresnel is enabled for all three.",
    "",
]
for filename, label in panels:
    mean, bright = stats(out / filename)
    lines.append(f"{filename}: {label}, mean_rgb={mean}, bright_fraction={bright:.4f}")
lines.append("")
for theta in [0, 60, 80, 88]:
    lines.append(f"Schlick glass ior=1.52, theta_from_normal={theta} deg, R={schlick(theta):.4f}")
(out / "manifest.txt").write_text("\n".join(lines) + "\n")
print(f"Wrote {out / 'manifest.txt'}")
PY

echo "Outputs written to $OUT_DIR"
