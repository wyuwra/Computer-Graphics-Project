# 计算机图形学大作业

- [A1 光线追踪](A1/README.md) 基于课程提供的 [NRenderer](https://gitee.com/nankaigraphics/nrenderer-comment) 框架。主要代码在 `A1/code/components/ray_tracing`，测试场景和 HDR 全景在 `A1/resource/ray_tracing`。
- [A2 流体模拟](A2/README.md) 在课程粒子框架中实现二维和三维溃坝、运动固体交互、隐式曲面重建与水体折射。[查看动画](A2/report/demo.gif)
- [A1 独立报告](A1/report/main.pdf) · [A2 独立报告](A2/report/main.pdf) · [联合实验报告 PDF](report/main.pdf) · [LaTeX 源文件](report/main.tex) · [编译说明](report/README.md)

## 编译和测试 A1

使用安装了 C++ 桌面开发、CMake 和 Ninja 的 Visual Studio 2022。在仓库根目录打开 x64 开发人员 PowerShell，执行以下命令。

~~~powershell
cmake -S A1/code -B A1/code/out/build/release -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build A1/code/out/build/release --parallel 6
ctest --test-dir A1/code/out/build/release -R RayTracing --output-on-failure
Set-Location A1/code/out/build/release
.\CeladonStudy.exe preview.ppm 800 160 10 16 qmc orb ../../../../resource/ray_tracing/hdr/lago_disola.hdr 63 0.88
~~~

程序输出原图 `preview.ppm` 和去噪版 `preview.clean.ppm`。其他场景的运行命令见 [A1 说明](A1/README.md)。
