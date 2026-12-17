#![windows_subsystem = "windows"]

mod ble;
mod metrics;
mod serial_shot;
mod video;
mod theme;

use std::path::PathBuf;
use std::time::Duration;

use eframe::egui;
use egui::RichText;
use image::RgbImage;
use theme::{Palette, Scheme};

const APP_TITLE: &str = "AERIS 监控";
const CRED_GITHUB: &str = "AERIS 天气时钟 · 电脑端 v3.0";

#[derive(Clone, Copy, PartialEq, Eq)]
enum Page {
    Monitor,
    Wall,
    Shot,
    Settings,
}

struct App {
    scheme: Scheme,
    page: Page,
    ble: ble::Handle,
    status: ble::Status,
    status_text: String,
    snap: metrics::Snapshot,
    host: String,

    device_name: String,
    auto_connect: bool,
    paused: bool,
    push_cpu: bool,
    push_freq: bool,
    push_ctemp: bool,
    push_cpower: bool,
    push_gpu: bool,
    push_vram: bool,
    push_gtemp: bool,
    push_ram: bool,
    push_disk: bool,
    push_net: bool,
    push_sys: bool,
    push_mask: ble::PushMask,

    wall_path: Option<PathBuf>,
    wall_tex: Option<egui::TextureHandle>,
    wall_progress: f32,
    wall_text: String,
    wall_done: bool,
    anim_path: Option<PathBuf>,
    anim_text: String,
    anim_frames: u32,
    anim_fps: u32,

    shot_tex: Option<egui::TextureHandle>,
    shot_img: Option<RgbImage>,
    shot_text: String,
    shot_progress: f32,
    shot_path: String,

    autostart: bool,
    close_to_tray: bool,
    start_minimized: bool,

    ctx: egui::Context,
    content_w: f32,
    tray: Option<tray_icon::TrayIcon>,
    hidden: bool,
    quitting: bool,
    auto_capture_at: Option<std::time::Instant>,
    auto_anim: Option<PathBuf>,
    need_hide_next: bool,
}

impl App {
    fn new(cc: &eframe::CreationContext<'_>) -> Self {
        let scheme = Scheme::Dark;
        theme::configure(&cc.egui_ctx, scheme);

        let all: u16 = ble::PUSH_CPU
            | ble::PUSH_FREQ
            | ble::PUSH_CTEMP
            | ble::PUSH_CPOWER
            | ble::PUSH_GPU
            | ble::PUSH_VRAM
            | ble::PUSH_GTEMP
            | ble::PUSH_RAM
            | ble::PUSH_DISK
            | ble::PUSH_NET
            | ble::PUSH_SYS;
        let push_mask: ble::PushMask =
            std::sync::Arc::new(std::sync::atomic::AtomicU16::new(all));
        let ble = ble::spawn("AERIS-Clock".to_string(), push_mask.clone());
        let autostart = autostart_enabled();
        let start_minimized = std::env::args().any(|a| a == "--startup");

        let mut app = Self {
            scheme,
            page: match std::env::args().nth(2).as_deref() {
                Some("wall") => Page::Wall,
                Some("shot") => Page::Shot,
                Some("settings") => Page::Settings,
                _ if std::env::args().nth(1).as_deref() == Some("--page") => Page::Monitor,
                _ => Page::Monitor,
            },
            ble,
            status: ble::Status::Idle,
            status_text: "未连接".into(),
            snap: metrics::Snapshot::default(),
            host: metrics::Sampler::host_name(),
            device_name: "AERIS-Clock".into(),
            auto_connect: true,
            paused: false,
            push_cpu: true,
            push_freq: true,
            push_ctemp: true,
            push_cpower: true,
            push_gpu: true,
            push_vram: true,
            push_gtemp: true,
            push_ram: true,
            push_disk: true,
            push_net: true,
            push_sys: true,
            push_mask,
            wall_path: None,
            wall_tex: None,
            wall_progress: 0.0,
            wall_text: "未选择图片".into(),
            wall_done: false,
            anim_path: None,
            anim_text: "未选择视频".into(),
            anim_frames: 8,
            anim_fps: 8,
            shot_tex: None,
            shot_img: None,
            shot_text: String::new(),
            shot_progress: 0.0,
            shot_path: String::new(),
            autostart,
            close_to_tray: true,
            start_minimized: false,
            ctx: cc.egui_ctx.clone(),
            content_w: 700.0,
            tray: None,
            hidden: start_minimized,
            quitting: false,
            auto_anim: {
                let args: Vec<String> = std::env::args().collect();
                args.iter()
                    .position(|a| a == "--anim")
                    .and_then(|i| args.get(i + 1))
                    .map(PathBuf::from)
            },
            auto_capture_at: if std::env::args().any(|a| a == "--capture-once") {
                Some(std::time::Instant::now() + Duration::from_secs(15))
            } else {
                None
            },
            need_hide_next: start_minimized,
        };
        app.tray = build_tray(&app.host);
        if app.hidden {
            // 第一帧之后再隐藏，避免窗口闪一下
            app.need_hide_next = true;
        }
        app
    }

    fn palette(&self) -> Palette {
        Palette::of(self.scheme)
    }

    fn set_scheme(&mut self, ctx: &egui::Context, scheme: Scheme) {
        self.scheme = scheme;
        theme::configure(ctx, scheme);
    }

    fn poll_ble(&mut self) {
        while let Ok(ev) = self.ble.rx.try_recv() {
            match ev {
                ble::Ev::Status(s, t) => {
                    self.status = s;
                    self.status_text = t;
                }
                ble::Ev::Metrics(s) => self.snap = s,
                ble::Ev::Wall { progress, text, done, ok } => {
                    self.wall_progress = progress;
                    self.wall_text = text;
                    self.wall_done = done && ok;
                    let _ = self.wall_done;
                }
                ble::Ev::ShotProgress { ratio, text } => {
                    self.shot_progress = ratio;
                    self.shot_text = text;
                }
                ble::Ev::Shot { img, text } => {
                    if let Some(img) = img {
                        self.shot_progress = 1.0;
                        self.shot_img = Some(img.clone());
                        self.shot_tex = Some(texture_from_rgb(&self.ctx, &img));
                        self.shot_text = text;
                    } else if !text.is_empty() {
                        self.shot_text = text;
                    }
                }
            }
        }
    }

    fn poll_tray(&mut self, ctx: &egui::Context) {
        use tray_icon::menu::MenuEvent;
        while let Ok(ev) = MenuEvent::receiver().try_recv() {
            match ev.id.0.as_str() {
                "show" => {
                    self.hidden = false;
                    ctx.send_viewport_cmd(egui::ViewportCommand::Visible(true));
                    ctx.send_viewport_cmd(egui::ViewportCommand::Focus);
                }
                "toggle" => {
                    self.paused = !self.paused;
                    let _ = self.ble.tx.send(ble::Cmd::Enable(!self.paused));
                }
                "quit" => {
                    self.quitting = true;
                    let _ = self.ble.tx.send(ble::Cmd::Quit);
                    ctx.send_viewport_cmd(egui::ViewportCommand::Close);
                }
                _ => {}
            }
        }
        while let Ok(ev) = tray_icon::TrayIconEvent::receiver().try_recv() {
            if let tray_icon::TrayIconEvent::Click { button, .. } = ev {
                if button == tray_icon::MouseButton::Left {
                    self.hidden = false;
                    ctx.send_viewport_cmd(egui::ViewportCommand::Visible(true));
                    ctx.send_viewport_cmd(egui::ViewportCommand::Focus);
                }
            }
        }
    }

    // ------------------------------------------------------------ 顶部
    fn header(&mut self, ui: &mut egui::Ui) {
        let p = self.palette();
        let connected = self.status == ble::Status::Connected;

        // 工具栏固定高度内：左侧标题，右侧用有界布局右对齐
        ui.horizontal(|ui| {
            ui.vertical(|ui| {
                ui.label(RichText::new(APP_TITLE).size(20.0).color(p.text).strong());
                ui.label(RichText::new(format!("本机 {}", self.host)).size(12.0).color(p.text_faint));
            });

            let w = (self.content_w - 170.0).max(360.0);
            ui.allocate_ui_with_layout(
                egui::vec2(w, 44.0),
                egui::Layout::right_to_left(egui::Align::Center),
                |ui| {
                    let label = if connected { "断开" } else { "连接" };
                    if theme::accent_button(ui, label, &p).clicked() {
                        if connected {
                            self.auto_connect = false;
                            let _ = self.ble.tx.send(ble::Cmd::Enable(false));
                            self.status = ble::Status::Off;
                            self.status_text = "已断开".into();
                        } else {
                            self.auto_connect = true;
                            self.paused = false;
                            let _ = self.ble.tx.send(ble::Cmd::Enable(true));
                        }
                    }
                    ui.add_space(10.0);
                    let color = match self.status {
                        ble::Status::Connected => p.success,
                        ble::Status::Scanning | ble::Status::Connecting => p.warn,
                        ble::Status::Idle => p.text_faint,
                        ble::Status::Off => p.danger,
                    };
                    theme::pill(ui, &self.status_text, Some(color), &p);
                },
            );
        });
    }

    // ------------------------------------------------------------ 导航
    fn nav(&mut self, ui: &mut egui::Ui) {
        let p = self.palette();
        ui.add_space(4.0);
        let items = [
            (Page::Monitor, "监控", theme::Icon::Monitor),
            (Page::Wall, "壁纸", theme::Icon::Image),
            (Page::Shot, "截图", theme::Icon::Camera),
            (Page::Settings, "设置", theme::Icon::Gear),
        ];
        for (page, label, icon) in items {
            if theme::nav_item(ui, label, icon, self.page == page, &p).clicked() {
                self.page = page;
            }
        }
        ui.with_layout(egui::Layout::bottom_up(egui::Align::LEFT), |ui| {
            ui.add_space(6.0);
            ui.label(RichText::new(CRED_GITHUB).size(11.0).color(p.text_faint));
        });
    }

    // ------------------------------------------------------------ 监控页
    /// 单列铺满宽度的卡片：左侧标题、右侧大数值、下方进度条
    fn page_monitor(&mut self, ui: &mut egui::Ui) {
        let p = self.palette();
        let s = self.snap.clone();
        let kv = |pairs: Vec<(&str, String)>| -> Vec<(String, String)> {
            pairs.into_iter().map(|(k, v)| (k.to_string(), v)).collect()
        };

        egui::ScrollArea::vertical()
            .auto_shrink([false, false])
            .show(ui, |ui| {
                ui.horizontal(|ui| {
                    theme::heading(ui, "实时监控", &p);
                    if theme::subtle_button(ui, if self.paused { "继续推送" } else { "暂停推送" }, &p)
                        .clicked()
                    {
                        self.paused = !self.paused;
                        let _ = self.ble.tx.send(ble::Cmd::Enable(!self.paused));
                    }
                    if theme::subtle_button(ui, "抓屏", &p).clicked() {
                        let _ = self.ble.tx.send(ble::Cmd::Screenshot);
                    }
                });
                ui.add_space(8.0);

                self.info_card(ui, "系统", &kv(vec![
                    ("主机名", s.host.clone()),
                    ("系统", s.os.clone()),
                    ("运行时间", metrics::fmt_uptime(s.uptime)),
                    ("进程数", format!("{}", s.procs)),
                    ("已推送", format!("{} 帧", s.frames)),
                ]));

                self.info_card(ui, "处理器", &kv(vec![
                    ("型号", if s.cpu_brand.is_empty() { "—".into() } else { s.cpu_brand.clone() }),
                    ("核心 / 线程", format!("{}", s.cores.len())),
                    ("实时频率", if s.cpu_mhz_now > 0.0 {
                        format!("{:.2} GHz", s.cpu_mhz_now / 1000.0)
                    } else {
                        "—".to_string()
                    }),
                    ("基频", format!("{:.2} GHz", s.cpu_freq as f32 / 1000.0)),
                    ("总占用", format!("{:.0}%", s.cpu)),
                ]));

                let gpu_rows = match s.gpu {
                    Some(g) => vec![
                        ("型号".to_string(), if s.gpu_name.is_empty() { "—".to_string() } else { s.gpu_name.clone() }),
                        ("占用率".to_string(), format!("{:.0}%", g.util)),
                        ("显存".to_string(), format!("{:.0} / {:.0} MB", g.mem, g.total)),
                        ("温度".to_string(), format!("{:.0} °C", g.temp)),
                    ],
                    None => vec![("状态".to_string(), "未检测到 NVIDIA 显卡".to_string())],
                };
                self.info_card(ui, "显卡", &gpu_rows);

                self.info_card(ui, "内存", &kv(vec![
                    ("总量", metrics::fmt_bytes(s.mem_total)),
                    ("已用", metrics::fmt_bytes(s.mem_used)),
                    ("可用", metrics::fmt_bytes(s.mem_avail)),
                    ("占用率", format!("{:.0}%", s.ram)),
                ]));

                let temp_rows = {
                    let cpu_t = s
                        .cpu_temp
                        .map(|c| format!("CPU {c:.0} C"))
                        .unwrap_or_else(|| "CPU --".to_string());
                    let gpu_t = s
                        .gpu
                        .map(|g| format!("GPU {:.0} C", g.temp))
                        .unwrap_or_else(|| "GPU --".to_string());
                    let cpu_pw = s
                        .cpu_power
                        .map(|w| format!("CPU {w:.0} W"))
                        .unwrap_or_else(|| "CPU --".to_string());
                    let gpu_pw = s
                        .gpu
                        .filter(|g| g.power > 0.0)
                        .map(|g| format!("GPU {:.0} W", g.power))
                        .unwrap_or_else(|| "GPU --".to_string());
                    kv(vec![
                        ("温度", format!("{cpu_t}   {gpu_t}")),
                        ("功耗", format!("{cpu_pw}   {gpu_pw}")),
                    ])
                };
                self.info_card(ui, "温度 / 功耗", &temp_rows);

                self.info_card(ui, "磁盘读写", &kv(vec![
                    ("读取", metrics::fmt_rate(s.disk_read)),
                    ("写入", metrics::fmt_rate(s.disk_write)),
                ]));

                let mut net_rows: Vec<(String, String)> = kv(vec![
                    ("总计", format!("下 {} 上 {}", metrics::fmt_rate(s.net_down), metrics::fmt_rate(s.net_up))),
                ]);
                for n in &s.nets {
                    net_rows.push((n.name.clone(), format!("下 {} 上 {}", metrics::fmt_rate(n.down), metrics::fmt_rate(n.up))));
                }
                self.info_card(ui, "网络", &net_rows);

                let disk_rows: Vec<(String, String)> = s
                    .disks
                    .iter()
                    .take(6)
                    .map(|d| {
                        let used = d.total.saturating_sub(d.free);
                        (
                            d.mount.clone(),
                            format!("{} / {}", metrics::fmt_bytes(used), metrics::fmt_bytes(d.total)),
                        )
                    })
                    .collect();
                if !disk_rows.is_empty() {
                    self.info_card(ui, "分区", &disk_rows);
                }

                self.cores_card(ui, &s, &p);

                if let Some(mask) = self.push_card(ui, &p) {
                    use std::sync::atomic::Ordering;
                    self.push_mask.store(mask, Ordering::Relaxed);
                }
            });
    }

    /// 信息卡片：一行一条「标签 + 值」，AIDA64 那种密度
    fn info_card(&self, ui: &mut egui::Ui, title: &str, rows: &[(String, String)]) {
        let p = self.palette();
        egui::Frame::NONE
            .fill(p.card)
            .stroke(egui::Stroke::new(1.0, p.stroke))
            .corner_radius(egui::CornerRadius::same(8))
            .inner_margin(egui::Margin::same(12))
            .show(ui, |ui| {
            ui.set_width((ui.available_width() - 2.0).max(160.0));
            ui.spacing_mut().item_spacing.y = 2.0;
            ui.label(RichText::new(title).size(12.0).color(p.text_dim));
            ui.add_space(3.0);
            for (k, v) in rows {
                ui.horizontal(|ui| {
                    ui.add_sized(
                        [76.0, 15.0],
                        egui::Label::new(RichText::new(k).size(11.5).color(p.text_faint)),
                    );
                    ui.label(RichText::new(v).size(11.5).color(p.text));
                });
            }
        });
        ui.add_space(10.0);
    }

    fn cores_card(&self, ui: &mut egui::Ui, s: &metrics::Snapshot, p: &Palette) {
        egui::Frame::NONE
            .fill(p.card)
            .stroke(egui::Stroke::new(1.0, p.stroke))
            .corner_radius(egui::CornerRadius::same(8))
            .inner_margin(egui::Margin::same(12))
            .show(ui, |ui| {
            ui.set_width((ui.available_width() - 2.0).max(160.0));
            ui.spacing_mut().item_spacing.y = 2.0;
            ui.label(RichText::new("每核心占用").size(12.0).color(p.text_dim));
            ui.add_space(4.0);
            let per_row = 8;
            for chunk in s.cores.chunks(per_row) {
                ui.horizontal(|ui| {
                    for v in chunk.iter() {
                        let color = if *v > 80.0 { p.danger } else if *v > 50.0 { p.warn } else { p.accent };
                        ui.vertical(|ui| {
                            ui.label(RichText::new(format!("{:>3.0}%", v)).size(9.5).color(p.text_faint));
                            ui.add_sized(
                                [30.0, 10.0],
                                egui::ProgressBar::new(*v / 100.0)
                                    .desired_width(30.0)
                                    .fill(color)
                                    .corner_radius(2),
                            );
                        });
                    }
                });
            }
        });
        ui.add_space(10.0);
    }

    /// 推送到时钟的选择：每一项都能单独开关
    fn push_card(&mut self, ui: &mut egui::Ui, p: &Palette) -> Option<u16> {
        let mut changed = false;
        let mut mask: u16 = 0;

        egui::Frame::NONE
            .fill(p.card)
            .stroke(egui::Stroke::new(1.0, p.stroke))
            .corner_radius(egui::CornerRadius::same(8))
            .inner_margin(egui::Margin::same(12))
            .show(ui, |ui| {
                ui.set_width((ui.available_width() - 2.0).max(160.0));
                ui.spacing_mut().item_spacing.y = 2.0;
                ui.label(RichText::new("推送到时钟").size(12.0).color(p.text_dim));
                ui.add_space(3.0);

                let mut row = |ui: &mut egui::Ui, label: &str, bit: u16, value: &mut bool| {
                    ui.horizontal(|ui| {
                        ui.add_sized(
                            [92.0, 17.0],
                            egui::Label::new(RichText::new(label).size(11.5).color(p.text_faint)),
                        );
                        if theme::toggle(ui, value, p).changed() {
                            changed = true;
                        }
                        if *value {
                            mask |= bit;
                        }
                    });
                };

                row(ui, "CPU 占用", ble::PUSH_CPU, &mut self.push_cpu);
                row(ui, "CPU 频率", ble::PUSH_FREQ, &mut self.push_freq);
                row(ui, "CPU 温度", ble::PUSH_CTEMP, &mut self.push_ctemp);
                row(ui, "CPU 功耗", ble::PUSH_CPOWER, &mut self.push_cpower);
                row(ui, "GPU 占用", ble::PUSH_GPU, &mut self.push_gpu);
                row(ui, "显存", ble::PUSH_VRAM, &mut self.push_vram);
                row(ui, "GPU 温度/功耗", ble::PUSH_GTEMP, &mut self.push_gtemp);
                row(ui, "内存", ble::PUSH_RAM, &mut self.push_ram);
                row(ui, "磁盘读写", ble::PUSH_DISK, &mut self.push_disk);
                row(ui, "网络速率", ble::PUSH_NET, &mut self.push_net);
                row(ui, "运行时间/进程", ble::PUSH_SYS, &mut self.push_sys);
            });
        ui.add_space(10.0);

        if changed { Some(mask) } else { None }
    }

    // ------------------------------------------------------------ 壁纸页
    fn page_wall(&mut self, ui: &mut egui::Ui) {
        let p = self.palette();
        theme::heading(ui, "自定义壁纸", &p);
        ui.add_space(4.0);
        ui.horizontal(|ui| {
            if theme::subtle_button(ui, "选择图片", &p).clicked() {
                if let Some(path) = rfd::FileDialog::new()
                    .add_filter("图片", &["png", "jpg", "jpeg", "bmp", "webp"])
                    .pick_file()
                {
                    self.load_wall_preview(&path);
                }
            }
            if theme::accent_button(ui, "发送到时钟", &p).clicked() {
                if let Some(path) = &self.wall_path {
                    self.wall_progress = 0.0;
                    self.wall_text = "准备发送…".into();
                    let _ = self.ble.tx.send(ble::Cmd::Wallpaper(path.clone()));
                } else {
                    self.wall_text = "请先选择图片".into();
                }
            }
        });
        ui.add_space(6.0);
        theme::caption(ui, "图片会自动裁剪缩放到 320×240 再发送，约 25 秒", &p);
        ui.add_space(12.0);

        theme::card_frame(&p).show(ui, |ui| {
            ui.set_width((self.content_w - 32.0).max(200.0));
            ui.horizontal_top(|ui| {
                let (rect, _) = ui.allocate_exact_size(egui::vec2(300.0, 225.0), egui::Sense::hover());
                ui.painter().rect_filled(rect, egui::CornerRadius::same(6), p.layer);
                if let Some(tex) = &self.wall_tex {
                    ui.painter().image(
                        tex.id(),
                        rect,
                        egui::Rect::from_min_max(egui::pos2(0.0, 0.0), egui::pos2(1.0, 1.0)),
                        egui::Color32::WHITE,
                    );
                } else {
                    ui.painter().text(rect.center(), egui::Align2::CENTER_CENTER,
                        "未选择图片", egui::FontId::proportional(13.0), p.text_faint);
                }
                ui.add_space(16.0);
                ui.vertical(|ui| {
                    let name = self.wall_path.as_ref()
                        .map(|p| p.file_name().unwrap_or_default().to_string_lossy().to_string())
                        .unwrap_or_else(|| "—".into());
                    ui.label(RichText::new(name).size(14.0).color(p.text));
                    ui.add_space(10.0);
                    theme::dim(ui, &self.wall_text, &p);
                    ui.add_space(10.0);
                    theme::bar(ui, self.wall_progress, p.accent, &p, 6.0);
                });
            });
        });

        // ---- 动态壁纸（MP4 → AWF）----
        ui.add_space(14.0);
        theme::heading(ui, "动态壁纸（MP4）", &p);
        ui.add_space(4.0);
        ui.horizontal(|ui| {
            if theme::subtle_button(ui, "选择视频", &p).clicked() {
                if let Some(path) = rfd::FileDialog::new()
                    .add_filter("视频", &["mp4", "mov", "mkv", "avi", "gif"])
                    .pick_file()
                {
                    self.anim_path = Some(path.clone());
                    self.anim_text = format!(
                        "{} · 将转成 {} 帧 {}fps",
                        path.file_name().unwrap_or_default().to_string_lossy(),
                        self.anim_frames, self.anim_fps
                    );
                }
            }
            if theme::accent_button(ui, "发送动画", &p).clicked() {
                if let Some(path) = &self.anim_path {
                    self.wall_progress = 0.0;
                    self.anim_text = "开始转换…".into();
                    let _ = self.ble.tx.send(ble::Cmd::Animation {
                        path: path.clone(),
                        frames: self.anim_frames,
                        fps: self.anim_fps,
                    });
                } else {
                    self.anim_text = "请先选择视频".into();
                }
            }
            ui.add_space(8.0);
            if theme::subtle_button(ui, "-", &p).clicked() && self.anim_frames > 2 {
                self.anim_frames -= 2;
            }
            ui.label(RichText::new(format!("{} 帧", self.anim_frames)).size(12.0).color(p.text_dim));
            if theme::subtle_button(ui, "+", &p).clicked() && self.anim_frames < 30 {
                self.anim_frames += 2;
            }
            ui.add_space(6.0);
            ui.label(RichText::new(format!("{} fps", self.anim_fps)).size(12.0).color(p.text_dim));
        });
        ui.add_space(4.0);
        theme::caption(ui, "视频在电脑上转成 8 位索引帧序列后发送；帧数越少上传越快", &p);
        ui.add_space(8.0);
        theme::card_frame(&p).show(ui, |ui| {
            ui.set_width((self.content_w - 32.0).max(200.0));
            ui.label(RichText::new(&self.anim_text).size(13.0).color(p.text));
            ui.add_space(8.0);
            theme::bar(ui, self.wall_progress, p.success, &p, 6.0);
        });
    }

    fn load_wall_preview(&mut self, path: &PathBuf) {
        self.wall_path = Some(path.clone());
        if let Ok(img) = image::open(path) {
            let rgb = img.to_rgb8();
            self.wall_tex = Some(texture_from_rgb(&self.ctx, &rgb));
            self.wall_text = "已选择，点击「发送到时钟」".into();
        } else {
            self.wall_text = "图片读取失败".into();
        }
    }

    // ------------------------------------------------------------ 截图页
    fn page_shot(&mut self, ui: &mut egui::Ui) {
        let p = self.palette();
        theme::heading(ui, "屏幕截图", &p);
        ui.add_space(4.0);
        ui.horizontal(|ui| {
            if theme::accent_button(ui, "抓取画面", &p).clicked() {
                self.shot_text = "抓屏中…".into();
                self.shot_progress = 0.0;
                let _ = self.ble.tx.send(ble::Cmd::Screenshot);
            }
            if theme::subtle_button(ui, "保存 PNG", &p).clicked() {
                if let Some(img) = &self.shot_img {
                    match save_png(img) {
                        Ok(path) => {
                            self.shot_path = path.clone();
                            self.shot_text = format!("已保存 {path}");
                        }
                        Err(e) => self.shot_text = format!("保存失败：{e}"),
                    }
                }
            }
            if theme::subtle_button(ui, "复制到剪贴板", &p).clicked() {
                if let Some(img) = &self.shot_img {
                    match copy_image(img) {
                        Ok(()) => self.shot_text = "已复制到剪贴板，Ctrl+V 可用".into(),
                        Err(e) => self.shot_text = format!("剪贴板写入失败：{e}"),
                    }
                }
            }
        });
        ui.add_space(6.0);
        theme::caption(ui, "从时钟抓取当前整屏，约 10~25 秒（画面越简单越快）", &p);
        ui.add_space(14.0);

        theme::card_frame(&p).show(ui, |ui| {
            ui.set_width((self.content_w - 32.0).max(200.0));
            let (rect, _) = ui.allocate_exact_size(egui::vec2(320.0, 240.0), egui::Sense::hover());
            ui.painter().rect_filled(rect, egui::CornerRadius::same(6), p.layer);
            if let Some(tex) = &self.shot_tex {
                ui.painter().image(
                    tex.id(),
                    rect,
                    egui::Rect::from_min_max(egui::pos2(0.0, 0.0), egui::pos2(1.0, 1.0)),
                    egui::Color32::WHITE,
                );
            } else {
                ui.painter().text(rect.center(), egui::Align2::CENTER_CENTER,
                    "还没有截图", egui::FontId::proportional(13.0), p.text_faint);
            }
            ui.add_space(8.0);
            if self.shot_progress > 0.0 && self.shot_progress < 1.0 {
                theme::bar(ui, self.shot_progress, p.accent, &p, 6.0);
                ui.add_space(4.0);
            }
            theme::dim(ui, &self.shot_text, &p);
        });
    }

    // ------------------------------------------------------------ 设置页
    fn page_settings(&mut self, ui: &mut egui::Ui) {
        let p = self.palette();
        theme::heading(ui, "设置", &p);
        ui.add_space(12.0);

        theme::card_frame(&p).show(ui, |ui| {
            ui.set_width((self.content_w - 32.0).max(200.0));
            ui.label(RichText::new("连接").size(13.0).color(p.text_dim));
            ui.add_space(8.0);
            ui.horizontal(|ui| {
                ui.label(RichText::new("设备名").size(13.0).color(p.text));
                let mut name = self.device_name.clone();
                if ui.add(egui::TextEdit::singleline(&mut name).desired_width(200.0)).changed() {
                    self.device_name = name;
                }
            });
            ui.add_space(6.0);
            ui.horizontal(|ui| {
                ui.label(RichText::new("开机自启").size(13.0).color(p.text));
                ui.add_space(8.0);
                let mut v = self.autostart;
                if theme::toggle(ui, &mut v, &p).changed() {
                    self.autostart = v;
                    let _ = set_autostart(v);
                }
            });
            ui.add_space(6.0);
            ui.horizontal(|ui| {
                ui.label(RichText::new("关闭窗口时最小化到托盘").size(13.0).color(p.text));
                ui.add_space(8.0);
                theme::toggle(ui, &mut self.close_to_tray, &p);
            });
        });

        ui.add_space(14.0);
        theme::card_frame(&p).show(ui, |ui| {
            ui.set_width((self.content_w - 32.0).max(200.0));
            ui.label(RichText::new("外观").size(13.0).color(p.text_dim));
            ui.add_space(8.0);
            ui.horizontal(|ui| {
                if theme::subtle_button(ui, if matches!(self.scheme, Scheme::Dark) { "深色 · 当前" } else { "深色" }, &p).clicked() {
                    let ctx = ui.ctx().clone();
                    self.set_scheme(&ctx, Scheme::Dark);
                }
                if theme::subtle_button(ui, if matches!(self.scheme, Scheme::Light) { "浅色 · 当前" } else { "浅色" }, &p).clicked() {
                    let ctx = ui.ctx().clone();
                    self.set_scheme(&ctx, Scheme::Light);
                }
            });
        });

        ui.add_space(14.0);
        theme::caption(ui, &format!("{CRED_GITHUB} · Fluent 2 · Rust"), &p);
    }
}

impl eframe::App for App {
    /// 后台逻辑：窗口隐藏时也会被调用，负责轮询事件与托盘
    fn logic(&mut self, ctx: &egui::Context, _frame: &mut eframe::Frame) {
        self.ctx = ctx.clone();
        self.poll_ble();
        self.poll_tray(ctx);

        if let Some(path) = self.auto_anim.take() {
            if std::time::Instant::now().elapsed().as_secs() >= 0 {
                self.page = Page::Wall;
                self.anim_path = Some(path.clone());
                self.wall_progress = 0.0;
                self.anim_text = "开始转换…".into();
                let _ = self.ble.tx.send(ble::Cmd::Animation {
                    path,
                    frames: self.anim_frames,
                    fps: self.anim_fps,
                });
            }
        }

        if let Some(at) = self.auto_capture_at {
            if std::time::Instant::now() >= at {
                self.auto_capture_at = None;
                self.shot_text = "抓屏中…".into();
                self.page = Page::Shot;
                let _ = self.ble.tx.send(ble::Cmd::Screenshot);
            }
        }

        if self.need_hide_next {
            self.need_hide_next = false;
            ctx.send_viewport_cmd(egui::ViewportCommand::Visible(false));
        }

        if ctx.input(|i| i.viewport().close_requested()) && !self.quitting {
            if self.close_to_tray {
                ctx.send_viewport_cmd(egui::ViewportCommand::CancelClose);
                ctx.send_viewport_cmd(egui::ViewportCommand::Visible(false));
                self.hidden = true;
            } else {
                self.quitting = true;
                let _ = self.ble.tx.send(ble::Cmd::Quit);
            }
        }
        ctx.request_repaint_after(Duration::from_millis(150));
    }

    fn ui(&mut self, ui: &mut egui::Ui, _frame: &mut eframe::Frame) {
        let p = self.palette();

        // 用面板布局，宽度由 egui 自己算，避免手写 rect 的偏移
        egui::Panel::top("header")
            .exact_size(72.0)
            .frame(
                egui::Frame::NONE
                    .fill(p.bg)
                    .inner_margin(egui::Margin::symmetric(20, 12)),
            )
            .show_inside(ui, |ui| self.header(ui));

        egui::Panel::left("nav")
            .exact_size(168.0)
            .resizable(false)
            .frame(
                egui::Frame::NONE
                    .fill(p.layer)
                    .inner_margin(egui::Margin::symmetric(10, 12)),
            )
            .show_inside(ui, |ui| self.nav(ui));

        egui::CentralPanel::default()
            .frame(
                egui::Frame::NONE
                    .fill(p.bg)
                    .inner_margin(egui::Margin::same(18)),
            )
            .show_inside(ui, |ui| {
                self.content_w = ui.available_width();
                match self.page {
                    Page::Monitor => self.page_monitor(ui),
                    Page::Wall => {
                        egui::ScrollArea::vertical()
                            .auto_shrink([false, false])
                            .show(ui, |ui| self.page_wall(ui));
                    }
                    Page::Shot => {
                        egui::ScrollArea::vertical()
                            .auto_shrink([false, false])
                            .show(ui, |ui| self.page_shot(ui));
                    }
                    Page::Settings => {
                        egui::ScrollArea::vertical()
                            .auto_shrink([false, false])
                            .show(ui, |ui| self.page_settings(ui));
                    }
                }
            });
    }
}

// ---------------------------------------------------------------- 辅助
fn texture_from_rgb(ctx: &egui::Context, img: &RgbImage) -> egui::TextureHandle {
    let (w, h) = (img.width() as usize, img.height() as usize);
    let mut rgba = Vec::with_capacity(w * h * 4);
    for px in img.pixels() {
        rgba.extend_from_slice(&[px[0], px[1], px[2], 255]);
    }
    let color = egui::ColorImage::from_rgba_unmultiplied([w, h], &rgba);
    ctx.load_texture("img", color, egui::TextureOptions::LINEAR)
}

fn save_png(img: &RgbImage) -> Result<String, String> {
    let dir = screenshot_dir();
    std::fs::create_dir_all(&dir).map_err(|e| e.to_string())?;
    let name = format!("aeris_{}.png", chrono::Local::now().format("%Y%m%d_%H%M%S"));
    let path = dir.join(name);
    img.save(&path).map_err(|e| e.to_string())?;
    Ok(path.display().to_string())
}

fn screenshot_dir() -> PathBuf {
    let base = std::env::current_exe()
        .ok()
        .and_then(|p| p.parent().map(|p| p.to_path_buf()))
        .unwrap_or_else(|| PathBuf::from("."));
    base.join("screenshots")
}

fn copy_image(img: &RgbImage) -> Result<(), String> {
    let (w, h) = (img.width() as usize, img.height() as usize);
    let mut rgba = Vec::with_capacity(w * h * 4);
    for px in img.pixels() {
        rgba.extend_from_slice(&[px[0], px[1], px[2], 255]);
    }
    let mut cb = arboard::Clipboard::new().map_err(|e| e.to_string())?;
    cb.set_image(arboard::ImageData { width: w, height: h, bytes: rgba.into() })
        .map_err(|e| e.to_string())
}

fn num_cpus() -> usize {
    std::thread::available_parallelism().map(|n| n.get()).unwrap_or(0)
}

// ---------------------------------------------------------------- 开机自启
fn autostart_enabled() -> bool {
    use winreg::enums::*;
    use winreg::RegKey;
    let hkcu = RegKey::predef(HKEY_CURRENT_USER);
    hkcu.open_subkey_with_flags(
        r"Software\Microsoft\Windows\CurrentVersion\Run",
        KEY_READ,
    )
    .and_then(|k| k.get_value::<String, _>("AERIS-Monitor"))
    .is_ok()
}

fn set_autostart(on: bool) -> std::io::Result<()> {
    use winreg::enums::*;
    use winreg::RegKey;
    let hkcu = RegKey::predef(HKEY_CURRENT_USER);
    let (key, _) = hkcu.create_subkey(r"Software\Microsoft\Windows\CurrentVersion\Run")?;
    if on {
        let exe = std::env::current_exe()?;
        key.set_value("AERIS-Monitor", &format!("\"{}\" --startup", exe.display()))?;
    } else {
        let _ = key.delete_value("AERIS-Monitor");
    }
    Ok(())
}

// ---------------------------------------------------------------- 托盘
fn build_tray(host: &str) -> Option<tray_icon::TrayIcon> {
    use tray_icon::menu::{Menu, MenuItem, PredefinedMenuItem};
    let menu = Menu::new();
    let show = MenuItem::with_id("show", "显示主界面", true, None);
    let toggle = MenuItem::with_id("toggle", "暂停/继续推送", true, None);
    let quit = MenuItem::with_id("quit", "退出", true, None);
    let _ = menu.append_items(&[
        &show,
        &PredefinedMenuItem::separator(),
        &toggle,
        &PredefinedMenuItem::separator(),
        &quit,
    ]);
    let icon = tray_icon::Icon::from_rgba(tray_rgba(), 32, 32).ok()?;
    tray_icon::TrayIconBuilder::new()
        .with_menu(Box::new(menu))
        .with_tooltip(format!("AERIS 监控 · {host}"))
        .with_icon(icon)
        .build()
        .ok()
}

/// 托盘图标：圆角方块 + 白色圆环
fn tray_rgba() -> Vec<u8> {
    let mut data = vec![0u8; 32 * 32 * 4];
    let accent = [0x60u8, 0xCD, 0xFF];
    for y in 0..32 {
        for x in 0..32 {
            let (fx, fy) = (x as f32 + 0.5, y as f32 + 0.5);
            // 圆角矩形（半径 7）
            let r = 7.0f32;
            let dx = (fx - 16.0).abs() - (16.0 - r);
            let dy = (fy - 16.0).abs() - (16.0 - r);
            let outside = if dx > 0.0 && dy > 0.0 {
                (dx * dx + dy * dy).sqrt() - r
            } else {
                dx.max(dy)
            };
            let idx = ((y * 32 + x) * 4) as usize;
            if outside <= 0.5 {
                let d = ((fx - 16.0).powi(2) + (fy - 16.0).powi(2)).sqrt();
                let (r8, g8, b8) = if (7.0..=9.0).contains(&d) {
                    (255, 255, 255)
                } else {
                    (accent[0], accent[1], accent[2])
                };
                data[idx] = r8;
                data[idx + 1] = g8;
                data[idx + 2] = b8;
                data[idx + 3] = 255;
            }
        }
    }
    data
}

fn notify_test(secs: u64) {
    use std::io::Write as _;
    let log_path = std::env::current_exe()
        .ok()
        .and_then(|p| p.parent().map(|d| d.join("notify_test.log")));
    let log = move |m: String| {
        if let Some(p) = &log_path {
            if let Ok(mut f) = std::fs::OpenOptions::new().create(true).append(true).open(p) {
                let _ = writeln!(f, "{}", m);
                let _ = f.flush();
            }
        }
    };

    log("start".into());
    let rt = tokio::runtime::Builder::new_multi_thread()
        .enable_all()
        .build()
        .expect("runtime");
    rt.block_on(async move {
        use btleplug::api::{Central, Manager as _, Peripheral as _, ScanFilter, WriteType};
        use btleplug::platform::Manager;

        log("step: manager".into());
        let manager = match Manager::new().await { Ok(m) => m, Err(e) => { log(format!("manager err {e}")); return; } };
        log("step: adapters".into());
        let adapters = match manager.adapters().await { Ok(a) => a, Err(e) => { log(format!("adapters err {e}")); return; } };
        let Some(central) = adapters.into_iter().next() else { log("no adapter".into()); return };
        central.start_scan(ScanFilter::default()).await.ok();
        tokio::time::sleep(std::time::Duration::from_secs(5)).await;
        let mut target = None;
        for p in central.peripherals().await.unwrap_or_default() {
            if let Ok(Some(props)) = p.properties().await {
                let name = props.local_name.unwrap_or_default();
                if name.to_uppercase().contains("AERIS") {
                    target = Some(p);
                    break;
                }
            }
        }
        let Some(per) = target else { log("device not found".into()); return };
        log("connected".into());
        if per.connect().await.is_err() { log("connect failed".into()); return; }
        per.discover_services().await.ok();
        let chars = per.characteristics();
        let wall = chars.iter().find(|c| c.uuid.to_string().ends_with("26a9")).cloned();
        let shot = chars.iter().find(|c| c.uuid.to_string().ends_with("26aa")).cloned();
        let (Some(wall), Some(shot)) = (wall, shot) else { log("chars missing".into()); return };

        if per.subscribe(&shot).await.is_err() { log("subscribe failed".into()); }
        else { log("subscribed".into()); }
        tokio::time::sleep(std::time::Duration::from_millis(300)).await;

        let mut stream = match per.notifications().await { Ok(s) => s, Err(_) => { log("no stream".into()); return } };
        log(format!("write 0x20: {:?}", per.write(&wall, &[0x20u8], WriteType::WithResponse).await));

        let mut n = 0usize;
        let mut bytes = 0usize;
        let deadline = tokio::time::Instant::now() + std::time::Duration::from_secs(secs);
        loop {
            let left = deadline.saturating_duration_since(tokio::time::Instant::now());
            if left.is_zero() { break; }
            match tokio::time::timeout(left, futures::StreamExt::next(&mut stream)).await {
                Ok(Some(v)) => {
                    n += 1;
                    bytes += v.value.len();
                    if n <= 3 || n % 200 == 0 { log(format!("notify #{n} len={} total={}", v.value.len(), bytes)); }
                }
                Ok(None) => { log("stream ended".into()); break; }
                Err(_) => break,
            }
        }
        log(format!("done: {n} notifications, {bytes} bytes"));
        let _ = per.disconnect().await;
    });
}

fn main() -> eframe::Result<()> {
    let args: Vec<String> = std::env::args().collect();
    if let Some(pos) = args.iter().position(|a| a == "--notify-test") {
        let secs = args.get(pos + 1).and_then(|s| s.parse().ok()).unwrap_or(10);
        notify_test(secs);
        return Ok(());
    }

    let options = eframe::NativeOptions {
        viewport: egui::ViewportBuilder::default()
            .with_icon(std::sync::Arc::new(egui::IconData {
                rgba: tray_rgba(),
                width: 32,
                height: 32,
            }))
            .with_inner_size([1020.0, 680.0])
            .with_min_inner_size([880.0, 560.0])
            .with_title(APP_TITLE),
        ..Default::default()
    };
    eframe::run_native(
        APP_TITLE,
        options,
        Box::new(|cc| Ok(Box::new(App::new(cc)))),
    )
}
