# 玻璃球与 HDR 环境照明

## NRenderer 图形界面

按仓库根目录的构建步骤编译后，运行 `A1/code/out/build/release/NRenderer.exe`。CMake 会将四张全景复制到构建目录下的 `hdr`。请保留同一构建生成的组件和 DLL。

1. 在 Render Settings 中选择默认组件 `A1_PathTracing`，直接点击 Render，左侧自动切到 Result。预设自带相机与几何，无需导入场景。
2. 选择 HDR Glass Orb 后，可在 HDR 菜单切换四张全景。每次切换都会加载相应的水平角度和曝光预设。用 IOR 调整玻璃折射率，Yaw 调整朝向，Exposure 调整亮度。
3. Sampling 提供随机采样、Halton 和自适应 Halton。自适应模式至少需要 16 SPP。预览默认 480 × 288、32 SPP。复现下方命令行结果可设 Width 为 800，SPP 为 160，Bounces 为 10，选择 Halton。Denoise 控制是否显示去噪结果。
4. Scene 还可切换青瓷、玻璃静物、水池和香水瓶。调整参数后再次点击 Render。要渲染自行导入的场景，切换回原有的 RayTracing 或 RayTracing_KDTree 组件。

![A1 设置和渲染结果](A1-preview.png)

## 命令行渲染
在课程项目的 code 目录通过 CMake 构建 CeladonStudy，进入可执行文件目录。以下使用 code/out/build/release 的相对路径。最后三个参数为 HDR 文件、全景水平转角（度）和相对曝光倍率。程序先以全景的对数平均亮度归一化，再乘以此倍率。

~~~powershell
$hdr = '../../../../resource/ray_tracing/hdr'
.\CeladonStudy.exe lago_disola.ppm 800 160 10 16 qmc orb "$hdr/lago_disola.hdr" 63 0.88
.\CeladonStudy.exe autumn_crossing.ppm 800 160 10 16 qmc orb "$hdr/autumn_crossing.hdr" 20 0.49
.\CeladonStudy.exe noordhoek_sunset.ppm 800 160 10 16 qmc orb "$hdr/noordhoek_sunset.hdr" 7 0.67
.\CeladonStudy.exe winter_lake_01.ppm 800 160 10 16 qmc orb "$hdr/winter_lake_01.hdr" 19 1.47
~~~

程序输出 PPM，带 .clean 的是程序自带的去噪版。四张图均为单个悬浮玻璃球，固定相机、光圈、球体位置和玻璃折射率（1.51）。全景方向与曝光分别调整，适合观察倒像和反射，不适合比较绝对亮度。

Environment.hpp 自行解码 Radiance RGBE，按方向做经纬映射与双线性插值。场景仅包含理想光滑的玻璃球，反射和折射光线离开球体后直接查询环境辐亮度。CeladonPathTracing.cpp 在玻璃球前两个界面按菲涅尔权重分别追踪反射和透射分支。未启用专用焦散算法或色散。场景几何在 CeladonScene.cpp 的 Subject::Orb 分支。

4K HDR 全景来自 Poly Haven，授权见 https://polyhaven.com/license
- https://polyhaven.com/a/lago_disola
- https://polyhaven.com/a/autumn_crossing
- https://polyhaven.com/a/noordhoek_sunset
- https://polyhaven.com/a/winter_lake_01
