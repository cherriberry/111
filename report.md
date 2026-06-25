# 真实感图像渲染实验报告

本文参考 `真实感图像渲染报告.pdf` 的组织方式，按“代码框架、算法实现、实验对比、最终效果、问题与不足”整理当前项目。报告中的图片均来自当前仓库 `results/` 目录，路径为相对路径，可直接在本地 Markdown 预览器中打开。

## 一、代码设计框架

本项目在 PA1 光线投射框架基础上扩展为一个 CPU/CUDA 双后端的真实感渲染器。CPU 侧主要用于基础 Whitted-style ray tracing、path tracing、NEE、调试和部分对比；CUDA 侧用于主要提高项展示和最终高分辨率图像。

| 模块 | 主要文件 | 说明 |
| --- | --- | --- |
| 命令行与场景解析 | `code/src/main.cpp`, `code/src/scene_parser.cpp` | 解析渲染模式、分辨率、SPP、CUDA 开关、MIS/Fresnel/景深/色散等参数；读取 `.txt` 场景文件。 |
| 几何体与求交 | `code/include/object3d.hpp`, `sphere.hpp`, `plane.hpp`, `triangle.hpp`, `mesh.hpp`, `droplet.hpp`, `transform.hpp` | 支持球、平面、三角形、OBJ 网格、矩形光源、Bezier 轮廓旋转曲面和仿射变换。 |
| 材质与贴图 | `code/include/material.hpp`, `code/src/image.cpp` | 支持 diffuse、mirror、glass、glossy、emissive，支持纹理、法线贴图、色散参数和 GGX/Cook-Torrance 风格 BRDF。 |
| 光源 | `code/include/light.hpp`, `code/include/rectangle_light.hpp` | 支持传统点/方向光和矩形面光源；矩形面光源可设置 `visible` 与局部采样窗口 `sampleBounds`。 |
| CPU 渲染器 | `code/src/renderer.cpp`, `code/include/renderer.hpp` | 实现 Whitted、path、path_nee、近似 BDPT、OpenMP 并行、gamma、firefly clamp 和后处理亮点滤波。 |
| CUDA 渲染器 | `code/src/cuda_renderer.cpp`, `code/src/cuda_renderer_kernel.cu`, `code/include/cuda_renderer_data.hpp` | 将场景拍平成 GPU 数据结构，支持 CUDA path tracing、NEE、MIS、Fresnel、cosine-weighted sampling、环境贴图、景深、BVH 和网格贴图。 |
| 测试场景与结果 | `code/testcases/`, `results/` | 保存基础结果、CUDA feature 对比图、旧版 bonus 对比图和最终展示图。 |

构建方面，当前 `code/CMakeLists.txt` 使用 `PROJECT(PA1 LANGUAGES CXX CUDA)`，因此完整构建需要 CUDA compiler。若在无 CUDA 的机器上重新配置，需要先把 CUDA 后端改为可选编译项。

## 二、完成内容总览

| 类型 | 功能 | 当前状态 | 说明 |
| --- | --- | --- | --- |
| 基础要求 | Whitted-style ray tracing | 已实现 | 递归反射、折射、阴影。 |
| 基础要求 | Path tracing | 已实现 | 多次弹射、Russian roulette、diffuse/mirror/glass/glossy/emissive。 |
| 基础要求 | NEE | 已实现 | 对矩形面光源显式采样；透明阴影中允许穿过 glass 并乘透射 tint。 |
| 基础要求 | Glossy BRDF | 已实现 | GGX/Cook-Torrance 风格 BRDF，roughness 控制高光宽度。 |
| 提高项 | OBJ 网格、UV、顶点法线 | 已实现 | 支持 `v/vt/vn`、多边形三角化、MTL、自动生成顶点法线。 |
| 提高项 | BVH | 已实现 | CPU mesh BVH，CUDA 侧导出三角形后构建 BVH。 |
| 提高项 | 纹理贴图 | 已实现 | CPU 最近邻采样；CUDA 双线性采样。 |
| 提高项 | 法线贴图 | 已实现但切线空间简化 | 当前 tangent frame 由几何法线临时构造，没有完整使用 UV 导数。 |
| 提高项 | 抗锯齿 | 已实现 | 像素内 jittered sampling，多 SPP 平均。 |
| 提高项 | Gamma 校正 | 已实现 | `--gamma 0|1` 控制输出前的显示空间校正。 |
| 提高项 | 景深 | 已实现 | 薄透镜模型，`--aperture` 和 `--focus` 控制。 |
| 提高项 | 色散 | 已实现 | glass 材质按 RGB/光谱通道使用不同 IOR。 |
| 提高项 | CUDA 并行 | 已实现 | 主要 showcase 和 feature 对比图使用 CUDA 后端。 |
| 提高项 | MIS | CUDA 已实现 | 主要用于 path_nee 中结合 light sampling 与 BSDF-hit-light。 |
| 提高项 | Fresnel | CUDA 已实现 | Schlick Fresnel 控制 glass 反射/折射概率；CPU glass 未完整接入此开关。 |
| 提高项 | Cosine-weighted sampling | CUDA 已实现 | diffuse 半球采样从 uniform 改为匹配 `cos(theta)` 的分布。 |
| 提高项 | BDPT | 近似实现 | 有相机子路径、光源子路径和非 delta 顶点连接；没有完整 Veach path-space MIS。 |
| 额外效果 | 环境映射 | CUDA 已实现 | miss ray 采样球面环境贴图，可在反射/折射中看到环境。 |
| 提高项 | Bezier 轮廓旋转曲面 | 已实现 | 分段三次 Bezier 曲线作为 `(y, r)` 母线，绕 y 轴生成曲面；CPU/CUDA 均支持 ray marching + 二分求交。 |
| 工程辅助 | Firefly clamp、后处理亮点滤波 | 已实现 | 用于控制异常亮点；会引入一定偏差。 |

需要特别说明：当前 Bezier 曲面实现范围是“分段三次 Bezier 轮廓旋转曲面”，并非任意 Bezier patch/NURBS 的通用 Newton 求交器。代码也没有实现运动模糊、位移贴图、LoD、LightMap、Path Guiding、ReSTIR 或完整物理严格 BDPT。报告中后续均按实际实现范围描述，避免过度声明。

## 三、基础渲染算法

### 1. Whitted-style ray tracing

Whitted-style 渲染器从相机发射主光线，在最近交点处根据材质类型计算局部光照，并递归追踪镜面反射和玻璃折射。阴影通过 shadow ray 判断光源方向是否被遮挡。该模式适合验证几何求交、反射折射和基础阴影，但对于漫反射间接光照、软阴影和复杂全局光照表达能力有限。

### 2. Path tracing 与 NEE

Path tracing 使用 Monte Carlo 积分估计渲染方程。光线在表面按材质 BSDF 随机采样出射方向，并通过 Russian roulette 控制路径长度。`path` 模式主要依靠路径随机命中光源，噪声较大；`path_nee` 在非 delta 表面额外显式采样矩形面光源，显著改善直接光收敛。

### 3. Glossy BRDF

glossy 材质采用 GGX/Cook-Torrance 风格模型。roughness 越小，高光越集中，噪声也越容易集中在小区域；开启 BRDF 重要性采样后，采样方向更贴近高光分布。

基础四张高分辨率结果如下。

| Whitted | Path tracing，无 NEE |
| --- | --- |
| <img src="results/whitted_hires.jpg" width="420"> | <img src="results/path_no_nee_hires.jpg" width="420"> |

| Path tracing，有 NEE | Glossy |
| --- | --- |
| <img src="results/path_nee_hires.jpg" width="420"> | <img src="results/glossy_hires.jpg" width="420"> |

从图像上看，Whitted 图像边界清晰但缺少间接漫反射；无 NEE 的 path tracing 噪声更明显；加入 NEE 后直接光区域收敛更快；glossy 图像展示了粗糙镜面反射带来的高光扩散。

## 四、几何建模、网格与加速结构

### 1. 基本几何求交

当前求交框架以 `Object3D` 为基类，各几何体实现自己的 `intersect` 方法。球体使用二次方程求交，平面使用法向点积求交，三角形使用重心坐标求交，网格由三角形集合组成。`Transform` 通过把射线变换到物体局部坐标系，实现平移、旋转、缩放后的物体求交。

### 2. OBJ 网格、法线插值与纹理坐标

OBJ 加载器支持 `v`、`vt`、`vn`，也支持多边形扇形三角化。命中三角形后，使用重心坐标插值 UV 与顶点法线。若模型缺少 `vn`，可生成面积加权顶点法线，用于缓解低模分面感。

| 法线插值关闭 | 法线插值开启 |
| --- | --- |
| <img src="results/cuda_features/normal_interp_off_compare.png" width="420"> | <img src="results/cuda_features/normal_interp_on_compare.png" width="420"> |

开启法线插值后，兔子模型表面高光和明暗过渡更连续；关闭时可以看到更明显的三角面片分块。

### 3. BVH 加速

BVH 通过层次包围盒减少三角网格求交次数。求交时先测试包围盒，如果射线不与包围盒相交，则整棵子树都可以跳过。BVH 是效率型功能，同一场景下理论图像应基本一致，主要差别体现在渲染时间。

| BVH 关闭 | BVH 开启 |
| --- | --- |
| <img src="results/cuda_features/bvh_off_compare.png" width="420"> | <img src="results/cuda_features/bvh_on_compare.png" width="420"> |

当前 `results/cuda_features/timings.json` 中记录的同一批测试：BVH on 约 0.540 秒，BVH off 约 1.267 秒，约为 2.35 倍加速。

### 4. Bezier 轮廓旋转曲面

代码中实现了 `Droplet` 曲面，它支持 `BezierProfile` 输入：用分段三次 Bezier 曲线描述二维 `(y, r)` 母线，再绕 y 轴旋转形成三维曲面。CPU 侧在 `code/include/droplet.hpp` 中计算 Bezier 点和导数；CUDA 侧在 `code/src/cuda_renderer_kernel.cu` 中实现同样的 Bezier profile 求值，并随场景上传到 GPU。

求交方法不是直接对任意二参数 Bezier patch 建立三元 Newton 方程，而是把旋转曲面写成场函数 `F(p)=sqrt(x^2+z^2)-r(y)`，沿射线 ray marching 查找符号变化区间，再通过二分法细化交点。法线由 `dr/dy` 与旋转半径方向共同确定。因此它可以作为 Bezier 曲线旋转曲面/参数曲面建模与求交来说明，但实现范围应限定为“Bezier 轮廓旋转曲面”，不要扩展表述为任意 Bezier patch 或 NURBS 求交。

| Bezier 旋转曲面展示 |
| --- |
| <img src="results/cuda_features/param_surface.png" width="520"> |

## 五、材质、纹理与真实感效果

### 1. 纹理贴图

纹理贴图通过命中点 UV 采样图片颜色，并与材质基础色相乘。CUDA 路径中使用双线性采样，能减少最近邻采样带来的块状边界。

| 纹理关闭 | 纹理开启 |
| --- | --- |
| <img src="results/cuda_features/texture_off_compare.png" width="420"> | <img src="results/cuda_features/texture_on_compare.png" width="420"> |

### 2. 法线贴图

法线贴图通过扰动 shading normal 改变局部光照，使平面或低几何复杂度表面表现出凹凸细节。当前实现的切线空间较简化，没有完整使用三角形 UV 导数，因此适合展示效果，但不是生产级 tangent-space normal mapping。

| 法线贴图关闭 | 法线贴图开启 |
| --- | --- |
| <img src="results/bonus_compare/normal_map_off.bmp" width="360"> | <img src="results/bonus_compare/normal_map_on.bmp" width="360"> |

### 3. Fresnel 玻璃折反射

Fresnel 描述反射比例随入射角变化的现象。玻璃在正视角更多表现为透射，在掠射角反射更强。CUDA 侧使用 Schlick 近似，在反射和折射之间按概率选择路径。

| Fresnel 关闭 | Fresnel 开启 |
| --- | --- |
| <img src="results/cuda_features/fresnel_off_compare.png" width="420"> | <img src="results/cuda_features/fresnel_on_compare.png" width="420"> |

开启后，玻璃球边缘和掠射区域的反射更明显，材质更接近真实玻璃。

### 4. 色散

色散通过给 RGB/光谱通道使用略有差异的折射率，使白光穿过玻璃后产生颜色分离。当前 CPU/CUDA 均有色散相关实现；CUDA 侧通过随机选择通道并加权估计。

| 色散关闭 | 色散开启 |
| --- | --- |
| <img src="results/cuda_features/dispersion_off_compare.png" width="420"> | <img src="results/cuda_features/dispersion_on_compare.png" width="420"> |

开启后，玻璃边缘可见红、蓝等色带分离。

### 5. 环境映射

环境映射在光线未命中场景几何时，根据方向采样球面环境贴图。镜面和玻璃反射/折射路径也可以间接看到环境，增强开放场景的真实感。

| 环境映射关闭 | 环境映射开启 |
| --- | --- |
| <img src="results/cuda_features/environment_off_compare.png" width="420"> | <img src="results/cuda_features/environment_mapping.png" width="420"> |

## 六、采样、降噪与积分优化

### 1. 像素内 jitter 抗锯齿

抗锯齿通过每像素多次随机抖动采样实现。它不是后处理滤波，也不是把低分辨率图像简单放大；本质上是对像素面积积分，用更多子采样降低几何边缘的阶梯感。

| Jitter 关闭 | Jitter 开启 |
| --- | --- |
| <img src="results/bonus_compare/aa_jitter_off.bmp" width="360"> | <img src="results/bonus_compare/aa_jitter_on.bmp" width="360"> |

### 2. Cosine-weighted sampling

漫反射 BRDF 的积分中包含 `cos(theta)` 项。uniform hemisphere sampling 会把很多样本浪费在贡献较小的掠射方向；cosine-weighted sampling 让采样概率与 `cos(theta)` 成正比，能在相同 SPP 下改善漫反射收敛。

| Uniform hemisphere | Cosine-weighted |
| --- | --- |
| <img src="results/cuda_features/cos_uniform_compare.png" width="420"> | <img src="results/cuda_features/cos_weighted_compare.png" width="420"> |

### 3. GGX/BRDF 重要性采样

对于 glossy 材质，uniform 采样很难稳定命中高光方向。GGX half-vector sampling 让采样分布更贴近微表面法线分布，能够减少高光区域噪声。

| BRDF 采样关闭 | BRDF 采样开启 |
| --- | --- |
| <img src="results/cuda_features/brdf_sampling_off_compare.png" width="420"> | <img src="results/cuda_features/brdf_sampling_on_compare.png" width="420"> |

### 4. MIS

MIS 用于组合不同采样策略。当前 CUDA path_nee 中主要结合 light sampling 和 BSDF-hit-light，用 power heuristic 降低小光源、高光材质场景中的亮点噪声。

| MIS 关闭 | MIS 开启 |
| --- | --- |
| <img src="results/cuda_features/mis_off_compare.png" width="420"> | <img src="results/cuda_features/mis.png" width="420"> |

### 5. Gamma 校正

渲染器内部颜色通常在线性空间累积，而常见显示器近似 sRGB/gamma 显示。Gamma 校正把线性亮度映射到更符合显示设备和人眼感知的输出空间。不开启 gamma 时，中间调通常会显得偏暗。

| Gamma 关闭 | Gamma 开启 |
| --- | --- |
| <img src="results/bonus_compare/gamma_off.bmp" width="360"> | <img src="results/bonus_compare/gamma_on.bmp" width="360"> |

## 七、相机与光照场景效果

### 1. 景深

景深使用薄透镜相机模型。相机不再从单一点发射光线，而是在镜头圆盘上随机采样光线起点，并让光线穿过焦平面上的目标点。焦距附近物体保持相对清晰，远离焦平面的区域出现模糊。

| 景深关闭 | 景深开启 |
| --- | --- |
| <img src="results/cuda_features/dof_off_compare.png" width="420"> | <img src="results/cuda_features/dof_on_compare.png" width="420"> |

### 2. 窗口光、玻璃可见性与背景亮度

浴室场景用于检查窗户、背景光和玻璃透射阴影。open 版本保留窗外光进入室内；black 版本用黑色区域遮挡窗户，用于对比窗户光对室内照明的贡献。当前 NEE/BDPT connection visibility 允许穿过 glass 并乘 specular tint，但仍不是完整焦散求解。

| 窗口打开 | 窗口遮挡 |
| --- | --- |
| <img src="results/cuda_features/bathroom_open_window_compare.png" width="420"> | <img src="results/cuda_features/bathroom_black_window_compare.png" width="420"> |

## 八、BDPT 近似实现

BDPT 的基本思想是同时从相机和光源生成子路径，并在非 delta 顶点之间尝试连接，从而比纯 path tracing 更容易采样到某些困难光路。当前实现包含相机子路径、光源子路径、顶点连接和可见性测试，也支持连接穿过玻璃时的简化透射。

但当前 BDPT 不是完整版本：没有严格记录所有 path-space PDF，也没有完整实现 Veach 风格 MIS 权重。因此这里作为“近似 BDPT/BDPT approximation”展示，不把它描述为完整物理严格 BDPT。

| Path tracing 对比 | 近似 BDPT |
| --- | --- |
| <img src="results/cuda_features/path_compare.png" width="420"> | <img src="results/cuda_features/bdpt_compare.png" width="420"> |

从当前结果看，BDPT 对比图能够展示双向连接路径，但亮度和收敛稳定性仍不如完整实现，渲染时间也明显更高。

## 九、CUDA、OpenMP 与计时结果

CUDA 后端把场景数据拍平成连续数组，在 GPU kernel 中按像素并行追踪路径。CPU 侧使用 OpenMP 并行像素循环。小分辨率、低 SPP 的测试中，CUDA 启动和数据准备开销会削弱优势；高分辨率、多 SPP 或大量路径样本时，GPU 并行更适合承担最终渲染。

| CPU/OpenMP | CUDA |
| --- | --- |
| <img src="results/cuda_features/cpu_openmp_compare.png" width="420"> | <img src="results/cuda_features/cuda_on_compare.png" width="420"> |

`results/cuda_features/timings.json` 中记录的部分计时如下。

| 测试 | 时间 |
| --- | ---: |
| path_compare | 3.673 s |
| bdpt_compare | 23.715 s |
| bvh_on | 0.540 s |
| bvh_off | 1.267 s |
| cuda_on | 0.553 s |
| cpu_openmp | 0.570 s |

这些时间只用于说明当前测试脚本下的相对开销，不代表所有场景的最终性能。尤其是 CUDA 与 CPU/OpenMP 的小图对比时间接近，不能简单外推为固定加速比。

## 十、最终展示图

最终展示图使用 `code/testcases/scene_cuda_final_showcase.txt`，输出文件为：

- `results/cuda_features/final_showcase_hd.png`
- `results/cuda_features/final_showcase_hd.jpg`
- `results/cuda_features/final_showcase_hd.bmp`

日志参数为：`path_nee`，2560x1920，512 spp，maxDepth 10，NEE samples 8，aperture 0，focus 6。场景中包含木纹桌面、背景图、玻璃/色散物体、镜面茶壶、glossy 材质、Bezier 轮廓旋转曲面和多个矩形面光源。

| 最终展示图 |
| --- |
| <img src="results/cuda_features/final_showcase_hd.png" width="820"> |

最终图主要综合展示以下能力：CUDA path tracing、矩形面光源、贴图材质、OBJ 网格、自动法线、玻璃折射、Fresnel/色散、glossy/mirror 材质和 Bezier 轮廓旋转曲面。由于仍是随机路径追踪，玻璃和高光区域仍可能有少量 firefly 或彩色噪点。

## 十一、补充对比图索引

除上文正文中使用的 PNG 对比图外，`results/bonus_compare/` 下还保存了早期 BMP 对比图。部分 Markdown 平台不直接预览 BMP 时，可点击路径或用本地图片查看器打开。

| 功能 | 关闭/基线 | 开启/对比 |
| --- | --- | --- |
| 纹理贴图 | <img src="results/bonus_compare/texture_off.bmp" width="300"> | <img src="results/bonus_compare/texture_on.bmp" width="300"> |
| 法线贴图 | <img src="results/bonus_compare/normal_map_off.bmp" width="300"> | <img src="results/bonus_compare/normal_map_on.bmp" width="300"> |
| 顶点法线 | <img src="results/bonus_compare/vn_off.bmp" width="300"> | <img src="results/bonus_compare/vn_on.bmp" width="300"> |
| UV 关闭展示 | <img src="results/bonus_compare/uv_off.bmp" width="300"> | `texture_on.bmp` 可作为 UV/texture 开启参照 |
| BVH bunny | <img src="results/bonus_compare/bvh_bunny_off_small.bmp" width="300"> | <img src="results/bonus_compare/bvh_bunny_on_small.bmp" width="300"> |
| BVH bunny 大图 | `bvh_bunny_off_small.bmp` 可作为关闭参照 | <img src="results/bonus_compare/bvh_bunny_on.bmp" width="300"> |
| BVH 单独结果 | `bvh_on.bmp` | <img src="results/bonus_compare/bvh_on.bmp" width="300"> |
| Gamma 校正 | <img src="results/bonus_compare/gamma_off.bmp" width="300"> | <img src="results/bonus_compare/gamma_on.bmp" width="300"> |
| 景深 | <img src="results/bonus_compare/dof_off.bmp" width="300"> | <img src="results/bonus_compare/dof_on.bmp" width="300"> |
| 色散 | <img src="results/bonus_compare/dispersion_off.bmp" width="300"> | <img src="results/bonus_compare/dispersion_on.bmp" width="300"> |
| GGX 采样 | <img src="results/bonus_compare/ggx_sampling_off.bmp" width="300"> | <img src="results/bonus_compare/ggx_sampling_on.bmp" width="300"> |
| Jitter AA | <img src="results/bonus_compare/aa_jitter_off.bmp" width="300"> | <img src="results/bonus_compare/aa_jitter_on.bmp" width="300"> |

CUDA feature 目录中的所有主要 `*_compare.png` 已在正文中归档，包含：texture、normal interpolation、Fresnel、cosine-weighted sampling、BRDF sampling、MIS、dispersion、environment、DOF、BDPT、bathroom window、BVH、CUDA/OpenMP。

## 十二、当前不足与后续完善方向

1. BDPT 仍是近似版。后续如果要稳妥申报高权重 BDPT，应补全路径 PDF 记录、策略枚举和 Veach MIS 权重。
2. Bezier 曲面当前限定为轮廓旋转曲面。若要进一步加强参数曲面部分，可以补任意 Bezier patch/NURBS 的二参数曲面求交，并提供 Newton 迭代或其他求根方法的说明与对比图。
3. CPU 与 CUDA 功能不完全一致。Fresnel、cosine-weighted sampling、环境映射主要在 CUDA 侧体现；报告和答辩中需要按后端说明。
4. 法线贴图切线空间仍简化。若继续完善，应基于 UV 导数构造 tangent/bitangent。
5. 最终图仍有随机噪声和少量 firefly。可以继续增加 SPP、调节 clamp 阈值、改进 MIS/BDPT，或加入更保守的去噪后处理。
6. 构建系统依赖 CUDA compiler。若要让代码在无 CUDA 环境也能编译，应把 CUDA 后端改成 CMake option。
