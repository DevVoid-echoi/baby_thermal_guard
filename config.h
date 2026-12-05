/**
 * =============================================================================
 *  HỆ THỐNG GIÁM SÁT NHIỆT ĐỘ TRẺ EM KHI NGỦ
 *  Child Sleep Thermal Monitoring System - Configuration
 * =============================================================================
 *  Phần cứng: ESP32 + MLX90640 BAB + TFT ST7735 1.8"
 *  Khoảng cách camera-mặt: 60-100cm, góc 90°
 *  IDE: Arduino IDE 2.x với ESP32 Board Support
 * =============================================================================
 */

#ifndef CONFIG_H
#define CONFIG_H

// =============================================================================
// PHẦN 1: CẤU HÌNH CHÂN KẾT NỐI (PIN CONFIGURATION)
// =============================================================================

// --- MLX90640 (I2C) ---
#define MLX_SDA_PIN       21    // GPIO21 - I2C SDA
#define MLX_SCL_PIN       22    // GPIO22 - I2C SCL
#define MLX_I2C_ADDR      0x33  // Địa chỉ I2C mặc định của MLX90640
#define MLX_I2C_FREQ      400000 // 400kHz I2C clock

// --- TFT ST7735 1.8" (SPI) ---
#define TFT_CS_PIN        5     // GPIO5  - Chip Select
#define TFT_DC_PIN        2     // GPIO2  - Data/Command
#define TFT_RST_PIN       4     // GPIO4  - Reset
#define TFT_MOSI_PIN      23    // GPIO23 - SPI MOSI (cố định trên ESP32)
#define TFT_SCK_PIN       18    // GPIO18 - SPI Clock (cố định trên ESP32)
// TFT_LED (Backlight) -> 3.3V hoặc qua transistor điều khiển

// --- BUZZER (Cảnh báo) ---
#define BUZZER_PIN        15    // GPIO15 - Buzzer cảnh báo
#define LED_ALERT_PIN     13    // GPIO13 - LED cảnh báo (tùy chọn)

// =============================================================================
// PHẦN 2: CẤU HÌNH MLX90640
// =============================================================================

// MLX90640 BAB: FOV 55° x 35° (góc rộng)
// Độ phân giải: 32 x 24 = 768 pixel nhiệt
#define MLX_WIDTH         32
#define MLX_HEIGHT        24
#define MLX_PIXELS        (MLX_WIDTH * MLX_HEIGHT) // 768

// =============================================================================
// PHẦN 3: CẤU HÌNH MÀN HÌNH TFT
// =============================================================================

#define TFT_WIDTH         160
#define TFT_HEIGHT        128

// Vùng hiển thị ảnh nhiệt (scale 32x24 -> 128x96)
#define THERMAL_DISPLAY_X      0
#define THERMAL_DISPLAY_Y      0
#define THERMAL_DISPLAY_W      128   // Chiều rộng hiển thị ảnh nhiệt
#define THERMAL_DISPLAY_H      96    // Chiều cao hiển thị ảnh nhiệt
#define THERMAL_SCALE_X        4     // Hệ số scale X (32 * 4 = 128)
#define THERMAL_SCALE_Y        4     // Hệ số scale Y (24 * 4 = 96)

// Vùng hiển thị thông tin
#define INFO_AREA_Y            98    // Y bắt đầu vùng thông tin
#define INFO_AREA_H            30    // Chiều cao vùng thông tin

// =============================================================================
// PHẦN 4: NGƯỠNG NHIỆT ĐỘ (TEMPERATURE THRESHOLDS)
// =============================================================================

// --- Nhiệt độ bề mặt da trẻ em (đo bằng IR tại khoảng cách 60-100cm) ---
// LƯU Ý: Nhiệt độ bề mặt da THẤP HƠN nhiệt độ lõi cơ thể khoảng 1-3°C

// Ngưỡng DA = ngưỡng LÕI y tế - SURFACE_TO_CORE_OFFSET (2.0°C), để trạng thái
// cảnh báo luôn khớp với nhiệt độ lõi hiển thị (T_core = T_da + OFFSET).
// Nếu chỉnh SURFACE_TO_CORE_OFFSET sau khi chuẩn độ, phải chỉnh lại các ngưỡng này.
#define TEMP_NORMAL_MIN       32.0f   // °C - Nhiệt độ bề mặt da tối thiểu bình thường
#define TEMP_NORMAL_MAX       35.5f   // °C - Da tối đa bình thường   (lõi < 37.5)
#define TEMP_WARNING          35.5f   // °C - Sốt nhẹ                 (lõi >= 37.5)
#define TEMP_DANGER           36.5f   // °C - Sốt cao                 (lõi >= 38.5)
#define TEMP_CRITICAL         37.5f   // °C - Sốt rất cao, nguy hiểm  (lõi >= 39.5)
#define TEMP_COLD_WARNING     31.0f   // °C - Ngưỡng cảnh báo lạnh (hạ thân nhiệt)

// --- Nhiệt độ môi trường ---
#define AMBIENT_TEMP_MIN      18.0f   // °C - Nhiệt độ phòng tối thiểu
#define AMBIENT_TEMP_MAX      32.0f   // °C - Nhiệt độ phòng tối đa

// =============================================================================
// PHẦN 5: CÁC THAM SỐ HIỆU CHỈNH (CALIBRATION PARAMETERS)
// =============================================================================

// --- Phát xạ (Emissivity) ---
// Da người: ε ≈ 0.95 - 0.98 | Khuyến nghị cho da trẻ em: 0.98
#define EMISSIVITY_SKIN       0.98f

// --- Hiệu chỉnh khoảng cách ---
// T_actual = T_measured + DISTANCE_OFFSET + (distance_cm * DISTANCE_COEFF)
#define DISTANCE_OFFSET       0.5f    // °C - Offset cố định (cần hiệu chỉnh)
#define DISTANCE_COEFF        0.005f  // °C/cm - Hệ số bù khoảng cách
#define DEFAULT_DISTANCE_CM   80.0f   // cm - Khoảng cách mặc định

// --- Hiệu chỉnh nhiệt độ môi trường ---
// T_corrected = T_measured + AMBIENT_COEFF * (T_ref - T_ambient)
#define AMBIENT_REF_TEMP      25.0f   // °C - Nhiệt độ tham chiếu
#define AMBIENT_COEFF         0.05f   // Hệ số bù nhiệt độ môi trường

// --- Chuyển đổi nhiệt độ bề mặt -> nhiệt độ lõi ---
// T_core_estimate = T_surface + SURFACE_TO_CORE_OFFSET
#define SURFACE_TO_CORE_OFFSET  2.0f  // °C (khoảng 1.5-3.0°C, cần hiệu chỉnh)

// =============================================================================
// PHẦN 6: CẤU HÌNH CẢNH BÁO
// =============================================================================

#define ALERT_BUZZER_FREQ     2000    // Hz - Tần số buzzer
#define ALERT_BUZZER_DURATION 500     // ms - Thời lượng mỗi tiếng bíp
#define ALERT_BUZZER_PAUSE    500     // ms - Khoảng nghỉ giữa các tiếng bíp
#define ALERT_COOLDOWN_MS     30000   // 30 giây - cooldown giữa 2 lần cảnh báo

// Vùng trễ (hysteresis) của mức cảnh báo: VÀO mức bất thường ngay tại ngưỡng,
// nhưng chỉ RA (về gần bình thường hơn) khi đã vượt qua ngưỡng thêm 0.3°C.
// Chống nhảy trạng thái liên tục khi nhiệt độ dao động sát ngưỡng.
#define ALERT_HYSTERESIS      0.3f    // °C

// =============================================================================
// PHẦN 7: BẢNG MÀU ẢNH NHIỆT
// =============================================================================

#define COLORMAP_TEMP_MIN     28.0f   // °C - Nhiệt độ tối thiểu trên colormap
#define COLORMAP_TEMP_MAX     40.0f   // °C - Nhiệt độ tối đa trên colormap

// =============================================================================
// PHẦN 8: CẤU HÌNH HỆ THỐNG
// =============================================================================

#define SERIAL_BAUD           115200
#define MAIN_LOOP_DELAY_MS    50      // ms - Delay vòng lặp chính
#define TEMP_AVG_SAMPLES      5       // Số mẫu trung bình cho nhiệt độ ổn định

// Vùng quan tâm (ROI) cho mặt trẻ em trên ma trận 32x24
#define ROI_X_START           8       // Cột bắt đầu (0-31)
#define ROI_X_END             24      // Cột kết thúc (0-31)
#define ROI_Y_START           4       // Hàng bắt đầu (0-23)
#define ROI_Y_END             20      // Hàng kết thúc (0-23)

// Phát hiện có trẻ trong ROI (so với T_raw max ROI, CHƯA hiệu chỉnh).
// Điều kiện CHÍNH là độ chênh so với nền (ambient = min toàn khung): phòng nóng
// 28-32°C thì chăn/gối vẫn vượt ngưỡng tuyệt đối nhưng không nóng hơn nền.
// Ngưỡng tuyệt đối phải THẤP HƠN HẲN vùng cảnh báo lạnh (T_cal < TEMP_COLD_WARNING
// tương ứng T_raw ~30°C), nếu không trẻ bị lạnh thật sẽ bị coi là "không có trẻ"
// và không bao giờ báo lạnh.
// Ngưỡng VÀO cao (28°C) để chăn/gối ấm không bị nhận nhầm là trẻ; ngưỡng RA thấp
// hơn nhiều (25°C) để trẻ ĐÃ được phát hiện mà lạnh dần vẫn được theo dõi và báo
// lạnh (vùng báo lạnh khi đang có trẻ: T_raw ~25..30°C thay vì chỉ 27..30°C).
#define PRESENCE_ON_TEMP      28.0f   // T_raw >= ngưỡng này (và đủ chênh) => có trẻ
#define PRESENCE_OFF_TEMP     25.0f   // T_raw <  ngưỡng này => mất trẻ (trễ 3°C)
#define PRESENCE_ON_DELTA     3.0f    // ROI max nóng hơn nền >= 3°C => có trẻ
#define PRESENCE_OFF_DELTA    2.0f    // Chênh < 2°C => mất trẻ (trễ 1°C)

// Phòng nóng: nền (min khung) >= ngưỡng này thì da trẻ chỉ nóng hơn nền 1-3°C,
// dùng độ chênh nhỏ hơn để không coi trẻ là "không có" (và mất cảnh báo sốt).
#define PRESENCE_HOT_AMBIENT     30.0f   // °C - nền từ mức này trở lên là phòng nóng
#define PRESENCE_HOT_ON_DELTA    1.5f    // Chênh vào khi phòng nóng
#define PRESENCE_HOT_OFF_DELTA   1.0f    // Chênh ra khi phòng nóng

// =============================================================================
// PHẦN 9: CẤU HÌNH IoT (BLYNK IoT + BLYNK.EDGENT)  -- MỚI THÊM
// =============================================================================

// --- Nút CONFIG/RESET và LED trạng thái mạng ---
// Hai chân này được Blynk.Edgent sử dụng thông qua Settings.h
// (BOARD_BUTTON_PIN = IOT_BUTTON_PIN, BOARD_LED_PIN = IOT_STATUS_LED_PIN)
// KHÔNG dùng GPIO2 (đã dùng cho TFT_DC) và GPIO4 (TFT_RST) cho Edgent.
#define IOT_BUTTON_PIN            27    // GPIO27 - Nút CONFIG/RESET (GPIO27 <-> GND, pull-up nội)
#define IOT_BUTTON_ACTIVE_LOW     true  // Nhấn = mức LOW
#define IOT_STATUS_LED_PIN        26    // GPIO26 - LED trạng thái Wi-Fi/Blynk (qua R220Ω -> GND)

// --- Buzzer dùng kênh LEDC riêng ---
// LED trạng thái của Edgent dùng PWM (LEDC kênh 1..3, timer 0..1).
// Hàm tone() mặc định của ESP32 core 2.x dùng kênh 0 -> chung timer 0 với
// LED Edgent -> đổi tần số buzzer sẽ làm hỏng LED. Vì vậy buzzer dùng kênh 6
// (timer 3) qua driver riêng trong buzzer.h.
#define BUZZER_LEDC_CHANNEL       6
#define BUZZER_LEDC_RES_BITS      8

// --- Virtual Pins trên Blynk (phải trùng với Datastreams trong Template) ---
#define VPIN_SKIN_TEMP            V0    // Double  - Nhiệt độ da đã hiệu chỉnh (°C)
#define VPIN_CORE_TEMP            V1    // Double  - Nhiệt độ lõi ước lượng (°C)
#define VPIN_AMBIENT_TEMP         V2    // Double  - Nhiệt độ phòng ước lượng (°C)
#define VPIN_STATE                V3    // Integer - 0=LẠNH, 1=BÌNH THƯỜNG, 2=NÓNG, 3=LỖI CẢM BIẾN, 4=KHÔNG THẤY TRẺ
#define VPIN_STATUS_TEXT          V4    // String  - Chuỗi trạng thái hiển thị (có đổi màu)
#define VPIN_ALERT_LEVEL          V5    // Integer - Mức cảnh báo chi tiết 0..4 (AlertLevel)

// --- Mã Event trên Blynk (Template -> Events & Notifications) ---
#define EVENT_CODE_COLD           "temp_cold"
#define EVENT_CODE_HOT            "temp_hot"
#define EVENT_CODE_SENSOR         "sensor_error"
#define EVENT_CODE_NO_CHILD       "no_child"

// --- Chu kỳ đồng bộ ---
#define IOT_TELEMETRY_INTERVAL_MS 2000      // Gửi nhiệt độ lên Blynk mỗi 2 giây
#define IOT_STATE_CHECK_MS        250       // Kiểm tra thay đổi trạng thái (gửi ngay khi đổi)
#define IOT_EVENT_CONFIRM_MS      10000UL   // Trạng thái bất thường kéo dài >= 10s mới gửi thông báo
#define IOT_EVENT_REPEAT_MS       1800000UL // Nhắc lại thông báo mỗi 30 phút nếu vẫn bất thường
#define IOT_STATE_CLEAR_MS        5000UL    // Trạng thái mới phải giữ ổn định >= 5s mới coi là
                                            // HẾT bất thường (chớp về BÌNH THƯỜNG thoáng qua
                                            // không làm reset bộ đếm thời gian gửi thông báo)
#define IOT_SENSOR_TIMEOUT_MS     5000UL    // Không có frame mới > 5s => coi là lỗi cảm biến
#define IOT_NO_CHILD_CONFIRM_MS   300000UL  // "Không thấy trẻ" kéo dài >= 5 phút => gửi thông báo
                                            // (trẻ bị chăn trùm, rời giường, hoặc quá lạnh/phòng quá nóng)

// Đăng ký lệnh Serial (calib/raw/rfilter/thermal) vào console của Edgent.
// Đặt 0 nếu phiên bản thư viện Blynk của bạn không có edgentConsole.
#define USE_EDGENT_CONSOLE_COMMANDS 1

// --- Task xử lý nhiệt (FreeRTOS) ---
#define THERMAL_TASK_STACK        12288     // bytes
#define THERMAL_TASK_PRIORITY     1
#define THERMAL_TASK_CORE         1         // Core 1 (Wi-Fi chạy trên core 0)
#define MLX_INIT_RETRY_MS         5000      // Lần thử lại khởi tạo MLX90640 đầu tiên sau 5s
#define MLX_INIT_RETRY_MAX_MS     30000     // Giãn dần tới tối đa 30s/lần, thử lại VÔ HẠN
#define MLX_FAIL_THRESHOLD        10        // 10 lần đọc frame lỗi liên tiếp => báo lỗi cảm biến
#define MLX_REINIT_EVERY_FAILS    50        // Đang lỗi: cứ 50 lần đọc lỗi (~5s+) thì khởi tạo lại MLX

#endif // CONFIG_H
