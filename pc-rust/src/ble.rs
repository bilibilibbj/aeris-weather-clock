//! BLE 后台线程：连接时钟、推送指标、传壁纸、抓屏

use std::path::PathBuf;
use std::sync::mpsc::{channel, Receiver, Sender};
use std::time::Duration;

use btleplug::api::{Central, Manager as _, Peripheral as _, ScanFilter, WriteType};
use btleplug::platform::Manager;
use futures::StreamExt;
use image::RgbImage;
use serde_json::json;
use tokio::sync::mpsc::{unbounded_channel, UnboundedReceiver, UnboundedSender};
use uuid::Uuid;

use crate::metrics::{Sampler, Snapshot};

/// 推送开关位（u16，覆盖每一类监控项）
pub const PUSH_CPU: u16 = 1 << 0;      // 占用率
pub const PUSH_FREQ: u16 = 1 << 1;     // 实时频率
pub const PUSH_CTEMP: u16 = 1 << 2;    // CPU 温度
pub const PUSH_CPOWER: u16 = 1 << 3;   // CPU 功耗
pub const PUSH_GPU: u16 = 1 << 4;      // GPU 占用
pub const PUSH_VRAM: u16 = 1 << 5;     // 显存
pub const PUSH_GTEMP: u16 = 1 << 6;    // GPU 温度/功耗
pub const PUSH_RAM: u16 = 1 << 7;      // 内存
pub const PUSH_DISK: u16 = 1 << 8;     // 磁盘读写
pub const PUSH_NET: u16 = 1 << 9;      // 网络
pub const PUSH_SYS: u16 = 1 << 10;     // 运行时间/进程数
pub type PushMask = std::sync::Arc<std::sync::atomic::AtomicU16>;

const DATA_UUID: Uuid = Uuid::from_u128(0xbeb5483e_36e1_4688_b7f5_ea07361b26a8);
const WALL_UUID: Uuid = Uuid::from_u128(0xbeb5483e_36e1_4688_b7f5_ea07361b26a9);
const SHOT_UUID: Uuid = Uuid::from_u128(0xbeb5483e_36e1_4688_b7f5_ea07361b26aa);

#[derive(Clone, Copy, PartialEq, Eq)]
pub enum Status {
    Off,
    Idle,
    Scanning,
    Connecting,
    Connected,
}

pub enum Cmd {
    Enable(bool),
    Wallpaper(PathBuf),
    Screenshot,
    Animation { path: PathBuf, frames: u32, fps: u32 },
    Quit,
}

pub enum Ev {
    Status(Status, String),
    Metrics(Snapshot),
    Wall { progress: f32, text: String, done: bool, ok: bool },
    Shot { img: Option<RgbImage>, text: String },
    ShotProgress { ratio: f32, text: String },
}

pub struct Handle {
    pub tx: UnboundedSender<Cmd>,
    pub rx: Receiver<Ev>,
}

pub fn spawn(device_name: String, mask: PushMask) -> Handle {
    let (cmd_tx, cmd_rx) = unbounded_channel::<Cmd>();
    let (ev_tx, ev_rx) = channel::<Ev>();
    std::thread::Builder::new()
        .name("aeris-ble".into())
        .spawn(move || {
            let rt = tokio::runtime::Builder::new_multi_thread()
                .enable_all()
                .build()
                .expect("tokio runtime");
            rt.block_on(run(ev_tx, cmd_rx, device_name, mask));
        })
        .expect("spawn ble thread");
    Handle { tx: cmd_tx, rx: ev_rx }
}

async fn run(
    ev: Sender<Ev>,
    mut cmd_rx: UnboundedReceiver<Cmd>,
    device_name: String,
    push_mask: PushMask,
) {
    // 指标采样独立于连接状态：界面任何时候都能看到本机数据
    // 注意 PDH 句柄不是 Send，采样必须放在自己的线程里
    let (snap_tx, snap_rx) = tokio::sync::watch::channel(Snapshot::default());
    {
        let ev2 = ev.clone();
        let watch_tx = snap_tx.clone();
        let _ = std::thread::Builder::new()
            .name("aeris-metrics".into())
            .spawn(move || {
                let mut sampler = Sampler::new();
                loop {
                    let snap = sampler.sample();
                    let _ = watch_tx.send(snap.clone());
                    let _ = ev2.send(Ev::Metrics(snap));
                    std::thread::sleep(Duration::from_secs(1));
                }
            });
    }

    let mut enabled = true;
    loop {
        // 关闭状态下只等命令
        if !enabled {
            match cmd_rx.recv().await {
                Some(Cmd::Enable(true)) => enabled = true,
                Some(Cmd::Quit) | None => break,
                _ => {}
            }
            continue;
        }

        // 未连接时把命令立刻打回，避免界面一直停在 0%
        while let Ok(cmd) = cmd_rx.try_recv() {
            match cmd {
                Cmd::Quit => {
                    let _ = ev.send(Ev::Status(Status::Off, "已退出".into()));
                    return;
                }
                Cmd::Enable(_) => {}
                Cmd::Screenshot => {
                    let _ = ev.send(Ev::Shot {
                        img: None,
                        text: "还没连上时钟，请稍后重试".into(),
                    });
                }
                Cmd::Wallpaper(_) | Cmd::Animation { .. } => {
                    let _ = ev.send(Ev::Wall {
                        progress: 0.0,
                        text: "还没连上时钟，请稍后重试".into(),
                        done: true,
                        ok: false,
                    });
                }
            }
        }

        let _ = ev.send(Ev::Status(Status::Scanning, "扫描中…".into()));
        let found = match scan_for(&device_name, &ev).await {
            Ok(v) => v,
            Err(e) => {
                let _ = ev.send(Ev::Status(Status::Idle, format!("蓝牙不可用：{e}")));
                tokio::time::sleep(Duration::from_secs(3)).await;
                continue;
            }
        };

        let Some(peripheral) = found else {
            let _ = ev.send(Ev::Status(Status::Idle, "未找到设备".into()));
            tokio::time::sleep(Duration::from_secs(3)).await;
            continue;
        };

        let _ = ev.send(Ev::Status(Status::Connecting, "连接中…".into()));
        if let Err(e) = peripheral.connect().await {
            let _ = ev.send(Ev::Status(Status::Idle, format!("连接失败：{e}")));
            tokio::time::sleep(Duration::from_secs(2)).await;
            continue;
        }
        if peripheral.discover_services().await.is_err() {
            let _ = peripheral.disconnect().await;
            continue;
        }

        let chars = peripheral.characteristics();
        let data_ch = chars.iter().find(|c| c.uuid == DATA_UUID).cloned();
        let wall_ch = chars.iter().find(|c| c.uuid == WALL_UUID).cloned();
        let shot_ch = chars.iter().find(|c| c.uuid == SHOT_UUID).cloned();

        let mut notify = peripheral.notifications().await.ok();
        if let Some(ch) = &shot_ch {
            let _ = peripheral.subscribe(ch).await;
        }

        let _ = ev.send(Ev::Status(Status::Connected, "已连接".into()));

        let mut tick = tokio::time::interval(Duration::from_secs(1));
        tikectx_init(&mut tick);


        loop {
            tokio::select! {
                _ = tick.tick() => {
                    let snap = snap_rx.borrow().clone();
                    if let (Some(ch), true) = (&data_ch, peripheral.is_connected().await.unwrap_or(false)) {
                        let body = to_json(&snap, push_mask.load(std::sync::atomic::Ordering::Relaxed));
                        {
                            static mut N: u32 = 0;
                            let n = unsafe { N += 1; N };
                            if n % 5 == 1 {
                                if let Some(p) = std::env::current_exe().ok().and_then(|p| p.parent().map(|d| d.join("ble.log"))) {
                                    use std::io::Write;
                                    if let Ok(mut f) = std::fs::OpenOptions::new().create(true).append(true).open(p) {
                                        let _ = writeln!(f, "{}", body);
                                        let _ = f.flush();
                                    }
                                }
                            }
                        }
                        let body_len = body.len();
                        if let Err(e) = peripheral.write(ch, body.as_bytes(), WriteType::WithoutResponse).await {
                            if let Some(p) = std::env::current_exe().ok().and_then(|p| p.parent().map(|d| d.join("ble.log"))) {
                                use std::io::Write;
                                if let Ok(mut f) = std::fs::OpenOptions::new().create(true).append(true).open(p) {
                                    let _ = writeln!(f, "[write err len={body_len}] {e}");
                                    let _ = f.flush();
                                }
                            }
                        }
                    }
                }
                Some(cmd) = cmd_rx.recv() => {
                    match cmd {
                        Cmd::Quit => {
                            let _ = peripheral.disconnect().await;
                            let _ = ev.send(Ev::Status(Status::Off, "已退出".into()));
                            return;
                        }
                        Cmd::Enable(false) => {
                            enabled = false;
                            let _ = peripheral.disconnect().await;
                            break;
                        }
                        Cmd::Enable(true) => {}
                        Cmd::Screenshot => {
                            if let (Some(w), Some(s)) = (&wall_ch, &shot_ch) {
                                let _ = ev.send(Ev::Shot { img: None, text: "抓屏中…".into() });
                                let (img, text) = capture_pull(&peripheral, w, s, &ev).await;
                                let _ = ev.send(Ev::Shot { img, text });
                            } else {
                                let _ = ev.send(Ev::Shot { img: None, text: "设备不支持截屏".into() });
                            }
                        }
                        Cmd::Wallpaper(path) => {
                            if let Some(w) = &wall_ch {
                                send_wallpaper(&peripheral, w, &path, &ev).await;
                            }
                        }
                        Cmd::Animation { path, frames, fps } => {
                            if let Some(w) = &wall_ch {
                                send_animation(&peripheral, w, &path, frames, fps, &ev).await;
                            } else {
                                let _ = ev.send(Ev::Wall { progress: 0.0, text: "设备不支持动画壁纸".into(), done: true, ok: false });
                            }
                        }
                    }
                }
            }

            if !peripheral.is_connected().await.unwrap_or(false) {
                break;
            }
        }

        let _ = peripheral.disconnect().await;
        let _ = ev.send(Ev::Status(Status::Idle, "连接断开".into()));
        let _ = ev.send(Ev::Shot { img: None, text: String::new() });
        tokio::time::sleep(Duration::from_secs(2)).await;
    }
}

fn tikectx_init(tick: &mut tokio::time::Interval) {
    tick.set_missed_tick_behavior(tokio::time::MissedTickBehavior::Delay);
}

async fn scan_for(
    name: &str,
    ev: &Sender<Ev>,
) -> Result<Option<btleplug::platform::Peripheral>, Box<dyn std::error::Error + Send + Sync>> {
    let manager = Manager::new().await?;
    let adapters = manager.adapters().await?;
    let central = adapters
        .into_iter()
        .next()
        .ok_or::<Box<dyn std::error::Error + Send + Sync>>("没有蓝牙适配器".into())?;

    central.start_scan(ScanFilter::default()).await?;
    tokio::time::sleep(Duration::from_secs(4)).await;

    let mut fallback = None;
    for p in central.peripherals().await.unwrap_or_default() {
        let Ok(Some(props)) = p.properties().await else { continue };
        let local = props.local_name.unwrap_or_default();
        if local.eq_ignore_ascii_case(name) {
            central.stop_scan().await.ok();
            return Ok(Some(p));
        }
        if fallback.is_none() && local.to_ascii_uppercase().contains(&name.to_ascii_uppercase()) {
            fallback = Some(p);
        }
    }
    central.stop_scan().await.ok();
    let _ = ev.send(Ev::Status(Status::Scanning, "扫描中…".into()));
    Ok(fallback)
}

fn to_json(s: &Snapshot, mask: u16) -> String {
    // 手写紧凑 JSON：serde 会把 f32 写成 17 位小数，超过 BLE MTU
    let mut f: Vec<String> = Vec::with_capacity(24);
    let on = |bit: u16| mask & bit != 0;

    if on(PUSH_CPU) {
        f.push(format!("\"cpu\":{:.1}", s.cpu));
    }
    if on(PUSH_FREQ) {
        f.push(format!("\"mhz\":{}", s.cpu_mhz_now.round() as i64));
    }
    if on(PUSH_CTEMP) {
        if let Some(c) = s.cpu_temp {
            f.push(format!("\"ctemp\":{c:.1}"));
        }
    }
    if on(PUSH_CPOWER) {
        if let Some(p) = s.cpu_power {
            f.push(format!("\"cpower\":{p:.1}"));
        }
    }
    if on(PUSH_RAM) {
        f.push(format!("\"ram\":{:.1}", s.ram));
        f.push(format!("\"memu\":{}", s.mem_used / 1_048_576));
        f.push(format!("\"memt\":{}", s.mem_total / 1_048_576));
    }
    if on(PUSH_DISK) {
        f.push(format!("\"dread\":{:.2}", s.disk_read));
        f.push(format!("\"dwrite\":{:.2}", s.disk_write));
    }
    if on(PUSH_NET) {
        f.push(format!("\"up\":{:.2}", s.net_up));
        f.push(format!("\"down\":{:.2}", s.net_down));
    }
    if let Some(g) = s.gpu {
        if on(PUSH_GPU) {
            f.push(format!("\"gpu\":{:.1}", g.util));
        }
        if on(PUSH_VRAM) {
            f.push(format!("\"gmem\":{}", g.mem.round() as i64));
            f.push(format!("\"gtotal\":{}", g.total.round() as i64));
        }
        if on(PUSH_GTEMP) {
            f.push(format!("\"gtemp\":{:.1}", g.temp));
            if g.power > 0.0 {
                f.push(format!("\"gpower\":{:.1}", g.power));
            }
        }
    }
    if on(PUSH_SYS) {
        f.push(format!("\"uptime\":{}", s.uptime));
        f.push(format!("\"procs\":{}", s.procs));
    }
    format!("{{{}}}", f.join(","))
}

// ---------------------------------------------------------------- 壁纸
async fn send_wallpaper(
    p: &btleplug::platform::Peripheral,
    wall: &btleplug::api::Characteristic,
    path: &PathBuf,
    ev: &Sender<Ev>,
) {
    const W: u32 = 320;
    const H: u32 = 240;

    let _ = ev.send(Ev::Wall { progress: 0.0, text: "处理图片…".into(), done: false, ok: true });

    let payload = match load_wallpaper_rgb565(path) {
        Ok(v) => v,
        Err(e) => {
            let _ = ev.send(Ev::Wall { progress: 0.0, text: format!("图片读取失败：{e}"), done: true, ok: false });
            return;
        }
    };

    let total = payload.len() as u32;
    let mut header = Vec::with_capacity(9);
    header.push(0x01u8);
    header.extend_from_slice(&total.to_le_bytes());
    header.extend_from_slice(&(W as u16).to_le_bytes());
    header.extend_from_slice(&(H as u16).to_le_bytes());
    if p.write(wall, &header, WriteType::WithResponse).await.is_err() {
        let _ = ev.send(Ev::Wall { progress: 0.0, text: "开始传输失败".into(), done: true, ok: false });
        return;
    }

    const CHUNK: usize = 240;
    let mut sent = 0usize;
    let mut last_pct = 101u32;
    while sent < payload.len() {
        let end = (sent + CHUNK).min(payload.len());
        let mut frame = Vec::with_capacity(end - sent + 1);
        frame.push(0x02u8);
        frame.extend_from_slice(&payload[sent..end]);
        if p.write(wall, &frame, WriteType::WithoutResponse).await.is_err() {
            let _ = ev.send(Ev::Wall { progress: 0.0, text: "传输中断".into(), done: true, ok: false });
            return;
        }
        sent = end;
        let pct = (sent as u32 * 100) / total;
        if pct != last_pct {
            last_pct = pct;
            let _ = ev.send(Ev::Wall { progress: sent as f32 / total as f32, text: format!("传输中 {pct}%  {sent}/{total}"), done: false, ok: true });
        }
        tokio::time::sleep(Duration::from_millis(20)).await;
    }

    tokio::time::sleep(Duration::from_millis(350)).await;

    // 回读已收字节数校验
    let mut received: i64 = -1;
    for _ in 0..3 {
        if let Ok(v) = p.read(wall).await {
            if v.len() >= 4 {
                received = i32::from_le_bytes([v[0], v[1], v[2], v[3]]) as i64;
                break;
            }
        }
        tokio::time::sleep(Duration::from_millis(250)).await;
    }
    if received != total as i64 {
        let _ = ev.send(Ev::Wall { progress: 0.0, text: format!("校验失败：{received}/{total}"), done: true, ok: false });
        return;
    }

    let ok = p.write(wall, &[0x03u8], WriteType::WithResponse).await.is_ok();
    let _ = ev.send(Ev::Wall {
        progress: 1.0,
        text: if ok { "已发送并校验通过".into() } else { "提交失败".into() },
        done: true,
        ok,
    });
}

async fn send_animation(
    p: &btleplug::platform::Peripheral,
    wall: &btleplug::api::Characteristic,
    path: &PathBuf,
    frames: u32,
    fps: u32,
    ev: &Sender<Ev>,
) {
    use crate::video;

    let log_path = std::env::current_exe()
        .ok()
        .and_then(|p| p.parent().map(|d| d.join("anim.log")));
    let alog = move |msg: String| {
        if let Some(p) = &log_path {
            use std::io::Write;
            if let Ok(mut f) = std::fs::OpenOptions::new().create(true).append(true).open(p) {
                let _ = writeln!(f, "[{}] {}", chrono::Local::now().format("%H:%M:%S"), msg);
                let _ = f.flush();
            }
        }
    };
    alog(format!("start: {:?} frames={} fps={}", path, frames, fps));

    let _ = ev.send(Ev::Wall { progress: 0.01, text: "查找 ffmpeg…".into(), done: false, ok: true });
    let Some(ffmpeg) = video::find_ffmpeg() else {
        alog("ffmpeg not found".to_string());
        let _ = ev.send(Ev::Wall {
            progress: 0.0,
            text: "没有找到 ffmpeg：把 ffmpeg.exe 放到程序目录，或安装 imageio-ffmpeg".into(),
            done: true,
            ok: false,
        });
        return;
    };

    alog(format!("ffmpeg={:?}", ffmpeg));
    let _ = ev.send(Ev::Wall {
        progress: 0.03,
        text: format!("解码视频（{} 帧 / {}fps）…", frames.clamp(2, 30), fps.clamp(1, 30)),
        done: false,
        ok: true,
    });

    let ff = ffmpeg.clone();
    let src = path.clone();
    let (fr, fs) = (frames, fps);
    let decoded = tokio::time::timeout(
        Duration::from_secs(40),
        tokio::task::spawn_blocking(move || video::extract_frames(&ff, &src, fs, fr)),
    )
    .await;

    let frames_vec = match decoded {
        Err(_) => {
            let _ = ev.send(Ev::Wall {
                progress: 0.0,
                text: "解码超时：视频太大或编码不受支持".into(),
                done: true,
                ok: false,
            });
            return;
        }
        Ok(Err(e)) => {
            let _ = ev.send(Ev::Wall { progress: 0.0, text: format!("解码失败：{e}"), done: true, ok: false });
            return;
        }
        Ok(Ok(Err(e))) => {
            alog(format!("decode error: {}", e));
            let _ = ev.send(Ev::Wall { progress: 0.0, text: e, done: true, ok: false });
            return;
        }
        Ok(Ok(Ok(v))) => v,
    };

    let count = frames_vec.len() as u16;
    alog(format!("decoded {} frames", count));
    let _ = ev.send(Ev::Wall {
        progress: 0.06,
        text: format!("量化 {count} 帧为 256 色…"),
        done: false,
        ok: true,
    });
    let (pal, indices) = video::quantize(&frames_vec);
    drop(frames_vec);

    let total: u32 = indices.iter().map(|f| f.len() as u32).sum();
    let _ = ev.send(Ev::Wall {
        progress: 0.08,
        text: format!("{count} 帧 · {fps}fps · 预计 {} 秒", total / 6000 + 1),
        done: false,
        ok: true,
    });

    // 0x10 begin
    let mut begin = vec![0x10u8];
    begin.extend_from_slice(&count.to_le_bytes());
    begin.push(fps as u8);
    if let Err(e) = p.write(wall, &begin, WriteType::WithResponse).await {
        let _ = ev.send(Ev::Wall { progress: 0.0, text: format!("开始传输失败：{e}"), done: true, ok: false });
        return;
    }

    // 0x13 调色板
    for chunk in pal.chunks(240) {
        let mut frame = vec![0x13u8];
        frame.extend_from_slice(chunk);
        if let Err(e) = p.write(wall, &frame, WriteType::WithResponse).await {
            let _ = ev.send(Ev::Wall { progress: 0.0, text: format!("调色板发送失败：{e}"), done: true, ok: false });
            return;
        }
    }

    let _ = ev.send(Ev::Wall {
        progress: 0.1,
        text: "设备正在写入（约 3 秒）…".into(),
        done: false,
        ok: true,
    });
    tokio::time::sleep(Duration::from_secs(3)).await;

    let mut sent = 0u32;
    let mut last_pct = 101u32;
    for frame in &indices {
        for chunk in frame.chunks(240) {
            let mut buf = vec![0x11u8];
            buf.extend_from_slice(chunk);
            if let Err(e) = p.write(wall, &buf, WriteType::WithoutResponse).await {
                let _ = ev.send(Ev::Wall { progress: 0.0, text: format!("传输中断：{e}"), done: true, ok: false });
                return;
            }
            sent += chunk.len() as u32;
            let pct = sent * 100 / total.max(1);
            if pct != last_pct {
                last_pct = pct;
                let _ = ev.send(Ev::Wall {
                    progress: 0.10 + 0.85 * (sent as f32 / total.max(1) as f32),
                    text: format!("传输中 {pct}%  {sent}/{total}"),
                    done: false,
                    ok: true,
                });
            }
            tokio::time::sleep(Duration::from_millis(20)).await;
        }
    }

    tokio::time::sleep(Duration::from_millis(400)).await;

    let mut received: i64 = -1;
    for _ in 0..3 {
        if let Ok(v) = p.read(wall).await {
            if v.len() >= 4 {
                received = i32::from_le_bytes([v[0], v[1], v[2], v[3]]) as i64;
                break;
            }
        }
        tokio::time::sleep(Duration::from_millis(250)).await;
    }
    if received != total as i64 {
        let _ = ev.send(Ev::Wall {
            progress: 0.0,
            text: format!("校验失败：{received}/{total}"),
            done: true,
            ok: false,
        });
        return;
    }

    alog("uploaded ok, verifying passed".to_string());
    let ok = p.write(wall, &[0x12u8], WriteType::WithResponse).await.is_ok();
    let _ = ev.send(Ev::Wall {
        progress: 1.0,
        text: if ok { format!("动态壁纸已发送（{count} 帧 {fps}fps）") } else { "提交失败".into() },
        done: true,
        ok,
    });
}

fn load_wallpaper_rgb565(path: &PathBuf) -> Result<Vec<u8>, String> {
    const W: u32 = 320;
    const H: u32 = 240;
    let img = image::open(path).map_err(|e| e.to_string())?.to_rgb8();
    let (iw, ih) = (img.width(), img.height());
    if iw == 0 || ih == 0 {
        return Err("空图片".into());
    }
    let scale = (W as f32 / iw as f32).max(H as f32 / ih as f32);
    let nw = ((iw as f32 * scale).ceil() as u32).max(W);
    let nh = ((ih as f32 * scale).ceil() as u32).max(H);
    let resized = image::imageops::resize(&img, nw, nh, image::imageops::FilterType::Lanczos3);
    let left = (nw - W) / 2;
    let top = (nh - H) / 2;
    let cropped = image::imageops::crop_imm(&resized, left, top, W, H).to_image();

    let mut out = Vec::with_capacity((W * H * 2) as usize);
    for px in cropped.pixels() {
        let r = (px[0] as u16) & 0xF8;
        let g = (px[1] as u16) & 0xFC;
        let b = (px[2] as u16) & 0xF8;
        let v = (r << 8) | (g << 3) | (b >> 3);
        out.extend_from_slice(&v.to_le_bytes());
    }
    Ok(out)
}

// ---------------------------------------------------------------- 抓屏
/// 主动读取式抓屏：写 0x20 让设备抓屏 → 读特征拿头 → 按偏移分片读回
async fn capture_pull(
    p: &btleplug::platform::Peripheral,
    wall: &btleplug::api::Characteristic,
    shot: &btleplug::api::Characteristic,
    ev: &Sender<Ev>,
) -> (Option<RgbImage>, String) {
    let log_path = std::env::current_exe()
        .ok()
        .and_then(|p| p.parent().map(|d| d.join("shot.log")));
    let log = move |m: String| {
        if let Some(p) = &log_path {
            use std::io::Write;
            if let Ok(mut f) = std::fs::OpenOptions::new().create(true).append(true).open(p) {
                let _ = writeln!(f, "[{}] {}", chrono::Local::now().format("%H:%M:%S"), m);
                let _ = f.flush();
            }
        }
    };

    log("write 0x20 (raw)".into());
    match tokio::time::timeout(Duration::from_secs(5), p.write(wall, &[0x20u8, 0x01u8], WriteType::WithResponse)).await {
        Ok(Ok(())) => log("capture request ok".into()),
        Ok(Err(e)) => { log(format!("write err {e}")); return (None, "抓屏请求发送失败".into()); }
        Err(_) => { log("write timeout".into()); return (None, "抓屏请求超时".into()); }
    }
    tokio::time::sleep(Duration::from_millis(800)).await;

    // 等设备抓屏完成并拿到头
    let mut header: Option<(u16, u16, u8, u32)> = None;
    for attempt in 0..60 {
        tokio::time::sleep(Duration::from_millis(150)).await;
        let rd = tokio::time::timeout(Duration::from_secs(3), p.read(shot)).await;
        if attempt % 10 == 0 { log(format!("read attempt {attempt}: {:?}", rd.as_ref().map(|r| r.as_ref().map(|v| v.len())))); }
        if let Ok(Ok(v)) = rd {
            if v.len() >= 16 && &v[..4] == b"SHT1" {
                let w = u16::from_le_bytes([v[4], v[5]]);
                let h = u16::from_le_bytes([v[6], v[7]]);
                let fmt = v[8];
                let size = u32::from_le_bytes([v[10], v[11], v[12], v[13]]);
                if size > 0 {
                    header = Some((w, h, fmt, size));
                    break;
                }
            }
        }
    }
    let Some((w, h, fmt, size)) = header else {
        log("no header".into());
        return (None, "设备没有返回画面（抓屏超时）".into());
    };
    log(format!("header {w}x{h} fmt={fmt} size={size}"));

    let mut data: Vec<u8> = Vec::with_capacity(size as usize);
    let mut last_pct = 101u32;
    let _ = ev.send(Ev::ShotProgress {
        ratio: 0.0,
        text: format!("开始接收 {size} 字节（原始 RGB565）"),
    });
    while (data.len() as u32) < size {
        let off = data.len() as u32;
        let mut cmd = vec![0x21u8];
        cmd.extend_from_slice(&off.to_le_bytes());
        let wres = p.write(wall, &cmd, WriteType::WithoutResponse).await;
        if data.len() < 400 {
            log(format!("offset {off} write {:?}", wres.as_ref().map(|_| "ok")));
        }
        if wres.is_err() {
            let _ = p.write(wall, &cmd, WriteType::WithoutResponse).await;
        }
        let rd = tokio::time::timeout(Duration::from_secs(3), p.read(shot)).await;
        if data.len() < 400 {
            log(format!("offset {off} read {:?}", rd.as_ref().map(|r| r.as_ref().map(|v| v.len()))));
        }
        match rd {
            Ok(Ok(chunk)) if !chunk.is_empty() => data.extend_from_slice(&chunk),
            Ok(Ok(_)) => {
                tokio::time::sleep(Duration::from_millis(80)).await;
            }
            Ok(Err(e)) => { log(format!("read err {e}")); return (None, format!("读取失败：{e}")); }
            Err(_) => { log("read timeout".into()); return (None, "读取超时".into()); }
        }
        let pct = data.len() as u32 * 100 / size.max(1);
        if pct != last_pct {
            last_pct = pct;
            let _ = ev.send(Ev::ShotProgress {
                ratio: data.len() as f32 / size.max(1) as f32,
                text: format!("接收中 {pct}%  {}/{}", data.len(), size),
            });
        }
    }
    data.truncate(size as usize);
    log(format!("received {}/{}", data.len(), size));

    let (wu, hu) = (w as usize, h as usize);
    let total = wu * hu;
    let mut rgb = vec![0u8; total * 3];
    if fmt == 1 {
        let mut pos = 0usize;
        let mut idx = 0usize;
        while pos + 3 <= data.len() && idx < total {
            let v = u16::from_le_bytes([data[pos], data[pos + 1]]);
            let cnt = data[pos + 2] as usize;
            pos += 3;
            let (r, g, b) = rgb565(v);
            for _ in 0..cnt {
                if idx >= total {
                    break;
                }
                rgb[idx * 3] = r;
                rgb[idx * 3 + 1] = g;
                rgb[idx * 3 + 2] = b;
                idx += 1;
            }
        }
    } else {
        for i in 0..total.min(data.len() / 2) {
            let v = u16::from_le_bytes([data[i * 2], data[i * 2 + 1]]);
            let (r, g, b) = rgb565(v);
            rgb[i * 3] = r;
            rgb[i * 3 + 1] = g;
            rgb[i * 3 + 2] = b;
        }
    }
    match RgbImage::from_raw(w as u32, h as u32, rgb) {
        Some(img) => (Some(img), format!("已接收 {size} 字节")),
        None => (None, "解码失败".into()),
    }
}

fn rgb565(v: u16) -> (u8, u8, u8) {
    let r = ((v >> 11) & 0x1F) as u32 * 255 / 31;
    let g = ((v >> 5) & 0x3F) as u32 * 255 / 63;
    let b = (v & 0x1F) as u32 * 255 / 31;
    (r as u8, g as u8, b as u8)
}
