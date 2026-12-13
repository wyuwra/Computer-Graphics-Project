# 计算机图形学大作业

- [A1 光线追踪](A1/README.md) 基于课程提供的 [NRenderer](https://gitee.com/nankaigraphics/nrenderer-comment) 框架。主要代码在 `A1/code/components/ray_tracing`，测试场景和 HDR 全景在 `A1/resource/ray_tracing`。
- [A2 流体模拟](A2/) 预留给组员独立提交。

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

## 提交 A2

克隆本仓库后将 A2 项目放到 `A2/`，保留源码、依赖及运行说明，跳过原项目的 .git 和本地编译目录。在仓库根目录执行以下命令。

~~~powershell
git switch -c a2
git add A2
git commit -m "Add A2 fluid simulation"
git push -u origin a2
~~~

在 GitHub 上发起合并到 main 的拉取请求。
