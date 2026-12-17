//! 系统指标采集：AIDA64 风格的完整信息 + 推送给时钟的实时值

use std::collections::HashMap;
use std::time::{Duration, Instant};

use sysinfo::{Disks, Networks, System};
use windows::core::w;
use windows::Win32::System::Performance::{
    PdhAddEnglishCounterW, PdhCollectQueryData, PdhGetFormattedCounterValue, PdhOpenQueryW,
    PDH_FMT_COUNTERVALUE, PDH_FMT_DOUBLE, PDH_HCOUNTER, PDH_HQUERY,
};

#[derive(Clone, Default)]
pub struct DiskInfo {
    pub name: String,
    pub mount: String,
    pub total: u64,
    pub free: u64,
}

#[derive(Clone, Default)]
pub struct NetInfo {
    pub name: String,
    pub down: f32,
    pub up: f32,
}

#[derive(Clone, Copy, Default)]
pub struct Gpu {
    pub util: f32,
    pub mem: f32,
    pub total: f32,
    pub temp: f32,
    pub power: f32,
}

#[derive(Clone, Default)]
pub struct Snapshot {
    // —— 推送到时钟的值 ——
    pub cpu: f32,
    pub ram: f32,
    pub disk_read: f32,  // MB/s
    pub disk_write: f32, // MB/s
    pub net_up: f32,     // MB/s
    pub net_down: f32,   // MB/s
    pub gpu: Option<Gpu>,

    // —— 界面展示 ——
    pub frames: u64,
    pub cores: Vec<f32>,
    pub cpu_brand: String,
    pub cpu_freq: u64,    // 标称/基频 MHz
    pub cpu_mhz_now: f32, // 实时频率 MHz（PDH 计数器）
    pub mem_total: u64,
    pub mem_used: u64,
    pub mem_avail: u64,
    pub host: String,
    pub os: String,
    pub uptime: u64, // 秒
    pub procs: usize,
    pub gpu_name: String,
    pub cpu_temp: Option<f32>,
    pub cpu_power: Option<f32>,
    pub disks: Vec<DiskInfo>,
    pub nets: Vec<NetInfo>,
}

struct Pdh {
    query: PDH_HQUERY,
    read: PDH_HCOUNTER,
    write: PDH_HCOUNTER,
    freq: PDH_HCOUNTER,
    thermal: PDH_HCOUNTER,
    thermal_ok: bool,
    rapl: PDH_HCOUNTER,
    rapl_ok: bool,
    ok: bool,
}

impl Pdh {
    fn new() -> Self {
        unsafe {
            let mut query = PDH_HQUERY::default();
            let mut read = PDH_HCOUNTER::default();
            let mut write = PDH_HCOUNTER::default();
            let mut freq = PDH_HCOUNTER::default();
            let mut thermal = PDH_HCOUNTER::default();
            let mut thermal_ok = false;
            let mut rapl = PDH_HCOUNTER::default();
            let mut rapl_ok = false;
            let mut ok = false;
            if PdhOpenQueryW(None, 0, &mut query) == 0 {
                let r = PdhAddEnglishCounterW(
                    query,
                    w!("\\PhysicalDisk(_Total)\\Disk Read Bytes/sec"),
                    0,
                    &mut read,
                );
                let w2 = PdhAddEnglishCounterW(
                    query,
                    w!("\\PhysicalDisk(_Total)\\Disk Write Bytes/sec"),
                    0,
                    &mut write,
                );
                // 实时主频（AIDA64 用的也是这个计数器）
                let f = PdhAddEnglishCounterW(
                    query,
                    w!("\\Processor Information(_Total)\\Processor Frequency"),
                    0,
                    &mut freq,
                );
                let _ = f;
                // 热区温度（部分机器需要管理员权限或不存在）
                let th = PdhAddEnglishCounterW(
                    query,
                    w!("\\Thermal Zone Information(*)\\Temperature"),
                    0,
                    &mut thermal,
                );
                thermal_ok = th == 0;
                // CPU 封装功耗（RAPL，单位 mW，普通用户即可读）
                let rp = PdhAddEnglishCounterW(
                    query,
                    w!("\\Energy Meter(RAPL_Package0_PKG)\\Power"),
                    0,
                    &mut rapl,
                );
                rapl_ok = rp == 0;
                ok = r == 0 && w2 == 0;
                let _ = PdhCollectQueryData(query);
            }
            Self { query, read, write, freq, thermal, thermal_ok, rapl, rapl_ok, ok }
        }
    }

    fn current_mhz(&self) -> f32 {
        if !self.ok {
            return 0.0;
        }
        unsafe {
            let mut v = PDH_FMT_COUNTERVALUE::default();
            if PdhGetFormattedCounterValue(self.freq, PDH_FMT_DOUBLE, None, &mut v) != 0 {
                return 0.0;
            }
            v.Anonymous.doubleValue as f32
        }
    }

    /// 热区温度平均值（摄氏度）
    fn cpu_temp(&self) -> Option<f32> {
        if !self.thermal_ok {
            return None;
        }
        unsafe {
            let mut size = 0u32;
            let mut count = 0u32;
            let _ = windows::Win32::System::Performance::PdhGetFormattedCounterArrayW(
                self.thermal,
                PDH_FMT_DOUBLE,
                &mut size,
                &mut count,
                None,
            );
            if size == 0 {
                return None;
            }
            let mut buf = vec![0u8; size as usize];
            let items = buf.as_mut_ptr()
                as *mut windows::Win32::System::Performance::PDH_FMT_COUNTERVALUE_ITEM_W;
            let r = windows::Win32::System::Performance::PdhGetFormattedCounterArrayW(
                self.thermal,
                PDH_FMT_DOUBLE,
                &mut size,
                &mut count,
                Some(items),
            );
            if r != 0 {
                return None;
            }
            let mut sum = 0.0f32;
            let mut n = 0usize;
            for i in 0..count as usize {
                let v = (*items.add(i)).FmtValue.Anonymous.doubleValue as f32;
                // 不同机器上报单位不同：开尔文×10 / 摄氏×10 / 摄氏
                let c = if v > 1000.0 {
                    v / 10.0 - 273.15
                } else if v > 100.0 {
                    v / 10.0
                } else {
                    v
                };
                if (5.0..=115.0).contains(&c) {
                    sum += c;
                    n += 1;
                }
            }
            if n == 0 {
                None
            } else {
                Some(sum / n as f32)
            }
        }
    }

    /// CPU 封装功耗（瓦）
    fn cpu_power(&self) -> Option<f32> {
        if !self.rapl_ok {
            return None;
        }
        unsafe {
            let mut v = PDH_FMT_COUNTERVALUE::default();
            if PdhGetFormattedCounterValue(self.rapl, PDH_FMT_DOUBLE, None, &mut v) != 0 {
                return None;
            }
            let mw = v.Anonymous.doubleValue as f32;
            if mw > 0.0 {
                Some(mw / 1000.0)
            } else {
                None
            }
        }
    }

    fn rates(&self) -> (f32, f32) {
        if !self.ok {
            return (0.0, 0.0);
        }
        unsafe {
            if PdhCollectQueryData(self.query) != 0 {
                return (0.0, 0.0);
            }
            let mut rd = PDH_FMT_COUNTERVALUE::default();
            let mut wr = PDH_FMT_COUNTERVALUE::default();
            let a = PdhGetFormattedCounterValue(self.read, PDH_FMT_DOUBLE, None, &mut rd);
            let b = PdhGetFormattedCounterValue(self.write, PDH_FMT_DOUBLE, None, &mut wr);
            if a != 0 || b != 0 {
                return (0.0, 0.0);
            }
            let r = rd.Anonymous.doubleValue as f32 / 1_048_576.0;
            let w_ = wr.Anonymous.doubleValue as f32 / 1_048_576.0;
            (r.max(0.0), w_.max(0.0))
        }
    }
}

pub struct Sampler {
    sys: System,
    networks: Networks,
    last_net: HashMap<String, (u64, u64)>,
    last_net_at: Instant,
    pdh: Pdh,
    gpu: Option<Gpu>,
    gpu_name: String,
    gpu_at: Instant,
    frames: u64,
    disks: Disks,
    disks_at: Instant,
    procs_at: Instant,
}

impl Sampler {
    pub fn new() -> Self {
        let mut sys = System::new().expect("初始化系统信息失败");
        sys.refresh_cpu_all();
        sys.refresh_memory();
        let networks = Networks::new_with_refreshed_list().expect("初始化网络信息失败");
        let mut last_net: HashMap<String, (u64, u64)> = HashMap::new();
        for (name, d) in networks.iter() {
            last_net.insert(name.to_string_lossy().to_string(), (d.received(), d.transmitted()));
        }
        let disks = Disks::new_with_refreshed_list().unwrap_or_else(|_| Disks::new().expect("磁盘信息初始化失败"));
        Self {
            sys,
            networks,
            last_net,
            last_net_at: Instant::now(),
            pdh: Pdh::new(),
            gpu: None,
            gpu_name: String::new(),
            gpu_at: Instant::now() - Duration::from_secs(10),
            frames: 0,
            disks,
            disks_at: Instant::now() - Duration::from_secs(60),
            procs_at: Instant::now() - Duration::from_secs(60),
        }
    }

    pub fn host_name() -> String {
        System::host_name().unwrap_or_else(|_| "PC".to_string())
    }

    pub fn sample(&mut self) -> Snapshot {
        self.sys.refresh_cpu_all();
        self.sys.refresh_memory();
        self.networks.refresh(true);

        let now = Instant::now();
        let dt = now.duration_since(self.last_net_at).as_secs_f32().max(0.2);

        // 每个网卡的速率（按接口名做差）
        let mut nets = Vec::new();
        let mut total_rx = 0.0f32;
        let mut total_tx = 0.0f32;
        for (name, d) in self.networks.iter() {
            let (rx, tx) = (d.received(), d.transmitted());
            let key = name.to_string_lossy().to_string();
            let (prx, ptx) = self.last_net.get(&key).copied().unwrap_or((rx, tx));
            let down = rx.saturating_sub(prx) as f32 / 1_048_576.0 / dt;
            let up = tx.saturating_sub(ptx) as f32 / 1_048_576.0 / dt;
            if down > 0.001 || up > 0.001 {
                nets.push(NetInfo {
                    name: key.clone(),
                    down,
                    up,
                });
            }
            total_rx += down;
            total_tx += up;
            self.last_net.insert(key, (rx, tx));
        }
        nets.sort_by(|a, b| (b.down + b.up).partial_cmp(&(a.down + a.up)).unwrap_or(std::cmp::Ordering::Equal));
        nets.truncate(4);
        self.last_net_at = now;

        // GPU（含型号），每秒一次
        if now.duration_since(self.gpu_at) >= Duration::from_secs(1) {
            self.gpu_at = now;
            if let Some((gpu, name)) = query_gpu() {
                self.gpu = Some(gpu);
                self.gpu_name = name;
            }
        }

        // 进程数 5 秒刷一次
        if now.duration_since(self.procs_at) >= Duration::from_secs(5) {
            self.procs_at = now;
            self.sys.refresh_processes(sysinfo::ProcessesToUpdate::All, true);
        }

        // 磁盘列表 60 秒刷新一次即可
        if now.duration_since(self.disks_at) >= Duration::from_secs(60) {
            self.disks_at = now;
            self.disks.refresh(true);
        }
        let disks: Vec<DiskInfo> = self
            .disks
            .iter()
            .map(|d| DiskInfo {
                name: d.name().to_string_lossy().to_string(),
                mount: d.mount_point().to_string_lossy().to_string(),
                total: d.total_space(),
                free: d.available_space(),
            })
            .collect();

        let (disk_read, disk_write) = self.pdh.rates();
        let mem_total = self.sys.total_memory();
        let mem_used = self.sys.used_memory();
        let ram = if mem_total > 0 {
            mem_used as f32 / mem_total as f32 * 100.0
        } else {
            0.0
        };
        let cores: Vec<f32> = self.sys.cpus().iter().map(|c| c.usage()).collect();
        let cpu_brand = self
            .sys
            .cpus()
            .first()
            .map(|c| c.brand().trim().to_string())
            .unwrap_or_default();
        let cpu_freq = self.sys.cpus().first().map(|c| c.frequency()).unwrap_or(0);

        self.frames += 1;
        Snapshot {
            frames: self.frames,
            cpu: self.sys.global_cpu_usage(),
            ram,
            disk_read,
            disk_write,
            net_up: total_tx,
            net_down: total_rx,
            gpu: self.gpu,
            cores,
            cpu_brand,
            cpu_freq,
            cpu_mhz_now: self.pdh.current_mhz(),
            cpu_temp: self.pdh.cpu_temp(),
            cpu_power: self.pdh.cpu_power(),
            mem_total,
            mem_used,
            mem_avail: self.sys.available_memory(),
            host: Self::host_name(),
            os: System::long_os_version()
                .or_else(|_| System::name())
                .unwrap_or_else(|_| "Windows".to_string()),
            uptime: System::uptime().unwrap_or(0),
            procs: self.sys.processes().len(),
            gpu_name: self.gpu_name.clone(),
            disks,
            nets,
        }
    }
}

fn query_gpu() -> Option<(Gpu, String)> {
    use std::os::windows::process::CommandExt;
    const CREATE_NO_WINDOW: u32 = 0x0800_0000;

    let out = std::process::Command::new("nvidia-smi")
        .args([
            "--query-gpu=name,utilization.gpu,memory.used,memory.total,temperature.gpu,power.draw",
            "--format=csv,noheader,nounits",
        ])
        .creation_flags(CREATE_NO_WINDOW)
        .output()
        .ok()?;
    if !out.status.success() {
        return None;
    }
    let text = String::from_utf8_lossy(&out.stdout);
    let first = text.lines().next()?;
    let parts: Vec<&str> = first.split(',').map(|s| s.trim()).collect();
    if parts.len() < 5 {
        return None;
    }
    let gpu = Gpu {
        util: parts[1].parse().unwrap_or(0.0),
        mem: parts[2].parse().unwrap_or(0.0),
        total: parts[3].parse().unwrap_or(0.0),
        temp: parts[4].parse().unwrap_or(0.0),
        power: parts.get(5).and_then(|v| v.parse().ok()).unwrap_or(0.0),
    };
    Some((gpu, parts[0].to_string()))
}

pub fn fmt_bytes(b: u64) -> String {
    let gb = b as f64 / 1_073_741_824.0;
    if gb >= 1.0 {
        format!("{gb:.1} GB")
    } else {
        format!("{:.0} MB", b as f64 / 1_048_576.0)
    }
}

pub fn fmt_uptime(secs: u64) -> String {
    let d = secs / 86400;
    let h = (secs % 86400) / 3600;
    let m = (secs % 3600) / 60;
    if d > 0 {
        format!("{d} 天 {h} 小时 {m} 分")
    } else {
        format!("{h} 小时 {m} 分")
    }
}

/// 速率单位自适应：B/s → KB/s → MB/s → GB/s
pub fn fmt_rate(mb_s: f32) -> String {
    let b = mb_s as f64 * 1_048_576.0;
    if b >= 1_073_741_824.0 {
        format!("{:.2} GB/s", b / 1_073_741_824.0)
    } else if b >= 1_048_576.0 {
        format!("{:.2} MB/s", b / 1_048_576.0)
    } else if b >= 1024.0 {
        format!("{:.1} KB/s", b / 1024.0)
    } else {
        format!("{:.0} B/s", b)
    }
}
