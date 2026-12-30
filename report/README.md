# 计算机图形学大作业报告

| 版本 | PDF | LaTeX 入口 |
|---|---|---|
| A1 玻璃球的光线追踪与采样优化 | [独立报告](../A1/report/main.pdf) | [A1/report/main.tex](../A1/report/main.tex) |
| A2 二维与三维粒子流体模拟 | [独立报告](../A2/report/main.pdf) | [A2/report/main.tex](../A2/report/main.tex) |
| A1 与 A2 合并版 | [联合报告](main.pdf) | [report/main.tex](main.tex) |

合并版共用封面和目录，依次排入 A1 摘要、A1 正文、A2 摘要、A2 正文。参考文献合并去重，附录统一放在末尾。附录 A 和 B 保留 A1 的 AI 使用说明、程序与场景素材，附录 C 记录 A2 的 AI 使用情况和实验复现步骤。

## 编译

每份报告均可单独复制对应的整个 report 目录编译。在 Windows 上安装 TeX Live，确保宋体、黑体、楷体和 Times New Roman 可用。进入需要编译的报告目录，执行以下命令。若日志提示交叉引用变化，再编译一次。

~~~powershell
xelatex -halt-on-error main.tex
xelatex -halt-on-error main.tex
~~~

## 同步内容

- A1 的摘要及正文分别在 abstract-a1.tex 和 a1.tex，取自 A1/report/main.tex。复核色散和 64 SPP 局部误差的原始数据见 [A1/report/data](../A1/report/data)。
- 修改 A2 时先编辑 A2/report 中的 abstract-a2.tex、a2.tex、appendix-a2.tex，再将这三个文件同步到本目录。图表引用由 LaTeX 随章节编号更新。
- A2 的图像和日志在独立版的 data 目录及合并版的 figures 目录各保留一份。screen.png 是初版水面重建的对照图，其余流体图可用当前框架的 --export 导出。曲线直接读取 CSV，更新实验后还需核对摘要、正文和表格中的统计值。
