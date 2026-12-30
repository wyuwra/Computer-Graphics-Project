# A2 · 二维与三维流体模拟

基于[课程流体框架](https://gitee.com/nankaigraphics/fluid-sim-comment) 的 e44d5693 版本。使用原有 FluidSimulationSystem 入口、粒子系统和 Inspector、Scene、Project 窗口。选做拉格朗日粒子法，原有欧拉模块保留。

[A2 独立报告](report/main.pdf) · [A2 LaTeX](report/main.tex) · [实验图与数据](report/data) · [联合报告](../report/main.pdf) · [运动障碍物演示](report/demo.gif)

## 编译运行

在 Windows x64 的 Visual Studio 开发人员 PowerShell 中进入 A2 目录。需要 C++ 桌面开发工具、CMake、Ninja 和 OpenGL 3.3。本机验证使用 MSVC 19.51 Release。

~~~powershell
cmake -S code -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel 8
.\build\FluidSimulationSystem.exe
~~~

在 Inspector 的 methods 选择 Lagrangian 2d 或 Lagrangian 3d，点击 Continue 开始，Stop 暂停，Rerun 重置。勾选 Moving obstacle 后水柱重新生成，点击 Continue 可观察绕流。默认三维显示液面，Particle view 可切换到粒子速度着色。View 调整三维观察角。

二维图的箭头取附近粒子的加权平均速度方向，长度相同。颜色表示速率，超过 5 m/s 均用色标末端的黄色。三维透明槽壁的刻度间隔为 0.1 m，中间长刻度为 0.5 m。槽壁仅标示容器边界。

## 实验内容

- 两个 Lagrangian 模块的 Solver::solve() 调用 code/a2/Pbf.h，执行邻域配对、单边密度约束、速度平滑和壁面投影。code/a2/Scene.h 设置单位容器和可复现实验初值。
- 运动圆盘和球体使用给定轨迹的单向接触。Iterations 调整每步约束迭代次数，Substeps 调整每次绘图前的步数。默认每步投影 5 次，步长 1/640 s。
- code/a2/Surface.h 用归一化核插值绘制二维速度，code/a2/Water.h 从三维粒子重建隐式水面，通过光线求交计算折射、全反射、吸收和槽底聚光。LiquidView.h 将结果作为纹理交给框架 SceneView。
- 课程自带的 GLM 用于数学运算，GLFW、GLAD、ImGui 和 stb 用于界面、显示和写出图像。未调用外部流体求解器。AI 辅助范围见独立报告附录 A、联合报告附录 C。

## 复现实验

~~~powershell
ctest --test-dir build --output-on-failure
New-Item -ItemType Directory -Force build/results
Push-Location build/results
..\FluidSimulationSystem.exe --export
Pop-Location
Push-Location report
xelatex -halt-on-error main.tex
xelatex -halt-on-error main.tex
Pop-Location
~~~

同一框架的 --export 参数在当前目录写出 6 份 CSV 和 32 张 PNG（含 4 张离散粒子对照图），同名文件会覆盖。每组 960 步，模拟 1.5 s。3ball5_320.png 表示三维运动球体、每步五轮投影、第 320 步。CSV 的 mean_compression 和 peak_compression 为正密度偏差比例。height 为质心高度，front 为粒子中心的最大横坐标，单位 m。max_speed 的单位为 m/s。projections 统计当前步内固体接触投影次数。统计时跳过第 0 步初始状态。独立报告使用 A2/report/data 中的结果，联合报告使用根目录 report/figures 中的同一份数据。screen.png 为初版屏幕空间重建结果，用于独立版图 2.1 与合并版图 7.1 的中图。

在空目录中运行同一程序并加 --frames，可导出从第 0 步至第 960 步、相隔 8 步的 121 张二维、三维同步结果。演示 GIF 在导出帧上方标注了模拟时刻和速度标尺，按 50 ms/帧播放，相当于四分之一速。
