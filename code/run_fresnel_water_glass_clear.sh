#!/usr/bin/env bash

set -euo pipefail

SCRIPT_DIR=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)
ROOT_DIR=$(cd "$SCRIPT_DIR/.." && pwd)
BUILD_DIR=${BUILD_DIR:-build_cuda}
BIN="$SCRIPT_DIR/$BUILD_DIR/PA1"
OUT_DIR="$ROOT_DIR/results/fresnel_water_glass_clear"
BMP_DIR="$OUT_DIR/_bmp"
LOG_DIR="$OUT_DIR/_logs"

WIDTH=${WIDTH:-1280}
HEIGHT=${HEIGHT:-960}
SPP=${SPP:-192}
MAX_DEPTH=${MAX_DEPTH:-12}
NEE_SAMPLES=${NEE_SAMPLES:-6}

mkdir -p "$OUT_DIR" "$BMP_DIR" "$LOG_DIR"

cmake --build "$SCRIPT_DIR/$BUILD_DIR" --target PA1 -j2

BMP="$BMP_DIR/water_left_glass_right_clear.bmp"
PNG="$OUT_DIR/water_left_glass_right_clear.png"
LOG="$LOG_DIR/water_left_glass_right_clear.log"

"$BIN" "$SCRIPT_DIR/testcases/scene_cuda_feature_fresnel_water_glass_clear.txt" "$BMP" \
    --cuda 1 --mode path_nee --width "$WIDTH" --height "$HEIGHT" \
    --spp "$SPP" --max-depth "$MAX_DEPTH" --nee-samples "$NEE_SAMPLES" \
    --firefly-clamp 8 --environment none --fresnel 1 > "$LOG" 2>&1

python3 - "$BMP" "$PNG" "$OUT_DIR/water_left_glass_right_clear_labeled.png" "$OUT_DIR/manifest.txt" <<'PY'
import sys
from pathlib import Path
from PIL import Image, ImageDraw, ImageFont, ImageStat

bmp, png, labeled, manifest = map(Path, sys.argv[1:])
im = Image.open(bmp).convert("RGB")
im.save(png)

font = ImageFont.load_default()
pad = 42
canvas = Image.new("RGB", (im.width, im.height + pad), (18, 20, 24))
canvas.paste(im, (0, pad))
draw = ImageDraw.Draw(canvas)
draw.text((im.width * 0.24, 14), "water  ior=1.333", fill=(230, 245, 255), font=font)
draw.text((im.width * 0.66, 14), "glass  ior=1.52", fill=(255, 242, 225), font=font)
canvas.save(labeled)

stat = ImageStat.Stat(im)
manifest.write_text(
    "Clear water/glass Fresnel comparison\n\n"
    "Same stripe pattern is placed behind both spheres.\n"
    "Left sphere: water, ior=1.333. Right sphere: glass, ior=1.52.\n"
    f"mean_rgb={[round(v, 2) for v in stat.mean]}\n"
)
print(f"Wrote {manifest}")
PY

echo "Outputs written to $OUT_DIR"
