#pragma once

#include <Arduino.h>

// PC 硬件监控：ESP32 作为 BLE GATT 服务端，PC 端程序把 CPU/GPU/内存/磁盘/网络
// 采样写成 JSON，这里的接口负责在 UI 侧读取。
namespace hwmon {

struct Sample {
  bool valid = false;
  uint32_t revision = 0;
  float cpu = NAN;       // %
  float gpu = NAN;       // %
  float gpuMem = NAN;    // MB used
  float gpuTotal = NAN;  // MB total
  float ram = NAN;       // %
  float disk = NAN;      // %（旧字段，保留兼容）
  float diskRead = NAN;  // MB/s
  float diskWrite = NAN; // MB/s
  float netUp = NAN;     // MB/s
  float netDown = NAN;   // MB/s
  float cpuTemp = NAN;   // °C
  float gpuTemp = NAN;   // °C
  float cpuMhz = NAN;    // MHz（实时频率）
  float memUsedMb = NAN; // MB
  float memTotalMb = NAN;
  float uptimeSec = NAN; // 秒
  float procs = NAN;     // 进程数
  float gpuPower = NAN;  // W
  float cpuPower = NAN;  // W（RAPL 封装功耗）
  char pcName[20] = "";
  uint32_t lastMs = 0;
};

void begin();                 // 按设置决定是否启动 BLE
void setEnabled(bool on);
void loop();  // 主循环里调用：广播守护     // 运行时开关 BLE
bool enabled();
bool connected();             // PC 是否已连上
bool snapshot(Sample& out);
void injectTest();  // 自检用：塞一个假样本   // 取一份最新采样（超过 10 秒无数据则 valid=false）

}  // namespace hwmon
