# 修正后的 Fresnel / 全反射实验说明

## 1. 同一场景 Fresnel 开关对比
使用：`results/fresnel_experiments/01_same_scene_fresnel_compare.png`。左侧关闭 Fresnel，右侧开启 Fresnel。开启后边缘和掠射区域反射更强。

## 2. 水和玻璃材质球，不同摄像机角度下观察全反射
使用：`results/fresnel_corrected/water_glass_camera_angle_tir_compare.png`。四张图固定 Fresnel 开启，固定水球/玻璃球材质和灯光，只改变摄像机角度。左球是水 ior=1.333，右球是玻璃 ior=1.52。

全反射发生在光线从高折射率介质内部射向空气时。临界角 theta_c=asin(n_air/n_medium)：水约 48.6 度，玻璃约 41.1 度。玻璃临界角更小，因此在更多内部入射方向上满足全反射条件。图中表现为玻璃球边缘和内部反射亮带更强、更集中；改变摄像机高度/斜视角后，这些内部反射亮带位置随视角变化。

## 3. theta_i 接近 0 度时反射率上升
使用：`results/fresnel_corrected/grazing_reflectance_curve_visual.png`。左侧是去掉中间绿色参照板后的掠射渲染，右侧是 Schlick 近似反射率曲线和标注值。这里 theta_i 按与表面平面的夹角计，theta_i 越接近 0 度表示越接近掠射入射，反射率趋近 1。
