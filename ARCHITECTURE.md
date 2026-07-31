# My3drenderer 架构说明

> 一个基于 SDL2 的纯软件光栅化 3D 渲染器（Software Rasterizer），用 C 语言实现，单线程 CPU 渲染。
> 本文件用于教学目的，梳理整体架构、模块职责与模块间的关联。

## 1. 总体定位

这是一个**固定功能管线（Fixed-Function Pipeline）式的软件渲染器**——用 C 语言把 GPU 的渲染流程完整地在 CPU 上实现了一遍。没有可编程着色器，每个阶段都是一个普通 C 函数，对应 GPU 管线的一个阶段：

| GPU 概念 | 本项目实现 | 位置 |
|---|---|---|
| 顶点处理（VS） | `process_graphic_pipeline_stages` | `Main.c:355` |
| 图元装配 + 裁剪 | `clip_polygon`（Sutherland–Hodgman） | `clipping.c:196` |
| 投影 + 视口变换 | 透视矩阵 + 透视除法 + 视口缩放 | `Main.c:514-536` |
| 光栅化（RS） | 扫描线 / AABB + edge function 两套 | `triangle.c` |
| 片元着色（PS） | Blinn-Phong / PBR 逐像素函数 | `light.c`、`pbr.c` |
| 深度测试 | Z-Buffer（存 1/w 倒深度） | `display.c:245-263` |
| 帧缓冲 | `color_buffer` + SDL 纹理上屏 | `display.c:265-274` |

学习价值：每一阶段都是独立、可单步调试的纯 CPU 代码，非常适合教学。

## 2. 模块全景与依赖关系

```
                    ┌─────────────────────────────────────┐
                    │            Main.c (应用层)           │
                    │  主循环 / 输入 / 管线编排 / 渲染调度   │
                    └──────────┬──────────┬──────────────┘
              (直接调用所有模块)│          │
        ┌──────────┬───────────┼──────────┼─────────┬─────────────┐
        ▼          ▼           ▼          ▼         ▼             ▼
   ┌─────────┐ ┌─────────┐ ┌────────┐ ┌────────┐ ┌────────┐ ┌──────────┐
   │ mesh.c  │ │camera.c │ │clipping│ │display │ │ light.c│ │  pbr.c   │
   │OBJ/贴图 │ │ FPS相机 │ │ 视锥裁剪│ │ SDL/缓冲│ │Blinn-   │ │  GGX PBR │
   │ 加载    │ └────┬────┘ └───┬────┘ └───┬────┘ │ Phong  │ └────┬─────┘
   └──┬──────┘      │          │          │      └───┬────┘      │
      │             ▼          ▼          ▼          │           │
      │        ┌─────────┐ ┌──────────┐              │           │
      │        │ matrix.c│ │triangle.c│◄─────────────┴───────────┘
      │        │ 4x4矩阵 │ │ 光栅化/   │   (shader 都在这层被调用)
      │        └────┬────┘ │ 逐像素着色│
      │             ▼      └────┬─────┘
      │        ┌─────────┐      │
      ├───────►│ vector.c│◄─────┘
      │        │ 向量运算 │
      │        └─────────┘
      ▼
 ┌──────────┐   ┌─────────┐   ┌──────────┐
 │  array.c │   │ material│   │  upng.c  │
 │ 动态数组 │   │  材质单例│   │PNG解码(第三方)│
 └──────────┘   └─────────┘   └──────────┘
```

依赖方向是单向的：`Main.c` 在最顶层编排，往下是各功能模块，最底层是 `vector.c`（数学基元）与 `upng.c`（PNG 解码）。`triangle.c` 是"光栅化 + 片元着色"的枢纽，同时被 `Main.c`、`mesh.c`、`clipping.c` 依赖（因为它定义了 `face_t` 与 `triangle_t` 两个核心结构）。

## 3. 核心数据结构（理解数据怎么流动的关键）

整个渲染器只围绕 4 个数据结构工作：

```
┌─────────────────────────────────────────────────────────┐
│ vect3_t/vect4_t   向量（float x,y,z[,w]）                │
│ mat4_t            4x4 矩阵（float m[4][4]）              │
└─────────────────────────────────────────────────────────┘
        │                                    │
        ▼                                    ▼
┌──────────────────┐              ┌──────────────────────┐
│  mesh_t  (mesh.h) │              │  face_t  (triangle.h) │
│ 模型空间数据      │   faces[]    │ 单个三角形面：         │
│ ├ vertices[]      │ ──────────►  │ ├ a,b,c  顶点索引     │
│ ├ model_normals[] │              │ ├ n0,n1,n2 法线索引   │
│ ├ faces[]         │              │ ├ a_uv..  每顶点UV    │
│ ├ tangents[]      │              │ └ color   面颜色      │
│ ├ bitangents[]    │              └──────────────────────┘
│ ├ textures(6张贴图)│
│ └ scale/rot/trans │
└──────────────────┘
        │ 渲染管线变换（Main.c）
        ▼
┌─────────────────────────────────────────────────────────┐
│  triangle_t  (triangle.h)   渲染就绪数据（屏幕空间）       │
│ ├ points[3]      → 屏幕空间 x,y,z,w（w 是投影前的 z！）    │
│ ├ normals/tangents/bitangents[3] → 世界空间插值属性        │
│ ├ texcoords[3]   → UV                                        │
│ ├ vertex_colors[3] → Gouraud 顶点色                          │
│ ├ color          → flat 面颜色                                │
│ └ texture/normalmap/glowmap/roughmap/metallic/ao → 贴图指针   │
└─────────────────────────────────────────────────────────┘
```

关键理解点：

- `mesh_t` 是**模型空间的静态数据**（从 OBJ 加载后不变）；
- `triangle_t` 是**屏幕空间的临时渲染数据**（每帧由管线重新生成）；
- `face_t` 是二者之间的桥——通过**索引**（而不是复制顶点）引用 mesh 里的顶点/法线；
- 中间还有一个裁剪用的 `polygon_t`（最多 10 个顶点的多边形），是裁剪过程中的中间态。

## 4. 渲染管线数据流（一帧的完整旅程）

```
                    ┌────────────────────────────────────┐
   OBJ/PNG 文件      │   load_mesh_* (mesh.c)             │
   ────────────────► │   顶点/面/法线/UV + 6 张贴图 → mesh_t │
                    └────────────────────────────────────┘
                                     │
                    ┌────────────────▼────────────────────┐
                    │ update() → process_graphic_pipeline │
                    │ _stages(mesh)   (Main.c:355)        │
                    │                                    │
                    │ ① 模型空间 (顶点/法线/切线)           │
                    │    × [T][Rz][Ry][Rx][S] 世界矩阵      │
                    │    法线 × 逆转置(世界矩阵)  ← 保证垂直  │
                    │ ② 世界空间 → × lookAt 视图矩阵          │
                    │ ③ 视图空间：背面剔除（点积判断）         │
                    │ ④ 视锥裁剪：6 平面逐面裁剪(Sutherland)  │
                    │ ⑤ 透视投影 → ÷w → NDC → y翻转 → 视口    │
                    │ ⑥ 计算 flat 色 + Gouraud 顶点色        │
                    │ ⑦ 组装 triangle_t → 全局渲染队列        │
                    └────────────────┬────────────────────┘
                                     │ triangles_to_render[]
                    ┌────────────────▼────────────────────┐
                    │ render()  (Main.c:684)              │
                    │ ① 清空 color/z buffer，画背景网格      │
                    │ ② 按渲染模式（数字键1-0切换）调用：     │
                    │   - 扫描线填充 / AABB填充              │
                    │   - AABB 纹理 (Blinn-Phong 逐像素)     │
                    │   - AABB 多纹理 (PBR 逐像素)           │
                    │   - 线框 / 顶点叠加                    │
                    │ ③ 每像素：重心坐标 → 插值 → 深度测试 →   │
                    │    着色 → 写入 color_buffer            │
                    │ ④ SDL_UpdateTexture → 上屏            │
                    └────────────────────────────────────┘
```

每一帧循环：`process_input() → update() → render()`，60FPS 限帧（`FRAME_TARGET_TIME`，见 `display.h`）。

## 5. 模块详细说明

### 5.1 `display.c/h` — 输出层（地基）

- **职责**：SDL 窗口（无边框全屏）、`color_buffer`（uint32_t RGBA）、`z_buffer`（float）、画点/线/矩形/网格、颜色打包解包、渲染模式/剔除模式的状态机（`render_method`、`cull_method` 枚举在此定义）。
- **关键关联**：所有其他模块都通过 `draw_pixel` / `get_z_buffer_at` / `pack_color` / `unpack_color` 与它交互。
- **教学点**：`draw_line` 是 DDA 算法；`pack_color` 是 ARGB 位运算。

### 5.2 `vector.c` / `matrix.c` — 数学库（最底层）

- `vector.c`：vect2/3/4 的加减乘除、点积、叉积、归一化、旋转。
- `matrix.c`：4x4 单位/缩放/旋转/平移矩阵、矩阵乘法、`mat4_make_perspective`（对称透视）、`mat4_look_at`（左手系）、`mat4_make_inverse`（手写伴随矩阵求逆）、`transform_NBT_to_world`（法线贴图用的 TBN 基变换）。
- **教学点**：`mat4_make_inverse` 是展开式手写逆矩阵，适合讲解伴随矩阵法。

### 5.3 `mesh.c/h` — 模型加载

- OBJ 解析（`load_mesh_obj_data`）：支持 `v`/`vt`/`vn`/`f v/vt/vn` 格式，索引从 1 开始所以要 `-1`。
- 6 种贴图加载：diffuse、normalmap、glowmap、roughmap、metalmap、aomap。
- `calculate_vertex_normal`：面法线累积到顶点再归一化（经典平均法线算法）。
- `calculate_tangents_and_bitangents`：根据 UV 差分解切线方程，再正交化。
- **关联**：依赖 `array.c`（动态数组）、`upng.c`（PNG 解码）、`material.c`（面颜色用全局材质色）。

### 5.4 `triangle.c/h` — 光栅化 + 片元着色（核心枢纽）

包含**两套光栅化方法**（本仓库最大的模块，约 1080 行）：

| 方法 | 函数 | 原理 | 状态 |
|---|---|---|---|
| 扫描线 | `draw_filled_triangle`（平底+平顶拆分） | 按 y 排序，逐扫描线插值 x 边界 | 在用（纯色填充） |
| 扫描线 | `draw_textured_triangle` | 同上 + 纹理 | 已弃用（Main.c 中调用被注释） |
| AABB | `draw_aabb_triangle` / `draw_aabb_base_textured_triangle` / `draw_aabb_multi_textured_triangle` | 包围盒 + edge function（`edge_cross`）+ top-left 规则（`is_top_left`） | 在用（纹理/PBR 走这个） |

- **教学点**：AABB 方法是现代 GPU 的标准做法；`is_top_left` 的 bias 规则解决共享边不重复填充的问题（避免裂缝）。
- **每像素处理流程**：重心坐标（`barycentric_weights`）→ 插值 1/w、u/w、v/w（**透视校正**）→ 插值法线/切线/副切线 → 深度测试 → 调 shader → 写缓冲。
- **关联**：是 `Main.c` 的渲染目标、`light.c`/`pbr.c` 的 shader 调用方、`display.c` 的像素写入方。

### 5.5 `clipping.c/h` — 视锥裁剪

- `init_frustum_planes`：用 fov 和 z_near/z_far 构造 6 个平面（点+法线表示）。
- `clip_polygon`：依次对 6 个平面做 Sutherland–Hodgman 裁剪，穿过的边用 `float_lerp` 插值出新顶点（同时插值 UV 和法线）。
- **关联**：在 `Main.c:499` 被调用，裁剪结果再拆回三角形（`triangles_from_polygon`）。
- 已知缺陷：切线/副切线没有随裁剪插值，被裁剪三角形边缘处法线贴图会轻微错位。

### 5.6 `light.c` — Blinn-Phong 光照（传统着色）

- `simple_phong_reflection`：ambient + diffuse（`max(N·L,0)`）+ specular（`max(N·H, shininess)` 半程向量）——用于 flat 和 Gouraud 两个层级。
- `phong_reflection`：进阶版——法线贴图扰动（TBN 变换）+ 粗糙度贴图混合光泽 + 发光贴图。
- **关联**：被 `Main.c`（顶点色计算）和 `triangle.c`（逐像素调用）共同使用。

### 5.7 `pbr.c` — 物理渲染

- 完整 Cook-Torrance BRDF：**GGX 法线分布**（`GGX_Distribution`）+ **Smith 几何项**（`GeometrySchlickGGX` ×2）+ **Schlick 菲涅尔**（`FresnelSchlick`）。
- 两条工作流：`BRDF_PBR_MetallicRoughness`（金属度/粗糙度）和 `BRDF_PBR_SpecularGlossiness`（高光色/光泽度）。
- 已知缺陷：MetallicRoughness 分支实际未使用光颜色；`pbr.c:79` 处 `vect3_new` 调用参数个数不匹配。
- **关联**：被 `draw_aabb_multi_textured_triangle` 调用，当前渲染硬编码使用 SpecularGlossiness 分支（`triangle.c:876`）。

### 5.8 `camera.c` / `material.c` — 全局状态单例

- `camera_t`：位置 + 方向 + yaw/pitch，`get_camera_look_at_target` 用旋转矩阵更新方向。键盘 WASD/方向键控制。
- `material_t`：全局材质（颜色/高光指数/镜面强度），被 OBJ 面加载和所有 shader 读取。

### 5.9 辅助模块

- `array.c`：宏版动态数组（`array_push`），容量/占用数存在指针前 2 个 int 里。
- `swap.c`：`int_swap` / `float_swap`（三角形顶点排序用）。
- `texture.c`：`tex2_t` UV 结构 + 克隆。
- `upng.c`：第三方 PNG 解码库（LodePNG 派生），`upng_new_from_file` → `upng_decode` → `upng_get_buffer` 取像素。

## 6. 三层着色体系（从简到繁）

```
层级 1   Flat（面着色）    面法线 → simple_phong_reflection      Main.c:564
层级 2   Gouraud（顶点着色）顶点法线 → 每顶点算色 → 像素间插值颜色  Main.c:571-578
层级 3   Phong（像素着色）  像素法线插值 → 逐像素算光照
         ├─ Blinn-Phong    simple_phong_reflection（无法线贴图） triangle.c:1033
         └─ PBR            GGX+Smith+Schlick（带法线贴图/6张贴图）triangle.c:859-876
```

同一光照模型可以应用在面/顶点/像素三个粒度，对应三种着色质量与开销，是很好的教学递进。

## 7. 设计约定与注意点

1. **左手坐标系**：lookAt 里 `x = cross(up, z)`，相机默认看向 +Z（`Main.c:60`）。
2. **Z-Buffer 存的是 `1.0 - 1/w`（倒深度）**而非线性深度——"越小越近"，与直觉相反。
3. **`w` 保留投影前的 z**：`triangle_t.points[].w` 在屏幕空间里存的是投影前的 z，用于透视校正插值。
4. **V 轴翻转**：纹理 v 在光栅化入口统一 `1.0 - v`（`triangle.c:699`）。
5. **渲染模式热切换**：数字键 1-0 切换 wire/fill/textured/AABB 等 8 种模式（见 `Main.c:239-281`），便于演示管线各阶段。
6. **裁剪发生在视图空间、投影之前**（正确做法）；背面剔除也在视图空间。
7. **已知技术债**：光照坐标空间混用（视图空间法线 vs 世界空间光源）、矩阵在顶点循环里重复计算、切线裁剪不插值、PBR 光颜色缺失。

## 8. 键盘控制速查

| 按键 | 功能 |
|---|---|
| 1 / 2 | 线框 / 线框+顶点 |
| 3 / 4 | 纯色填充 / 填充+线框 |
| 5 / 6 | 纹理 / 纹理+线框 |
| 7 / 8 | 背面剔除 开 / 关 |
| 9 / 0 | AABB 填充 / AABB 多纹理（PBR） |
| W/S/A/D | 相机 pitch / 平移 |
| Q/E | 相机 y 轴升降 |
| 方向键 | 相机 yaw / 前进后退 |
| ESC | 退出 |

## 9. 构建

- 依赖：Visual Studio（平台工具集 v145，即 VS 2026+；若使用 VS 2022 请在 IDE 中右键解决方案 → "Retarget solution" 改回 v143），SDL2 安装于 `C:\SDL2`（头文件路径在 `renderer.vcxproj` 中硬编码）。
- 打开 `renderer/renderer.sln` 直接生成；模型与贴图位于 `renderer/renderer/assets/`。
- VS Code 用户：`.vscode/c_cpp_properties.json` 已配置 SDL2 includePath 供 IntelliSense 使用。
