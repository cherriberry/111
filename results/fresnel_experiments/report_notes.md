## Fresnel 对比实验说明

### 1. 同一个场景使用菲涅尔系数前后对比

对比图：

`results/fresnel_experiments/01_same_scene_fresnel_compare.png`

左图关闭 Fresnel，右图开启 Fresnel。开启后，玻璃球边缘和大入射角区域的反射更明显，右侧白色面光源会在球体边缘形成更强高光；关闭 Fresnel 时，反射/折射比例不随角度变化，边缘亮度变化不明显。

### 2. 水和玻璃两种材质球对比

带标签图：

`results/fresnel_water_glass_clear/water_left_glass_right_clear_labeled.png`

左侧为水球，折射率 `ior=1.333`；右侧为玻璃球，折射率 `ior=1.52`。玻璃折射率更高，因此对背景彩色条纹的折射偏折更强，边缘反射和内部亮带更明显。

从介质内部射向空气时会发生全反射。临界角满足 `sin(theta_c)=n_air/n_medium`，所以：

- 水：`theta_c = asin(1/1.333) ≈ 48.6°`
- 玻璃：`theta_c = asin(1/1.52) ≈ 41.1°`

玻璃的临界角更小，因此玻璃球内部更容易发生全反射。渲染图中表现为玻璃球边缘更暗、更亮的反射边界更集中，内部反射条纹更明显。

### 3. 入射角接近 0 度时反射率升高

对比图：

`results/fresnel_experiments/03_grazing_angle_fresnel_compare.png`

这里的 `theta_i` 按“与表面平面夹角”理解；`theta_i -> 0°` 表示掠射入射，也就是光线几乎贴着表面。开启 Fresnel 后，球体上缘和左右边缘出现明显更强的反射高光；关闭 Fresnel 时这些边缘反射不会随角度显著增强。

Schlick 近似下玻璃 `ior=1.52` 的反射率示例：

- `theta_i = 0°`：`R ≈ 1.0000`
- `theta_i = 2°`：`R ≈ 0.8442`
- `theta_i = 5°`：`R ≈ 0.6494`
- `theta_i = 10°`：`R ≈ 0.4115`
- `theta_i = 30°`：`R ≈ 0.0725`
- `theta_i = 90°`：`R ≈ 0.0426`

因此，当入射方向越来越贴近表面时，反射率会快速上升到较大数值，极限情况下趋近于 1。
