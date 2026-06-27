#!/usr/bin/env bash

set -euo pipefail

SCRIPT_DIR=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)
ROOT_DIR=$(cd "$SCRIPT_DIR/.." && pwd)
BUILD_DIR=${BUILD_DIR:-build_cuda}
BIN="$SCRIPT_DIR/$BUILD_DIR/PA1"
OUT_DIR="$ROOT_DIR/results/fresnel_camera_four_angles"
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

render 01_top_camera_down_view testcases/scene_cuda_feature_fresnel_camera_four_01_top_down.txt
render 02_bottom_camera_up_view testcases/scene_cuda_feature_fresnel_camera_four_02_bottom_up.txt
render 03_level_view testcases/scene_cuda_feature_fresnel_camera_four_03_level.txt
render 04_upper_left_to_lower_right testcases/scene_cuda_feature_fresnel_camera_four_04_upper_left_down_right.txt

python3 - "$OUT_DIR" <<'PY'
from pathlib import Path
from PIL import Image, ImageDraw, ImageFont, ImageStat
import sys

out = Path(sys.argv[1])
font = ImageFont.load_default()
panels = [
    ("01_top_camera_down_view.png", "camera moved up, looking down"),
    ("02_bottom_camera_up_view.png", "camera moved down, looking up"),
    ("03_level_view.png", "level view"),
    ("04_upper_left_to_lower_right.png", "upper-left camera, looking lower-right"),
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

contact = Image.new("RGB", (sum(i.width for i in images) + gap * (len(images) - 1),
                             max(i.height for i in images)), (12, 14, 18))
x = 0
for im in images:
    contact.paste(im, (x, 0))
    x += im.width + gap
contact.save(out / "four_camera_angles_contact.png")

lines = [
    "Four-camera-angle Fresnel experiment",
    "",
    "All renders use the same geometry, materials, lights and render options.",
    "Only PerspectiveCamera center/direction changes. Fresnel is enabled for all four.",
    "",
]
for filename, label in panels:
    im = Image.open(out / filename).convert("RGB")
    stat = ImageStat.Stat(im)
    pix = list(im.getdata())
    bright = sum(1 for p in pix if max(p) >= 245) / len(pix)
    lines.append(f"{filename}: {label}, mean_rgb={[round(v, 2) for v in stat.mean]}, bright_fraction={bright:.4f}")
(out / "manifest.txt").write_text("\n".join(lines) + "\n")
print(f"Wrote {out / 'manifest.txt'}")
PY

echo "Outputs written to $OUT_DIR"
