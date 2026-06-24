# PA1 Path Tracing Implementation Notes

## Overview

This project extends the original PA1 ray casting framework into the basic ray tracing assignment requirements and several bonus features:

- Whitted-style ray tracing: mirror reflection, glass refraction, recursive tracing, and shadow rays.
- Path tracing: diffuse, mirror, glass, glossy materials, rectangular area lights, Russian roulette termination, and NEE.
- Comparison rendering scripts and scenes for `whitted`, `path`, and `path_nee`.
- Bonus features: BRDF sampling, MIS, jittered anti-aliasing, depth of field, motion blur, gamma correction, texture/normal map support, interpolated normals, OpenMP rendering, chromatic dispersion, and BVH-accelerated mesh intersection.

The current high-quality NEE result is:

- `results/path_nee.bmp`

It is rendered from `code/testcases/scene_path_area_light.txt` with a transparent water-drop-like object in the foreground and a high-contrast striped board behind it to show refraction and chromatic dispersion.

## Modified And Added Files

## Summary Of Changes To The Original PA1 Code

- Replaced the single-pass ray casting logic with a configurable renderer.
- Kept old PA1 scenes compatible while adding recursive Whitted ray tracing.
- Added path tracing, NEE, material sampling, and area-light sampling.
- Extended scene files with new materials and new object types.
- Reworked mesh loading to support OBJ texture/normal indices and BVH traversal.
- Rendering parameters are fixed in `code/src/main.cpp` instead of being exposed as command-line flags.

### `code/src/main.cpp`

Keeps only the two required I/O arguments:

```bash
build_pa1copy/PA1 <input scene file> <output bmp/tga file>
```

All rendering parameters are now fixed inside `makeInternalRenderOptions()` in `main.cpp`. The internal presets are selected by the assignment output name:

- `whitted.bmp`: Whitted-style ray tracing, 1 SPP, max depth 8.
- `path_no_nee.bmp`: path tracing without NEE, 64 SPP, max depth 8.
- `path_nee.bmp`: path tracing with NEE, 256 SPP, max depth 12, 12 NEE samples, firefly clamp and post-filter enabled.
- `glossy.bmp`: path tracing with NEE, 256 SPP, max depth 8, 8 NEE samples.
- Original PA1 scenes `scene01` to `scene07`: raycast compatibility mode.

It delegates rendering to `Renderer` instead of doing all shading directly in `main`.

### `code/include/renderer.hpp` and `code/src/renderer.cpp`

Implements the renderer core.

Important responsibilities:

- `traceWhitted`: recursive Whitted-style rendering for diffuse, mirror, and glass materials.
- `tracePath`: Monte Carlo path tracing with Russian roulette.
- `estimateDirectLight`: NEE by sampling rectangular area lights.
- Shadow ray visibility tests with endpoint tolerance to avoid acne/noisy black dots.
- Pixel accumulation, gamma correction, and optional firefly clamp.
- Optional small post-filter for isolated path-tracing fireflies.
- Jittered pixel sampling for anti-aliasing.
- Depth-of-field rays through a lens aperture.
- Motion-blur support through ray time.
- MIS weighting between light sampling and BRDF sampling.

The previous black speckles in Whitted output were caused by shadow rays hitting the area light at the light endpoint. This is fixed by shortening finite shadow rays slightly before visibility testing.

### `code/include/material.hpp`

Extends the old PA1 Phong material into a material system with:

- `DIFFUSE`
- `MIRROR`
- `GLASS`
- `GLOSSY`
- `EMISSIVE`

It provides:

- Phong shading for Whitted direct lighting.
- BRDF evaluation for path tracing and NEE.
- BSDF sampling for diffuse, glossy, mirror, and glass paths.
- GGX BRDF sampling for glossy materials.
- Reflection and refraction helper functions.
- Texture and normal-map storage.
- Optional chromatic dispersion for glass/water materials.

Glass refraction uses the geometric normal so that rays entering and exiting a sphere choose the correct index-of-refraction ratio.

### `code/include/camera.hpp`

Extends the perspective camera with:

- Aperture sampling for depth of field.
- Focus distance support.
- Shutter-time sampling for motion blur.

The original `generateRay(point)` interface still works.

### `code/include/ray.hpp`

Adds a `time` field to rays.

This is used by moving transforms for motion blur.

### `code/include/object3d.hpp`

Adds the minimum interface needed for light sampling:

- `isEmitter`
- `area`
- `sampleSurface`

Existing geometry still works through the original `intersect` interface.

### `code/include/droplet.hpp`

Adds a water-drop primitive implemented as a surface of revolution.

The shape is defined by a 2D `(y, radius)` profile curve and revolved around the y axis. Ray intersection samples along the ray and refines sign changes with bisection; normals come from the profile derivative.

### `code/include/rectangle_light.hpp`

Adds a rectangular area light object.

It is both:

- A renderable/intersectable object, so path tracing can hit it.
- A sampleable light source, so NEE can directly sample points on it.

Scene syntax example:

```txt
RectangleLight {
    center 0 3.85 0
    u 1.4 0 0
    v 0 0 1.4
    emission 7.5 7.0 6.2
}
```

### `code/include/light.hpp`

Extends existing point and directional lights so they can return distance to the light.

This is needed for correct Whitted shadow rays:

- Point lights only test blockers before the light distance.
- Directional lights test any blocker along the ray.

### `code/include/group.hpp`

Adds emitter collection from the scene graph.

The renderer uses this to find all sampleable area lights for NEE.

### `code/include/transform.hpp`

Adds optional `Velocity` support.

When shutter time is nonzero, transformed objects move by `velocity * ray.time`, enabling motion blur.

### `code/include/mesh.hpp` and `code/src/mesh.cpp`

Replaces brute-force mesh intersection with BVH-accelerated triangle traversal.

Also extends OBJ loading to support:

- `v`
- `vt`
- `vn`
- polygon triangulation
- texture-coordinate indices
- normal indices

Meshes now support interpolated vertex normals and texture coordinates.

### `code/include/hit.hpp`

Adds texture-coordinate storage to hit records.

This is used for texture maps, normal maps, and mesh UV interpolation.

### `code/include/triangle.hpp`

Adds optional vertex-normal interpolation and UV interpolation.

### `code/include/scene_parser.hpp` and `code/src/scene_parser.cpp`

Extends scene parsing to support:

- `type diffuse|mirror|glass|glossy|emissive`
- `ior`
- `roughness`
- `emission`
- `RectangleLight`
- `Droplet`
- `texture`
- `normalMap`
- `dispersion`
- `Velocity` inside `Transform`

Old PA1 scene files remain compatible.

### `code/CMakeLists.txt`

Adds the new renderer and area light files to the build.

### `code/testcases/scene_path_area_light.txt`

Main basic-requirement comparison scene.

It includes:

- Point light for Whitted rendering.
- Rectangular area light for path tracing and NEE.
- Mirror sphere.
- Glossy sphere.
- Foreground transparent water drop generated from a revolved profile curve.
- High-contrast colored stripe board behind the transparent object to make lens inversion and dispersion visible.

### `code/testcases/scene_glossy.txt`

Glossy BRDF demonstration scene with different roughness behavior.

### `code/testcases/scene_whitted_reflect_refract_shadow.txt`

Small Whitted-specific scene for reflection, refraction, and shadow checks.

### `code/run_all.sh`

Runs the original PA1 test scenes using the new build directory `build_pa1copy`.

### `code/run_assignment.sh`

Generates assignment result images into `results/`.

Current high-quality NEE command:

```bash
build_pa1copy/PA1 testcases/scene_path_area_light.txt ../results/path_nee.bmp
```

The SPP, max depth, NEE samples, OpenMP, clamp, and post-filter settings are hard-coded in `code/src/main.cpp`.

## Current Verification

Commands used:

```bash
cd code
cmake --build build_pa1copy
bash run_all.sh
build_pa1copy/PA1 testcases/scene_path_area_light.txt ../results/path_nee.bmp
```

`bash run_all.sh` successfully rendered the original PA1 scenes.

## Notes And Limitations

- `path_no_nee.bmp` is intentionally noisy at low SPP to show the comparison against NEE.
- `path_nee.bmp` uses higher SPP and more direct-light samples for a cleaner final image.
- The glass material is an ideal refraction material without Fresnel splitting or absorption, matching the basic assignment requirement. It can show refraction, but it is not a full physically accurate glass shader.
- In the current lens-test scene, the colored stripes appear inverted inside the front transparent object. This is expected for a convex refractive shape when the background pattern is sufficiently far behind it.
- Dispersion is implemented by tracing R/G/B channels with slightly different IOR values. It is an approximation intended to make wavelength splitting visible.
- Firefly clamp is used only for final-image stability; it reduces isolated high-energy samples in glossy/path-traced output.
- The internal post-filter only replaces isolated high-luminance outliers and is meant for final presentation images, not numerical comparisons.
