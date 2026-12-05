/**
 * =============================================================================
 *  HỆ THỐNG GIÁM SÁT NHIỆT ĐỘ TRẺ EM KHI NGỦ - PHIÊN BẢN IoT (v1.1)
 *  Child Sleep Thermal Monitoring System + Blynk IoT + Blynk.Edgent
 * =============================================================================
 *
 *  Phần cứng:
 *    - ESP32 DevKit v1
 *    - MLX90640 BAB (32x24, FOV 55°x35°)
 *    - TFT ST7735 1.8" (160x128, SPI)
 *    - Buzzer + LED cảnh báo (GPIO15, GPIO13)
 *    - MỚI: Nút CONFIG/RESET (GPIO27 <-> GND)
 *    - MỚI: LED trạng thái Wi-Fi/Blynk (GPIO26 -> R220Ω -> GND)
 *
 *  KIẾN TRÚC:
 *    ┌──────────────── Core 1 ─────────────────┐
 *    │ thermalTask: MLX90640 -> ROI -> lọc ->  │
 *    │ hiệu chỉnh -> cảnh báo -> TFT/LED/Buzzer│──► ThermalSnapshot ──┐
 *    └─────────────────────────────────────────┘                      │
 *    ┌──────────────── loop() ─────────────────┐                      │
 *    │ BlynkEdgent.run(): Wi-Fi, cấu hình,     │◄─────── đọc ─────────┘
 *    │ nút RESET, LED trạng thái, OTA          │
 *    │ iotTimer: gửi V0..V5 + Event lên Blynk  │
 *    └─────────────────────────────────────────┘
 *    => Mất mạng / đang cấu hình Wi-Fi KHÔNG làm gián đoạn đo và cảnh báo.
 *
 *  CHUẨN BỊ PROJECT (xem README.md để biết chi tiết):
 *    1. Cài thư viện "Blynk" (>= 1.3.2) + các thư viện Adafruit như bản v1.0
 *    2. File -> Examples -> Blynk -> Blynk.Edgent -> Edgent_ESP32
 *       -> File -> Save As... "baby_thermal_guard"
 *       (giữ lại các file BlynkEdgent.h, BlynkState.h, ConfigMode.h,
 *        ConfigStore.h, Console.h, Indicator.h, OTA.h, ResetButton.h, Settings.h)
 *    3. Thay nội dung file .ino bằng file này, chép thêm: config.h,
 *       thermal_processing.h, shared_state.h, buzzer.h, thermal_task.h, blynk_iot.h
 *    4. Sửa khối "custom board" trong Settings.h theo Settings_custom_board.txt
 *    5. Tools -> Partition Scheme -> "Minimal SPIFFS (1.9MB APP with OTA/190KB SPIFFS)"
 *       (KHÔNG dùng "Huge APP ... No OTA" vì Edgent cần phân vùng OTA)
 * =============================================================================
 */

// -----------------------------------------------------------------------------
// THÔNG TIN TEMPLATE BLYNK (lấy trong Blynk Console -> Template -> Info)
// PHẢI đặt trước mọi #include. KHÔNG khai báo BLYNK_AUTH_TOKEN:
// mỗi thiết bị nhận token riêng khi cấp phát qua app (phù hợp sản xuất loạt).
// -----------------------------------------------------------------------------
#define BLYNK_TEMPLATE_ID       "TMPL6_Vd3Qz89"
#define BLYNK_TEMPLATE_NAME     "Child Thermal Monitor"
#define BLYNK_FIRMWARE_VERSION  "1.1.0"   // Tăng mỗi lần phát hành để OTA qua Blynk.Air

#define BLYNK_PRINT Serial
//#define BLYNK_DEBUG
#define APP_DEBUG

// KHÔNG bỏ comment bất kỳ USE_xxx_BOARD nào: dự án dùng khối "custom board"
// trong Settings.h (nút GPIO27, LED GPIO26) vì GPIO2/GPIO4 đã dùng cho TFT.
//#define USE_ESP32_DEV_MODULE

#include "config.h"          // Phải trước BlynkEdgent.h (Settings.h dùng IOT_*_PIN)
#include "BlynkEdgent.h"

#include "thermal_processing.h"
#include "shared_state.h"
#include "buzzer.h"
#include "thermal_task.h"
#include "blynk_iot.h"

// =============================================================================
// SETUP
// =============================================================================

void setup() {
    Serial.begin(SERIAL_BAUD);
    delay(500);

    Serial.println();
    Serial.println(F("=========================================================="));
    Serial.println(F("  HE THONG GIAM SAT NHIET DO TRE EM KHI NGU             "));
    Serial.println(F("  Child Sleep Thermal Monitor v1.1 IoT (Blynk.Edgent)    "));
    Serial.println(F("=========================================================="));
    Serial.println(F("  ESP32 + MLX90640 BAB + TFT ST7735 1.8\"                 "));
    Serial.println(F("=========================================================="));
    Serial.println();

    // 1. Buzzer (kênh LEDC riêng) - trước khi task nhiệt dùng
    buzzerInit();

    // 2. Task đo nhiệt chạy độc lập với mạng (TFT, MLX, LED, buzzer)
    startThermalTask();

    // 3. Blynk.Edgent: tự đọc Wi-Fi đã lưu trong NVS;
    //    chưa có cấu hình => vào chế độ cấp phát (AP) chờ app Blynk
    BlynkEdgent.begin();

    // 4. Đồng bộ dữ liệu lên Blynk
    iotSetup();
}

// =============================================================================
// LOOP: chỉ lo mạng & IoT. Đo nhiệt nằm trong thermalTask.
// =============================================================================

void loop() {
    BlynkEdgent.run();
    iotTimer.run();
}
