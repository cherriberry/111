# PA1 代码修改整理与功能分类

本文档整理目前在原始 PA1 光线投射框架上完成的代码改动，并标注每个功能属于哪一类：

- 【基础要求】：对应作业 PDF 1.2 中的 Whitted-Style 光线追踪和支持 NEE 的路径追踪。
- 【提高要求-低】：对应作业 PDF 1.3 中低权重加分项。
- 【提高要求-中】：对应作业 PDF 1.3 中中权重加分项。
- 【自加/工程辅助】：不是 PDF 明确要求的功能，主要用于调试、提高图像稳定性、组织代码或改善展示效果。

## 1. 功能分类总览

| 功能点 | 分类 | 当前实现位置 |
| --- | --- | --- |
| Whitted-style 反射、折射、阴影 | 【基础要求】 | `renderer.cpp`, `material.hpp`, `light.hpp` |
| Path tracing 多次弹射 | 【基础要求】 | `renderer.cpp`, `material.hpp` |
| Russian roulette 终止 | 【基础要求】 | `renderer.cpp` |
| 面光源 | 【基础要求】 | `rectangle_light.hpp`, `renderer.cpp` |
| NEE 光源采样 | 【基础要求】 | `renderer.cpp`, `rectangle_light.hpp` |
| 漫反射、理想反射、理想折射材质 | 【基础要求】 | `material.hpp` |
| glossy BRDF | 【基础要求】 | `material.hpp`, `renderer.cpp` |
| Whitted 与 path tracing 对比输出 | 【基础要求】 | `run_assignment.sh`, 测试场景 |
| 无 NEE 与有 NEE 对比输出 | 【基础要求】 | `run_assignment.sh`, `renderer.cpp` |
| BRDF 采样、cos-weighted 采样 | 【提高要求-低】 | `material.hpp`, `renderer.cpp` |
| MIS 多重重要性采样 | 【提高要求-低】 | `renderer.cpp` |
| 抗锯齿 | 【提高要求-低】 | `camera.hpp`, `renderer.cpp` |
| 景深 | 【提高要求-低】 | `camera.hpp`, `renderer.cpp` |
| 运动模糊 | 【提高要求-低】 | `ray.hpp`, `camera.hpp`, `transform.hpp`, `renderer.cpp` |
| 纹理贴图、法线贴图、OBJ `vt` 支持 | 【提高要求-低，部分支持】 | `material.hpp`, `hit.hpp`, `triangle.hpp`, `mesh.cpp` |
| 法向插值 | 【提高要求-低】 | `triangle.hpp`, `mesh.cpp` |
| Gamma 校正 | 【提高要求-低】 | `renderer.cpp` |
| OpenMP CPU 并行 | 【提高要求-低】 | `CMakeLists.txt`, `renderer.cpp` |
| 复杂网格模型求交加速 BVH | 【提高要求-中】 | `mesh.hpp`, `mesh.cpp` |
| 色散 | 【提高要求-中】 | `material.hpp`, `renderer.cpp` |
| 水滴曲面造型 | 【自加/工程辅助】 | `droplet.hpp`, `scene_parser.cpp` |
| 内部固定渲染 preset | 【自加/工程辅助】 | `main.cpp`, `renderer.hpp` |
| firefly clamp 与后处理滤波 | 【自加/工程辅助】 | `renderer.cpp` |
| 原 PA1 `raycast` 兼容模式 | 【自加/工程辅助】 | `renderer.cpp` |
| 作业运行脚本和文档整理 | 【自加/工程辅助】 | `run_assignment.sh`, 本文档 |

当前主要输出图像是：

```txt
results/path_nee.bmp
```

## 2. 基础要求部分

### Whitted-style 光线追踪

分类：【基础要求】

涉及文件：

- `code/src/renderer.cpp`
- `code/include/renderer.hpp`
- `code/include/material.hpp`
- `code/include/light.hpp`

完成内容：

- 实现递归反射。
- 实现递归折射。
- 实现阴影射线。
- 对漫反射表面仍使用 Phong 风格直接光照，保持 Whitted 模型特点。
- 修正 shadow ray 在光源端点附近产生的自遮挡黑点。

对应作业要求：

- 材质：反射。
- 材质：折射。
- Shadow Ray：阴影。
- Whitted-style 与路径追踪结果对比。

### 路径追踪

分类：【基础要求】

涉及文件：

- `code/src/renderer.cpp`
- `code/include/material.hpp`
- `code/include/rectangle_light.hpp`

完成内容：

- 实现 Monte Carlo path tracing。
- 漫反射表面继续随机弹射，不再只做一次局部光照。
- 支持理想反射和理想折射路径。
- 支持 `glossy` 材质路径追踪。
- 使用 Russian roulette 终止路径。
- 支持矩形面光源，路径可以直接击中光源获得 radiance。

对应作业要求：

- 无穷递归。
- 面光源。
- Russian roulette。
- PBR/蒙特卡洛积分求 radiance。
- 漫反射、理想折射、理想反射、glossy BRDF。

### NEE

分类：【基础要求】

涉及文件：

- `code/src/renderer.cpp`
- `code/include/rectangle_light.hpp`
- `code/include/object3d.hpp`
- `code/include/group.hpp`

完成内容：

- 对矩形面积光进行直接采样。
- 在 path tracing 中显式估计直接光照。
- 通过 shadow ray 判断采样光源点是否可见。
- 支持 `path` 与 `path_nee` 两种模式，用于比较无 NEE 和有 NEE 的收敛差异。

对应作业要求：

- NEE：对光源采样。
- 未实现 NEE 与实现 NEE 的路径追踪对比分析。

### glossy BRDF

分类：【基础要求】

涉及文件：

- `code/include/material.hpp`
- `code/src/renderer.cpp`

完成内容：

- 实现粗糙高光材质。
- 使用 GGX/Cook-Torrance 风格的 glossy BRDF。
- 支持 roughness 参数控制材质从接近镜面到更粗糙的变化。

说明：

- 作业 PDF 的基础要求中明确要求路径追踪支持 glossy BRDF。
- 后面“BRDF 采样”和“MIS”属于提高要求，不和 glossy BRDF 本身混为一类。

## 3. 提高要求-低

### BRDF 采样、cos-weighted 采样

分类：【提高要求-低】

涉及文件：

- `code/include/material.hpp`
- `code/src/renderer.cpp`

完成内容：

- 漫反射使用余弦半球采样。
- glossy 材质使用混合采样：
  - 50% 余弦半球采样，覆盖漫反射分量。
  - 50% GGX 采样，覆盖高光分量。
- 对应计算混合 pdf，避免 BRDF 和 pdf 不匹配导致的高方差噪声。

这部分主要用于降低右侧粗糙反光球的噪点。

### MIS 多重重要性采样

分类：【提高要求-低】

涉及文件：

- `code/src/renderer.cpp`

完成内容：

- 在 NEE 光源采样和 BRDF 采样之间使用 MIS 权重。
- 减少直接光、高光反射和 glossy 表面上的方差。
- MIS 当前在程序内部固定开启；如果要做关闭 MIS 的对比，需要修改 `code/src/main.cpp` 中的内部 preset。

### 抗锯齿

分类：【提高要求-低】

涉及文件：

- `code/include/camera.hpp`
- `code/src/renderer.cpp`

完成内容：

- 每个像素内使用 jittered sampling。
- 每像素采样数在 `code/src/main.cpp` 的内部 preset 中固定。
- 不只是简单放大再缩小的 SSAA，而是在相机射线生成阶段进行像素内随机采样。

### 景深

分类：【提高要求-低】

涉及文件：

- `code/include/camera.hpp`
- `code/src/renderer.cpp`
- `code/src/main.cpp`

完成内容：

- 支持光圈半径。
- 支持对焦距离。
- 当前默认 preset 将光圈设为 0，即最终主图不启用景深；如需展示景深，需要在 `code/src/main.cpp` 中修改内部 preset。
- 从镜头孔径上采样射线，实现离焦模糊。

### 运动模糊

分类：【提高要求-低】

涉及文件：

- `code/include/ray.hpp`
- `code/include/camera.hpp`
- `code/include/transform.hpp`
- `code/src/scene_parser.cpp`
- `code/src/renderer.cpp`

完成内容：

- `Ray` 增加 `time` 字段。
- 相机支持快门时间采样。
- `Transform` 支持 `Velocity`。
- 场景文件可以写：

```txt
Velocity vx vy vz
```

对象会按 `velocity * ray.time` 偏移，从而产生运动模糊。

### 纹理贴图、法线贴图、OBJ `vt`

分类：【提高要求-低，部分支持】

涉及文件：

- `code/include/material.hpp`
- `code/include/hit.hpp`
- `code/include/sphere.hpp`
- `code/include/triangle.hpp`
- `code/include/mesh.hpp`
- `code/src/mesh.cpp`
- `code/src/scene_parser.cpp`

完成内容：

- `Hit` 记录 UV。
- 球体支持球面 UV。
- 三角形支持 UV 插值。
- OBJ 解析支持 `vt`。
- 材质中保留 texture 和 normal map 参数。
- Whitted/Phong 局部着色路径中可以根据 UV 采样 texture 和 normal map。

说明：

- 作业 PDF 指出三角网格贴图需要支持 OBJ 文件中的 `vt`。
- 当前代码已经做了 `vt`/UV 支持和材质采样接口，但 path tracing 的 BRDF 评估目前主要仍使用材质常量色和命中法线；如果最终报告要完整申报这项加分，建议继续把 texture/normal map 接入 path tracing 的 BRDF，并专门渲染一张对比图。

### 法向插值

分类：【提高要求-低】

涉及文件：

- `code/include/triangle.hpp`
- `code/src/mesh.cpp`

完成内容：

- OBJ 解析支持 `vn`。
- 三角形命中后使用重心坐标插值顶点法线。
- 网格模型表面可显示更平滑的 shading。

### Gamma 校正

分类：【提高要求-低】

涉及文件：

- `code/src/renderer.cpp`
- `code/src/main.cpp`

完成内容：

- 输出前进行 Gamma 校正。
- 当前默认 preset 固定开启 Gamma 校正；如果要做关闭对比，需要修改 `code/src/main.cpp` 中的内部 preset。

### OpenMP CPU 并行

分类：【提高要求-低】

涉及文件：

- `code/CMakeLists.txt`
- `code/src/renderer.cpp`

完成内容：

- CMake 中查找 OpenMP。
- 渲染循环可用 OpenMP 并行计算像素。
- 是否开启 OpenMP 由 `code/src/main.cpp` 中的内部 preset 固定。
- 用于提高多采样路径追踪的渲染速度。

## 4. 提高要求-中

### 复杂网格模型及其求交加速

分类：【提高要求-中】

涉及文件：

- `code/include/mesh.hpp`
- `code/src/mesh.cpp`
- `code/include/triangle.hpp`
- `code/include/hit.hpp`

完成内容：

- 重构 OBJ 网格数据结构。
- 支持 `v`、`vt`、`vn`。
- 支持 `v`、`v/vt`、`v//vn`、`v/vt/vn` 面格式。
- 支持多边形自动三角化。
- 构建 BVH 包围盒层次结构。
- 使用 BVH 替代原始逐三角形遍历。
- 命中后插值法线和 UV。

对应作业要求：

- 复杂网格模型及其求交加速。
- 包围盒和层次结构。

### 色散

分类：【提高要求-中】

涉及文件：

- `code/include/material.hpp`
- `code/src/renderer.cpp`
- `code/src/scene_parser.cpp`

完成内容：

- glass/water 材质支持 `dispersion` 参数。
- RGB 三个通道使用略有差异的折射率。
- 透明水滴边缘可以出现轻微色散。
- 为避免递归开销爆炸，路径追踪中只在第一次色散命中处分裂 RGB，后续路径保持单通道。

对应作业要求：

- 色散。

## 5. 自加功能和工程辅助

### 统一渲染器与内部固定 preset

分类：【自加/工程辅助】

涉及文件：

- `code/src/main.cpp`
- `code/include/renderer.hpp`
- `code/src/renderer.cpp`

完成内容：

- 把原来写在 `main.cpp` 里的渲染逻辑移动到 `Renderer`。
- 程序只保留输入场景和输出图片两个 I/O 参数。
- Whitted、无 NEE、有 NEE、glossy、原 PA1 raycast 这些模式由 `code/src/main.cpp` 内部 preset 固定选择。
- 便于同一场景下生成 Whitted、无 NEE、有 NEE 的对比图。

这不是 PDF 单独要求的算法效果，但它支撑了基础要求中的对比实验。

### 原 PA1 `raycast` 兼容模式

分类：【自加/工程辅助】

涉及文件：

- `code/src/renderer.cpp`
- `code/run_all.sh`

完成内容：

- 保留原始 PA1 风格的一次求交渲染。
- 原 PA1 七个测试场景仍可运行。
- 用于确认扩展代码没有破坏基础框架。

### 水滴曲面造型

分类：【自加/工程辅助】

涉及文件：

- `code/include/droplet.hpp`
- `code/src/scene_parser.cpp`
- `code/testcases/scene_path_area_light.txt`

完成内容：

- 使用二维轮廓曲线绕 y 轴旋转生成水滴。
- 射线求交使用 ray marching 加二分细化。
- 法线由轮廓半径关于高度的导数估计。

说明：

- 这个功能主要是为了替代普通玻璃球，让折射、透镜成像和色散在最终图里更明显。
- 它没有在 PDF 里作为独立功能点列出，因此这里不把它单独归为官方提高项。

### firefly clamp 和后处理滤波

分类：【自加/工程辅助】

涉及文件：

- `code/src/renderer.cpp`

完成内容：

- firefly clamp 限制极端亮值。
- post-filter 对孤立亮点做轻量后处理。
- 两者由 `code/src/main.cpp` 中的内部 preset 固定开启或关闭。

说明：

- 这主要用于展示图降低孤立噪点。
- 它会引入偏差，不适合用于严格无偏算法对比。

### 场景和脚本整理

分类：【自加/工程辅助】

涉及文件：

- `code/run_assignment.sh`
- `code/testcases/scene_path_area_light.txt`
- `code/testcases/scene_whitted_reflect_refract_shadow.txt`
- `code/testcases/scene_glossy.txt`

完成内容：

- 准备 Whitted 功能测试场景。
- 准备 path/path_nee 对比场景。
- 准备 glossy 材质展示场景。
- 用脚本批量生成作业结果图。

## 6. 代码改动明细

### `code/src/main.cpp`

分类：【基础要求支撑】+【提高要求支撑】+【自加/工程辅助】

改动内容：

- 原始 PA1 的 `main.cpp` 直接负责遍历像素、发射相机射线、求交和着色。
- 现在改为只保留两个命令行参数：输入场景文件和输出图像文件。
- 删除了 `--mode`、`--spp`、`--max-depth`、`--openmp` 等运行时参数控制。
- 新增 `makeInternalRenderOptions()`，在程序内部写死不同输出图对应的渲染 preset。
- 根据输入/输出文件名自动选择 `raycast`、`whitted`、`path`、`path_nee` 或 glossy 展示配置。
- 创建 `SceneParser`、`Camera`、`Image` 后，把实际渲染工作交给 `Renderer`。

修改目的：

- 把渲染算法从入口函数中拆出去，避免 `main.cpp` 继续堆积算法逻辑。
- 满足“去除所有参数控制，把参数写死到程序内”的要求。
- 让作业运行方式更简单，固定为：

```bash
build_pa1copy/PA1 <scene.txt> <output.bmp>
```

生成代码的作用：

- `makeInternalRenderOptions()` 是当前所有渲染参数的集中位置。
- 例如 `path_nee.bmp` 默认使用 path tracing + NEE、256 SPP、最大深度 12、12 次 NEE 采样、OpenMP、firefly clamp 和 post-filter。
- `whitted.bmp`、`path_no_nee.bmp`、`glossy.bmp` 分别使用不同内部 preset，支撑报告中的算法对比图。
- 原 PA1 的 `scene01` 到 `scene07` 自动走 `raycast` 兼容路径，用于回归测试旧功能。

### `code/include/renderer.hpp` 和 `code/src/renderer.cpp`

分类：【基础要求】+【提高要求-低】+【提高要求-中】+【自加/工程辅助】

改动内容：

- 新增 `RenderMode`，包含 `RAYCAST`、`WHITTED`、`PATH`、`PATH_NEE`。
- 新增 `RenderOptions`，保存采样数、最大深度、随机种子、RR 概率、NEE 采样次数、OpenMP、Gamma、post-filter 等内部配置。
- 新增 `Renderer` 类，把所有渲染算法集中在一个模块中。
- 实现 `traceRaycast()`，用于兼容原 PA1 的一次求交着色。
- 实现 `traceWhitted()`，用于递归反射、折射和阴影射线。
- 实现 `tracePath()`，用于路径追踪、多次弹射、Russian roulette 和色散路径。
- 实现 `estimateDirectLight()`，用于 NEE 面光源采样。
- 实现 `occluded()` 和 `offsetPoint()`，用于阴影可见性测试和避免自相交。
- 实现 `toneMap()`，用于输出前的 Gamma 校正和颜色截断。
- 实现 `postFilterImage()`，用于最终展示图中孤立 firefly 的轻量抑制。
- 删除了外部 `parseRenderMode()` 参数解析函数，模式选择现在由 `main.cpp` 内部 preset 完成。

修改目的：

- 原 PA1 的局部着色无法表达反射、折射、多次间接光和 NEE，因此需要独立渲染器。
- Whitted 和 path tracing 的递归逻辑相对复杂，放在 `main.cpp` 中会很难维护。
- NEE、MIS、BRDF 采样、色散、后处理等功能需要共享场景、材质、光源和求交接口，因此集中在 `Renderer` 更合理。

生成代码的作用：

- `render()` 是像素级入口：对每个像素做多次采样，生成相机射线，调用对应追踪函数。
- `traceWhitted()` 支撑基础要求 1：镜面反射、玻璃折射和 shadow ray。
- `tracePath()` 支撑基础要求 2：路径追踪、Russian roulette、理想镜面/折射、glossy 和间接光。
- `estimateDirectLight()` 支撑 NEE：显式采样矩形面积光，提高收敛速度。
- MIS 权重让光源采样和 BRDF 采样不会重复计算同一条直接光路径，降低 glossy 表面的噪声。
- 色散逻辑让透明水滴的 R/G/B 通道使用略不同折射率，产生轻微色边。
- firefly clamp 和 post-filter 主要用于最终展示图，不作为严格无偏算法的一部分。

### `code/include/material.hpp`

分类：【基础要求】+【提高要求-低】+【提高要求-中】

改动内容：

- 原始材质只保存 PA1 Phong 着色需要的 diffuse/specular/shininess。
- 新增 `MaterialType`：`DIFFUSE`、`MIRROR`、`GLASS`、`GLOSSY`、`EMISSIVE`。
- 新增 emission、ior、roughness、dispersion、texture、normalMap 等字段。
- 保留 `Shade()`，用于 Whitted/Phong 直接光照。
- 新增 `evaluateBRDF()`，用于 path tracing 和 NEE 中计算 BRDF 值。
- 新增 `pdfBRDF()`，用于 MIS 和 BRDF 采样概率计算。
- 新增 `sampleBSDF()`，用于根据材质随机采样下一条路径方向。
- 新增 `reflect()`、`refract()`、`faceForward()` 等静态工具函数。
- 新增 `diffuseAt()` 和 `shadeNormal()`，用于 Whitted 路径中的纹理/法线贴图采样。

修改目的：

- 路径追踪需要基于 BRDF/PDF 的材质接口，原来的 Phong `Shade()` 不够用。
- Whitted 折射/反射和 path tracing 的理想镜面/玻璃路径都需要统一的反射、折射工具函数。
- glossy BRDF 是基础要求的一部分，同时 BRDF 采样是低级提高项，因此材质内部需要同时支持 BRDF 评估和采样。
- 色散需要玻璃/水材质保存额外的 `dispersion` 参数。

生成代码的作用：

- 漫反射材质返回 Lambert BRDF。
- 镜面和玻璃材质在 `sampleBSDF()` 中作为 delta 材质处理，直接给出唯一反射/折射方向。
- glossy 材质使用 GGX/Cook-Torrance 风格 BRDF，roughness 控制反射模糊程度。
- glossy 采样采用“50% 余弦半球 + 50% GGX”的混合策略，修复右侧粗糙反光球的明显高方差噪点。
- `dispersion` 被 `Renderer::tracePath()` 读取，用于透明水滴的 RGB 折射率差异。

### `code/include/ray.hpp`

分类：【提高要求-低】

改动内容：

- 原始 `Ray` 只保存 origin 和 direction。
- 新增 `time` 字段，并在构造函数中支持传入 ray time。
- 新增 `getTime()` 访问接口。

修改目的：

- 运动模糊需要同一个像素的不同采样射线对应不同快门时间。
- 变换节点可以根据 `ray.time` 决定对象在该时刻的位置。

生成代码的作用：

- 相机生成主射线时随机采样快门时间。
- 反射、折射和路径追踪递归射线会继续传递同一个时间值，保证一条光路中的物体位置一致。

### `code/include/camera.hpp`

分类：【提高要求-低】

改动内容：

- 保留原始 `generateRay(point)` 接口，确保旧 PA1 调用方式仍可用。
- 新增带随机数发生器和相机参数的 `generateRay()` 重载。
- 支持像素内 jitter 采样。
- 支持光圈圆盘采样和焦平面计算。
- 支持快门开闭时间之间的随机 ray time。

修改目的：

- 抗锯齿、景深和运动模糊都发生在相机射线生成阶段。
- 保留旧接口可以避免大范围修改旧代码。

生成代码的作用：

- 当 SPP 大于 1 时，每个像素内使用不同亚像素位置，降低边缘锯齿。
- 当 aperture 大于 0 时，相机射线从镜头圆盘不同位置出发并汇聚到焦平面，形成景深。
- 当 shutterOpen/shutterClose 不相等时，每条相机射线带不同时间，配合 `Transform` 的 velocity 形成运动模糊。

### `code/include/hit.hpp`

分类：【提高要求-低】+【提高要求-中支撑】

改动内容：

- 原始 `Hit` 主要保存命中距离、材质和法线。
- 新增 `texCoord` 和 `hasTexCoord`。
- 新增设置/读取 UV 的接口。

修改目的：

- 纹理贴图、法线贴图和 OBJ `vt` 支持都需要在求交结果中保存 UV。
- 三角网格求交后需要把重心插值得到的 UV 传给材质。

生成代码的作用：

- 球体、三角形、mesh 都可以在命中时写入 UV。
- 材质可以通过 `Hit` 读取 UV 进行纹理采样。
- 这也是复杂网格贴图和法线插值的公共数据通道。

### `code/include/sphere.hpp`

分类：【提高要求-低，部分支持】

改动内容：

- 在球体求交成功后，根据命中点相对球心的方向计算球面 UV。
- 将 UV 写入 `Hit`。

修改目的：

- 为球体纹理和法线贴图提供坐标。
- 让材质系统的 texture/normalMap 不只适用于三角网格。

生成代码的作用：

- Whitted 局部着色路径可以对球体使用贴图颜色或法线扰动。
- 当前 path tracing 中贴图还没有完整接入 BRDF，因此这一项在文档中标注为“部分支持”。

### `code/include/triangle.hpp`

分类：【提高要求-低】+【提高要求-中支撑】

改动内容：

- 扩展三角形存储结构，允许保存每个顶点的法线和 UV。
- 求交时计算重心坐标。
- 命中后用重心坐标插值顶点法线。
- 命中后用重心坐标插值 UV。

修改目的：

- 原始三角形只有面法线，复杂 OBJ 模型会呈现明显的平面切面感。
- OBJ 的 `vn` 和 `vt` 需要传递到求交结果中。

生成代码的作用：

- 支持法向插值，提高网格模型表面平滑度。
- 支持 UV 插值，为三角网格纹理和法线贴图提供数据。
- 为 mesh BVH 中每个三角形的准确命中信息提供基础。

### `code/include/mesh.hpp` 和 `code/src/mesh.cpp`

分类：【提高要求-中】+【提高要求-低支撑】

改动内容：

- 重构 OBJ 读取逻辑。
- 支持 `v` 顶点、`vt` 纹理坐标、`vn` 顶点法线。
- 支持 `v`、`v/vt`、`v//vn`、`v/vt/vn` 多种 face 写法。
- 支持多边形 face 自动三角化。
- 新增三角形索引结构，保存 position/texcoord/normal 的索引。
- 新增 AABB 包围盒结构。
- 新增 BVH 节点结构。
- 构建 BVH 后再进入渲染循环。
- 求交时先遍历 BVH，再只测试可能命中的三角形。

修改目的：

- 原始 mesh 逐三角形遍历，复杂模型求交开销很高。
- 中级提高项要求复杂网格模型和包围盒层次求交加速。
- 贴图、法向插值都依赖 OBJ 的 `vt` 和 `vn` 数据。

生成代码的作用：

- `mesh.cpp` 现在负责把 OBJ 文件解析成内部三角网格。
- BVH 在渲染前构建，用空间层次结构减少每条射线测试的三角形数量。
- 命中三角形后，根据重心坐标插值法线和 UV，写入 `Hit`。
- 这部分代码支撑复杂网格模型求交加速，也支撑低级提高项中的法向插值和 OBJ `vt`。

### `code/include/rectangle_light.hpp`

分类：【基础要求】

改动内容：

- 新增矩形面积光类。
- 实现普通射线求交。
- 实现 `area()`。
- 实现 `sampleSurface()`。
- 材质使用 emissive 类型返回 emission。

修改目的：

- 基础路径追踪要求实现面光源，因为普通 path tracing 需要有非零概率打到光源。
- NEE 需要能够直接在光源表面采样一个点。

生成代码的作用：

- 路径追踪射线直接命中矩形光时返回 emission。
- NEE 每次从矩形光上随机取一个点，计算几何项、pdf 和可见性。
- 当前主场景的顶部光源就是这个矩形面积光。

### `code/include/droplet.hpp`

分类：【自加/工程辅助】

改动内容：

- 新增一个水滴几何体。
- 使用二维 `(y, radius)` 轮廓曲线绕 y 轴旋转形成水滴曲面。
- 使用 ray marching 查找射线和隐式轮廓之间的符号变化。
- 使用二分法细化交点。
- 根据轮廓半径对高度的导数估算法线。

修改目的：

- 之前使用普通玻璃球时，水滴/透镜视觉特征不明显。
- 水滴形状比球体更适合展示折射、上下倒置成像和色散边缘。

生成代码的作用：

- 场景文件中可以写 `Droplet { ... }`。
- 渲染时透明水滴作为真实几何参与求交、反射和折射。
- 水滴不是贴图效果，而是会改变穿过它的光线方向。

### `code/include/transform.hpp`

分类：【提高要求-低】

改动内容：

- 在 Transform 节点中增加 velocity。
- 求交时根据 `ray.getTime()` 对变换位置做时间偏移。
- 场景解析器支持在 Transform 中读取 `Velocity vx vy vz`。

修改目的：

- 运动模糊需要对象在快门期间移动。
- 通过 Transform 层实现，可以让已有物体不需要各自重写运动逻辑。

生成代码的作用：

- 当相机射线带有不同 time 时，同一个 moving transform 在不同采样中位置不同。
- 多次采样平均后形成运动模糊。

### `code/include/scene_parser.hpp` 和 `code/src/scene_parser.cpp`

分类：【基础要求支撑】+【提高要求支撑】+【自加/工程辅助】

改动内容：

- 扩展材质解析，支持 `type diffuse|mirror|glass|glossy|emissive`。
- 支持 `ior`、`roughness`、`dispersion`、`emission`。
- 支持 `texture` 和 `normalMap`/`bumpMap`。
- 支持解析 `RectangleLight`。
- 支持解析 `Droplet`。
- 支持解析 Transform 内部的 `Velocity`。

修改目的：

- 新增材质、光源和几何体都需要从 scene txt 中声明。
- 保持旧 PA1 场景文件可用，同时扩展新语法支撑大作业功能。

生成代码的作用：

- 场景文件可以直接指定不同物体是 diffuse、mirror、glass、glossy 或 emissive。
- `scene_path_area_light.txt` 可以创建矩形光、水滴、色散玻璃材质和 glossy 球。
- `scene_glossy.txt` 和 Whitted 测试场景可以复用同一个解析框架。

支持的新场景语法包括：

```txt
type diffuse|mirror|glass|glossy|emissive
ior
roughness
dispersion
emission
texture
normalMap
RectangleLight
Droplet
Velocity
```

### `code/CMakeLists.txt`

分类：【提高要求-低】+【自加/工程辅助】

改动内容：

- 将新增的 `src/renderer.cpp` 加入 PA1 可执行文件。
- 保持 `src/mesh.cpp` 等源文件参与构建。
- 添加 OpenMP 查找和链接逻辑。

修改目的：

- 新增渲染器源文件后，CMake 必须知道它需要编译。
- OpenMP 是低级提高项，也能显著缩短高 SPP 渲染时间。

生成代码的作用：

- `cmake --build build_pa1copy` 可以编译完整的新渲染器。
- 如果系统支持 OpenMP，渲染循环可以并行执行。

### `code/run_all.sh`

分类：【自加/工程辅助】

改动内容：

- 使用 `build_pa1copy` 构建目录。
- 继续渲染原始 PA1 的七个测试场景。
- 调用程序时只传输入场景和输出图片，不再传渲染参数。

修改目的：

- 确认新增路径追踪框架没有破坏原 PA1 基础场景。
- 在参数写死后，旧场景仍然可以自动走 raycast 兼容模式。

生成代码的作用：

- 一键回归测试原 PA1 场景。
- 生成 `code/output/scene01.bmp` 到 `scene07.bmp`。

### `code/run_assignment.sh`

分类：【基础要求支撑】+【提高要求展示】+【自加/工程辅助】

改动内容：

- 负责构建工程。
- 创建 `results` 目录。
- 生成 `whitted.bmp`、`path_no_nee.bmp`、`path_nee.bmp`、`glossy.bmp`。
- 参数写死后，脚本只传 scene 路径和 output 路径。

修改目的：

- 作业报告需要 Whitted/path/path_nee 的对比图。
- 用脚本保证生成结果的流程固定可复现。

生成代码的作用：

- `whitted.bmp` 用于展示基础要求 1。
- `path_no_nee.bmp` 用于展示没有 NEE 时的高噪声收敛。
- `path_nee.bmp` 用于展示最终主结果。
- `glossy.bmp` 用于展示 glossy BRDF 和采样效果。

## 7. 场景和结果

### `code/testcases/scene_path_area_light.txt`

分类：【基础要求展示】+【提高要求展示】+【自加展示】

改动内容：

- 设置主相机、背景、点光源和矩形面积光。
- 创建镜面球、透明水滴、glossy 粗糙反射球。
- 添加彩色条纹背景板。
- 水滴材质设置为 glass/water 风格，包含 `ior 1.333` 和 `dispersion`。
- 右侧 glossy 球调节了 diffuse/specular/roughness，用于减轻噪声并展示模糊反射。

修改目的：

- 用同一个场景支持 Whitted、无 NEE path tracing、有 NEE path tracing 的对比。
- 让镜面、折射、glossy、面光源、NEE、色散都能在一张图中被观察到。
- 彩色条纹板用于检查水滴透镜是否产生反转和折射偏移。

生成场景的作用：

- 【基础要求】点光源用于 Whitted 直接光照和阴影对比。
- 【基础要求】矩形面积光用于 path tracing 和 NEE。
- 【基础要求】镜面球、透明折射物体、glossy 球分别展示核心材质。
- 【提高要求-中】透明水滴启用色散。
- 【自加】水滴造型和彩色条纹背景增强最终展示效果。

### `code/testcases/scene_whitted_reflect_refract_shadow.txt`

分类：【基础要求展示】

改动内容：

- 新增一个小型 Whitted 测试场景。
- 包含镜面、玻璃和可产生阴影的物体布局。

修改目的：

- 单独验证基础要求 1，不受复杂 path tracing 噪声影响。

生成场景的作用：

- 镜面反射。
- 玻璃折射。
- 阴影射线。

### `code/testcases/scene_glossy.txt`

分类：【基础要求展示】+【提高要求-低展示】

改动内容：

- 新增 glossy 材质展示场景。
- 用 roughness 和 specular 设置突出粗糙反射效果。

修改目的：

- 单独检查 glossy BRDF 和 BRDF 采样。
- 便于和普通 diffuse/mirror 材质区分。

生成场景的作用：

- glossy BRDF 效果。
- BRDF 采样对噪声的影响。
- roughness 改变后材质从接近镜面到更粗糙的变化。

### `results/path_nee.bmp`

分类：【基础要求最终图】+【提高要求展示】+【自加展示】

生成内容：

- 【基础要求】path tracing + NEE。
- 【基础要求】面光源、镜面、折射、glossy。
- 【提高要求-中】色散。
- 【自加】水滴造型和彩色条纹背景板。
- 【自加】post-filter/firefly 抑制后的展示效果。

生成目的：

- 作为当前最终展示图。
- 用于观察 NEE 后的收敛效果、水滴透镜效果、glossy 反射和色散。
- 当前图像分辨率来自场景相机设置，为 `180 x 140`；如果最终报告需要更高展示质量，可以提高场景宽高和 `main.cpp` 内部 preset 中的 SPP。

## 8. 文档和验证

### `IMPLEMENTATION_NOTES.md`

分类：【自加/工程辅助】

改动内容：

- 新增/更新英文实现说明。
- 记录渲染器、材质、几何、场景解析和验证命令。
- 已同步说明当前渲染参数写死在 `code/src/main.cpp`，不再通过命令行开关控制。

生成文档的作用：

- 作为实现过程记录。
- 可以为报告中的“代码逻辑”和“实现功能”部分提供素材。

### `CODE_CHANGES_SUMMARY.md`

分类：【自加/工程辅助】

改动内容：

- 当前这份中文整理文档。
- 按基础要求、提高要求和自加功能点分类。
- 详细说明每个主要源码文件改了什么、为什么改、生成代码有什么作用。

生成文档的作用：

- 方便后续写实验报告。
- 方便检查哪些功能属于官方基础项、哪些属于提高项、哪些只是工程辅助。

已经做过的检查：

```bash
cd code
cmake --build build_pa1copy
bash run_all.sh
```

主结果图生成命令：

```bash
cd code
build_pa1copy/PA1 testcases/scene_path_area_light.txt ../results/path_nee.bmp
```

## 9. 需要注意的文件

- `code/build_pa1copy/` 是 CMake 生成的构建目录，里面的 `.o`、`Makefile`、可执行文件等不是手写代码。
- `results/path_nee.bmp` 是渲染结果，不是源码。
- `../PA2/code/include/revsurface.hpp` 在父目录的 git 状态里也显示为修改，但它不属于本次 PA1 工作范围。
- 内部 post-filter 主要用于最终展示图的孤立亮点抑制；如果做严格无偏对比，应在 `code/src/main.cpp` 中关闭这个内部选项并提高采样数。
