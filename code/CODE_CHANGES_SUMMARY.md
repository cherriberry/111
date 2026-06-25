# PA1 代码修改整理与功能分类

本文档按当前源码整理在原始 PA1 光线投射框架上完成的修改，并标注功能属于作业 PDF 中的哪一类。

分类说明：

- 【基础要求】：对应 Whitted-Style 光线追踪和支持 NEE 的路径追踪。
- 【提高要求-低】：对应 PDF 1.3 中低权重加分项。
- 【提高要求-中】：对应 PDF 1.3 中中权重加分项。
- 【提高要求-高】：对应 PDF 1.3 中高权重加分项。
- 【自加/工程辅助】：主要用于展示、调试、稳定图像或工程组织。
- 【未完成/不建议声明】：源码中没有完整实现，或当前实现不足以作为该加分项申报。

## 1. 功能总表

| 功能点 | 分类 | 当前状态 | 主要位置 | 说明 |
| --- | --- | --- | --- | --- |
| Whitted-style 反射、折射、阴影 | 【基础要求】 | 已实现 | `renderer.cpp`, `material.hpp`, `light.hpp` | CPU 路径支持递归镜面/玻璃和 shadow ray；CUDA 路径也支持 Whitted 模式。 |
| Path tracing 多次弹射 | 【基础要求】 | 已实现 | `renderer.cpp`, `cuda_renderer_kernel.cu`, `material.hpp` | 支持漫反射、理想反射、玻璃、glossy、emissive。 |
| Russian roulette | 【基础要求】 | 已实现 | `renderer.cpp`, `cuda_renderer_kernel.cu` | 深度 3 以后按 `rrProb` 或 throughput 做终止。 |
| 矩形面光源 | 【基础要求】 | 已实现 | `rectangle_light.hpp`, `scene_parser.cpp`, `renderer.cpp`, `cuda_renderer.cpp` | 既可被相机看见，也可作为面积光源采样；支持 `visible` 和 `sampleBounds`。 |
| NEE 光源采样 | 【基础要求】 | 已实现 | `renderer.cpp`, `cuda_renderer_kernel.cu` | 对矩形面积光做直接采样并进行可见性测试。 |
| Whitted / path / path_nee 对比模式 | 【基础要求】 | 已实现 | `main.cpp`, `renderer.hpp`, `renderer.cpp` | `--mode whitted|path|path_nee`，也保留内部 preset。 |
| Glossy BRDF | 【基础要求】 | 已实现 | `material.hpp`, `cuda_renderer_kernel.cu` | 使用 GGX/Cook-Torrance 风格 BRDF，roughness 控制粗糙度。 |
| BVH 网格求交加速 | 【提高要求-中】 | 已实现 | `mesh.hpp`, `mesh.cpp`, `cuda_renderer.cpp`, `cuda_renderer_kernel.cu` | CPU mesh 有 BVH；CUDA 导出三角形后也构建 BVH。 |
| OBJ `v/vt/vn` 和多边形三角化 | 【提高要求-中/低】 | 已实现 | `mesh.cpp`, `triangle.hpp` | 支持纹理坐标、顶点法线、多边形扇形三角化。 |
| 三角网格纹理贴图 | 【提高要求-低】 | 已实现 | `material.hpp`, `mesh.cpp`, `image.cpp`, `cuda_renderer_kernel.cu` | 支持 scene material 的 `texture` 和 MTL 的 `map_Kd`；CUDA 侧使用双线性采样，CPU 侧为最近邻采样。 |
| 三角网格法线贴图 | 【提高要求-低】 | 已实现但切线空间简化 | `material.hpp`, `mesh.cpp`, `cuda_renderer_kernel.cu` | 支持 `normalMap`/`bumpMap`/MTL normal map；当前 tangent frame 由几何法线临时构造，没有使用 UV 导数。 |
| 法向插值 | 【提高要求-低】 | 已实现 | `triangle.hpp`, `mesh.cpp`, `cuda_renderer.cpp` | 命中三角形后用重心坐标插值 `vn`。 |
| Gamma 校正 | 【提高要求-低】 | 已实现 | `renderer.cpp`, `cuda_renderer_kernel.cu`, `main.cpp` | `--gamma 0|1` 控制。 |
| OpenMP CPU 并行 | 【提高要求-低】 | 已实现 | `renderer.cpp`, `CMakeLists.txt` | CPU 渲染循环使用 OpenMP。 |
| CUDA GPU 并行加速 | 【提高要求-中】 | 已实现但依赖 CUDA 编译环境 | `cuda_renderer.cpp`, `cuda_renderer_kernel.cu`, `CMakeLists.txt` | `--cuda 1` 启用；当前 CMake 要求 CUDA compiler。 |
| 抗锯齿 | 【提高要求-低】 | 已实现 | `renderer.cpp`, `cuda_renderer_kernel.cu` | 每像素内 jittered sampling，多 SPP 平均；不是后处理 SSAA。 |
| 景深 | 【提高要求-低】 | 已实现 | `camera.hpp`, `cuda_renderer_kernel.cu`, `main.cpp` | `--aperture` 和 `--focus` 控制；默认 aperture 为 0。 |
| 色散 | 【提高要求-中】 | 已实现 | `renderer.cpp`, `cuda_renderer_kernel.cu`, `scene_parser.cpp` | glass 材质支持 `dispersion`；CPU 侧 RGB 分裂，CUDA 侧随机选择光谱通道并加权。 |
| Fresnel / Schlick 玻璃折反射 | 正文点名加分项 | CUDA 已实现；CPU 玻璃未接入 | `cuda_renderer_kernel.cu`, `main.cpp` | `--fresnel 0|1` 只影响 CUDA BSDF；CPU glass 仍是折射或全反射。 |
| Cosine-weighted sampling | 【提高要求-低】 | CUDA 已实现；CPU 未接入 | `cuda_renderer_kernel.cu`, `main.cpp` | `--cos-weighted 0|1` 只影响 CUDA diffuse/light subpath 采样；CPU diffuse 仍为 uniform hemisphere。 |
| MIS | 【提高要求-低】 | CUDA path_nee 已实现；CPU BDPT 只有简化权重 | `cuda_renderer_kernel.cu`, `renderer.cpp`, `main.cpp` | CUDA 使用 power heuristic 连接 light sampling 与 BSDF-hit-light；CPU `bdptMISWeight` 是按策略数平均的近似。 |
| BDPT | 【提高要求-高】 | 已实现近似版本 | `renderer.cpp`, `cuda_renderer_kernel.cu`, `renderer.hpp` | 有 camera subpath、light subpath、顶点连接和可见性测试；MIS/pdf 不是完整 PBRT 级 BDPT，报告中建议写“简化/近似 BDPT”。 |
| 环境映射 | 额外效果 | CUDA 已实现 | `scene_parser.cpp`, `cuda_renderer.cpp`, `cuda_renderer_kernel.cu` | `Background { texture ... }` 或 `--environment <image>`；CPU miss 仍返回纯背景色。 |
| 双线性纹理采样 | 自加/质量提升 | CUDA 已实现；CPU 未实现 | `cuda_renderer_kernel.cu`, `material.hpp` | CUDA `sampleTexture` 双线性；CPU `sampleImage` 最近邻。 |
| 透明阴影/玻璃可见性透射 | 自加/质量提升 | 已实现 | `renderer.cpp`, `cuda_renderer_kernel.cu` | NEE/BDPT 连接时允许穿过 glass 并乘 specular tint。 |
| Bezier 轮廓旋转曲面 | 【提高要求-中】 | 已实现 | `droplet.hpp`, `scene_parser.cpp`, `cuda_renderer_kernel.cu` | 使用分段三次 Bezier 曲线作为 `(y, r)` 母线，绕 y 轴旋转生成曲面；ray marching + 二分求交。实现范围是旋转曲面，不是任意 Bezier patch/NURBS。 |
| 矩形光源局部采样窗口 | 自加/工程辅助 | 已实现 | `rectangle_light.hpp`, `scene_parser.cpp`, `cuda_renderer.cpp` | `sampleBounds` 可只采样矩形光源子区域，用于窗户或局部补光。 |
| Firefly clamp | 自加/工程辅助 | 已实现 | `renderer.cpp`, `cuda_renderer_kernel.cu` | `--firefly-clamp` 限制异常亮值；会引入偏差。 |
| 后处理亮点滤波 | 自加/工程辅助 | 已实现 | `renderer.cpp` | `--post-filter 1` 对孤立亮点做 3x3 滤波。 |
| 原 PA1 raycast 兼容模式 | 自加/工程辅助 | 已实现 | `renderer.cpp`, `main.cpp` | 原 scene01-scene07 自动走兼容路径。 |
| 任意 Bezier patch / NURBS 求交 | 【提高要求-中】 | 未完成/不建议声明 | - | 当前已实现 Bezier 轮廓旋转曲面，但没有实现任意二参数 Bezier patch 或 NURBS 的通用 Newton 求交器。 |
| 运动模糊 | 【提高要求-低】 | 未实现 | - | `Ray` 没有 time 字段，`Transform` 没有 Velocity，不能声明。 |
| LoD、位移贴图、LightMap、风格化、超分辨率、Path Guiding、ReSTIR、SDF tracing | 加分项 | 未实现 | - | 当前源码未覆盖。 |

## 2. 基础要求实现

### Whitted-style 光线追踪

涉及文件：

- `code/src/renderer.cpp`
- `code/src/cuda_renderer_kernel.cu`
- `code/include/material.hpp`
- `code/include/light.hpp`

完成内容：

- 镜面材质递归反射。
- 玻璃材质递归折射，全反射时走反射方向。
- 漫反射表面使用 Phong 风格直接光照。
- 对点光源和方向光执行 shadow ray 遮挡判断。
- CUDA Whitted 模式使用同一套 flattened scene 数据。

### Path tracing 与 NEE

涉及文件：

- `code/src/renderer.cpp`
- `code/src/cuda_renderer_kernel.cu`
- `code/include/material.hpp`
- `code/include/rectangle_light.hpp`
- `code/include/object3d.hpp`
- `code/include/group.hpp`

完成内容：

- Monte Carlo path tracing。
- 漫反射、镜面、玻璃、glossy、emissive 材质。
- Russian roulette 终止。
- 矩形面光源直接命中和 NEE 显式采样。
- `path` 与 `path_nee` 模式可用于无 NEE / 有 NEE 对比。
- 可见性测试中增加玻璃透射路径，减少透明物体导致的硬黑阴影。

### Glossy BRDF

涉及文件：

- `code/include/material.hpp`
- `code/src/cuda_renderer_kernel.cu`

完成内容：

- GGX/Cook-Torrance 风格 BRDF。
- roughness 控制高光范围。
- glossy 材质支持 BRDF 采样。
- glossy BRDF 计算中使用 Schlick 形式的 Fresnel 项。

## 3. 提高要求和额外效果

### 复杂网格和 BVH

涉及文件：

- `code/include/mesh.hpp`
- `code/src/mesh.cpp`
- `code/include/triangle.hpp`
- `code/src/cuda_renderer.cpp`
- `code/src/cuda_renderer_kernel.cu`

完成内容：

- OBJ `v`、`vt`、`vn` 解析。
- OBJ `mtllib` / `usemtl` / `map_Kd` / normal map 解析。
- 多边形面片自动三角化。
- CPU mesh BVH。
- CUDA 侧导出所有三角形后构建独立 BVH。
- 命中后插值顶点法线和 UV。

### 纹理和法线贴图

涉及文件：

- `code/include/material.hpp`
- `code/src/image.cpp`
- `code/src/mesh.cpp`
- `code/src/cuda_renderer.cpp`
- `code/src/cuda_renderer_kernel.cu`

完成内容：

- 支持 PPM、TGA、PNG、JPG/JPEG 读取。
- scene material 支持 `texture` 和 `normalMap`/`bumpMap`。
- MTL 支持 `map_Kd` 和多种 normal map 字段。
- CPU path 使用材质贴图和法线贴图参与 BRDF。
- CUDA path 支持双线性纹理采样和贴图化 emissive 材质。

限制：

- CPU 纹理采样是最近邻。
- normal map 切线空间较简化，没有用三角形 UV 导数生成 tangent/bitangent。

### CUDA GPU 渲染后端

涉及文件：

- `code/include/cuda_renderer.hpp`
- `code/include/cuda_renderer_data.hpp`
- `code/src/cuda_renderer.cpp`
- `code/src/cuda_renderer_kernel.cu`
- `code/CMakeLists.txt`

完成内容：

- CPU scene graph flatten 到 CUDA 数组。
- 支持 sphere、plane、droplet、triangle mesh、visible rectangle light。
- CUDA 侧 BVH 遍历。
- CUDA path/path_nee/whitted/近似 bdpt。
- CUDA 支持 texture、normal map、environment map、MIS、Fresnel、cos-weighted、dispersion、DOF。

注意：

- 当前 CMake 使用 `PROJECT(PA1 LANGUAGES CXX CUDA)`，编译环境必须有 CUDA compiler。
- 在没有 `nvcc`/CUDA compiler 的机器上，完整重新配置会失败。

### BDPT 近似实现

涉及文件：

- `code/include/renderer.hpp`
- `code/src/renderer.cpp`
- `code/src/cuda_renderer_kernel.cu`

完成内容：

- `--mode bdpt` 模式。
- camera subpath 生成。
- light subpath 生成。
- 非 delta 顶点之间连接。
- 连接路径可见性测试。
- 连接穿过玻璃时做简化 transmittance。

限制：

- 当前 MIS 权重是按策略数量的简化权重，不是完整路径空间 PDF 的 balance/power heuristic。
- light subpath 发射和路径 pdf 记录较简化。
- 建议在报告中称为“简化 BDPT/BDPT approximation”，不要声明为完整物理严格 BDPT。

### 采样和降噪相关

涉及文件：

- `code/src/renderer.cpp`
- `code/src/cuda_renderer_kernel.cu`
- `code/src/main.cpp`

完成内容：

- 像素内 jittered sampling 抗锯齿。
- CUDA diffuse 支持 cosine-weighted sampling。
- CUDA path_nee 支持 MIS。
- Firefly clamp。
- CPU 后处理亮点滤波。

限制：

- CPU diffuse 仍使用 uniform hemisphere。
- CPU path_nee 没有完整 MIS。

### Fresnel、色散、环境映射

涉及文件：

- `code/src/cuda_renderer_kernel.cu`
- `code/src/renderer.cpp`
- `code/src/scene_parser.cpp`
- `code/src/cuda_renderer.cpp`

完成内容：

- CUDA glass BSDF 使用 Schlick Fresnel 在反射/折射之间随机选择。
- CPU/CUDA glass 支持 `dispersion`。
- CUDA miss ray 可采样球面环境贴图。
- `Background` 支持 `texture` / `environment` / `envmap` 字段。
- 命令行支持 `--environment <image>`，也支持 `none/off/0` 关闭。

限制：

- CPU glass 没有接入 `options.fresnel`。
- CPU miss ray 不采样环境贴图。

### 景深和相机采样

涉及文件：

- `code/include/camera.hpp`
- `code/src/cuda_renderer_kernel.cu`
- `code/src/main.cpp`

完成内容：

- `--aperture` 设置光圈半径。
- `--focus` 设置焦距。
- CPU 和 CUDA 均在镜头圆盘上采样 ray origin。

限制：

- 默认 aperture 为 0，最终图若要展示景深需要显式开启。

## 4. 新增场景和资源

新增或扩展的测试场景包括：

- `scene_path_area_light.txt`：path/path_nee/色散/水滴/面光源基础展示。
- `scene_glossy.txt`：glossy BRDF 展示。
- `scene_bonus_mesh_texture_normal.txt`：OBJ 纹理和法线贴图展示。
- `scene_bonus_bvh_bunny.txt`：BVH 网格展示。
- `scene_bathroom_glass_nee_demo.txt`：玻璃和 NEE 场景。
- `scene_bathroom_bdpt_env_window.txt`：BDPT/环境贴图/窗户光场景。
- `scene_cuda_feature_sampling.txt`：CUDA sampling/MIS/cos-weighted 对比用场景。
- `scene_cuda_feature_fresnel.txt`：CUDA Fresnel 对比用场景。
- `scene_cuda_feature_environment.txt`：CUDA environment map 展示。
- `scene_cuda_feature_dispersion.txt`：CUDA 色散展示。
- `scene_cuda_feature_param_surface.txt`：Bezier 轮廓旋转曲面展示；注意实现范围是旋转曲面，不是任意 Bezier patch/NURBS。
- `scene_cuda_final_showcase.txt`：最终综合展示场景。

新增资源包括背景图、环境图、贴图化 mesh 和 showcase 脚本等。

## 5. 当前不应过度声明的内容

以下内容不要在报告中写成“已完整实现”，除非后续继续补代码：

- 任意 Bezier patch/NURBS 求交：当前已有 Bezier 轮廓旋转曲面，但没有任意二参数 Bezier patch/NURBS 的 Newton 求交。
- 运动模糊：没有 ray time、shutter sampling 或 velocity transform。
- 完整 MIS BDPT：当前 BDPT 是简化实现。
- CPU Fresnel/cos-weighted/environment：这些主要在 CUDA 路径。
- 位移贴图、LoD、LightMap、风格化渲染、超分辨率、Path Guiding、ReSTIR、Lumen SDF tracing。

## 6. 命令行开关摘要

常用开关：

```bash
--mode raycast|whitted|path|path_nee|bdpt
--width <pixels> --height <pixels>
--spp <samples> --max-depth <bounces> --seed <value>
--nee-samples <samples> --firefly-clamp <value>
--aperture <radius> --focus <distance>
--openmp 0|1 --cuda 0|1
--post-filter 0|1 --gamma 0|1
--bvh 0|1 --mesh-uv 0|1 --mesh-normals 0|1
--textures 0|1 --normal-maps 0|1
--dispersion 0|1 --jitter 0|1 --ggx-sampling 0|1
--mis 0|1 --cos-weighted 0|1 --fresnel 0|1
--environment <image|none>
```

其中 `--mis`、`--cos-weighted`、`--fresnel`、`--environment` 主要在 CUDA 渲染路径中体现。

## 7. 构建注意事项

当前 `code/CMakeLists.txt` 启用了 CUDA 语言：

```cmake
PROJECT(PA1 LANGUAGES CXX CUDA)
```

因此完整构建需要 CUDA compiler。没有 CUDA compiler 的环境会在 CMake 配置阶段失败。若需要在无 CUDA 环境下构建，需要后续把 CUDA 后端改成可选编译项。
