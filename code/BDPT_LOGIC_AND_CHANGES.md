# BDPT 近似实现逻辑与修改说明

本文档说明本项目中 BDPT（Bidirectional Path Tracing，双向路径追踪）相关代码的实现逻辑、主要函数职责、关键变量含义，以及本次为修复“镜子中窗户反射为黑色”所做的修改。

需要先说明：当前实现是一个简化/近似 BDPT。它实现了相机子路径、光源子路径、非 delta 顶点连接、直接连光源、透明可见性透射和简化 MIS 权重，但没有完整记录每种采样策略的 path-space PDF，也没有实现严格 Veach MIS 权重。因此报告中应称为“近似 BDPT”或“BDPT approximation”，不要写成完整物理严格 BDPT。

## 一、BDPT 要解决的问题

普通 path tracing 从相机出发随机弹射。如果场景中存在小面积光源、窗户光、玻璃、镜子、间接照明等情况，相机路径很难随机命中有效光路，收敛会慢，甚至局部区域长期偏黑。

BDPT 的核心思路是：

1. 从相机生成一条 camera subpath。
2. 从光源生成一条 light subpath。
3. 尝试把相机路径上的顶点和光源路径上的顶点连接起来。
4. 额外从相机路径顶点直接采样光源。
5. 把这些路径贡献加起来，得到像素 radiance 的估计。

在代码中，目标是估计每条相机 ray 对应的入射辐射亮度 `radiance`，最后经过 tone mapping 写入图像。

## 二、相关文件

主要实现位置：

- CPU BDPT：`code/src/renderer.cpp`
- CPU BDPT 接口和顶点结构：`code/include/renderer.hpp`
- CUDA BDPT：`code/src/cuda_renderer_kernel.cu`
- CUDA 场景数据结构：`code/include/cuda_renderer_data.hpp`
- 材质采样和 BRDF：`code/include/material.hpp`、`code/src/cuda_renderer_kernel.cu`
- OBJ/MTL 材质导入：`code/src/mesh.cpp`
- 矩形面光导出到 CUDA：`code/src/cuda_renderer.cpp`

## 三、核心数据结构

### 1. CPU 侧 `Renderer::BDPTVertex`

定义在 `code/include/renderer.hpp`。

字段含义：

- `position`：路径顶点的世界坐标，也就是 ray 与物体交点。
- `normal`：该点用于 shading/连接的朝向法线，已用 `faceForward` 调整到面向入射方向。
- `prevDir`：从当前点看向上一个路径顶点的方向。对相机子路径来说，它通常是 `wo = -ray.direction`。连接时用它作为 BRDF 的出射方向。
- `beta`：路径 throughput，记录从路径起点走到当前顶点之前已经累积的 BSDF 权重、透射颜色、Russian roulette 补偿等。后续贡献会乘 `beta`。
- `surfaceColor`：当前点的漫反射/纹理颜色，由 `material->diffuseAt(hit)` 得到。
- `material`：当前顶点命中的材质指针。
- `delta`：当前顶点是否是 delta 材质。镜面和玻璃属于 delta，不能用普通几何连接直接连接。
- `emissive`：当前顶点是否命中发光材质。

### 2. CUDA 侧 `BDPTVertex`

定义在 `code/src/cuda_renderer_kernel.cu`。字段与 CPU 版本基本对应，但为了 GPU 内核可用，材质直接存为 `CudaMaterial`，有效性用整数：

- `valid`：该顶点是否有效。
- `delta`：是否为 mirror/glass。
- `emissive`：是否为发光材质。

无效顶点由 `makeInvalidVertex()` 创建，避免数组未初始化。

### 3. `BSDFSample`

CPU 定义在 `code/include/material.hpp`，CUDA 定义在 `code/src/cuda_renderer_kernel.cu`。

字段含义：

- `direction`：下一条 ray 的方向。
- `weight`：该次 BSDF 采样贡献的权重，通常是 `BRDF * cos / pdf`，delta 材质则直接是镜面/玻璃颜色权重。
- `pdf`：采样该方向的概率密度。
- `valid`：采样是否有效。
- `delta`：该样本是否来自 delta 分布。

BDPT 子路径生成时，每次弹射都会执行：

```cpp
beta = beta * sample.weight;
```

也就是说，`beta` 是整条路径到当前点的累积乘积。

## 四、CPU BDPT 总流程

入口函数是 `Renderer::traceBDPT(const Ray &ray, std::mt19937 &rng)`。

### 1. 没有 emissive 光源时回退 path tracing

```cpp
if (emitters.empty()) {
    return tracePath(ray, 0, rng, true);
}
```

`emitters` 在 `Renderer` 构造函数中由 `group->collectEmitters(emitters)` 收集。BDPT 需要从光源出发生成 light subpath，如果没有面光/发光物体，就回退普通 path tracing。

### 2. 生成相机子路径

```cpp
std::vector<BDPTVertex> cameraPath;
Vector3f escapedRadiance = Vector3f::ZERO;
generateCameraSubpath(ray, rng, cameraPath, &escapedRadiance);
```

`cameraPath` 保存从相机 ray 出发依次命中的所有顶点。

`escapedRadiance` 是本次修改新增/强化的量，用来记录：相机路径为空，或相机路径最后一个顶点是 delta 表面时，路径逃逸到背景/环境产生的贡献。例如：

```text
camera -> mirror -> environment
camera -> glass -> environment
```

这类路径不能通过普通非 delta 顶点连接来恢复，因此需要在相机子路径生成阶段直接记录。

### 3. 初始化 radiance

```cpp
Vector3f radiance = escapedRadiance;
```

最终要返回的就是该像素 ray 的辐射亮度估计。这里先把 specular 逃逸环境贡献放进去。

### 4. 处理相机路径直接打到 emissive 的情况

```cpp
for (int ci = 0; ci < cameraPath.size(); ++ci) {
    if (cameraPath[ci].emissive && cameraPath[ci].material != nullptr &&
        (ci == 0 || cameraPath[ci - 1].delta)) {
        radiance += cameraPath[ci].beta * cameraPath[ci].material->getEmission();
    }
}
```

这段处理两类路径：

- 第一跳直接看见发光面：`camera -> light`
- 经过镜面/玻璃后看见发光面：`camera -> mirror/glass -> light`

本次修改前，CPU 版本只处理 `cameraPath[0].emissive`。这会漏掉“镜子里看到窗户面光”的路径。本次改为遍历整条 camera path，并允许“前一跳是 delta”的 emissive 命中贡献。

为什么要求 `ci == 0 || cameraPath[ci - 1].delta`？

因为非 delta 表面直接命中光源时，通常应由 NEE/MIS 处理，避免重复计数。delta 表面没有普通 BRDF 面密度，不能被 `connectToLight` 或 `connectVertices` 以同样方式连接，所以要在这里直接计入。

### 5. 从相机顶点直接采样光源

```cpp
for (int ci = 0; ci < cameraPath.size(); ++ci) {
    const BDPTVertex &cv = cameraPath[ci];
    if (cv.material == nullptr || cv.delta || cv.emissive) {
        continue;
    }
    radiance += connectToLight(cv, ci + 1, rng);
}
```

只对非 delta、非 emissive 顶点做直接光源采样。原因：

- mirror/glass 是 delta 分布，不能用普通面积光源采样直接连接。
- emissive 顶点本身是光源，不需要再连光。

`cameraDepth = ci + 1` 表示该相机顶点位于相机子路径的第几个顶点，用于简化 MIS 权重。

### 6. 生成光源子路径并连接两条路径

```cpp
int lightPathCount = std::max(1, options.neeSamples);
Vector3f lightConnections = Vector3f::ZERO;
for (int lp = 0; lp < lightPathCount; ++lp) {
    std::vector<BDPTVertex> lightPath;
    generateLightSubpath(rng, lightPath);
    for (int ci = 0; ci < cameraPath.size(); ++ci) {
        for (int li = 0; li < lightPath.size(); ++li) {
            lightConnections += connectVertices(cv, ci + 1, lv, li + 1);
        }
    }
}
return radiance + lightConnections / float(lightPathCount);
```

这里 `options.neeSamples` 被复用为每个像素/样本中生成 light subpath 的数量。每条 light subpath 会尝试和 camera path 上所有可连接顶点相连。

`lightConnections` 最后除以 `lightPathCount`，得到多次光源路径采样的平均值。

## 五、相机子路径生成

CPU 函数：

```cpp
Renderer::generateCameraSubpath(...)
```

CUDA 函数：

```cpp
generateCameraSubpath(...)
```

逻辑步骤：

1. 初始化 `beta = (1,1,1)`。
2. 从相机 ray 开始，循环最多 `maxDepth` 次。
3. 与场景求交。
4. 如果没有交点：
   - 如果当前路径为空，表示 ray 直接看向背景。
   - 如果最后一个顶点是 delta，表示 ray 经过镜面/玻璃后看向背景。
   - 这两类情况把 `beta * background/environment` 加到 `escapedRadiance`。
5. 如果命中物体：
   - 计算 `hitPoint`。
   - 计算 `wo = -ray.direction`。
   - 计算 shading normal，并用 `faceForward` 得到朝向正确的 `n`。
   - 读取 `surfaceColor`。
   - 创建 `BDPTVertex` 并 push 到 `cameraPath`。
6. 如果材质 emissive，停止路径。
7. 否则调用 `sampleBSDF` 采样下一跳。
8. 更新 `beta *= sample.weight`。
9. 深度大于等于 3 时执行 Russian roulette：
   - `rr = options.rrProb` 或 `maxComponent(beta)`。
   - 限制到 `[0.05, 0.95]`。
   - 若随机数大于 `rr`，终止路径。
   - 否则 `beta /= rr` 做无偏补偿。
10. 使用 `offsetPoint` 偏移起点，避免自相交，再继续下一跳。

本函数的目标是得到相机路径顶点序列，并记录普通连接逻辑无法覆盖的 specular-emissive/specular-environment 路径基础信息。

## 六、光源子路径生成

CPU 函数：

```cpp
Renderer::generateLightSubpath(...)
```

CUDA 函数：

```cpp
generateLightSubpath(...)
```

逻辑步骤：

1. 随机选择一个 emitter/rectangle light。
2. 在光源面积上采样一个点。
3. 从光源法线半球采样一个发射方向。
4. 计算初始 `beta`：

CPU 逻辑近似为：

```cpp
beta = emission * cosLight / (lightSample.pdfArea * selectPdf * dirPdf)
```

CUDA 逻辑近似为：

```cpp
beta = light.emission * cosLight / (selectPdf * light.sampleArea * dirPdf)
```

这里的目的是把“选择光源、选择光源表面点、选择发射方向”的概率密度除掉，得到从光源发射出去的路径 throughput。

变量含义：

- `selectPdf`：选中某个光源的概率。
- `pdfArea` 或 `sampleArea`：面积采样概率相关项。
- `dirPdf`：半球方向采样概率。
- `cosLight`：光源法线和发射方向夹角的 cosine。

后续弹射与相机路径类似：命中场景，生成 `BDPTVertex`，采样 BSDF，更新 `beta`，执行 Russian roulette。

## 七、直接连接光源：`connectToLight`

CPU 函数：

```cpp
Renderer::connectToLight(const BDPTVertex &vertex, int cameraDepth, std::mt19937 &rng)
```

CUDA 函数：

```cpp
connectBDPTToLight(...)
```

`connectBDPTToLight` 内部调用 `estimateDirectLight`。

作用：对相机路径上的一个非 delta 顶点显式采样面积光源，相当于 NEE。

主要步骤：

1. 随机选择一个 emitter/light。
2. 在光源表面采样一点。
3. 计算从当前顶点到光源点的方向 `wi` 和距离平方 `distance2`。
4. 计算几何项中的两个 cosine：
   - `cosSurface = dot(vertex.normal, wi)`
   - `cosLight = dot(light.normal, -wi)`
5. 用 `visibilityTransmittance` 检查两点之间是否可见。
6. 计算面积光采样 pdf 转换到立体角后的 `lightPdf`。
7. 计算当前材质的 `brdf = evaluateBRDF(...)`。
8. 累加贡献：

```cpp
vertex.beta * transmittance * emission * brdf * cosSurface / lightPdf * bdptMISWeight(cameraDepth, 0)
```

这里想估计的是路径：

```text
camera -> ... -> non-delta surface -> light
```

为什么 delta 顶点不做这个？

因为镜面/玻璃的散射方向是确定的 delta 分布，普通面积光采样出的方向几乎不可能正好等于镜面反射/折射方向。代码中直接跳过 delta 顶点。

## 八、连接相机路径和光源路径：`connectVertices`

CPU 函数：

```cpp
Renderer::connectVertices(const BDPTVertex &cameraVertex, int cameraDepth,
                          const BDPTVertex &lightVertex, int lightDepth)
```

CUDA 函数：

```cpp
connectBDPTVertices(...)
```

作用：尝试连接一个 camera subpath 顶点和一个 light subpath 顶点，形成完整路径：

```text
camera -> ... -> cameraVertex -> lightVertex -> ... -> light
```

主要步骤：

1. 如果任一顶点无效、是 delta、是 emissive，返回 0。
2. 计算连接向量：

```cpp
link = lightVertex.position - cameraVertex.position;
distance2 = length2(link);
wiCamera = link / distance;
wiLight = -wiCamera;
```

3. 计算两个端点的 cosine：

```cpp
cosCamera = dot(cameraVertex.normal, wiCamera);
cosLight = dot(lightVertex.normal, wiLight);
```

4. 用 `visibilityTransmittance` 检查中间是否无遮挡，允许穿过 glass 并乘透射 tint。
5. 在两个端点分别计算 BRDF：

```cpp
cameraBrdf = evaluateBRDF(cameraMaterial, wiCamera, cameraPrevDir, cameraNormal, cameraSurfaceColor);
lightBrdf = evaluateBRDF(lightMaterial, wiLight, lightPrevDir, lightNormal, lightSurfaceColor);
```

6. 计算几何项：

```cpp
geometry = cosCamera * cosLight / distance2;
```

7. 累加贡献：

CPU：

```cpp
cameraVertex.beta * lightVertex.beta * tr * cameraBrdf * lightBrdf
    * geometry * bdptMISWeight(cameraDepth, lightDepth)
```

CUDA：

```cpp
cameraVertex.beta * lightVertex.beta * tr * cameraBrdf * lightBrdf
    * geometry / strategies
```

这里的 `strategies = 1 + cameraDepth + lightDepth`，与 CPU 的 `bdptMISWeight` 近似一致。

## 九、可见性和玻璃透射：`visibilityTransmittance`

CPU 函数：

```cpp
Renderer::visibilityTransmittance(...)
```

CUDA 函数：

```cpp
visibilityTransmittance(...)
```

作用：判断两点之间是否可见，并允许连接射线穿过玻璃。

普通 shadow ray 如果遇到任何物体都会认为遮挡。但当前实现为了让 NEE/BDPT 连接能穿过 glass，做了特殊处理：

1. 沿连接方向发射 ray。
2. 如果没有命中物体，返回当前 `throughput`。
3. 如果命中距离超过 `maxDistance`，说明到达目标点前没有遮挡，返回 `throughput`。
4. 如果命中材质不是 glass，返回 0，表示被遮挡。
5. 如果命中 glass，则乘上 glass 的 `specularColor` tint，继续向前。
6. 最多穿过 8 次玻璃。

变量：

- `throughput`：透明遮挡路径上的颜色衰减。
- `traveled`：已经沿连接方向走过的距离。
- `maxDistance`：目标点距离，防止穿过目标继续检测。

## 十、BRDF 与 BSDF 采样

### 1. `evaluateBRDF`

CPU 在 `Material::evaluateBRDF`，CUDA 在 `evaluateBRDF`。

支持：

- diffuse：返回 `surfaceColor / pi`。
- glossy：使用 GGX/Cook-Torrance 风格模型，包含：
  - 法线分布项 `D`
  - 几何遮蔽项 `G`
  - Schlick Fresnel 近似 `F`
  - 加上 diffuse 项

mirror/glass 返回 0，因为它们是 delta 材质，不能用普通 BRDF 面密度参与 `connectVertices`。

### 2. `pdfBRDF`

用于给 BSDF 采样方向计算 pdf。

- diffuse：CPU 侧 `sampleBSDF` 使用均匀半球采样；CUDA 侧会根据 `useCosWeighted` 选择 cosine-weighted 的 `cos/pi` 或均匀半球的 `1/(2pi)`。
- glossy：如果启用 GGX sampling，使用 GGX half-vector pdf 转换。

### 3. `sampleBSDF`

作用：从当前材质采样下一跳方向，同时返回权重。

不同材质：

- mirror：反射方向为 `reflect(-wo, normal)`，`delta=true`，`pdf=1`。
- glass：折射或全反射。CUDA 还支持 Fresnel 随机选择反射/折射，以及 dispersion 通道采样。
- diffuse：采样半球方向，权重为 `BRDF * cos / pdf`。
- glossy：采样 GGX 反射或半球方向，权重同样为 `BRDF * cos / pdf`。

这些 sample 的 `weight` 会乘进路径 `beta`。

## 十一、CUDA BDPT 与 CPU BDPT 的对应关系

CUDA 入口：

```cpp
traceBDPTApprox(scene, origin, dir, rng)
```

整体结构与 CPU `traceBDPT` 对应：

1. 创建固定长度数组 `cameraPath[kMaxVertices]` 和 `lightPath[kMaxVertices]`。
2. 调用 `generateCameraSubpath` 生成相机路径。
3. 如果相机路径为空，返回 `environmentColor(scene, dir)`。
4. 从 `escapedRadiance` 初始化 `radiance`。
5. 遍历 camera path，计入第一跳或前一跳为 delta 的 emissive 命中。
6. 遍历 camera path 调用 `connectBDPTToLight`。
7. 生成 `scene.neeSamples` 条 light subpath。
8. 双层循环连接 camera/light 顶点。
9. 返回 `radiance + connected / lightPathCount`。

CUDA 主要差异：

- 为了 GPU 简化，路径数组长度固定为 `kMaxVertices = 8`。
- 材质、纹理、几何都通过 `CudaSceneData` 中的数组访问。
- 环境颜色用 `environmentColor(scene, dir)`，支持背景色或环境贴图。
- light subpath 只从 `scene.lights` 中的矩形光源采样。

## 十二、本次修改的内容

本次修改主要是为了解决：`bathroom_open_window_bdpt_rerender.bmp` 中窗户在镜子里的反射是黑色。

### 1. 修复 OBJ/MTL 中 Mirror 材质被误判为 glossy

文件：`code/src/mesh.cpp`

原逻辑：

```cpp
if emissive
else if isLikelyGlossy(Ks)
else if isLikelyMirror(name, Ks, Ns)
```

浴室模型的 `Mirror` 材质有：

```text
newmtl Mirror
Kd 0 0 0
Ns 8192
Ks 0.99 0.99 0.99
```

因为 `Ks` 很大，旧逻辑会先满足 `isLikelyGlossy`，所以 `Mirror` 被分成 glossy，而不是 mirror。这会导致：

- `material->isDelta()` 返回 false。
- BDPT 会把镜子当普通 glossy 表面连接，而不是确定反射方向。
- 镜子中的窗户/面光更容易被采样逻辑漏掉或偏黑。

新逻辑改为：

```cpp
if emissive
else if isLikelyMirror(name, Ks, Ns)
else if isLikelyGlossy(Ks)
```

这样 `Mirror` 会优先变成 `MaterialType::MIRROR`，成为 delta 材质。

### 2. 为相机子路径增加 specular escape radiance

文件：

- `code/include/renderer.hpp`
- `code/src/renderer.cpp`
- `code/src/cuda_renderer_kernel.cu`

新增/强化变量：

```cpp
escapedRadiance
```

目的：记录如下路径的贡献：

```text
camera -> environment
camera -> mirror/glass -> environment
```

旧 BDPT 的 camera subpath 如果 miss 场景就直接 break，没有把 `beta * background/environment` 加入结果。这样镜子反射到窗外背景或环境贴图时会变黑。

新逻辑：

- CPU：`generateCameraSubpath(..., Vector3f *escapedRadiance)`
- CUDA：`generateCameraSubpath(..., CudaVec3 *escapedRadiance)`

miss 场景时：

```cpp
if (escapedRadiance != nullptr && (path empty || last vertex is delta)) {
    escapedRadiance += beta * background/environment;
}
```

其中：

- 路径为空：相机 ray 直接看到背景。
- 最后一个顶点是 delta：镜面/玻璃路径逃逸到背景。
- `beta`：记录镜面/玻璃反射或折射的颜色衰减。
- CPU 侧当前使用 `scene->getBackgroundColor()`；CUDA 侧使用 `environmentColor(scene, dir)`，因此可以返回背景色或环境贴图采样。

### 3. 计入经过 delta 后命中 emissive 的路径

文件：

- `code/src/renderer.cpp`
- `code/src/cuda_renderer_kernel.cu`

旧逻辑只处理：

```text
camera -> light
```

新逻辑处理：

```text
camera -> light
camera -> mirror/glass -> light
```

代码逻辑：

```cpp
for each camera vertex ci:
    if vertex is emissive and (ci == 0 or previous vertex is delta):
        radiance += vertex.beta * emission
```

这正是修复“镜子里看见窗户/可见面光却为黑”的关键之一。

### 4. CUDA 同步修改

实际渲染 `bathroom_open_window_bdpt_rerender.bmp` 使用的是 CUDA BDPT，所以 CPU 修复还不够。CUDA 中同步做了：

- `generateCameraSubpath` 增加 `escapedRadiance` 输出。
- `traceBDPTApprox` 用 `escapedRadiance` 初始化 `radiance`。
- `traceBDPTApprox` 遍历整个 camera path，计入前一跳为 delta 的 emissive 命中。

## 十三、浴室窗户黑色问题的具体原因

该问题不是 BMP 保存问题，而是渲染逻辑问题，主要由两部分叠加造成：

1. 浴室 OBJ 的 `Mirror` 材质被旧导入逻辑判成 glossy，不是 delta mirror。
2. 旧 BDPT 对 specular 链路后的 emissive/environment 命中计入不完整。

因此，当相机通过镜子看到窗户或窗外亮面时，路径类似：

```text
camera -> mirror -> window light
```

或：

```text
camera -> mirror -> background/environment
```

旧逻辑没有稳定地把这些贡献算进 `radiance`，所以镜子里的窗户可能变黑。

修复后：

- `Mirror` 被正确识别为 delta mirror。
- `camera -> mirror -> light` 会在 emissive 遍历中被计入。
- `camera -> mirror -> environment` 会通过 `escapedRadiance` 被计入。

## 十四、当前实现仍然简化的地方

当前 BDPT 仍有以下限制：

1. 没有完整记录每条路径每种策略的 path-space PDF。
2. `bdptMISWeight` 使用 `1 / (1 + cameraDepth + lightDepth)` 这类简化权重，不是完整 Veach MIS。
3. delta 顶点之间的复杂连接没有完整处理，只处理相机子路径自然采样到的 specular-emissive/specular-environment 情况。
4. 玻璃可见性是简化透射：连接射线可以穿过 glass 并乘 tint，但没有完整求解焦散路径。
5. CUDA 路径数组固定 `kMaxVertices = 8`，超过长度会截断。
6. CPU 和 CUDA 的一些采样细节不完全一致，例如 CUDA 支持 Fresnel/dispersion 的路径更完整。

因此，在报告中更合适的表述是：

```text
实现了一个近似 BDPT：包含相机子路径、光源子路径、顶点连接、直接连光源、透明可见性和简化 MIS 权重。该实现可改善部分困难光路，但不是完整 Veach BDPT。
```

## 十五、函数索引

| 功能 | CPU 函数 | CUDA 函数 |
|---|---|---|
| BDPT 主入口 | `Renderer::traceBDPT` | `traceBDPTApprox` |
| 生成相机子路径 | `Renderer::generateCameraSubpath` | `generateCameraSubpath` |
| 生成光源子路径 | `Renderer::generateLightSubpath` | `generateLightSubpath` |
| 直接连接光源 | `Renderer::connectToLight` | `connectBDPTToLight` / `estimateDirectLight` |
| 连接两个路径顶点 | `Renderer::connectVertices` | `connectBDPTVertices` |
| 简化 MIS 权重 | `Renderer::bdptMISWeight` | `strategies = 1 + cameraDepth + lightDepth` |
| 透明可见性 | `Renderer::visibilityTransmittance` | `visibilityTransmittance` |
| BSDF 采样 | `Material::sampleBSDF` | `sampleBSDF` |
| BRDF 评估 | `Material::evaluateBRDF` | `evaluateBRDF` |
| 材质导入分类 | `Mesh::loadMaterialLibrary` | CPU 导入后再导出为 `CudaMaterial` |
| 矩形光源导出 | N/A | `collectObject` 中处理 `RectangleLight` |

## 十六、最终贡献的组成

一个像素样本的 BDPT 输出可以概括为：

```text
radiance =
    specular/environment escape
  + camera path direct emissive hit
  + camera vertex direct light sampling
  + camera/light vertex connections
```

对应代码中：

- `escapedRadiance`：第一项。
- 遍历 `cameraPath[ci].emissive`：第二项。
- `connectToLight` / `connectBDPTToLight`：第三项。
- `connectVertices` / `connectBDPTVertices`：第四项。

这些项共同估计从相机 ray 方向进入相机的光能。
