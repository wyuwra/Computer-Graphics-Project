# 玻璃球与 HDR 环境照明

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
