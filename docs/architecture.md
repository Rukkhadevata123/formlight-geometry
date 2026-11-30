# 架构与核心实现

Formlight Geometry 将几何内核、交互文档状态和 Vulkan/ImGui 前端拆分成清晰的三层 C++23 命名模块，让几何算法与拟合逻辑可以在无窗口环境下独立测试。[CMakeLists.txt](../CMakeLists.txt)

## 1. 模块分层

| CMake 目标 | 职责 | 主要源码目录 |
| --- | --- | --- |
| `formlight_geometry_core` | 纯几何内核：B-Rep 实体与三角化、B 样条/Bézier 曲线与曲面求值、节点与权重工具、等参线与采样网格 | `src/geometry/brep/`、`src/geometry/curves/`、`src/geometry/surfaces/` |
| `formlight_geometry_model` | 应用与文档层：可编辑曲线/曲面会话、曲线/曲面插值与逼近、单步撤销历史、`.occtlab` 与 STEP 读写、GPU NURBS 缓冲打包、B-Rep 面拾取与投影变换 | `src/application/`、`src/document/`、`src/render/compute/nurbs_grid_*`、`src/render/viewport/` |
| `formlight-geometry` | 交互工作台前端：Vulkan-Hpp（动态渲染 + Synchronization2）、Slang 计算/预览管线、环绕相机、SDL3 窗口与 Dear ImGui 编辑面板 | `src/vulkan_window.cppm`、`src/render/`、`src/ui/` |

模块书写约定：`.cppm` 文件用 `export` 暴露对外接口，像曲线拟合、曲面插值/逼近这类较长的实现拆到同模块的独立 `.cpp` 单元中（例如 [bspline_curve.cppm](../src/geometry/curves/bspline_curve.cppm) 与 [curve_fitting.cpp](../src/geometry/curves/curve_fitting.cpp)）。

## 2. GPU NURBS 曲面求值与数值稳定性

在工作台中开启 `Show GPU mesh` 或执行 `Compare positions and normals with OCCT` 时，CPU 负责打包参数与节点，GPU 通过计算着色器 [nurbs_grid.slang](../shaders/nurbs_grid.slang) 并行计算网格顶点与单位法向，再与 OCCT 在 CPU（`double` 精度）的求值结果逐点对照。[缓冲打包](../src/render/compute/nurbs_grid_input.cppm) · [计算管线](../src/render/compute/nurbs_grid_mesh.cppm) · [误差报告](../src/render/compute/nurbs_grid_report.cppm)

### 内存布局
CPU 将整张曲面的输入与输出打包进同一块 `RWByteAddressBuffer`（binding 0）：
1. **输出顶点区**：每个采样点占 8 个 `float`（`NurbsGridVertex`：局部坐标 + 有理分母 `W`，以及单位法向 + 状态标志 `W`）；初始化为全 0，用来检测未被着色器写入的异常顶点。
2. **控制点区**：每个控制点存为 `float4(local_xyz, scaled_weight)`，坐标相对 `origin = poles.front()` 偏移、权重按最大权重归一化，减少 FP32 精度损失。
3. **节点与采样表**：U、V 两轴各自展开后的归一化节点向量，紧跟每个网格采样点的 `(parameter, packed_span_and_crease)` 对。

### 为保证 FP32 精度与法向一致性所做的四处设计
1. **CPU 双精度定位 span 与折痕**：在 `pack_nurbs_grid` 中用 `double` 查找每个采样参数所在的节点区间 `span`，同时检测重数等于次数的内部节点并打上 `crease` 标记，打包为 `(span << 1) | crease` 传给 GPU。这样参数舍入到 `float` 时不会意外跨过 $C^0$ 折痕。
2. **每采样点选最大基函数控制点作局部锚点**：着色器用 `strongestBasis` 选出当前贡献最大的控制点作为局部 `anchor`，累加所有偏移量 `(p.xyz - anchor) * (p.w * bu[i] * bv[j])` 后再加回 `anchor`。即使在退化边或权重相差悬殊的区域，也能避免大坐标相减造成有效位丢失。
3. **按局部跨距缩放导数**：`basisAt` 在递推最高阶基函数时对局部跨距坐标求导（乘以当前区间宽度 `width`），保持正向缩放而不必除以极小的节点区间长度。
4. **商法则切向与退化法向保护**：记齐次和为 $(S, W)$，其对局部参数的一阶偏导为 $(S_u, W_u)$ 与 $(S_v, W_v)$，则切向量方向满足（略去正公共分母 $W$）：

$$
\mathbf{t}_u \propto S_u - \mathbf{p}\, W_u, \qquad \mathbf{t}_v \propto S_v - \mathbf{p}\, W_v
$$

着色器先将 $\mathbf{t}_u$、$\mathbf{t}_v$ 各自按最大分量缩放后单位化，再做叉积。结果 `normal.w` 明确区分三种状态：`1` 为有效单位法向，`0` 为折痕处或两切向近乎平行（叉积模长 $\le 8\varepsilon_{\text{fp32}}$），`-1` 为非有限数值异常。

## 3. B-Rep 三角化、面拾取与 STEP 往返

- **保留拓扑面映射的三角化**（[brep_mesh.cppm](../src/geometry/brep/brep_mesh.cppm)）：`BRepMeshData` 除了保存连续的 `MeshVertex`（局部坐标 + 法向）与 `indices` 供 Vulkan 绘制外，还记录每个 `TopoDS_Face` 对应的 `(first_index, index_count, face)` 区间。拾取射线命中三角形后，可沿索引区间反查回具体的 OCCT 拓扑面，高亮整个面并读取其解析曲面类型与表面积（[面拾取](../src/render/viewport/brep_face_picking.cppm) · [面属性](../src/geometry/brep/brep_face_properties.cppm)）。
- [单实体 STEP 读写](../src/document/step_solid.cppm)使用毫米坐标。`read_step_solid` 接受一个可转换根，可逐层解开仅含一个子项的 compound，最终实体须通过 `BRepCheck_Analyzer` 校验。`write_step_solid` 校验实体后通过 `io::write_atomically` 写出。
- [带孔板示例校验](../src/document/plate_step.cppm)使用 `BRepGProp` 对照原件与导入件的体积及唯一柱面孔壁的面积。
- [实体视图](../src/application/solid_view.cppm)持有 CPU 网格及其原始拓扑。导入时以包围盒中心为网格原点，以对角线确定取景比例。拾取结果同时携带 `TopoDS_Face` 和面属性。
- [B-Rep 工作区](../src/ui/brep_workspace.cppm)通过 SDL 原生文件选择器打开 STEP。回调将选择结果交给主线程，主线程读取实体并上传网格。上传成功后才替换当前导入件、清空选面并重置相机。取消选择或导入失败时可以在原视图上继续操作。

### 接入单实体编辑

在 STEP 实体模式下，从 `BRepPreview::source_solid(PreviewShape::imported)` 取得当前实体，从 `selected_face()` 取得选中面。几何操作应构造独立的结果，保留原件供失败回退和撤销使用。在主线程等待上一帧绘制完成后，将结果 `TopoDS_Solid` 交给 `replace_imported_solid(result)`。实体和选面的引用只在当前快照有效。

尺寸编辑和导入件编辑共用同一条替换路径。它先校验结果，再沿用原网格的世界坐标原点、显示比例和离散精度生成网格。GPU 上传完成后才切换快照，并清空旧拓扑的高亮。方块和导入件分别保留一步撤销与重做。打开另一个 STEP 会为新文件建立独立的历史。见[视口接口](../src/render/preview/brep_preview.cppm)和[选面平移回归](../tests/brep/solid_edit.cpp)。
