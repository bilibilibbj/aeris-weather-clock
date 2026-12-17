//! Fluent 2 视觉：配色、字体、圆角卡片、开关、进度条

use egui::{
    Color32, CornerRadius, FontFamily, FontId, Frame, Margin, Response, RichText, Stroke, StrokeKind,
    TextStyle, Ui, Vec2,
};

#[derive(Clone, Copy, PartialEq, Eq)]
pub enum Scheme {
    Dark,
    Light,
}

#[derive(Clone, Copy)]
pub struct Palette {
    pub bg: Color32,
    pub layer: Color32,
    pub card: Color32,
    pub card_hover: Color32,
    pub stroke: Color32,
    pub text: Color32,
    pub text_dim: Color32,
    pub text_faint: Color32,
    pub accent: Color32,
    pub accent_text: Color32,
    pub accent_soft: Color32,
    pub success: Color32,
    pub warn: Color32,
    pub danger: Color32,
    pub track: Color32,
}

impl Palette {
    pub fn of(scheme: Scheme) -> Self {
        match scheme {
            Scheme::Dark => Palette {
                bg: Color32::from_rgb(0x20, 0x20, 0x20),
                layer: Color32::from_rgb(0x27, 0x27, 0x27),
                card: Color32::from_rgb(0x2C, 0x2C, 0x2C),
                card_hover: Color32::from_rgb(0x32, 0x32, 0x32),
                stroke: Color32::from_rgb(0x3A, 0x3A, 0x3A),
                text: Color32::from_rgb(0xFF, 0xFF, 0xFF),
                text_dim: Color32::from_rgb(0xC5, 0xC5, 0xC5),
                text_faint: Color32::from_rgb(0x9A, 0x9A, 0x9A),
                accent: Color32::from_rgb(0x60, 0xCD, 0xFF),
                accent_text: Color32::from_rgb(0x00, 0x3A, 0x50),
                accent_soft: Color32::from_rgba_unmultiplied(0x60, 0xCD, 0xFF, 0x28),
                success: Color32::from_rgb(0x6C, 0xCB, 0x5F),
                warn: Color32::from_rgb(0xFC, 0xE1, 0x00),
                danger: Color32::from_rgb(0xFF, 0x99, 0xA4),
                track: Color32::from_rgb(0x3A, 0x3A, 0x3A),
            },
            Scheme::Light => Palette {
                bg: Color32::from_rgb(0xF3, 0xF3, 0xF3),
                layer: Color32::from_rgb(0xEE, 0xEE, 0xEE),
                card: Color32::from_rgb(0xFF, 0xFF, 0xFF),
                card_hover: Color32::from_rgb(0xF9, 0xF9, 0xF9),
                stroke: Color32::from_rgb(0xE5, 0xE5, 0xE5),
                text: Color32::from_rgb(0x1A, 0x1A, 0x1A),
                text_dim: Color32::from_rgb(0x5D, 0x5D, 0x5D),
                text_faint: Color32::from_rgb(0x8A, 0x8A, 0x8A),
                accent: Color32::from_rgb(0x00, 0x67, 0xC0),
                accent_text: Color32::from_rgb(0xFF, 0xFF, 0xFF),
                accent_soft: Color32::from_rgba_unmultiplied(0x00, 0x67, 0xC0, 0x1E),
                success: Color32::from_rgb(0x0F, 0x7B, 0x0F),
                warn: Color32::from_rgb(0x9D, 0x5D, 0x00),
                danger: Color32::from_rgb(0xC4, 0x2B, 0x1C),
                track: Color32::from_rgb(0xE0, 0xE0, 0xE0),
            },
        }
    }
}

/// 加载 Windows 自带字体：Segoe UI Variable（拉丁）+ 中文字体
fn load_system_fonts(ctx: &egui::Context) {
    let mut fonts = egui::FontDefinitions::default();

    let latin = load_first(&[
        r"C:\Windows\Fonts\SegUIVar.ttf",
        r"C:\Windows\Fonts\segoeui.ttf",
    ]);
    let cjk = load_first(&[r"C:\Windows\Fonts\msyh.ttc", r"C:\Windows\Fonts\simhei.ttf"]);

    let mut proportional: Vec<String> = Vec::new();
    if let Some((name, data)) = latin {
        fonts.font_data.insert(name.clone(), std::sync::Arc::new(egui::FontData::from_owned(data)));
        proportional.push(name);
    }
    if let Some((name, data)) = cjk {
        fonts.font_data.insert(name.clone(), std::sync::Arc::new(egui::FontData::from_owned(data)));
        proportional.push(name);
    }
    for (i, fallback) in fonts.families.get(&FontFamily::Proportional).cloned().unwrap_or_default().iter().enumerate() {
        if !proportional.contains(fallback) {
            proportional.push(fallback.clone());
            let _ = i;
        }
    }
    if !proportional.is_empty() {
        fonts.families.insert(FontFamily::Proportional, proportional);
    }

    // 等宽：Consolas + 中文
    let mut mono: Vec<String> = Vec::new();
    if let Some((name, data)) = load_first(&[r"C:\Windows\Fonts\consola.ttf"]) {
        fonts.font_data.insert(name.clone(), std::sync::Arc::new(egui::FontData::from_owned(data)));
        mono.push(name);
    }
    if let Some(list) = fonts.families.get(&FontFamily::Monospace).cloned() {
        for f in list {
            if !mono.contains(&f) {
                mono.push(f);
            }
        }
    }
    if !mono.is_empty() {
        fonts.families.insert(FontFamily::Monospace, mono);
    }

    ctx.set_fonts(fonts);
}

/// 读取字体文件；遇到 TTC 集合（egui 无法解析）就跳过
fn load_first(paths: &[&str]) -> Option<(String, Vec<u8>)> {
    for (i, p) in paths.iter().enumerate() {
        let Ok(data) = std::fs::read(p) else { continue };
        if data.len() < 4 {
            continue;
        }
        if &data[..4] == b"ttcf" {
            continue; // 字体集合不支持
        }
        let name = format!("sysfont{i}");
        return Some((name, data));
    }
    None
}

pub fn configure(ctx: &egui::Context, scheme: Scheme) {
    load_system_fonts(ctx);
    let p = Palette::of(scheme);

    let mut visuals = match scheme {
        Scheme::Dark => egui::Visuals::dark(),
        Scheme::Light => egui::Visuals::light(),
    };
    visuals.panel_fill = p.bg;
    visuals.window_fill = p.bg;
    visuals.extreme_bg_color = p.layer;
    visuals.faint_bg_color = p.layer;
    visuals.override_text_color = Some(p.text);
    visuals.widgets.noninteractive.bg_fill = p.card;
    visuals.widgets.noninteractive.bg_stroke = Stroke::new(1.0, p.stroke);
    visuals.widgets.inactive.bg_fill = p.card;
    visuals.widgets.inactive.weak_bg_fill = p.card;
    visuals.widgets.inactive.bg_stroke = Stroke::new(1.0, p.stroke);
    visuals.widgets.inactive.fg_stroke = Stroke::new(1.0, p.text);
    visuals.widgets.hovered.bg_fill = p.card_hover;
    visuals.widgets.hovered.weak_bg_fill = p.card_hover;
    visuals.widgets.hovered.bg_stroke = Stroke::new(1.0, p.stroke);
    visuals.widgets.hovered.fg_stroke = Stroke::new(1.0, p.text);
    visuals.widgets.active.bg_fill = p.card_hover;
    visuals.widgets.active.weak_bg_fill = p.card_hover;
    visuals.widgets.active.bg_stroke = Stroke::new(1.0, p.accent);
    visuals.widgets.active.fg_stroke = Stroke::new(1.0, p.text);
    visuals.selection.bg_fill = p.accent_soft;
    visuals.selection.stroke = Stroke::new(1.0, p.accent);
    visuals.window_corner_radius = CornerRadius::same(8);
    visuals.window_stroke = Stroke::new(1.0, p.stroke);
    ctx.set_visuals(visuals);

    ctx.all_styles_mut(|style| {
        style.text_styles = [
            (TextStyle::Heading, FontId::new(22.0, FontFamily::Proportional)),
            (TextStyle::Body, FontId::new(14.0, FontFamily::Proportional)),
            (TextStyle::Button, FontId::new(14.0, FontFamily::Proportional)),
            (TextStyle::Small, FontId::new(12.0, FontFamily::Proportional)),
            (TextStyle::Monospace, FontId::new(13.0, FontFamily::Monospace)),
        ]
        .into();
        style.spacing.item_spacing = Vec2::new(10.0, 8.0);
        style.spacing.button_padding = Vec2::new(14.0, 7.0);
        style.spacing.interact_size.y = 30.0;
        style.animation_time = 0.12;
    });
}

// ---------------------------------------------------------------- 组件
pub fn card_frame(p: &Palette) -> Frame {
    Frame::NONE
        .fill(p.card)
        .stroke(Stroke::new(1.0, p.stroke))
        .corner_radius(CornerRadius::same(8))
        .inner_margin(Margin::same(16))
}

/// 圆角填充块
pub fn rounded_rect(ui: &mut Ui, size: Vec2, radius: u8, fill: Color32, stroke: Option<Color32>) -> Response {
    let (rect, resp) = ui.allocate_exact_size(size, egui::Sense::hover());
    let painter = ui.painter();
    painter.rect_filled(rect, CornerRadius::same(radius), fill);
    if let Some(s) = stroke {
        painter.rect_stroke(
            rect,
            CornerRadius::same(radius),
            Stroke::new(1.0, s),
            StrokeKind::Inside,
        );
    }
    resp
}

/// Fluent 开关
pub fn toggle(ui: &mut Ui, on: &mut bool, p: &Palette) -> Response {
    let size = Vec2::new(40.0, 20.0);
    let (rect, mut resp) = ui.allocate_exact_size(size, egui::Sense::click());
    if resp.clicked() {
        *on = !*on;
        resp.mark_changed();
    }
    let t = ui.ctx().animate_bool_responsive(resp.id, *on);
    let bg = if *on { p.accent } else { p.track };
    let r = rect.height() / 2.0;
    ui.painter().rect_filled(rect, CornerRadius::same(10), bg);
    let cx = egui::lerp((rect.left() + r)..=(rect.right() - r), t);
    let knob = if *on { p.accent_text } else { p.text_dim };
    ui.painter().circle_filled(egui::pos2(cx, rect.center().y), r - 3.0, knob);
    resp
}

/// 细进度条
pub fn bar(ui: &mut Ui, ratio: f32, color: Color32, p: &Palette, height: f32) {
    let width = ui.available_width();
    let (rect, _) = ui.allocate_exact_size(Vec2::new(width, height), egui::Sense::hover());
    let r = CornerRadius::same((height / 2.0) as u8);
    ui.painter().rect_filled(rect, r, p.track);
    let w = (width * ratio.clamp(0.0, 1.0)).max(if ratio > 0.0 { height } else { 0.0 });
    if w > 0.0 {
        let fill = egui::Rect::from_min_size(rect.min, Vec2::new(w, height));
        ui.painter().rect_filled(fill, r, color);
    }
}

/// 状态胶囊
pub fn pill(ui: &mut Ui, text: &str, dot: Option<Color32>, p: &Palette) {
    let galley = ui.painter().layout_no_wrap(
        text.to_string(),
        FontId::new(13.0, FontFamily::Proportional),
        p.text,
    );
    let pad = Vec2::new(12.0, 5.0);
    let dot_w = if dot.is_some() { 10.0 } else { 0.0 };
    let size = Vec2::new(galley.size().x + pad.x * 2.0 + dot_w, galley.size().y + pad.y * 2.0);
    let (rect, _) = ui.allocate_exact_size(size, egui::Sense::hover());
    ui.painter().rect_filled(rect, CornerRadius::same(12), p.layer);
    ui.painter().rect_stroke(
        rect,
        CornerRadius::same(12),
        Stroke::new(1.0, p.stroke),
        StrokeKind::Inside,
    );
    let mut x = rect.left() + pad.x;
    if let Some(c) = dot {
        ui.painter().circle_filled(egui::pos2(x + 4.0, rect.center().y), 4.0, c);
        x += dot_w;
    }
    ui.painter().galley(
        egui::pos2(x, rect.center().y - galley.size().y / 2.0),
        galley,
        p.text_dim,
    );
}

/// 主按钮（Fluent 强调色）
pub fn accent_button(ui: &mut Ui, text: &str, p: &Palette) -> Response {
    let galley = ui.painter().layout_no_wrap(
        text.to_string(),
        FontId::new(14.0, FontFamily::Proportional),
        p.accent_text,
    );
    let size = Vec2::new(galley.size().x + 32.0, 32.0);
    let (rect, resp) = ui.allocate_exact_size(size, egui::Sense::click());
    let fill = if resp.hovered() {
        p.accent.linear_multiply(0.9)
    } else {
        p.accent
    };
    ui.painter().rect_filled(rect, CornerRadius::same(4), fill);
    ui.painter().galley(
        rect.center() - galley.size() / 2.0,
        galley,
        p.accent_text,
    );
    resp
}

/// 次按钮（描边）
pub fn subtle_button(ui: &mut Ui, text: &str, p: &Palette) -> Response {
    let galley = ui.painter().layout_no_wrap(
        text.to_string(),
        FontId::new(14.0, FontFamily::Proportional),
        p.text,
    );
    let size = Vec2::new(galley.size().x + 28.0, 32.0);
    let (rect, resp) = ui.allocate_exact_size(size, egui::Sense::click());
    let fill = if resp.hovered() { p.card_hover } else { p.card };
    ui.painter().rect_filled(rect, CornerRadius::same(4), fill);
    ui.painter().rect_stroke(
        rect,
        CornerRadius::same(4),
        Stroke::new(1.0, p.stroke),
        StrokeKind::Inside,
    );
    ui.painter().galley(rect.center() - galley.size() / 2.0, galley, p.text);
    resp
}

/// 导航项
pub fn nav_item(ui: &mut Ui, label: &str, icon: Icon, selected: bool, p: &Palette) -> Response {
    let width = ui.available_width();
    let (rect, resp) = ui.allocate_exact_size(Vec2::new(width, 40.0), egui::Sense::click());
    if selected {
        ui.painter().rect_filled(rect, CornerRadius::same(6), p.accent_soft);
        let bar_rect = egui::Rect::from_min_size(
            egui::pos2(rect.left(), rect.center().y - 8.0),
            Vec2::new(3.0, 16.0),
        );
        ui.painter().rect_filled(bar_rect, CornerRadius::same(2), p.accent);
    } else if resp.hovered() {
        ui.painter().rect_filled(rect, CornerRadius::same(6), p.card_hover);
    }
    let fg = if selected { p.text } else { p.text_dim };
    draw_icon(ui, icon, egui::pos2(rect.left() + 18.0, rect.center().y), fg);
    ui.painter().text(
        egui::pos2(rect.left() + 36.0, rect.center().y),
        egui::Align2::LEFT_CENTER,
        label,
        FontId::new(14.0, FontFamily::Proportional),
        fg,
    );
    resp
}

#[derive(Clone, Copy)]
pub enum Icon {
    Monitor,
    Image,
    Camera,
    Gear,
}

fn draw_icon(ui: &Ui, icon: Icon, c: egui::Pos2, color: Color32) {
    let pt = ui.painter();
    let s = Stroke::new(1.6, color);
    match icon {
        Icon::Monitor => {
            let r = egui::Rect::from_center_size(c, Vec2::new(16.0, 12.0));
            pt.rect_stroke(r, CornerRadius::same(2), s, StrokeKind::Inside);
            pt.line_segment([egui::pos2(c.x - 5.0, c.y + 9.0), egui::pos2(c.x + 5.0, c.y + 9.0)], s);
            pt.line_segment([egui::pos2(c.x, c.y + 6.0), egui::pos2(c.x, c.y + 9.0)], s);
        }
        Icon::Image => {
            let r = egui::Rect::from_center_size(c, Vec2::new(16.0, 13.0));
            pt.rect_stroke(r, CornerRadius::same(2), s, StrokeKind::Inside);
            pt.circle_filled(egui::pos2(c.x - 4.0, c.y - 3.0), 1.6, color);
            pt.line_segment([egui::pos2(c.x - 7.0, c.y + 5.0), egui::pos2(c.x - 1.0, c.y - 1.0)], s);
            pt.line_segment([egui::pos2(c.x - 1.0, c.y - 1.0), egui::pos2(c.x + 7.0, c.y + 5.0)], s);
        }
        Icon::Camera => {
            let r = egui::Rect::from_center_size(egui::pos2(c.x, c.y + 1.0), Vec2::new(17.0, 12.0));
            pt.rect_stroke(r, CornerRadius::same(3), s, StrokeKind::Inside);
            pt.circle_stroke(egui::pos2(c.x, c.y + 1.0), 4.0, s);
            pt.line_segment([egui::pos2(c.x - 4.0, c.y - 8.0), egui::pos2(c.x + 4.0, c.y - 8.0)], s);
        }
        Icon::Gear => {
            pt.circle_stroke(c, 6.5, s);
            for i in 0..8 {
                let a = i as f32 * std::f32::consts::TAU / 8.0;
                let d = Vec2::new(a.cos(), a.sin());
                pt.line_segment([c + d * 6.5, c + d * 9.0], s);
            }
        }
    }
}

pub fn heading(ui: &mut Ui, text: &str, p: &Palette) {
    ui.label(RichText::new(text).size(20.0).color(p.text).strong());
}

pub fn caption(ui: &mut Ui, text: &str, p: &Palette) {
    ui.label(RichText::new(text).size(12.0).color(p.text_faint));
}

pub fn dim(ui: &mut Ui, text: &str, p: &Palette) {
    ui.label(RichText::new(text).size(13.0).color(p.text_dim));
}
