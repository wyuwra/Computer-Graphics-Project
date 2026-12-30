# 玻璃球与 HDR 环境照明

## 编译与运行

使用 Windows x64、Visual Studio 的“使用 C++ 的桌面开发”工作负载、CMake 与 Ninja。在 x64 开发人员 PowerShell 中进入 A1 目录，执行下列命令。原实验使用 VS 2022，复核时也在 VS 2026 上完成构建和光追测试。运行图形界面无需 Python。

~~~powershell
cmake -S code -B code/out/build/release -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build code/out/build/release --parallel 6
ctest --test-dir code/out/build/release -R RayTracing --output-on-failure
.\code\out\build\release\NRenderer.exe
~~~

保留程序旁边的 NRServer.dll、components 和 hdr 目录。首次演示推荐选择 IOR Test。

## 文件索引

- code/components/ray_tracing/tools 包含光线追踪、场景、焦散网格、环境贴图、命令行与实验脚本。
- code/components/ray_tracing/src/StudyAdapter.cpp 将渲染器注册进课程框架。code/app/src/ui/views/SceneView.cpp 管理界面选项。
- resource/ray_tracing 保存环境贴图与自动测试场景。ray_cast 提供共用的求交与材质实现。
- [A1 报告](report/main.pdf) 的图 4.1 至 4.4 依次对应 Glass Steps、IOR Test、Dispersion Test 和 Glass Sampling。图 4.5 是采样误差收敛曲线，图 4.6 对应 HDR Glass Orb。
- [色散边缘数据](report/data/edges.csv) 中 abbe 为 0 表示关闭色散。[64 SPP 逐轮数据](report/data/detail64.csv) 给出两种 Halton 方法在种子 1 至 5 的全图 RMSE、亮斑局部 RMSE 和局部平均 SPP。图 4.4 的采样示意图使用种子 0，未参与五轮统计。

## NRenderer 图形界面

运行 code/out/build/release/NRenderer.exe。CMake 会将四张全景复制到构建目录下的 `hdr`。请保留同一构建生成的组件和 DLL。更新含共享结构体的头文件后，建议使用“全部重新生成”，避免旧组件读取错误的参数。

1. 在 Render Settings 中选择默认组件 `A1_PathTracing`，直接点击 Render，左侧自动切到 Result。预设自带相机与几何，无需导入场景。
2. 选择 HDR Glass Orb 后，可在 HDR 菜单切换四张全景。每次切换都会加载相应的水平角度和曝光预设。用 IOR 调整玻璃折射率，Yaw 调整朝向，Exposure 调整亮度。勾选 Dispersion 可开启玻璃球色散。保持 IOR 为 1.51，先关闭色散，再分别设 Abbe Vd 为 58 和 20，每次点击 Render，观察球内山脊和天空交界处的彩边。
3. Sampling 提供随机采样、Halton 和自适应 Halton。自适应模式至少需要 16 SPP。预览默认 480 × 288、32 SPP。复现下方命令行结果可设 Width 为 800，SPP 为 160，Bounces 为 10，选择 Halton。Denoise 控制是否显示去噪结果。
4. Scene 还可切换青瓷、玻璃静物、水池和香水瓶。调整参数后再次点击 Render。要渲染自行导入的场景，切换回原有的 RayTracing 或 RayTracing_KDTree 组件。

![A1 设置和渲染结果](A1-preview.png)

## 报告中的三组实验

在 Render Settings 中选择 A1_PathTracing，然后切换 Scene。选好参数后点击 Render，在 Result 中观察。切换到下列场景时，程序自动载入实验预设。离开实验场景时，普通展示参数恢复默认值。

| 入口 | 操作 | 观察内容 |
|---|---|---|
| IOR Test | 依次选择 1.00、1.33、1.51、2.42 | 林间小路的倒像与树冠反光。1.00 时球体轮廓消失是预期结果 |
| Dispersion Test | 依次选择 Off、Vd 60、Vd 30、Vd 15 | 固定 IOR 1.51，观察白色条纹右缘的彩边 |
| Glass Sampling | 切换 Sampling、SPP 和 Seed | 观察矩形光斑的噪声。默认 64 SPP，种子 1 |

前两组固定无吸收玻璃和针孔相机，关闭去噪与胶片颗粒。默认宽度 800、24 SPP、10 次反弹、Halton 采样。黑白条纹全景随构建复制到 hdr/bands.hdr。下列命令在程序目录运行，分别对应三组预设的默认结果。

~~~powershell
.\CeladonStudy.exe index.ppm 800 24 10 16 qmc optics hdr/autumn_crossing.hdr 20 0.49 0 1.51
.\CeladonStudy.exe bands.ppm 800 24 10 16 qmc optics hdr/bands.hdr 11.25 0.52 15 1.51
.\CeladonStudy.exe sample.ppm 480 64 10 16 qmc sampling hdr/winter_lake_01.hdr 19 1.47 0.15 1.51 1
~~~

在 A1/code 下运行以下命令复现报告数据，依赖 NumPy 和 Pillow。采样实验按 8 档预算、3 种策略和种子 1 至 5 运行，输出位于 out/glass_validation。脚本优先读取 A1/report/figures/reference.png。若没有可用的参考图，会自动渲染独立的 4096 SPP 参考图。

~~~powershell
python components/ray_tracing/tools/glass_validation.py optics
python components/ray_tracing/tools/glass_validation.py detail64
python components/ray_tracing/tools/glass_validation.py sampling
python components/ray_tracing/tools/glass_validation.py check
~~~

只核对图 4.2、4.3 和正文的 64 SPP 结果时，运行前两条即可。detail64 从左上角坐标 (236, 193) 起截取 96 × 58 像素，先对每个种子计算 RMSE，再对五轮取均值。sampling 运行完整的 120 次采样实验并生成 runs.csv 和 summary.csv。check 使用之前生成的图像复核统计量。不同机器上的耗时会有变化。

## 材质递进与光学对照

在 A1_PathTracing 中选择 Glass Steps，Material 依次选择 Diffuse（漫反射）、Mirror（镜面）、Fixed reflection（固定为法向反射率的玻璃）和 Fresnel（按入射角计算反射率）。前两项分别演示两种表面响应。后两项比较同一折射率的玻璃模型，全反射时都只追踪反射路径。Fresnel 下可独立开关 Dispersion 和 Caustics。摄影棚主光和桌面保持固定，HDR 环境用于离开场景的光线。对照图 4.1(b) 和 (c) 时关闭色散和去噪，只切换焦散。

从可执行文件目录运行以下命令预览同时开启焦散与色散的效果。steps 后依次是 HDR、转角、曝光、材质编号（0 到 3）、焦散开关、阿贝数（0 关闭色散）、折射率。

~~~powershell
.\CeladonStudy.exe result.ppm 1280 48 10 16 qmc steps hdr/lago_disola.hdr 63 0.88 3 1 20 1.51
~~~

提交包内的 data/render.ps1 可以从任意目录运行，使用 Release 版生成材质、焦散和环境对照图，输出到 code/out/showcase。需要 Python、Pillow 和 NumPy。

## 玻璃球采样实验

在 A1_PathTracing 中选择 Glass Sampling，HDR 选择 Winter Lake，保持 Yaw 19、Exposure 1.47，设置 IOR 1.51、Roughness 0.15、Width 480、Bounces 10，关闭 Denoise。选择 Random、Halton 或 Adaptive Halton，修改 SPP 后点击 Render。采样预设中的光斑由相机路径穿过玻璃后命中矩形面光源产生，独立于 Caustic Studio 的光子图。

玻璃采用 GGX 可见微表面法线采样，分布参数为粗糙度的平方。利用菲涅尔项选择反射与折射，按玻璃内的路径长度计算吸收。漫反射地面同时采用面光源直接采样与余弦半球采样，对命中面光源的贡献使用多重重要性采样。HDR 环境通过路径离开场景时查询。

三种策略共享相机采样、场景和路径深度。Random 随机生成散射及面光源位置样本。Halton 对前两次玻璃交互、第一次漫反射方向和面光源位置采用不同维度的低差异序列，每个像素独立平移。Adaptive Halton 先用独立随机样本估计亮度方差，再用 5 × 5 邻域平滑，在保留最低样本数的基础上按估计波动分配剩余路径。预采样计入总预算，不计入最终颜色。后续反弹仍使用伪随机数。

### 初版四档采样基准

在 A1/code 目录运行，Python 需安装 numpy、Pillow、matplotlib。工具会使用独立相机样本序列渲染 4096 SPP 参考图，再以 16、64、256、512 SPP 运行三组算法。

~~~powershell
python components/ray_tracing/tools/glass_benchmark.py
python components/ray_tracing/tools/glass_plots.py
Invoke-Item out/glass_sampling/index.html
~~~

输出目录为 out/glass_sampling。metrics.csv 保存三轮耗时和图像误差，matrix.png 为全景对比，curves.pdf 为矢量曲线，heat_64.png 等热力图由 16 位 counts.pgm 生成。每档色标随数据范围变化。三轮轮换算法顺序，各轮固定采样序列，测量时间取中位数。计时包含预采样、分配、样本分布图写入和路径追踪，排除 HDR 加载、场景构建与最终图像写入。RMSE 和 PSNR 在关闭去噪、关闭胶片颗粒的 8 位 RGB 图像上计算。参考图仍有采样误差。

### 本机实测

| 平均 SPP | Random RMSE | Halton RMSE | Adaptive Halton RMSE |
|---:|---:|---:|---:|
| 16 | 9.500 | 8.040 | 8.154 |
| 64 | 5.051 | 4.043 | 3.852 |
| 256 | 2.672 | 2.036 | 1.910 |
| 512 | 1.975 | 1.516 | 1.426 |

16 SPP 时，3 次预采样占每像素平均预算的 18.75%，普通 Halton 的实测误差最低。64 SPP 时，自适应分配的实际范围为 36 至 147 SPP，透射光斑附近的采样明显增加。在结果页的“透射光斑”框内（左上角为 x=236、y=193，宽 96、高 58），自适应平均分配 93.83 SPP，局部 RMSE 从随机采样的 12.47 降到 8.60。全图 RMSE 降低 23.7%，耗时中位数从 0.865 秒增至 0.921 秒。

## 玻璃球焦散

在 A1_PathTracing 中选择 Caustic Studio，固定 IOR = 1.51，切换 Caustics 后重新渲染。关闭时保留直射光遮挡、补光和玻璃反射折射，开启时加入透过玻璃球落在桌面的光能。勾选 Dispersion 可以对照三个波段的焦散。将 IOR 调至 1.25、Abbe Vd 调至 20 能更清楚地看到亮环，这是用于观察的低折射率参数。

从可执行文件目录运行，studio 后的参数依次为焦散开关、阿贝数（0 关闭色散）、折射率。

~~~powershell
.\CeladonStudy.exe shadow.ppm 1280 48 10 16 qmc studio 0 0 1.51
.\CeladonStudy.exe focus.ppm 1280 48 10 16 qmc studio 1 0 1.51
.\CeladonStudy.exe split.ppm 1280 48 10 16 qmc studio 1 20 1.51
.\CeladonStudy.exe ring.ppm 1280 48 10 16 qmc studio 1 20 1.25
~~~

CausticMap.hpp 在垂直于平行主光的球体投影圆盘上分配 524288 个等面积样本。根据斯涅尔定律求球内方向，用球内弦长定位出射点。光子功率乘以两次界面的菲涅尔透射率和球内吸收衰减。出射光与桌面的交点按双线性权重将功率分配到 768 × 768 的网格，除以单元面积并进行归一化核平滑，得到辐照度。相机路径命中桌面时，按漫反射率除以 π 将辐照度转换为出射辐亮度。

该估计针对单球和平面，只统计主光两次透射后直接抵达桌面的路径。暖白色主光从左后方照向球体，在右侧形成焦散。桌面的细粒石材纹理与灰蓝色补光渐变都按世界坐标计算，可以观察明暗交界在球内的弯曲。球内反射分支继续按菲涅尔权重分离，减少高光噪点。补光、反光板和直射阴影半影采用近似模型。调整 SPP 影响相机采样，光子样本数保持固定。

## 命令行渲染
在课程项目的 code 目录通过 CMake 构建 CeladonStudy，进入可执行文件目录。以下使用 code/out/build/release 的相对路径。orb 后依次指定 HDR 文件、全景水平转角（度）和相对曝光倍率。末尾可追加阿贝数（0 关闭，开启时为 15 至 90）与折射率（默认 1.51）。程序先以全景的对数平均亮度归一化，再乘以此倍率。

~~~powershell
$hdr = '../../../../resource/ray_tracing/hdr'
.\CeladonStudy.exe lago_disola.ppm 800 160 10 16 qmc orb "$hdr/lago_disola.hdr" 63 0.88
.\CeladonStudy.exe autumn_crossing.ppm 800 160 10 16 qmc orb "$hdr/autumn_crossing.hdr" 20 0.49
.\CeladonStudy.exe noordhoek_sunset.ppm 800 160 10 16 qmc orb "$hdr/noordhoek_sunset.hdr" 7 0.67
.\CeladonStudy.exe winter_lake_01.ppm 800 160 10 16 qmc orb "$hdr/winter_lake_01.hdr" 19 1.47
~~~

程序输出 PPM，带 .clean 的是程序自带的去噪版。四张图均为单个悬浮玻璃球，固定相机、光圈、球体位置和玻璃折射率（1.51）。全景方向与曝光分别调整，适合观察倒像和反射，不适合比较绝对亮度。

Environment.hpp 自行解码 Radiance RGBE，按方向做经纬映射与双线性插值。场景仅包含理想光滑的玻璃球，反射和折射光线离开球体后直接查询环境辐亮度。CeladonPathTracing.cpp 在玻璃球前两个界面按菲涅尔权重分别追踪反射和透射分支。色散默认关闭。开启后按两项柯西公式拟合折射率，用 656.3、587.6、486.1 nm 分别近似红、绿、蓝通道。三条路径共用相机采样，分别计算折射方向和菲涅尔权重，渲染耗时会增加。固定折射率时，阿贝数越小，红蓝光的折射率差越大。场景几何在 CeladonScene.cpp 的 Subject::Orb 分支。

4K HDR 全景来自 Poly Haven，授权见 https://polyhaven.com/license
- https://polyhaven.com/a/lago_disola
- https://polyhaven.com/a/autumn_crossing
- https://polyhaven.com/a/noordhoek_sunset
- https://polyhaven.com/a/winter_lake_01
