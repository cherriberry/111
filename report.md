# 真实感图像渲染实验报告

## 1. 实验目标与总体完成情况

本项目在 PA1 框架上实现了 Whitted-style ray tracing、path tracing、NEE，并将主要渲染路径迁移到 CUDA。最终主图使用 CUDA path tracing + NEE + MIS，分辨率 2560x1920，512 spp。

最终图：

![final](results/cuda_features/final_showcase_hd.png)

基础四张结果也已导出 JPG，并重新渲染了 1920x1080 高分辨率版本：

- `results/whitted.jpg`，`results/whitted_hires.jpg`
- `results/path_no_nee.jpg`，`results/path_no_nee_hires.jpg`
- `results/path_nee.jpg`，`results/path_nee_hires.jpg`
- `results/glossy.jpg`，`results/glossy_hires.jpg`

## 2. 基础要求

- Ray tracing / Whitted-style：支持反射、折射和阴影，入口为 `--mode whitted`。
- Path tracing：支持多次弹射、Russian roulette、漫反射/镜面/玻璃/glossy 材质。
- NEE：矩形面积光显式采样，降低直接光噪声。
- CUDA 并行渲染：最终图和主要提高项对比图均使用 `--cuda 1` 渲染。

基础展示：

- Whitted：![whitted](results/whitted_hires.jpg)
- Path tracing without NEE：![path_no_nee](results/path_no_nee_hires.jpg)
- Path tracing with NEE：![path_nee](results/path_nee_hires.jpg)
- Glossy：![glossy](results/glossy_hires.jpg)

## 3. 提高要求与对比图说明

### CUDA 并行加速

CUDA 路径覆盖 sphere、plane、triangle mesh、rectangle light、BVH、纹理/法线贴图、环境映射、Fresnel、色散、MIS、景深、Bezier 旋转体、简化 BDPT。BVH、纹理、path tracer 等都已经在 CUDA 侧参与计算；它们属于“并行 GPU 加速”的一部分。

- CUDA：`results/cuda_features/cuda_on_compare.png`
- CPU/OpenMP：`results/cuda_features/cpu_openmp_compare.png`

### BVH 加速

BVH 是效率型提高项，同一图像应基本一致，差异主要体现在时间。原始计时中 BVH on 约 0.540s，BVH off 约 1.267s。

- off：`results/cuda_features/bvh_off_compare.png`
- on：`results/cuda_features/bvh_on_compare.png`

### 纹理贴图与法线贴图

同一平面场景中，关闭时为普通灰色材质；开启后显示 checker 纹理和法线扰动。

- off：![texture_off](results/cuda_features/texture_off_compare.png)
- on：![texture_on](results/cuda_features/texture_on_compare.png)

### 法线插值

使用 bunny_1k 自动生成面积加权顶点法线。关闭 `--mesh-normals` 时可见明显三角面分片；开启后轮廓和高光变平滑。

- off：![normal_off](results/cuda_features/normal_interp_off_compare.png)
- on：![normal_on](results/cuda_features/normal_interp_on_compare.png)

### Fresnel

玻璃球暗背景场景中，Fresnel 开启后掠射角反射增强，球边缘和右侧光源反射更明显；关闭后主要表现为折射，边缘反射较弱。

- off：![fresnel_off](results/cuda_features/fresnel_off_compare.png)
- on：![fresnel_on](results/cuda_features/fresnel_on_compare.png)

### Cosine-weighted sampling

同一 Cornell 漫反射场景、低 spp、关闭 NEE/MIS。cosine-weighted 不改变积分目标，而是让漫反射半球采样更匹配 `cos(theta)` 项。对比图中 on 版本暗部和墙面收敛更充分，漏采样造成的大面积黑斑更少。

- uniform：![cos_uniform](results/cuda_features/cos_uniform_compare.png)
- cosine-weighted：![cos_weighted](results/cuda_features/cos_weighted_compare.png)

### MIS

在 glossy 小光源场景中，MIS 使用 light sampling 与 BSDF sampling 的 power heuristic。on 版本高频噪声 proxy 从 1.684 降到 1.399，亮点更少。

- off：![mis_off](results/cuda_features/mis_off_compare.png)
- on：![mis_on](results/cuda_features/mis.png)

### BRDF / GGX 重要性采样

glossy 材质下比较 uniform hemisphere 与 GGX half-vector sampling。修正后两者亮度接近，on 版本高频噪声 proxy 从 0.871 降到 0.634。

- off：![brdf_off](results/cuda_features/brdf_sampling_off_compare.png)
- on：![brdf_on](results/cuda_features/brdf_sampling_on_compare.png)

### 色散

玻璃材质按 RGB 三通道随机选择不同 IOR。棱镜场景中开启后白光边缘分裂出蓝/红/橙色带。

- off：![disp_off](results/cuda_features/dispersion_off_compare.png)
- on：![disp_on](results/cuda_features/dispersion_on_compare.png)

### Bezier 曲线旋转体 / 参数曲面解析求交

实现了由 `(y, r)` 三次 Bezier profile 旋转得到的参数曲面。CUDA kernel 中直接对旋转体做求交和法线计算。最终图和单独展示图中均包含鸡尾酒杯/高脚杯形 Bezier 旋转体。

- 展示：![param](results/cuda_features/param_surface.png)

### 环境映射

使用球面环境贴图作为未命中光线颜色，同时在镜面/玻璃中反射折射可见。为了避免背景上下断裂，场景中也放置了一整张沙滩图作为可见背景。

- off：![env_off](results/cuda_features/environment_off_compare.png)
- on：![env_on](results/cuda_features/environment_mapping.png)

### 景深

CUDA 相机支持薄透镜采样。对比图中 off 为针孔相机，on 使用 aperture 0.10、focus 6.1，焦点附近相对清晰，前后景产生模糊。

- off：![dof_off](results/cuda_features/dof_off_compare.png)
- on：![dof_on](results/cuda_features/dof_on_compare.png)

### BDPT

未申报光子映射。当前 BDPT 为 CUDA 侧相机子路径 + 光源子路径 + 非 delta 顶点连接的简化实现，未完整实现 Veach path-space MIS。图像通常比 path tracing 偏暗，但可展示双向连接路径。

- path：![path](results/cuda_features/path_compare.png)
- BDPT：![bdpt](results/cuda_features/bdpt_compare.png)

浴室用于检查窗户和玻璃透射：open 版本窗外光源已后移到窗框后方；black 版本使用黑色挡板覆盖窗户。当前代码的 shadow / connection visibility 支持穿过 glass 并乘以 tint，但仍不是完整 caustics 模拟。

- open：![bath_open](results/cuda_features/bathroom_open_window_compare.png)
- black：![bath_black](results/cuda_features/bathroom_black_window_compare.png)

## 4. 最终图说明

最终图采用 Cornell-room 桌面静物构图：木纹桌面、完整沙滩背景图、透明有棱角 cube、较小的鸡尾酒高脚杯式 Bezier 旋转体、半透明玻璃球、镜面茶壶和反光球。茶壶使用全反射材质，并对无 `vn` 的 teapot OBJ 自动生成平滑顶点法线，避免壶身分面突起。

- PNG：`results/cuda_features/final_showcase_hd.png`
- JPG：`results/cuda_features/final_showcase_hd.jpg`
- BMP：`results/cuda_features/final_showcase_hd.bmp`
- 参数：2560x1920，512 spp，CUDA，path_nee，MIS，NEE samples 8。

## 5. 关键实现修改

- `Mesh` 增加 `generate_normals`：对没有 OBJ 顶点法线的模型生成面积加权顶点法线。
- `TriangleMesh` 增加 `ignore_mtl`：允许最终图中 teapot 忽略自带 mtl，使用场景里的 mirror 材质。
- CUDA glossy sampling 修正：关闭 GGX sampling 时使用 uniform hemisphere PDF，避免 off 对比图曝光错误。
- 浴室 open 窗外光源后移，避免白色光面贴在窗户前。
- 最终图高脚杯缩小为鸡尾酒杯比例。

## 6. 局限性

- BDPT 是简化版，没有完整 path-space MIS，复杂浴室图仍偏噪/偏暗。
- 玻璃透射阴影支持 tint transmittance，但不是完整焦散求解。
- 2560x1920、512 spp 最终图仍可见少量彩色 firefly；已通过 firefly clamp 和更高 spp 控制，但未做激进去噪以避免破坏材质细节。
