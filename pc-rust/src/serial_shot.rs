//! 串口截图：走 USB CDC（时钟插在电脑上时又快又稳，约 1 秒）
//!
//! 协议（设备端 shell.cpp case 'S'）：16 字节头 `SHT2` + w + h + fmt + rsv
//! + size(u32) + rsv(4)，随后是 RLE/原始数据。

use std::io::{Read, Write};
use std::time::{Duration, Instant};

use image::RgbImage;
use serialport::SerialPort;

/// 找到时钟的串口：逐个 USB 串口发 'V'，期待回 "AERIS1"
pub fn find_port() -> Option<String> {
    let ports = serialport::available_ports().ok()?;
    for p in ports {
        if !matches!(p.port_type, serialport::SerialPortType::UsbPort(_)) {
            continue;
        }
        let Ok(mut port) = serialport::new(&p.port_name, 115200)
            .timeout(Duration::from_millis(300))
            .open()
        else {
            continue;
        };
        // 打开串口可能复位芯片，先等它起来再探测
        std::thread::sleep(Duration::from_millis(1500));
        for _ in 0..6 {
            let _ = port.write_all(b"V");
            let _ = port.flush();
            let mut buf = [0u8; 32];
            let n = port.read(&mut buf).unwrap_or(0);
            if buf[..n].windows(6).any(|w| w == b"AERIS1") {
                return Some(p.port_name);
            }
            std::thread::sleep(Duration::from_millis(400));
        }
    }
    None
}

fn read_exact_timeout(port: &mut Box<dyn SerialPort>, buf: &mut [u8], secs: u64) -> Result<(), String> {
    let deadline = Instant::now() + Duration::from_secs(secs);
    let mut got = 0usize;
    while got < buf.len() {
        match port.read(&mut buf[got..]) {
            Ok(0) => {
                if Instant::now() > deadline {
                    return Err(format!("读取超时（{}/{}）", got, buf.len()));
                }
                std::thread::sleep(Duration::from_millis(20));
            }
            Ok(n) => {
                got += n;
            }
            Err(e) if e.kind() == std::io::ErrorKind::TimedOut => {
                if Instant::now() > deadline {
                    return Err(format!("读取超时（{}/{}）", got, buf.len()));
                }
            }
            Err(e) => return Err(format!("串口错误：{e}")),
        }
    }
    Ok(())
}

/// 抓一张截图；`port_name` 为 None 时自动查找
pub fn capture(port_name: Option<&str>) -> Result<(RgbImage, String), String> {
    let name = match port_name {
        Some(n) => n.to_string(),
        None => find_port().ok_or("没有找到时钟的 USB 串口（请用数据线连接）")?,
    };

    let mut port = serialport::new(&name, 115200)
        .timeout(Duration::from_millis(250))
        .open()
        .map_err(|e| format!("打开 {name} 失败：{e}"))?;

    // 等待设备就绪
    let mut ready = false;
    for _ in 0..15 {
        let _ = port.write_all(b"V");
        let _ = port.flush();
        let mut buf = [0u8; 32];
        let n = port.read(&mut buf).unwrap_or(0);
        if buf[..n].windows(6).any(|w| w == b"AERIS1") {
            ready = true;
            break;
        }
        std::thread::sleep(Duration::from_millis(300));
    }
    if !ready {
        return Err(format!("{name} 没有响应 AERIS1（串口被占用？）"));
    }

    let _ = port.write_all(b"S");
    let _ = port.flush();

    let mut hdr = [0u8; 16];
    read_exact_timeout(&mut port, &mut hdr, 15)?;
    if &hdr[..4] != b"SHT2" {
        return Err("返回数据头不是 SHT2".into());
    }
    let w = u16::from_le_bytes([hdr[4], hdr[5]]) as usize;
    let h = u16::from_le_bytes([hdr[6], hdr[7]]) as usize;
    let fmt = hdr[8];
    let size = u32::from_le_bytes([hdr[10], hdr[11], hdr[12], hdr[13]]) as usize;
    if size == 0 || size > 400_000 {
        return Err(format!("截图长度异常：{size}"));
    }

    let mut data = vec![0u8; size];
    read_exact_timeout(&mut port, &mut data, 30)?;

    let total = w * h;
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
        Some(img) => Ok((img, format!("串口 {name} · {size} 字节"))),
        None => Err("解码失败".into()),
    }
}

fn rgb565(v: u16) -> (u8, u8, u8) {
    let r = ((v >> 11) & 0x1F) as u32 * 255 / 31;
    let g = ((v >> 5) & 0x3F) as u32 * 255 / 63;
    let b = (v & 0x1F) as u32 * 255 / 31;
    (r as u8, g as u8, b as u8)
}
