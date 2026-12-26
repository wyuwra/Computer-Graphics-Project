# 联合实验报告

[完整 PDF](main.pdf) 的 LaTeX 入口为 [main.tex](main.tex)。在 Windows 上安装 TeX Live，确保宋体、黑体、楷体和 Times New Roman 可用。在本目录执行两轮 XeLaTeX，若页数变化，再执行一次以更新末页引用。

~~~powershell
xelatex -halt-on-error main.tex
xelatex -halt-on-error main.tex
~~~

- main.tex 包含双人封面、摘要、目录、参考文献和 A1 附录。
- a1.tex 保留王雅枫的玻璃球光线追踪与采样实验，a2.tex 为李子谦的粒子模拟和透明水面实验。appendix-a2.tex 记录 A2 开发过程与复现步骤。
- figures 中包含两部分插图及 A2 的 CSV。可单独复制整个 report 目录编译。screen.png 来自初版 A2 程序，用于图 7.1 对照。其余 A2 图可用当前框架的 --export 重建。
- 第 8 节曲线直接从 CSV 读取。替换日志后需同步核对正文数值和表 3。