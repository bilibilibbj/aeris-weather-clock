#!/usr/bin/env python3
"""Build the AERIS BOM / wiring workbook."""
from __future__ import annotations

from pathlib import Path

from openpyxl import Workbook
from openpyxl.styles import Alignment, Border, Font, PatternFill, Side
from openpyxl.utils import get_column_letter

ROOT = Path(__file__).resolve().parents[1]
OUT = ROOT / "docs" / "BOM_采购清单.xlsx"

NAVY = "102A43"
NAVY_2 = "1B3A57"
TEAL = "0E7490"
LIGHT = "F4F8FB"
LIGHT_BLUE = "E8F3F8"
LIGHT_AMBER = "FFF7E6"
WHITE = "FFFFFF"
INK = "182230"
MUTED = "53687A"
GRID = "C9D6E2"

THIN = Side(style="thin", color=GRID)
BORDER = Border(left=THIN, right=THIN, top=THIN, bottom=THIN)
CENTER = Alignment(horizontal="center", vertical="center", wrap_text=True)
LEFT = Alignment(horizontal="left", vertical="center", wrap_text=True)
RIGHT = Alignment(horizontal="right", vertical="center")


def fill(color: str) -> PatternFill:
    return PatternFill("solid", fgColor=color)


def style_range(ws, cell_range, font=None, fill_color=None, align=None,
                border=True, number_format=None):
    for row in ws[cell_range]:
        for cell in row:
            if font:
                cell.font = font
            if fill_color:
                cell.fill = fill(fill_color)
            if align:
                cell.alignment = align
            if border:
                cell.border = BORDER
            if number_format:
                cell.number_format = number_format


def title_block(ws, title: str, subtitle: str, ncols: int):
    last = get_column_letter(ncols)
    ws.merge_cells(f"A1:{last}1")
    ws["A1"] = title
    ws["A1"].font = Font(name="微软雅黑", size=22, bold=True, color=WHITE)
    ws["A1"].fill = fill(NAVY)
    ws["A1"].alignment = Alignment(horizontal="left", vertical="center")
    ws.row_dimensions[1].height = 42

    ws.merge_cells(f"A2:{last}2")
    ws["A2"] = subtitle
    ws["A2"].font = Font(name="微软雅黑", size=11, color=MUTED)
    ws["A2"].alignment = Alignment(horizontal="left", vertical="center")
    ws.row_dimensions[2].height = 24


def build_bom(wb: Workbook):
    ws = wb.active
    ws.title = "BOM"
    title_block(ws, "AERIS 天气时钟 · 物料清单（BOM）",
                "ESP32-S3-N16R8  /  2.8\" ILI9341 + XPT2046  /  SHT31-D  /  Open-Meteo  |  价格：2026-11 中国电商参考价，含税不含运费",
                9)

    headers = ["序号", "类别", "物料名称", "规格 / 型号", "数量",
               "参考单价\n(¥)", "小计\n(¥)", "采购关键词 / 备注", "属性"]
    ws.append([])
    ws.append(headers)
    header_row = 4
    for col in range(1, 10):
        c = ws.cell(row=header_row, column=col)
        c.font = Font(name="微软雅黑", size=11, bold=True, color=WHITE)
        c.fill = fill(NAVY_2)
        c.alignment = CENTER
        c.border = BORDER
    ws.row_dimensions[header_row].height = 36

    rows = [
        (1, "核心", "ESP32-S3 开发板", "ESP32-S3-N16R8，16MB Flash / 8MB OPI PSRAM，双 USB-C（已有）",
         1, 0.00, "已有；如需新购约 ¥45", "必选"),
        (2, "显示", "2.8 英寸 SPI TFT 触摸模块", "ILI9341，240×320，3.3V 逻辑，VCC 5V（接 5Vin），带 XPT2046 电阻触摸",
         1, 35.00, "2.8寸 ILI9341 SPI 240x320 带触摸 XPT2046", "必选"),
        (3, "传感", "SHT31-D 温湿度模块", "I2C，3.3V，0x44，板载上拉，±2%RH / ±0.3°C",
         1, 15.00, "SHT31-D 温湿度传感器模块 I2C 3.3V", "必选"),
        (4, "交互", "6×6×5 轻触按键", "常开，四脚，配 6mm 圆帽；页面切换/长按刷新",
         2, 0.80, "6*6*5 轻触按键 带帽 四脚", "必选"),
        (5, "电源", "电解电容", "470µF / 10V，跨接 5V 与 GND，抑制背光浪涌",
         2, 0.60, "470uF 10V 电解电容 直插", "必选"),
        (6, "电源", "陶瓷电容", "100nF / 50V，SHT31 与屏幕电源去耦",
         5, 0.10, "0.1uF 104 瓷片电容", "必选"),
        (7, "连接", "2.54mm 单排母", "1×9P，屏幕排线座", 2, 0.50, "2.54mm 单排母 9P", "必选"),
        (8, "连接", "2.54mm 单排母", "1×4P，SHT31 排线座", 2, 0.30, "2.54mm 单排母 4P", "必选"),
        (9, "连接", "2.54mm 单排母", "1×5P，XPT2046 触摸排线座", 2, 0.40, "2.54mm 单排母 5P", "必选"),
        (10, "线材", "24AWG 硅胶线", "8 色套装，约 30cm/色，耐弯折", 1, 8.00, "24AWG 硅胶线 8色 30cm", "必选"),
        (11, "装配", "双面洞洞板", "5×7cm，用于屏幕/传感器转接与固定", 2, 1.50, "5*7cm 双面洞洞板", "必选"),
        (12, "电源", "USB-C 5V 电源", "5V / 1A 以上，建议 5V/2A 余量", 1, 15.00, "5V 1A USB-C 电源适配器", "必选"),
        (13, "电源", "USB-C 数据线", "1m，支持数据传输（不是纯充电线）", 1, 8.00, "USB-C 数据线 1m", "必选"),
        (14, "紧固", "M2.5 螺丝", "M2.5×6 / ×8，内六角或十字", 8, 0.20, "M2.5*6 螺丝 不锈钢", "必选"),
        (15, "紧固", "M2.5 热熔铜螺母", "M2.5×5，3D 打印外壳预埋", 8, 0.40, "M2.5*5 热熔铜螺母", "必选"),
        (16, "装配", "3M 泡棉双面胶", "1mm 厚，固定屏幕与传感器", 1, 2.00, "3M 泡棉双面胶 1mm", "必选"),
        (17, "外壳", "3D 打印外壳", "PETG/ABS，哑光黑；按 hardware/enclosure.scad 打印",
         1, 25.00, "3D打印 PETG 黑色 哑光（或嘉立创3D打印）", "可选"),
        (18, "外壳", "亚克力透明面板", "60×45×2mm，激光切割，保护屏幕",
         1, 5.00, "亚克力面板 定制 60*45*2mm", "可选"),
    ]

    start = 5
    for i, (no, cat, name, spec, qty, price, note, attr) in enumerate(rows, start=start):
        ws.cell(row=i, column=1, value=no)
        ws.cell(row=i, column=2, value=cat)
        ws.cell(row=i, column=3, value=name)
        ws.cell(row=i, column=4, value=spec)
        ws.cell(row=i, column=5, value=qty)
        ws.cell(row=i, column=6, value=price)
        ws.cell(row=i, column=7, value=f"=E{i}*F{i}")
        ws.cell(row=i, column=8, value=note)
        ws.cell(row=i, column=9, value=attr)
        ws.row_dimensions[i].height = 42

        base_fill = LIGHT_AMBER if attr == "可选" else (LIGHT_BLUE if i % 2 == 1 else LIGHT)
        for col in range(1, 10):
            c = ws.cell(row=i, column=col)
            c.font = Font(name="微软雅黑", size=10, color=INK)
            c.fill = fill(base_fill)
            c.border = BORDER
            c.alignment = CENTER if col in (1, 2, 5, 6, 7, 9) else LEFT
        ws.cell(row=i, column=6).number_format = '"¥"#,##0.00'
        ws.cell(row=i, column=7).number_format = '"¥"#,##0.00'

    # Totals
    last = start + len(rows) - 1
    total_rows = [
        (last + 2, "必选小计（不含已有开发板）", f'=SUMIF($I${start}:$I${last},"必选",$G${start}:$G${last})'),
        (last + 3, "可选小计（外壳 + 亚克力）", f'=SUMIF($I${start}:$I${last},"可选",$G${start}:$G${last})'),
        (last + 4, "合计（含可选，不含已有开发板）", f"=G{last + 2}+G{last + 3}"),
        (last + 5, "若新购开发板，估算总价", f"=G{last + 4}+45"),
    ]
    for r, label, formula in total_rows:
        ws.merge_cells(start_row=r, start_column=1, end_row=r, end_column=6)
        c = ws.cell(row=r, column=1, value=label)
        c.font = Font(name="微软雅黑", size=11, bold=True, color=INK)
        c.alignment = Alignment(horizontal="right", vertical="center")
        c.fill = fill(LIGHT_BLUE)
        for col in range(1, 7):
            ws.cell(row=r, column=col).border = BORDER
            ws.cell(row=r, column=col).fill = fill(LIGHT_BLUE)
        v = ws.cell(row=r, column=7, value=formula)
        v.font = Font(name="微软雅黑", size=12, bold=True, color=TEAL)
        v.number_format = '"¥"#,##0.00'
        v.alignment = RIGHT
        v.fill = fill(WHITE)
        v.border = BORDER
        ws.merge_cells(start_row=r, start_column=8, end_row=r, end_column=9)
        note = ws.cell(row=r, column=8, value="价格仅供预算，下单前以店铺实时价为准")
        note.font = Font(name="微软雅黑", size=9, color=MUTED)
        note.alignment = LEFT
        ws.row_dimensions[r].height = 26

    widths = {"A": 6, "B": 9, "C": 22, "D": 44, "E": 7, "F": 12, "G": 11, "H": 44, "I": 8}
    for col, width in widths.items():
        ws.column_dimensions[col].width = width
    ws.freeze_panes = "A5"
    ws.sheet_view.showGridLines = False
    ws.print_title_rows = "1:4"
    ws.page_setup.orientation = "landscape"
    ws.page_setup.fitToWidth = 1
    ws.page_setup.fitToHeight = 0
    ws.sheet_properties.pageSetUpPr.fitToPage = True
    ws.oddFooter.center.text = "AERIS 天气时钟 · BOM v1.0 · 2026-11"
    ws.oddFooter.right.text = "第 &P / &N 页"
    return start, last


def build_wiring(wb: Workbook):
    ws = wb.create_sheet("接线表")
    title_block(ws, "接线表 · ESP32-S3-N16R8",
                "断电接线；屏幕逻辑 3.3V、VCC 5Vin、LED 3.3V；所有模块共地。以实物丝印为准。", 5)
    headers = ["ESP32-S3 引脚", "屏幕 / 外设引脚", "线色建议", "功能", "备注"]
    ws.append([])
    ws.append(headers)
    for col in range(1, 6):
        c = ws.cell(row=4, column=col)
        c.font = Font(name="微软雅黑", size=11, bold=True, color=WHITE)
        c.fill = fill(NAVY_2)
        c.alignment = CENTER
        c.border = BORDER
    ws.row_dimensions[4].height = 30

    rows = [
        ("5Vin", "VCC", "红", "5V 供电", "开发板 5V 轨（来自 USB-C）；不是 GPIO，不要接 3.3V"),
        ("GND", "GND", "黑", "地", "共地"),
        ("GPIO10", "CS", "橙", "SPI 片选", "屏幕 CS"),
        ("GPIO8", "RST", "紫", "屏幕复位", "也可接开发板 RST 以外的空闲脚"),
        ("GPIO9", "DC", "蓝", "数据/命令", "屏幕 DC"),
        ("GPIO11", "MOSI", "绿", "SPI 数据", "屏幕 SDI/MOSI"),
        ("GPIO12", "SCK", "黄", "SPI 时钟", "屏幕 SCK/CLK"),
        ("3V3", "LED", "橙", "背光", "屏幕 LED/BL；不要接 GPIO"),
        ("GPIO13", "MISO", "灰", "SPI 读回", "本项目不读屏幕，可不接"),
        ("3V3", "VCC", "橙", "SHT31 供电", "3.3V，不要接 5Vin/5V"),
        ("GND", "GND", "黑", "SHT31 地", "共地"),
        ("GPIO4", "SDA", "青", "I2C 数据", "模块地址 0x44"),
        ("GPIO5", "SCL", "青", "I2C 时钟", "100kHz"),
        ("GPIO6", "按键一端", "绿", "按键输入", "内部上拉，按下为低（备用）"),
        ("GND", "按键另一端", "黑", "按键地", "短按切页，长按刷新"),
        ("GPIO16", "T_CLK", "绿", "触摸 SPI 时钟", "独立 GPIO 位操作，不占屏幕 SPI"),
        ("GPIO7", "T_CS", "黄", "触摸片选", "低有效"),
        ("GPIO17", "T_DIN", "蓝", "触摸数据输入", ""),
        ("GPIO18", "T_DO", "紫", "触摸数据输出", ""),
        ("GPIO15", "T_IRQ", "红", "触摸中断", "低有效；不接则把 TOUCH_USE_IRQ 改 0"),
    ]
    for i, row in enumerate(rows, start=5):
        for j, value in enumerate(row, start=1):
            c = ws.cell(row=i, column=j, value=value)
            c.font = Font(name="微软雅黑", size=10, color=INK)
            c.fill = fill(LIGHT_BLUE if i % 2 else LIGHT)
            c.alignment = CENTER if j in (1, 2, 3) else LEFT
            c.border = BORDER
        ws.row_dimensions[i].height = 34

    note_row = 5 + len(rows) + 1
    ws.merge_cells(start_row=note_row, start_column=1, end_row=note_row, end_column=5)
    c = ws.cell(row=note_row, column=1,
                value="注意：屏幕模块若为 3.3V 单电源版本，请把 VCC 接 3V3 并确认背光限流；常见 2.8 寸 ILI9341 模块为 VCC 5V（接开发板 5Vin）、逻辑 3.3V。5Vin 是板载 5V 轨，不是 GPIO；不要同时外接 5V 与 USB。照片中的红色 V1.2 模块触摸排针只有 T_CLK/T_CS/T_DIN/T_DO/T_IRQ 五根信号，没有独立触摸 VCC/GND，触摸芯片由屏幕 VCC/GND 供电。")
    c.font = Font(name="微软雅黑", size=10, color="B45309", bold=True)
    c.fill = fill(LIGHT_AMBER)
    c.alignment = LEFT
    c.border = BORDER
    ws.row_dimensions[note_row].height = 66

    widths = {"A": 18, "B": 18, "C": 12, "D": 22, "E": 58}
    for col, width in widths.items():
        ws.column_dimensions[col].width = width
    ws.freeze_panes = "A5"
    ws.sheet_view.showGridLines = False
    ws.print_title_rows = "1:4"
    ws.page_setup.orientation = "landscape"
    ws.page_setup.fitToWidth = 1
    ws.page_setup.fitToHeight = 0
    ws.sheet_properties.pageSetUpPr.fitToPage = True


def build_notes(wb: Workbook):
    ws = wb.create_sheet("采购与装配")
    title_block(ws, "采购、装配与调试说明",
                "建议先按 BOM 备料，再按接线表焊接/压线，最后烧录固件。", 3)
    ws.column_dimensions["A"].width = 4
    ws.column_dimensions["B"].width = 24
    ws.column_dimensions["C"].width = 90
    ws.sheet_view.showGridLines = False

    sections = [
        ("采购提示", [
            ("屏幕", "买“2.8寸 ILI9341 SPI 240×320 带触摸”时确认：触摸芯片是 XPT2046、排针有 T_CLK/T_CS/T_DIN/T_DO/T_IRQ、3.3V 逻辑。不同批次引脚顺序可能不同，以丝印为准。"),
            ("触摸版", "如果店家只写“电容触摸/FT6236”，接线和本代码不同；本方案按 XPT2046 电阻触摸写。"),
            ("按键", "4 脚内部只有 A/B 两组节点，同组两脚常通；每组任取一脚接 GPIO6/GND。用万用表确认分组，不要同组两脚分别接信号和地。"),
            ("传感器", "SHT31-D 模块比 DHT22 贵几元，但精度和一致性更好；不要买成 SHT30 裸片。"),
            ("电源", "5V/1A 足够；若背光较亮或线较长，建议 5V/2A。USB-C 线必须能传数据。"),
            ("外壳", "没有 3D 打印机可在嘉立创/淘宝找 PETG 打印服务；也可用亚克力板 + 铜柱搭一个简化外壳。"),
        ]),
        ("装配顺序", [
            ("1", "先在洞洞板上焊好屏幕排母、触摸排母、SHT31 排母、按键和电源去耦电容，不装屏幕。"),
            ("2", "用万用表检查 5Vin 与 GND、3.3V 与 GND 是否短路。"),
            ("3", "只给开发板上电，确认 3.3V/5Vin 正常，再插屏幕和传感器。"),
            ("4", "先烧录固件，完成 4 点触摸校准，确认屏幕点亮、WiFi 连接、时间同步，再装入外壳。"),
            ("5", "传感器放在外壳底部通风处，远离 ESP32 与稳压器；必要时在传感器与主板之间加泡棉隔热。"),
        ]),
        ("调试要点", [
            ("白屏/花屏", "检查 CS/DC/RST/SCK/MOSI 与 3.3V 逻辑；降低 SPI 频率到 20MHz 测试；确认 `LCD_ROTATION` 与 `LCD_INVERT`。"),
            ("颜色反相", "把 config.h 中 `LCD_INVERT` 改为 1。"),
            ("SHT31 读不到", "确认 ADDR 接 GND（0x44）、SDA/SCL 不反、模块 3.3V 供电、总线上拉正常。"),
            ("触摸没反应", "检查屏幕 VCC/GND 是否正常、T_CLK/T_CS/T_DIN/T_DO/T_IRQ 五根信号是否接对；触摸排针没有 VCC/GND，不要额外供电；T_IRQ 不接时把 TOUCH_USE_IRQ 改成 0；长按 BOOT 可先跳过校准。"),
            ("触摸坐标偏", "正常运行时长按左上角状态点，或上电时按住 BOOT，重新做 4 点校准；数据保存在 NVS。"),
            ("WiFi 连不上", "ESP32-S3 只支持 2.4GHz；检查 SSID/密码、路由器是否开启 AP 隔离/ MAC 过滤。"),
            ("天气不更新", "看串口日志；确认 NTP 已同步、api.open-meteo.com 可访问；代码使用 `setInsecure()`，公共天气数据无 token。"),
            ("字体缺字", "UI 字体只含 GB2312 一级常用字；城市名用生僻字时，运行 `tools/gen_fonts.py` 重新生成并加入字形。"),
        ]),
        ("可选升级", [
            ("RTC", "加 DS3231/PCF8563 做断电走时；当前依赖 NTP，断电后需重新同步。"),
            ("自动亮度", "加 BH1750 与环境光，通过屏幕背光三极管/MOSFET 做 PWM 调光；当前 LED 固定接 3.3V。"),
            ("触摸", "换带 CST816S 的圆屏或加触摸面板，可去掉按键。"),
            ("OTA", "分区表已留双 4MB OTA 槽位，可加 ArduinoOTA/HTTP OTA。"),
        ]),
        ("资料与许可", [
            ("天气数据", "Open-Meteo（https://open-meteo.com），免费非商用；商用请阅读其条款并署名。"),
            ("字体", "Noto Sans SC，SIL Open Font License；生成脚本在 tools/gen_fonts.py。"),
            ("代码", "示例工程可自由修改用于个人学习与作品制作。"),
        ]),
    ]

    row = 4
    for title, items in sections:
        ws.merge_cells(start_row=row, start_column=1, end_row=row, end_column=3)
        c = ws.cell(row=row, column=1, value=title)
        c.font = Font(name="微软雅黑", size=13, bold=True, color=WHITE)
        c.fill = fill(NAVY_2)
        c.alignment = Alignment(horizontal="left", vertical="center")
        ws.row_dimensions[row].height = 28
        row += 1
        for key, value in items:
            k = ws.cell(row=row, column=2, value=key)
            k.font = Font(name="微软雅黑", size=10, bold=True, color=INK)
            k.alignment = Alignment(horizontal="left", vertical="top", wrap_text=True)
            k.fill = fill(LIGHT_BLUE)
            k.border = BORDER

            v = ws.cell(row=row, column=3, value=value)
            v.font = Font(name="微软雅黑", size=10, color=INK)
            v.alignment = Alignment(horizontal="left", vertical="top", wrap_text=True)
            v.fill = fill(LIGHT)
            v.border = BORDER
            ws.row_dimensions[row].height = 38
            row += 1
        row += 1

    ws.page_setup.orientation = "portrait"
    ws.page_setup.fitToWidth = 1
    ws.page_setup.fitToHeight = 0
    ws.sheet_properties.pageSetUpPr.fitToPage = True


def main():
    wb = Workbook()
    build_bom(wb)
    build_wiring(wb)
    build_notes(wb)
    wb.calculation.fullCalcOnLoad = True
    OUT.parent.mkdir(parents=True, exist_ok=True)
    wb.save(OUT)
    print(f"wrote {OUT}")


if __name__ == "__main__":
    main()
