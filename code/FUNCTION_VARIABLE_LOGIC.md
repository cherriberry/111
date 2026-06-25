# 功能实现逻辑、函数与变量说明

本文档按当前源码梳理项目的主要实现逻辑。重点覆盖答辩和维护时最容易被问到的内容：每个模块做什么、核心函数做什么、关键变量表示什么、各个功能点如何在代码里落地。

代码主线可以概括为：`main.cpp` 解析命令行和默认参数 -> `SceneParser` 读取场景 -> `Renderer` 选择 CPU 或 CUDA 后端 -> 几何体求交、材质采样、光源采样共同估计像素颜色 -> `Image` 保存结果。

## 1. 程序入口与渲染参数

位置：`code/src/main.cpp`、`code/include/renderer.hpp`

### 1.1 `RenderMode`

`RenderMode` 是渲染模式枚举：

| 枚举值 | 含义 |
| --- | --- |
| `RAYCAST` | 原 PA1 兼容模式，只做一次求交和直接光照。 |
| `WHITTED` | Whitted-style 递归光线追踪，支持镜面反射、玻璃折射和阴影。 |
| `PATH` | 普通路径追踪，不做显式直接光源采样。 |
| `PATH_NEE` | 路径追踪 + NEE，显式采样矩形面光源。 |
| `BDPT` | 近似双向路径追踪，连接相机子路径和光源子路径。 |

`renderModeName(RenderMode mode)` 把枚举转成日志字符串，如 `path_nee`、`bdpt`。

### 1.2 `RenderOptions`

`RenderOptions` 是渲染控制参数集合，CPU 和 CUDA 都读取它：

| 字段 | 作用 |
| --- | --- |
| `mode` | 当前渲染模式。 |
| `spp` | 每像素样本数。路径追踪中每个像素会发射 `spp` 条相机光线并平均。 |
| `maxDepth` | 最大路径深度或递归深度，防止无限反射/折射。 |
| `seed` | 随机数种子，用于可复现实验。 |
| `rrProb` | Russian roulette 存活概率。深度大于等于 3 后使用。 |
| `neeSamples` | NEE 每次直接采样的面光源样本数；BDPT 中也复用为 light subpath 数量。 |
| `fireflyClamp` | 限制异常亮值，减少 firefly，但会引入偏差。 |
| `apertureRadius` | 光圈半径；为 0 时无景深。 |
| `focusDistance` | 景深焦距。 |
| `openmp` | CPU 渲染循环是否启用 OpenMP。 |
| `postFilter` | 是否开启 3x3 孤立亮点后处理滤波。 |
| `gammaCorrect` | 输出前是否执行 gamma 1/2.2 校正。 |
| `dispersion` | 是否启用玻璃色散。 |
| `jitter` | 多 SPP 时是否做像素内随机抖动抗锯齿。 |
| `cuda` | 是否优先使用 CUDA 后端。 |
| `mis` | CUDA path_nee 中是否使用 MIS 权重。 |
| `cosWeighted` | CUDA diffuse 是否使用 cosine-weighted hemisphere sampling。 |
| `fresnel` | CUDA glass 是否使用 Schlick Fresnel 随机选择反射/折射。 |
| `useBVH` | 网格求交是否启用 BVH。 |
| `useTextures` | 是否启用纹理贴图。 |
| `useNormalMaps` | 是否启用法线贴图。 |
| `useGGXSampling` | glossy 材质是否使用 GGX half-vector 重要性采样。 |
| `environmentTexture` | 命令行指定的环境贴图路径；`none/off/0` 表示关闭。 |

### 1.3 `main.cpp` 函数

| 函数 | 作用 | 关键变量 |
| --- | --- | --- |
| `contains(text, needle)` | 判断字符串是否包含子串，用于根据输入/输出文件名选择默认 preset。 | `text` 是被查找字符串，`needle` 是目标子串。 |
| `makeInternalRenderOptions(inputFile, outputFile)` | 构造默认渲染参数。原 PA1 场景走 `RAYCAST`；`whitted` 输出走 `WHITTED`；`path_no_nee` 输出走 `PATH`；默认走高质量 `PATH_NEE`。 | `options` 是最终返回的参数集；`inputFile/outputFile` 决定 preset。 |
| `printUsage()` | 打印命令行帮助。 | 无核心渲染变量。 |
| `parseMode(value, mode)` | 把命令行字符串转换成 `RenderMode`。 | `value` 是用户输入，`mode` 是输出枚举引用。 |
| `parseBool(value)` | 将 `1/true/on/yes` 解析成 true，其它值为 false。 | `value` 是命令行布尔字符串。 |
| `main(argc, argv)` | 程序入口。读取场景路径和输出路径，解析选项，设置全局开关，创建 `SceneParser/Image/Renderer`，最后保存图片。 | `inputFile/outputFile` 是输入输出路径；`overrideWidth/overrideHeight` 覆盖场景分辨率；`useBVH/useMeshUV/useMeshNormals/useTextures/useNormalMaps/useGGXSampling` 会同步到 `Mesh`/`Material` 静态开关和 `RenderOptions`。 |

`main` 中几个容易混淆的变量：

- `useBVH`、`useMeshUV`、`useMeshNormals` 是 CPU mesh 的静态全局控制，最终写入 `Mesh::useBVH`、`Mesh::useTexCoords`、`Mesh::useVertexNormals`。
- `useTextures`、`useNormalMaps`、`useGGXSampling` 是材质采样开关，最终写入 `Material::useTextures`、`Material::useNormalMaps`、`Material::useGGXSampling`。
- `overrideWidth/overrideHeight` 只在两个都大于 0 时生效，否则保持场景文件里的分辨率。

## 2. 场景解析

位置：`code/include/scene_parser.hpp`、`code/src/scene_parser.cpp`

### 2.1 `SceneParser` 成员变量

| 变量 | 含义 |
| --- | --- |
| `file` | 当前打开的场景文件句柄。 |
| `camera` | 场景相机，当前主要是 `PerspectiveCamera`。 |
| `background_color` | 未命中场景时的背景颜色。 |
| `environment_texture` | 场景文件中 `Background` 指定的环境贴图路径。 |
| `source_directory` | 场景文件所在目录，用于解析相对资源路径。 |
| `num_lights` / `lights` | 传统点光源/方向光数量和数组，主要用于 raycast/Whitted。 |
| `num_materials` / `materials` | 场景材质数量和数组。 |
| `owned_materials` | 解析 `RectangleLight` 时动态创建的 emissive 材质，由 parser 负责释放。 |
| `current_material` | `Group` 中当前 `MaterialIndex` 选中的材质。 |
| `group` | 根场景对象，里面包含所有几何体、变换和光源对象。 |

### 2.2 路径工具函数

| 函数 | 作用 |
| --- | --- |
| `directoryOf(path)` | 取路径所在目录。 |
| `joinPath(base, path)` | 把资源相对路径接到场景目录下；绝对路径保持不变。 |
| `fileExists(path)` | 检查文件是否存在。 |
| `resolveResourcePath(sourceDir, path)` | 先按场景目录解析资源，找不到再回退到原路径。 |

### 2.3 解析函数

| 函数 | 作用 | 关键变量 |
| --- | --- | --- |
| `parseFile()` | 顶层解析入口，按 token 读取 `PerspectiveCamera`、`Background`、`Lights`、`Materials`、`Group`。 | `token` 是当前语法关键词。 |
| `parsePerspectiveCamera()` | 读取相机 `center/direction/up/angle/width/height`，创建 `PerspectiveCamera`。 | `angle_degrees` 转成 `angle_radians`。 |
| `parseBackground()` | 读取背景颜色和环境贴图路径。 | `background_color`、`environment_texture`。 |
| `parseLights()` | 读取传统 `DirectionalLight` 和 `PointLight` 数组。 | `num_lights`、`count`。 |
| `parseDirectionalLight()` | 读取方向光方向和颜色。 | `direction` 是光照方向，`color` 是光强。 |
| `parsePointLight()` | 读取点光源位置和颜色。 | `position` 是光源位置。 |
| `parseMaterials()` | 读取材质数组。 | `num_materials`、`count`。 |
| `parseMaterial()` | 读取材质类型、颜色、IOR、roughness、emission、texture、normalMap。 | `diffuseColor/specularColor/emissionColor` 是基础材质颜色；`ior` 是玻璃折射率；`roughness` 控制 glossy；`dispersion` 控制色散强度；`filename/normalFilename` 是贴图路径。 |
| `parseObject(token)` | 根据对象 token 分发到具体对象解析函数。 | `answer` 是返回的 `Object3D*`。 |
| `parseGroup()` | 读取对象数量并构建场景层次；遇到 `MaterialIndex` 时更新 `current_material`。 | `num_objects` 是目标对象数，`count` 是已加入对象数。 |
| `parseSphere()` / `parsePlane()` / `parseTriangle()` | 读取基础几何体。 | 分别读取 `center/radius`、`normal/offset`、三角形三个顶点。 |
| `parseRectangleLight()` | 读取矩形面光源，并创建 emissive 材质。 | `center/u/v` 定义矩形；`emission` 是发光颜色；`visible` 控制是否作为可见几何；`sampleBounds` 控制只采样局部区域。 |
| `parseDroplet()` | 读取 Bezier/折线轮廓旋转曲面。 | `center/radius/stretch/thickness/preset/profile` 控制水滴或杯状曲面形状。 |
| `parseTriangleMesh()` | 读取 OBJ 网格路径和过滤/平滑法线选项。 | `skipObjects/skipMaterials` 跳过指定 OBJ group/material；`generateMissingVertexNormals` 自动生成顶点法线；`ignoreMaterials` 忽略 MTL。 |
| `parseTransform()` | 读取变换矩阵并包裹一个子对象。 | `matrix` 是 object-to-world 变换；代码按读取顺序右乘缩放/旋转/平移。 |
| `getToken()` | 读取下一个空白分隔 token。 | `token` 是输出缓冲区。 |
| `readVector3f()` / `readFloat()` / `readInt()` | 读取基础数据类型。 | 读取失败会 assert。 |

## 3. 相机和图像

### 3.1 `Camera` / `PerspectiveCamera`

位置：`code/include/camera.hpp`

| 成员/函数 | 作用 |
| --- | --- |
| `center` | 相机世界坐标。 |
| `direction` | 相机朝向，归一化。 |
| `horizontal` | 屏幕横向基向量，由 `direction x up` 得到。 |
| `up` | 屏幕纵向基向量。 |
| `width/height` | 输出分辨率。 |
| `angle_y/angle_x` | 纵向/横向视角弧度。`angle_x` 根据宽高比计算。 |
| `generateRay(point)` | 生成穿过像素坐标的 pinhole ray。 |
| `generateRay(point, rng, apertureRadius, focusDistance)` | 景深版本：先算 pinhole 方向，再在镜头圆盘上采样 `lensOffset`，让 ray 指向焦平面点。 |
| `rayDirection(point)` | 把像素坐标转换为世界空间 ray 方向。 |

景深关键变量：

- `r = apertureRadius * sqrt(rand)` 保证圆盘面积均匀采样。
- `theta` 是圆盘极角。
- `lensOffset` 是镜头采样点相对相机中心的偏移。
- `focusPoint = center + ray_dir * focusDistance` 是焦平面上的目标点。

### 3.2 `Image`

位置：`code/include/image.hpp`、`code/src/image.cpp`

| 函数/变量 | 作用 |
| --- | --- |
| `width/height` | 图像尺寸。 |
| `data` | `Vector3f` 像素数组，按 `data[y * width + x]` 存储 RGB 浮点颜色。 |
| `GetPixel(x,y)` / `SetPixel(x,y,color)` | 读取/写入像素。 |
| `SetAllPixels(color)` | 初始化整张图。 |
| `LoadImage(filename)` | 根据扩展名分发到 PPM/TGA/PNG/JPEG 加载器。 |
| `SaveImage(filename)` | 根据扩展名保存，常用 BMP/TGA/PPM。 |
| `LoadPPM/LoadTGA/LoadPNGImage/LoadJPEGImage` | 读取不同图片格式，供纹理、法线贴图、环境贴图使用。 |
| `SaveBMP/SavePPM/SaveTGA` | 输出渲染结果。 |

## 4. CPU 渲染器

位置：`code/include/renderer.hpp`、`code/src/renderer.cpp`

### 4.1 `Renderer` 成员变量

| 变量 | 含义 |
| --- | --- |
| `scene` | 指向 `SceneParser`，用于访问相机、背景、光源、材质和根 group。 |
| `options` | 当前渲染参数。 |
| `emitters` | 从根 group 收集到的可采样发光对象，目前主要是有面积的 `RectangleLight`。 |

### 4.2 CPU 辅助函数

| 函数 | 作用 |
| --- | --- |
| `maxComponent(v)` | 返回 RGB 三个通道最大值，Russian roulette 可用它估计 throughput 强度。 |
| `clamp01(v)` | 把 RGB 夹到 `[0,1]`。 |
| `offsetPoint(p, normal, direction)` | 沿法线正/反方向偏移 `kEps`，避免 shadow acne 和自相交。 |
| `occluded(origin, direction, maxDistance)` | 发射 shadow ray，判断指定距离前是否被任意物体遮挡。 |
| `visibilityTransmittance(origin, direction, maxDistance)` | 连接光源/BDPT 时的可见性测试；允许穿过 glass，并把玻璃 `specularColor` 当作透射 tint 乘到 throughput。遇到非 glass 阻挡返回黑色。 |
| `toneMap(color)` | 非负截断、gamma 校正、clamp 到 `[0,1]`。 |
| `postFilterImage(image)` | 对孤立高亮像素做 3x3 邻域滤波，降低 firefly。 |

### 4.3 `Renderer::render(Image &image)`

这是 CPU/CUDA 统一入口：

1. 如果 `options.cuda` 为 true，先调用 `renderCuda(scene, options, image)`。
2. CUDA 成功则可选执行 `postFilterImage` 后返回。
3. CUDA 不支持或失败，则回退 CPU。
4. CPU 模式中遍历每个像素 `(x,y)`。
5. 每个像素循环 `samples = options.spp` 次。
6. 用 `options.seed + y * width * samples + x * samples + s` 构造每个样本的独立随机数。
7. 如果 `jitter` 开启，`dx/dy` 在 `[0,1)` 内随机；否则固定 0.5。
8. 相机生成 ray 后按 `mode` 分发到 `traceRaycast`、`traceWhitted`、`traceBDPT` 或 `tracePath`。
9. 平均样本，应用 `fireflyClamp`、`toneMap`，写入图片。

关键局部变量：

- `color`：当前像素所有样本累积 radiance。
- `samples`：实际 SPP。
- `rng`：当前像素样本随机数生成器。
- `dx/dy`：像素内采样偏移。
- `pixelColor`：平均后的线性颜色。

### 4.4 `traceRaycast`

原 PA1 兼容路径：

- 与场景求最近交。
- 未命中返回背景色。
- 命中后遍历传统 `Light`，调用材质 `Shade` 做局部 Phong 光照。
- 如果命中 emissive 材质，额外加 emission。

它不做递归反射、路径追踪或 NEE。

### 4.5 `traceWhitted`

Whitted 递归逻辑：

1. 深度超过 `maxDepth` 返回黑色。
2. 未命中返回背景色。
3. 命中 emissive 直接返回 emission。
4. mirror：计算反射方向，递归 `traceWhitted`，乘镜面颜色。
5. glass：尝试折射；全反射时改用反射；递归结果乘 specular tint。
6. 其它材质：对传统点/方向光做 shadow ray，可见则调用 `Shade`。

关键变量：

- `depth`：递归深度。
- `hitPoint`：交点世界坐标。
- `normal`：几何/插值法线。
- `wo`：从表面指向相机/上一跳的方向。
- `n`：`faceForward` 后用于偏移和着色的法线。
- `distanceToLight`：点光源为有限距离，方向光为无穷远。
- `shadowDistance`：比真实光源距离略短，避免 shadow ray 命中光源端点。

### 4.6 `tracePath`

CPU 路径追踪递归函数：

1. 深度达到 `maxDepth` 返回黑色。
2. 未命中返回背景色。
3. 命中 emissive：如果是第一跳、上一跳是 delta、或当前是普通 `PATH` 模式，则返回 emission；否则返回黑色，避免 NEE 重复计数。
4. `PATH_NEE` 且非 delta 材质时调用 `estimateDirectLight`。
5. 如果是 glass 且开启色散：RGB 三个通道分别用 `ior+d`、`ior`、`ior-d` 折射，只取对应通道结果。
6. 调用 `material->sampleBSDF` 采样下一跳。
7. 深度大于等于 3 后 Russian roulette：随机终止或把后续贡献除以 `rr` 补偿。
8. 递归追踪下一跳，乘 `sample.weight` 加到 `radiance`。

关键变量：

- `lastBounceDelta`：上一跳是否 mirror/glass，用来决定直接命中光源是否计入。
- `spectralChannel`：色散递归中当前通道，`-1` 表示未拆分。
- `surfaceColor`：纹理采样后的当前表面颜色。
- `radiance`：当前节点估计出的直接光 + 间接光。
- `sample.weight`：`BRDF * cos / pdf` 或 delta 材质 tint。
- `rr`：Russian roulette 存活概率。

### 4.7 NEE：`estimateDirectLight`

对当前非 delta 表面显式采样矩形面光源：

1. 从 `emitters` 中随机选一个光源。
2. 在光源表面采样 `lightSample.position`。
3. 计算表面到光源方向 `wi`、距离平方 `distance2`。
4. 检查表面余弦 `cosSurface` 和光源背面余弦 `cosLight`。
5. 用 `occluded` 测试无遮挡。
6. 把面积 pdf 转成当前点的方向 pdf：`lightPdf = pdfArea * selectPdf * distance2 / cosLight`。
7. 计算 `brdf = material->evaluateBRDF(...)`。
8. 累加 `emission * brdf * cosSurface / lightPdf`。
9. 最后除以 `sampleCount`。

关键变量：

- `selectPdf = 1 / emitters.size()`：选中某个光源的概率。
- `lightSample.pdfArea = 1 / sampleArea`：光源面积采样 pdf。
- `lightPdf`：转换到立体角/方向域后的 pdf。

### 4.8 近似 BDPT 数据结构与函数

`Renderer::BDPTVertex` 字段：

| 字段 | 含义 |
| --- | --- |
| `position` | 路径顶点交点位置。 |
| `normal` | 面向上一跳的 shading normal。 |
| `prevDir` | 从当前顶点指向上一顶点的方向，即 BRDF 的出射方向 `wo`。 |
| `beta` | 从路径起点到当前顶点的 throughput。 |
| `surfaceColor` | 纹理后的表面颜色。 |
| `material` | 当前顶点材质。 |
| `delta` | 是否 mirror/glass。delta 顶点不能用普通面积连接。 |
| `emissive` | 当前顶点是否发光。 |

BDPT 函数：

| 函数 | 作用 |
| --- | --- |
| `traceBDPT(ray, rng)` | 总入口。生成相机子路径，计入 specular-emissive/specular-environment，直接连接光源，生成多条 light subpath 并连接顶点。 |
| `generateCameraSubpath(ray, rng, vertices, escapedRadiance)` | 从相机 ray 出发生成路径顶点。遇到未命中且路径为空或上一顶点是 delta 时，把背景贡献写入 `escapedRadiance`。 |
| `generateLightSubpath(rng, vertices)` | 从随机面光源表面点出发，在光源半球采样方向，生成光源路径顶点。初始 `beta` 除以选光源、选面积、选方向的 pdf。 |
| `connectToLight(vertex, cameraDepth, rng)` | 从相机路径某个非 delta 顶点直接采样光源，类似 NEE，但乘 `vertex.beta`、透明可见性和简化 MIS 权重。 |
| `connectVertices(cameraVertex, cameraDepth, lightVertex, lightDepth)` | 连接相机路径顶点和光源路径顶点，计算两端 BRDF、几何项、透明可见性和 throughput。 |
| `bdptMISWeight(cameraDepth, lightDepth)` | 简化权重：`1 / (1 + cameraDepth + lightDepth)`，不是严格 Veach MIS。 |

BDPT 关键变量：

- `cameraPath`：相机子路径顶点数组。
- `lightPath`：光源子路径顶点数组。
- `escapedRadiance`：相机路径经过 delta 后打到背景/环境的贡献。
- `lightPathCount`：每个样本生成的 light subpath 数，取 `max(1, options.neeSamples)`。
- `lightConnections`：所有 camera-light 顶点连接贡献累积。
- `geometry = cosCamera * cosLight / distance2`：路径连接几何项。
- `tr`：透明可见性透射颜色。

注意：当前 BDPT 是近似实现，没有完整记录 path-space PDF，也没有完整 Veach MIS 权重。报告中应称为“近似 BDPT”。

## 5. 材质系统

位置：`code/include/material.hpp`

### 5.1 `MaterialType`

| 类型 | 含义 |
| --- | --- |
| `DIFFUSE` | 漫反射。 |
| `MIRROR` | 理想镜面反射，delta 分布。 |
| `GLASS` | 理想玻璃折射/反射，delta 分布。 |
| `GLOSSY` | GGX/Cook-Torrance 风格粗糙高光材质。 |
| `EMISSIVE` | 发光材质。 |

### 5.2 `BSDFSample`

| 字段 | 含义 |
| --- | --- |
| `direction` | 采样出的下一跳方向。 |
| `weight` | 该样本的贡献权重，通常为 `BRDF * cos / pdf`。 |
| `pdf` | 采样该方向的概率密度。 |
| `valid` | 样本是否有效。 |
| `delta` | 是否来自 mirror/glass 这种 delta 分布。 |

### 5.3 `Material` 成员变量

| 变量 | 含义 |
| --- | --- |
| `diffuseColor` | 基础漫反射/底色。 |
| `specularColor` | 镜面或玻璃 tint，也用作 glossy F0。 |
| `emissionColor` | 发光颜色。非零表示 emissive。 |
| `texture` | 颜色纹理贴图。 |
| `normalMap` | 法线贴图。 |
| `shininess` | Phong 高光指数，主要用于 Whitted/兼容着色。 |
| `ior` | 玻璃折射率。 |
| `roughness` | glossy 粗糙度，下限 0.02。 |
| `dispersion` | 色散强度，控制 RGB 通道 IOR 差异。 |
| `type` | 材质类型。 |
| `useTextures` | 静态开关，禁用后忽略所有颜色纹理。 |
| `useNormalMaps` | 静态开关，禁用后忽略法线贴图。 |
| `useGGXSampling` | 静态开关，控制 glossy 是否使用 GGX 重要性采样。 |

### 5.4 `Material` 主要函数

| 函数 | 作用 |
| --- | --- |
| `Shade(ray, hit, dirToLight, lightColor)` | Phong 风格直接光照：漫反射项 + specularColor * pow(specular, shininess)。用于 raycast/Whitted。 |
| `evaluateBRDF(wi, wo, normal, surfaceColor)` | 计算 diffuse 或 glossy BRDF。diffuse 返回 `surfaceColor/pi`；glossy 计算 GGX D、Smith G、Schlick F 并加 diffuse。 |
| `diffuseAt(hit)` | 如果启用纹理且 hit 有 UV，就采样 `texture`；否则返回 `diffuseColor`。 |
| `shadeNormal(hit)` | 如果启用 normal map 且 hit 有 UV，将贴图 RGB 映射到 `[-1,1]`，用临时 tangent/bitangent 转到世界空间；否则返回 hit normal。 |
| `pdfBRDF(wi, wo, normal)` | 返回当前材质采样该方向的 pdf。diffuse CPU 当前是 uniform hemisphere 的 `1/(2pi)`；glossy 是 GGX half-vector pdf。 |
| `sampleBSDF(wo, normal, surfaceColor, rng)` | 按材质类型采样下一跳。mirror 反射，glass 折射/全反射，diffuse 半球采样，glossy GGX 或半球采样。 |
| `reflect(incident, normal)` | 反射方向公式 `incident - 2 dot(incident, normal) normal`。 |
| `refract(incident, normal, materialIor, refracted)` | 根据 Snell 定律计算折射方向；全反射返回 false。 |
| `faceForward(normal, wo)` | 保证法线朝向出射方向 `wo` 所在半球。 |
| `uniformSampleHemisphere(normal, rng)` | 在法线半球均匀采样方向。 |
| `sampleGGXReflection(wo, normal, rng)` | 采样 GGX half-vector，再反射 `-wo` 得到 glossy 下一跳。 |
| `sampleImage(image, uv)` | CPU 纹理采样，使用最近邻并处理 UV wrapping。 |

## 6. 几何、求交与光源

### 6.1 `Ray` 和 `Hit`

位置：`code/include/ray.hpp`、`code/include/hit.hpp`

- `Ray` 保存 `origin` 和 `direction`，`pointAtParameter(t)` 返回 `origin + t * direction`。
- `Hit` 保存当前最近交点：`t`、`material`、`normal`、`texCoord` 和 `hasTexCoord`。
- `Hit::set(...)` 更新最近交点信息；带 UV 的重载会设置 `hasTexCoord=true`。

### 6.2 `Object3D` / `Group`

位置：`code/include/object3d.hpp`、`code/include/group.hpp`

| 函数/变量 | 作用 |
| --- | --- |
| `Object3D::material` | 对象默认材质。 |
| `intersect(r,h,tmin)` | 所有几何体必须实现的求交接口。 |
| `isEmitter()` | 默认用材质是否 emissive 判断是否发光。 |
| `area()` | 可采样面积；普通几何默认 0。 |
| `sampleSurface(rng)` | 面光源采样接口；普通几何默认返回无效。 |
| `Group::objects` | 子对象数组。 |
| `Group::intersect` | 遍历所有子对象，让 `Hit` 保持最近交点。 |
| `Group::collectEmitters` | 递归收集 `isEmitter && area>0` 的对象，供 NEE/BDPT 使用。 |

### 6.3 基础几何

| 类/函数 | 实现逻辑 | 关键变量 |
| --- | --- | --- |
| `Sphere::intersect` | 将 ray 方向归一化，投影球心到 ray，判断最近距离是否小于半径，求入口/出口 t。命中时设置球面法线和球面 UV。 | `center/radius` 是球参数；`t_poly` 是球心投影距离；`center_to_ray_dist` 是球心到 ray 距离；`t_to_sphere` 是半弦长。 |
| `Plane::intersect` | 平面方程 `normal dot p = length`，求 `t=(length-dot(origin,normal))/dot(normal,dir)`。 | `normal` 是平面法线，`length` 是 offset。 |
| `Triangle::intersect` | 先和平面求交，再用行列式/重心坐标判断点是否在三角形内。命中后插值顶点法线和 UV。 | `a/b/c` 是顶点；`beta/gamma/alpha` 是重心坐标；`na/nb/nc` 是顶点法线；`ta/tb/tc` 是 UV。 |
| `Transform::intersect` | 把 ray 变到局部空间，调用子对象求交，再把交点/法线变回世界空间。 | `transform` 存的是 world-to-object；`getObjectToWorld()` 返回其逆矩阵。 |

### 6.4 `RectangleLight`

位置：`code/include/rectangle_light.hpp`

| 成员/函数 | 作用 |
| --- | --- |
| `center` | 矩形中心。 |
| `edgeU/edgeV` | 矩形两条边向量，范围参数默认 `[-0.5,0.5]`。 |
| `normal` | `edgeU x edgeV` 归一化。 |
| `rectArea` | 完整矩形面积。 |
| `sampleMinU/sampleMaxU/sampleMinV/sampleMaxV` | 局部采样窗口。 |
| `sampleArea` | 当前采样窗口面积。 |
| `visible` | 是否作为可见几何参与相机求交。 |
| `setSampleBounds` | 限制面光源采样子区域，非法面积时回退完整矩形。 |
| `intersect` | 与矩形平面求交，再检查局部坐标 `a/b` 是否在 `[-0.5,0.5]`。 |
| `area` | 返回完整矩形面积。 |
| `sampleSurface` | 在采样窗口内随机选点，返回位置、法线、材质和 `pdfArea = 1/sampleArea`。 |

### 6.5 `Droplet`

位置：`code/include/droplet.hpp`

`Droplet` 是 Bezier/折线轮廓旋转曲面，不是任意 Bezier patch。

| 成员/函数 | 作用 |
| --- | --- |
| `center/radius/stretch` | 曲面中心、横向半径尺度、纵向拉伸。 |
| `preset` | 默认轮廓预设。`0` 是水滴，`1` 是杯状/玻璃形态。 |
| `profile` | 一组 `(y, radius)` 控制点；当点数满足 `3n+1` 时按分段三次 Bezier 解释。 |
| `thickness` | 大于 0 时生成薄壳，有内外表面和端盖。 |
| `defaultProfile` | 返回预设轮廓控制点。 |
| `usesBezierProfile` | 判断 profile 是否可作为三次 Bezier 分段。 |
| `bezierPoint/bezierDerivative` | 三次 Bezier 点和导数。 |
| `bezierRadius(yy, drdy)` | 给定归一化高度 `yy`，在 Bezier 段上二分参数 t，得到半径和 `dr/dy`。 |
| `localRadius(y, drdy)` | 给定局部高度 y，返回旋转曲面目标半径；支持 Bezier 或折线插值。 |
| `field(p)` | 隐式场 `sqrt(x^2+z^2) - localRadius(y)`，零值为表面。 |
| `gradient(p)` | 根据半径方向和 `dr/dy` 估算法线。 |
| `intersect` | 沿 ray 分段扫描场函数符号变化，再二分细化 t，命中后写入法线和 UV。 |
| `intersectShell` | 厚度大于 0 时分别求外表面、内表面和上下端盖。 |
| `dropletUV` | 用球面形式从局部位置生成 UV。 |

## 7. OBJ 网格、MTL、BVH

位置：`code/include/mesh.hpp`、`code/src/mesh.cpp`

### 7.1 `Mesh` 关键成员

| 变量 | 含义 |
| --- | --- |
| `v` | OBJ 顶点坐标 `v`。 |
| `vt` | OBJ 纹理坐标 `vt`。 |
| `vn` | OBJ 顶点法线 `vn`。 |
| `t` | 三角形索引数组，每个元素是 `TriangleIndex`。 |
| `n` | 每个三角形的面法线。 |
| `triOrder` | BVH 叶子中使用的三角形重排索引。 |
| `bvhNodes` | CPU BVH 节点数组。 |
| `meshMaterials` | OBJ/MTL 解析出的材质列表，包含默认材质。 |
| `materialNameToIndex` | MTL 名称到材质数组下标的映射。 |
| `skipObjectNames/skipMaterialNames` | 加载时要跳过的 OBJ object/group 或 material 名称。 |
| `useBVH/useVertexNormals/useTexCoords` | 静态开关，控制是否使用 BVH、顶点法线和 UV。 |

`TriangleIndex` 字段：

- `x[3]`：三个顶点下标。
- `tex[3]`：三个 UV 下标，缺失为 -1。
- `normal[3]`：三个顶点法线下标，缺失为 -1。
- `material`：该三角形使用的 `meshMaterials` 下标。

### 7.2 OBJ/MTL 辅助函数

| 函数 | 作用 |
| --- | --- |
| `fixIndex(idx,count)` | OBJ 下标从 1 开始，负数表示相对末尾；函数把它统一成 0-based。 |
| `parseFaceVertex(token, v, vt, vn, ...)` | 解析 `f` 中的 `v/vt/vn`、`v//vn`、`v/vt` 等格式。 |
| `directoryOf/joinPath` | 解析 MTL 和贴图路径。 |
| `normalizeTexturePath` | 把反斜杠换成正斜杠。 |
| `lowerCopy` | 转小写，便于扩展名/材质名判断。 |
| `hasSupportedImageExtension` | 判断贴图是否是 PPM/TGA/PNG/JPG/JPEG。 |
| `isLikelyMirror/isLikelyGlossy` | 根据 MTL 名称、`Ks`、`Ns` 估计材质类型。 |
| `containsName` | 判断是否在 skip 列表。 |

### 7.3 `Mesh` 函数

| 函数 | 作用 |
| --- | --- |
| `Mesh(filename, material, ...)` | 加载 OBJ：读取 `mtllib/usemtl/o/g/v/vt/vn/f`，将多边形扇形三角化，设置材质索引，最后计算法线和 BVH。 |
| `intersect(r,h,tmin)` | 如果启用 BVH 则从根节点遍历，否则遍历所有三角形。 |
| `loadMaterialLibrary(objFilename, mtlFilename)` | 解析 MTL 的 `newmtl/Kd/Ks/Ke/Ns/map_Kd/normalMap` 等字段，创建 `Material` 和贴图。 |
| `materialIndexForName(name)` | 找到 MTL 名称对应材质；未知材质回退默认材质。 |
| `computeNormal()` | 为每个三角形计算面法线。 |
| `generateVertexNormals()` | 对每个顶点累加相邻三角形面积法线，再归一化，用于缺失 `vn` 的模型。 |
| `makeTriangle(triId)` | 根据索引、法线、UV、材质构造临时 `Triangle` 对象用于求交。 |
| `triangleBounds/triangleCentroid` | 计算三角形包围盒和中心点，供 BVH 构建。 |
| `buildBVH()` | 初始化 `triOrder` 并递归构建 BVH。 |
| `buildBVHRecursive(start,end)` | 计算当前节点包围盒；叶子阈值为 4；否则按中心点最大轴用 `nth_element` 分裂。 |
| `intersectBounds` | slab 方法测试 ray 与 AABB 是否相交。 |
| `intersectNode` | 先测节点 AABB，叶子遍历三角形，内部节点递归左右子树。 |

## 8. CUDA 后端

位置：`code/include/cuda_renderer_data.hpp`、`code/src/cuda_renderer.cpp`、`code/src/cuda_renderer_kernel.cu`

### 8.1 CUDA 数据结构

这些结构把 C++ 对象图拍平成 GPU 可直接访问的数组：

| 结构 | 主要字段含义 |
| --- | --- |
| `CudaVec3/CudaVec2` | GPU 侧简单向量。 |
| `CudaMaterial` | `diffuse/specular/emission/ior/roughness/dispersion/type/texture/normalMap`。`texture/normalMap` 是纹理数组下标。 |
| `CudaSphere` | `center/radius/material`。 |
| `CudaPlane` | `normal/offset/material`。 |
| `CudaDroplet` | `center/radius/stretch/thickness/material/preset/profileOffset/profileCount`。 |
| `CudaTriangle` | 三个顶点、三个法线、三个 UV、材质下标、是否有法线/UV。 |
| `CudaBVHNode` | AABB、左右孩子、叶子起始下标和数量。 |
| `CudaRectLight` | 矩形面光源中心、边、法线、发光、采样窗口和面积。 |
| `CudaCamera` | 相机参数、分辨率、景深参数。 |
| `CudaTexture` | `pixels/width/height`。 |
| `CudaSceneData` | 所有 GPU 数组指针、数量、渲染选项和开关。 |

### 8.2 Host 侧导出：`cuda_renderer.cpp`

| 函数 | 作用 |
| --- | --- |
| `toCuda(Vector3f/Vector2f)` | 把 vecmath 向量转成 CUDA 简单结构。 |
| `transformNormalForExport(objectToWorld, normal)` | 用逆转置矩阵变换法线。 |
| `textureIndex(image, textures, texturePixels, indices)` | 去重注册纹理，把像素复制到 host 临时数组，返回纹理下标。 |
| `materialIndex(material, ...)` | 去重注册材质，同时注册其 texture/normalMap。 |
| `addTriangle(...)` | 把三角形顶点、法线、UV 经 `objectToWorld` 变换后加入 `CudaTriangle` 数组。 |
| `collectObject(object, objectToWorld, ...)` | 递归遍历 `Group/Transform/Sphere/Plane/Droplet/RectangleLight/Triangle/Mesh`，导出对应 CUDA 数组。 |
| `triangleBounds/triangleCentroid` | CUDA 三角形 BVH 构建辅助。 |
| `buildBVHRecursive` | 为全部 CUDA 三角形构建 host 侧 BVH 节点数组。 |
| `modeToCuda` | 把 `RenderMode` 转成 kernel 使用的整数模式。 |
| `renderCuda(scene, options, image)` | CUDA 后端主入口：检查相机类型，收集场景，加载环境贴图，构建 BVH，填充 `CudaSceneData`，调用 `launchCudaRender`，再把 GPU 输出写回 `Image`。 |

重要 host 侧变量：

- `materials/spheres/planes/droplets/triangles/lights/textures`：将要上传 GPU 的数组。
- `texturePixels`：纹理像素的 host 存储，保证 `CudaTexture.pixels` 上传前指向有效数据。
- `textureIndices/materialIndices`：去重映射，避免同一贴图/材质重复上传。
- `environmentIndex`：环境贴图在 textures 数组中的下标。
- `triIndices/bvhNodes`：CUDA 三角形 BVH 的索引和节点。
- `cudaScene`：最终传给 kernel 的场景数据。

### 8.3 Kernel 侧基础函数

| 函数 | 作用 |
| --- | --- |
| 向量运算符、`dot/cross/length/normalize/clamp01/maxComponent` | GPU 侧基础数学。 |
| `faceForward/reflect/refract/fresnelSchlick` | 法线朝向、反射、折射、Schlick Fresnel。 |
| `hashSeed/rand01` | 每像素伪随机数生成。 |
| `tangentToWorld/uniformSampleHemisphere/cosineSampleHemisphere` | 半球采样方向生成。 |
| `sampleTexture` | CUDA 纹理双线性采样，并做 UV wrapping。 |
| `environmentColor` | 未命中时按方向采样球面环境贴图；无环境时返回背景色。 |
| `materialDiffuseAt/materialNormalAt/materialEmissionAt` | 读取材质贴图、法线贴图、发光贴图/颜色。 |

### 8.4 Kernel 侧求交

| 函数 | 作用 |
| --- | --- |
| `intersectSphere/intersectPlane/intersectTriangle` | GPU 侧基础几何求交。 |
| `bezierPoint2/bezierDerivative2` | CUDA 侧二维三次 Bezier。 |
| `dropletBezierRadius/dropletLocalRadius/.../intersectDroplet` | CUDA 侧 Droplet 半径查询、场函数、梯度、外壳/端盖求交，逻辑对应 CPU。 |
| `intersectBounds` | CUDA BVH AABB slab 测试。 |
| `intersectTrianglesBVH` | 栈式遍历三角形 BVH；`useBVH` 关闭时可遍历所有三角形。 |
| `intersectScene` | 依次测试 sphere、plane、droplet、triangle/BVH，得到最近 `HitData`。 |
| `offsetPoint/occluded/visibilityTransmittance` | GPU 侧偏移、自遮挡测试和透明可见性。 |

`HitData` 关键字段：

- `t`：当前最近命中距离。
- `normal`：命中法线。
- `uv` 和 `hasUv`：贴图坐标及其有效性。
- `material`：命中材质下标。

### 8.5 Kernel 侧材质和采样

| 函数 | 作用 |
| --- | --- |
| `evaluateBRDF` | CUDA diffuse/glossy BRDF。 |
| `pdfBRDF` | diffuse 可选 cosine-weighted pdf；glossy 可选 GGX pdf。 |
| `sampleGGXReflection` | CUDA GGX half-vector 采样。 |
| `sampleBSDF` | CUDA BSDF 采样。mirror 反射；glass 支持 dispersion 和 Fresnel；diffuse 支持 cosine/uniform；glossy 支持 GGX/uniform。 |
| `estimateDirectLight` | CUDA NEE。支持透明可见性和 MIS power heuristic。 |

CUDA glass 色散关键变量：

- `channelMask`：随机选择 RGB 某个通道并乘 3，保持期望能量近似不变。
- `ior`：当前样本通道使用的折射率。
- `reflected/refracted`：候选反射/折射方向。
- `kr`：Schlick Fresnel 反射概率。

### 8.6 Kernel 侧路径追踪和 BDPT

| 函数 | 作用 |
| --- | --- |
| `tracePath(scene, origin, dir, rng, forceNEE)` | 迭代式 path/path_nee。维护 `radiance` 和 `throughput`，命中 emissive、NEE、BSDF 采样、MIS hit-light、Russian roulette。 |
| `traceWhitted(scene, origin, dir, rng)` | CUDA Whitted。mirror/glass 通过 `sampleBSDF` 更新方向；普通材质调用 `estimateDirectLight`。 |
| `makeInvalidVertex` | 初始化无效 BDPT 顶点，避免 GPU 数组脏数据。 |
| `generateCameraSubpath` | CUDA 相机子路径生成。 |
| `generateLightSubpath` | CUDA 光源子路径生成。 |
| `connectBDPTVertices` | CUDA 相机/光源顶点连接。 |
| `connectBDPTToLight` | CUDA 相机顶点直接连光源。 |
| `traceBDPTApprox` | CUDA 近似 BDPT 总入口，固定 `kMaxVertices=8`。 |
| `generateRayDir/generateCameraRay` | CUDA 相机 ray 和景深 ray 生成。 |
| `renderKernel` | 每个 CUDA thread 负责一个像素，循环 `spp` 次采样，按 mode 调用 Whitted/BDPT/path，最后 clamp/gamma 写入 pixels。 |

`tracePath` 关键变量：

- `radiance`：累积到相机的亮度。
- `throughput`：路径当前权重。
- `lastDelta`：上一跳是否 delta，用于 emissive 命中计数。
- `lightPdf/bsdfPdf/w`：MIS 中 light sampling 和 BSDF-hit-light 的 pdf 与权重。

### 8.7 CUDA 内存上传与释放

| 函数 | 作用 |
| --- | --- |
| `uploadArray(host, count, device)` | `cudaMalloc` + `cudaMemcpy` 上传 host 数组。空数组直接成功。 |
| `freeScene(deviceScene)` | 释放所有上传的 CUDA 数组，包括每张 texture 的 pixels。 |
| `launchCudaRender(hostScene, width, height, spp, seed, gammaCorrect, fireflyClamp, hostPixels)` | 上传纹理和场景数组，分配输出像素，启动 `renderKernel`，同步并拷回结果，最后释放 GPU 内存。 |

## 9. 小功能点实现索引

| 功能点 | 实现方式 | 主要位置 |
| --- | --- | --- |
| Whitted 反射 | `Material::reflect` 得到 mirror 下一跳，递归 `traceWhitted`。 | `renderer.cpp`, `cuda_renderer_kernel.cu` |
| Whitted 折射 | `Material::refract` / CUDA `refract` 按 IOR 求折射，全反射则反射。 | `material.hpp`, `renderer.cpp`, `cuda_renderer_kernel.cu` |
| 阴影 | shadow ray 调 `occluded`，点光源用有限距离。 | `renderer.cpp` |
| Path tracing | BSDF 采样下一跳，累积 `sample.weight * incoming`。 | `renderer.cpp`, `cuda_renderer_kernel.cu` |
| Russian roulette | 深度 >= 3 时按 `rrProb` 或 throughput 最大通道随机终止，存活则除以 `rr`。 | `renderer.cpp`, `cuda_renderer_kernel.cu` |
| NEE | 随机选择矩形光源，面积采样，BRDF * emission * cos / pdf。 | `estimateDirectLight` |
| MIS | CUDA 中 light sampling 和 BSDF-hit-light 用 power heuristic。 | `cuda_renderer_kernel.cu` |
| 矩形面光源 | `RectangleLight` 同时是可见几何和可采样 emitter。 | `rectangle_light.hpp`, `scene_parser.cpp` |
| 透明阴影 | `visibilityTransmittance` 允许连接 ray 穿过 glass 并乘 tint。 | `renderer.cpp`, `cuda_renderer_kernel.cu` |
| Glossy BRDF | GGX D、Smith G、Schlick F，roughness 控制高光。 | `material.hpp`, `cuda_renderer_kernel.cu` |
| GGX 重要性采样 | 采样 half-vector，再反射视线方向得到下一跳。 | `sampleGGXReflection` |
| 纹理贴图 | `diffuseAt` / CUDA `materialDiffuseAt` 用 UV 查颜色。 | `material.hpp`, `cuda_renderer_kernel.cu` |
| 法线贴图 | RGB -> `[-1,1]`，临时 tangent frame 转世界法线。 | `material.hpp`, `cuda_renderer_kernel.cu` |
| OBJ UV/法线 | `parseFaceVertex` 解析 `v/vt/vn`，`Triangle` 用重心坐标插值。 | `mesh.cpp`, `triangle.hpp` |
| 自动顶点法线 | 每个顶点累加相邻三角形面积法线后归一化。 | `Mesh::generateVertexNormals` |
| BVH | 按三角形中心最大轴二分，求交时先测 AABB。 | `mesh.cpp`, `cuda_renderer.cpp`, `cuda_renderer_kernel.cu` |
| Bezier 轮廓旋转曲面 | `localRadius(y)` 得到半径，ray marching 找 `r-localRadius(y)=0`。 | `droplet.hpp`, `cuda_renderer_kernel.cu` |
| 色散 | CPU 三通道递归；CUDA 随机选通道并使用不同 IOR。 | `renderer.cpp`, `cuda_renderer_kernel.cu` |
| Fresnel | CUDA glass 用 Schlick `kr` 随机反射或折射。 | `cuda_renderer_kernel.cu` |
| 环境映射 | miss ray 调 `environmentColor` 采样球面贴图。 | `cuda_renderer.cpp`, `cuda_renderer_kernel.cu` |
| 景深 | 相机在圆形光圈采样起点，ray 指向焦平面。 | `camera.hpp`, `cuda_renderer_kernel.cu` |
| 抗锯齿 | 多 SPP 时 `dx/dy` 像素内随机 jitter。 | `renderer.cpp`, `renderKernel` |
| Gamma 校正 | 输出前 `pow(color, 1/2.2)`。 | `toneMap`, `renderKernel` |
| Firefly clamp | 每通道限制到 `fireflyClamp`。 | `Renderer::render`, `renderKernel` |
| 后处理亮点滤波 | 3x3 邻域中检测过亮中心点，用邻域较暗平均替换。 | `postFilterImage` |
| OpenMP | CPU 像素循环 `#pragma omp parallel for schedule(dynamic)`。 | `renderer.cpp` |
| CUDA 并行 | 一个 CUDA thread 渲染一个像素。 | `renderKernel` |
| 近似 BDPT | 相机/光源子路径 + 顶点连接 + 直接连光 + 简化权重。 | `renderer.cpp`, `cuda_renderer_kernel.cu` |

## 10. 当前实现边界

- BDPT 是近似版，不是完整 Veach BDPT。缺少完整 path-space PDF 和严格 MIS 策略权重。
- Bezier 曲面是“轮廓旋转曲面”，不是任意 Bezier patch 或 NURBS。
- CPU diffuse 采样仍是 uniform hemisphere；cosine-weighted 主要在 CUDA 侧。
- CPU miss ray 返回背景色，不采样环境贴图；环境映射主要在 CUDA 侧。
- 法线贴图 tangent frame 是简化构造，没有用三角形 UV 导数。
- Firefly clamp 和后处理滤波能稳定图像，但会引入偏差。
