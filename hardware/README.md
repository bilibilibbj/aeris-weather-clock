# 外壳文件说明

- `enclosure.scad`：参数化 OpenSCAD 源文件，改尺寸/开孔请改这里。
- `enclosure_front.stl`：前框，正面朝下打印，无需支撑。
- `enclosure_back.stl`：后壳，背板朝下（绕 X 轴旋转 180°）打印；内部显示 shelf 需要树状支撑。
- `enclosure_back_iso.png`：后壳渲染图，仅用于预览方向/开孔，不是打印文件。

## 默认尺寸

| 项目 | 尺寸 |
|---|---:|
| 外形 | 92 × 72 × 32 mm |
| 屏幕窗口 | 60 × 46 mm |
| 屏幕 PCB 安装位 | 69.2 × 50 × 1.6 mm |
| 主板 cradle | 27 × 53 mm |
| 前框固定 | 4 × M2.5 热熔铜螺母 |
| USB 出线 | 14 × 8 mm，底部 |
| 按键孔 | 6.2 mm，顶部 |

## 打印建议

- PETG，0.2mm 层高，3 圈壁，20% 填充。
- 前框正面朝下；后壳背板朝下。
- 后壳内部显示 shelf 是悬空结构，需要支撑；打印后清理支撑并试装屏幕。
- 前框四个孔压入 M2.5×5 热熔铜螺母（烙铁 250–280°C）。
- 屏幕与前框之间贴 1mm 泡棉胶；SHT31 用泡棉胶固定在后壳底部 shelf。

## 重新导出 STL

```bash
openscad -D 'part="front"' -o enclosure_front.stl enclosure.scad
openscad -D 'part="back"'  -o enclosure_back.stl  enclosure.scad
```

Windows PowerShell 中引号可能需要写成：

```powershell
& "C:\Program Files\OpenSCAD\openscad.com" -D 'part=\"front\"' -o enclosure_front.stl enclosure.scad
& "C:\Program Files\OpenSCAD\openscad.com" -D 'part=\"back\"'  -o enclosure_back.stl  enclosure.scad
```

## 触摸版注意

带 XPT2046 的触摸版会在屏幕前面多一层触摸玻璃/胶层，整体比无触摸版厚约 1.5–2.5mm。默认 `bezel_t=4` 是按无触摸模块留的余量；装触摸版前先量“触摸面到 PCB 背面”的总厚度：

- 如果总厚度 >4mm，把 `bezel_t` 改成 6，并把 `front_bezel()` 里的 recess 深度从 1.8 改成 3.0–4.0；
- 或在屏幕与前框之间加 1mm 泡棉垫高，不要硬压触摸玻璃；
- 重新导出 STL 后再打印。

## 重要提醒

不同厂家的 2.8 寸 ILI9341 模块 PCB 尺寸可能相差 1–2mm。**打印前先用卡尺量实物**，至少核对：

- PCB 长宽；
- 排针/排线位置和高度；
- 屏幕 active area 与 PCB 边缘的距离；
- 4 个安装孔是否存在（本外壳用 shelf + 泡棉压紧，不依赖屏幕安装孔）。

如需调整，修改 `enclosure.scad` 顶部的 `case_w`、`win_w`、`disp_w` 等参数后重新导出。
