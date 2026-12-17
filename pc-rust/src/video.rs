//! MP4 → AWF（8bpp 索引 + 256 色全局调色板）
//!
//! 解码走 ffmpeg 子进程输出 rawvideo，避免引入 ffmpeg 开发库依赖；
//! 量化用「RGB555 直方图取前 256 色 + 查表最近邻」，纯 Rust，毫秒级。

use std::io::Read;
use std::path::{Path, PathBuf};
use std::process::{Command, Stdio};

use image::RgbImage;

pub const W: u32 = 320;
pub const H: u32 = 240;
pub const MAX_FRAMES: u32 = 30;

/// 找可用的 ffmpeg：程序目录 → PATH → imageio-ffmpeg 自带
pub fn find_ffmpeg() -> Option<PathBuf> {
    use std::os::windows::process::CommandExt;

    if let Ok(exe) = std::env::current_exe() {
        if let Some(dir) = exe.parent() {
            let p = dir.join("ffmpeg.exe");
            if p.exists() {
                return Some(p);
            }
        }
    }

    // PATH
    let ok = Command::new("ffmpeg")
        .arg("-version")
        .creation_flags(0x0800_0000)
        .stdout(Stdio::null())
        .stderr(Stdio::null())
        .status()
        .map(|s| s.success())
        .unwrap_or(false);
    if ok {
        return Some(PathBuf::from("ffmpeg"));
    }

    // imageio-ffmpeg（Python 依赖装过就有）
    let roots = [
        std::env::var("LOCALAPPDATA").map(PathBuf::from).ok(),
        std::env::var("USERPROFILE").map(PathBuf::from).ok(),
        std::env::var("APPDATA").map(PathBuf::from).ok(),
    ];
    for root in roots.into_iter().flatten() {
        for base in [
            root.join("Programs").join("Python"),
            root.join("AppData").join("Local").join("Programs").join("Python"),
            root.clone(),
        ] {
            let bin = base.join("Lib").join("site-packages").join("imageio_ffmpeg").join("binaries");
            if let Ok(entries) = std::fs::read_dir(&bin) {
                for e in entries.flatten() {
                    let name = e.file_name().to_string_lossy().to_string();
                    if name.starts_with("ffmpeg") && name.ends_with(".exe") {
                        return Some(e.path());
                    }
                }
            }
        }
    }
    // 常见 wheel 布局：Python\Lib\site-packages\imageio_ffmpeg\binaries
    None
}

/// 从视频取 `frames` 帧，输出 320×240 RGB
pub fn extract_frames(ffmpeg: &Path, src: &Path, fps: u32, frames: u32) -> Result<Vec<RgbImage>, String> {
    use std::os::windows::process::CommandExt;
    const CREATE_NO_WINDOW: u32 = 0x0800_0000;

    let fps = fps.clamp(1, 30);
    let frames = frames.clamp(2, MAX_FRAMES);
    let window = frames as f32 / fps as f32;

    let vf = format!("fps={fps},scale={W}:{H}:force_original_aspect_ratio=increase,crop={W}:{H}");
    let mut child = Command::new(ffmpeg)
        .args(["-v", "error", "-ss", "0", "-t", &format!("{window:.3}"), "-i"])
        .arg(src)
        .args(["-vf", &vf, "-frames:v", &frames.to_string()])
        .args(["-f", "rawvideo", "-pix_fmt", "rgb24", "-"])
        .creation_flags(CREATE_NO_WINDOW)
        .stdout(Stdio::piped())
        .stderr(Stdio::piped())
        .spawn()
        .map_err(|e| format!("无法启动 ffmpeg：{e}"))?;

    let mut stderr = child.stderr.take();
    let mut stdout = child.stdout.take().ok_or("ffmpeg 无输出")?;
    let frame_bytes = (W * H * 3) as usize;
    let mut out = Vec::new();
    let mut buf = vec![0u8; frame_bytes];
    loop {
        match stdout.read_exact(&mut buf) {
            Ok(()) => {
                if let Some(img) = RgbImage::from_raw(W, H, buf.clone()) {
                    out.push(img);
                }
            }
            Err(_) => break,
        }
        if out.len() >= frames as usize {
            break;
        }
    }
    let _ = child.kill();
    let _ = child.wait();

    let mut err_text = String::new();
    if let Some(mut e) = stderr.take() {
        let mut buf = Vec::new();
        let _ = e.read_to_end(&mut buf);
        err_text = String::from_utf8_lossy(&buf).trim().to_string();
    }

    if out.is_empty() {
        let detail = if err_text.is_empty() {
            "没有读到视频帧（检查文件是否可解码）".to_string()
        } else {
            format!("没有读到视频帧：{}", err_text.lines().last().unwrap_or("").trim())
        };
        return Err(detail);
    }
    Ok(out)
}

/// 生成 256 色调色板（RGB565 LE）和每帧索引
pub fn quantize(frames: &[RgbImage]) -> (Vec<u8>, Vec<Vec<u8>>) {
    // 1) RGB555 直方图：每帧每 3 个像素取 1 个
    let mut hist = vec![0u32; 32768];
    for f in frames {
        let p = f.as_raw();
        let n = (W * H) as usize;
        let mut i = 0usize;
        while i < n {
            let o = i * 3;
            let key = (((p[o] as usize) >> 3) << 10)
                | (((p[o + 1] as usize) >> 3) << 5)
                | ((p[o + 2] as usize) >> 3);
            hist[key] += 1;
            i += 3;
        }
    }

    // 2) 取出现最多的 256 个格子作为调色板
    let mut idx: Vec<u32> = (0..32768u32).collect();
    idx.sort_unstable_by_key(|&k| std::cmp::Reverse(hist[k as usize]));
    let mut pal_rgb = [[0u16; 3]; 256];
    let mut chosen = Vec::with_capacity(256);
    for &k in idx.iter().take(256) {
        let (r5, g5, b5) = ((k >> 10) & 31, (k >> 5) & 31, k & 31);
        // 取该格中心色
        let r = (r5 * 8 + 4).min(255) as u8;
        let g = (g5 * 8 + 4).min(255) as u8;
        let b = (b5 * 8 + 4).min(255) as u8;
        pal_rgb[chosen.len()] = [r as u16, g as u16, b as u16];
        chosen.push(k);
    }
    let used = chosen.len();

    // 3) 32768 → 256 的最近邻查表
    let mut lut = vec![0u8; 32768];
    for k in 0..32768u32 {
        let (r, g, b) = (((k >> 10) & 31) * 8, ((k >> 5) & 31) * 8, (k & 31) * 8);
        let mut best = 0usize;
        let mut best_d = i32::MAX;
        for (i, c) in pal_rgb.iter().take(used).enumerate() {
            let dr = r as i32 - c[0] as i32;
            let dg = g as i32 - c[1] as i32;
            let db = b as i32 - c[2] as i32;
            let d = dr * dr * 3 + dg * dg * 6 + db * db;
            if d < best_d {
                best_d = d;
                best = i;
            }
        }
        lut[k as usize] = best as u8;
    }

    // 4) 调色板打包成 RGB565 小端
    let mut pal_bytes = vec![0u8; 512];
    for i in 0..256 {
        let [r, g, b] = pal_rgb[i];
        let v = (((r as u16) & 0xF8) << 8) | (((g as u16) & 0xFC) << 3) | ((b as u16) >> 3);
        pal_bytes[i * 2] = (v & 0xFF) as u8;
        pal_bytes[i * 2 + 1] = (v >> 8) as u8;
    }

    // 5) 每帧索引
    let mut out = Vec::with_capacity(frames.len());
    for f in frames {
        let p = f.as_raw();
        let n = (W * H) as usize;
        let mut ix = vec![0u8; n];
        for i in 0..n {
            let o = i * 3;
            let key = (((p[o] as usize) >> 3) << 10)
                | (((p[o + 1] as usize) >> 3) << 5)
                | ((p[o + 2] as usize) >> 3);
            ix[i] = lut[key];
        }
        out.push(ix);
    }
    (pal_bytes, out)
}
