/**
 * =============================================================================
 *  TASK THU NHẬN & XỬ LÝ ẢNH NHIỆT (FreeRTOS, core 1)
 *  Thermal acquisition / processing / TFT / LED / buzzer
 * =============================================================================
 *  Đây là toàn bộ pipeline của bản v1.0 (loop() cũ), được chuyển sang một task
 *  FreeRTOS riêng. Thuật toán đo, hiệu chỉnh, lọc, ngưỡng cảnh báo, vẽ TFT,
 *  LED và buzzer GIỮ NGUYÊN. Task này:
 *    - Là nơi duy nhất truy cập MLX90640 (I2C) và TFT (SPI)
 *    - Không phụ thuộc Wi-Fi/Blynk: vẫn chạy khi mất mạng, khi đang ở chế độ
 *      cấu hình Wi-Fi (Edgent chặn loop()), hay khi đang kết nối lại.
 *    - Sau mỗi frame, công bố kết quả qua publishSnapshot() cho phần IoT.
 *
 *  YÊU CẦU: include sau "BlynkEdgent.h" (dùng BlynkState để hiện trạng thái
 *  mạng trên TFT - chỉ ĐỌC, không điều khiển Edgent).
 * =============================================================================
 */

#ifndef THERMAL_TASK_H
#define THERMAL_TASK_H

#include <Wire.h>
#include <SPI.h>
#include <Adafruit_GFX.h>
#include <Adafruit_ST7735.h>
#include <Adafruit_MLX90640.h>
#include "esp_system.h"      // esp_reset_reason()

#include "config.h"
#include "thermal_processing.h"
#include "shared_state.h"
#include "buzzer.h"

// =============================================================================
// ĐỐI TƯỢNG & BIẾN TRẠNG THÁI (chỉ task nhiệt được dùng)
// =============================================================================

static Adafruit_ST7735   tft = Adafruit_ST7735(TFT_CS_PIN, TFT_DC_PIN, TFT_RST_PIN);
static Adafruit_MLX90640 mlx;

static float             mlxFrame[MLX_PIXELS];
static TemperatureFilter tempFilter;
static uint16_t          lineBuffer[THERMAL_DISPLAY_W];

static float currentMaxTemp       = 0;
static float currentAvgTemp       = 0;
static float filteredTemp         = 0;
static float ambientTemp          = 0;
static float calibratedTemp       = 0;
static float estimatedCoreTempVal = 0;

static int hotspotX = 0, hotspotY = 0;

static AlertLevel    currentAlert  = ALERT_NONE;
static unsigned long lastAlertTime = 0;
static bool          buzzerActive  = false;

static unsigned long lastFrameTime = 0;
static unsigned long frameCount    = 0;
static float         fps           = 0;

static TaskHandle_t  sThermalTaskHandle = nullptr;
static int           sLastNetLabelIdx   = -1;   // -1 => buộc vẽ lại nhãn mạng

static bool          childPresent       = false; // L8: có trẻ trong ROI hay không
static bool          sensorFaultShown   = false; // L7: đã vẽ thông báo lỗi cảm biến
static int           sLastBarMin        = INT32_MIN; // L10: nhãn thang màu đã vẽ
static int           sLastBarMax        = INT32_MIN;

// =============================================================================
// KHỞI TẠO (giữ nguyên bản gốc)
// =============================================================================

static void initTFT() {
    Serial.println(F("[TFT] Dang khoi tao man hinh..."));

    // Nếu màu sai, thử: INITR_GREENTAB, INITR_REDTAB, INITR_MINI160x80
    tft.initR(INITR_BLACKTAB);
    tft.setRotation(1);  // Xoay ngang: 160x128
    tft.fillScreen(ST77XX_BLACK);

    tft.setTextColor(ST77XX_WHITE);
    tft.setTextSize(1);
    tft.setCursor(10, 20);
    tft.println(F("CHILD THERMAL"));
    tft.setCursor(10, 35);
    tft.println(F("MONITOR v1.1 IoT"));
    tft.setCursor(10, 55);
    tft.setTextColor(ST77XX_YELLOW);
    tft.println(F("Dang khoi tao..."));

    Serial.println(F("[TFT] OK!"));
}

/**
 * Khởi tạo MLX90640.
 *  showScreen = true : lúc khởi động - vẽ màn hình đỏ báo lỗi nếu thất bại
 *  showScreen = false: khởi tạo lại khi đang chạy (L8) - không xóa màn hình,
 *                      và reset lại bus I2C (MLX có thể bị sụt áp/treo bus)
 */
static bool initMLX90640(bool showScreen = true) {
    Serial.println(F("[MLX] Dang khoi tao camera nhiet..."));

    if (!showScreen) Wire.end();   // Giải phóng bus I2C đang kẹt trước khi khởi tạo lại
    Wire.begin(MLX_SDA_PIN, MLX_SCL_PIN);
    Wire.setClock(MLX_I2C_FREQ);

    if (!mlx.begin(MLX_I2C_ADDR, &Wire)) {
        Serial.println(F("[MLX] LOI: Khong tim thay MLX90640!"));
        Serial.println(F("[MLX] Kiem tra ket noi:"));
        Serial.println(F("       SDA -> GPIO21"));
        Serial.println(F("       SCL -> GPIO22"));
        Serial.println(F("       VCC -> 3.3V (KHONG 5V!)"));
        Serial.println(F("       GND -> GND"));
        if (!showScreen) return false;

        tft.fillScreen(ST77XX_RED);
        tft.setTextColor(ST77XX_WHITE);
        tft.setTextSize(1);
        tft.setCursor(5, 40);
        tft.println(F("LOI: Khong tim"));
        tft.setCursor(5, 55);
        tft.println(F("thay MLX90640!"));
        tft.setCursor(5, 75);
        tft.println(F("Kiem tra day noi"));
        tft.setCursor(5, 95);
        tft.println(F("Dang thu lai..."));
        return false;
    }

    mlx.setMode(MLX90640_CHESS);
    mlx.setResolution(MLX90640_ADC_18BIT);
    mlx.setRefreshRate(MLX90640_4_HZ);

    Serial.println(F("[MLX] OK!"));
    Serial.println(F("[MLX] Mode: Chess | ADC: 18-bit | Rate: 4Hz"));
    return true;
}

static void initAlert() {
    // Buzzer đã được gắn vào LEDC trong buzzerInit() (gọi ở setup())
    pinMode(LED_ALERT_PIN, OUTPUT);
    digitalWrite(LED_ALERT_PIN, LOW);

    // Test buzzer CHỈ khi cấp nguồn (L9): khởi động lại do OTA / lệnh reboot /
    // watchdog... sẽ không kêu bíp làm trẻ thức giấc.
    if (esp_reset_reason() == ESP_RST_POWERON) {
        buzzerTone(1000, 100);
        vTaskDelay(pdMS_TO_TICKS(150));
        buzzerTone(2000, 100);
        vTaskDelay(pdMS_TO_TICKS(150));
    }
    buzzerOff();

    Serial.println(F("[ALERT] Buzzer & LED OK!"));
}

// =============================================================================
// HIỂN THỊ TFT
// =============================================================================

/**
 * L10: Nhãn min/max của thang màu phải khớp với dải nhiệt độ thực tế đang
 * dùng để tô ảnh (tự co giãn theo từng frame). Chỉ vẽ lại khi giá trị đổi.
 */
static void drawColorBarLabels(float tempMin, float tempMax) {
    int vMin = (int)lroundf(tempMin);
    int vMax = (int)lroundf(tempMax);
    if (vMin == sLastBarMin && vMax == sLastBarMax) return;
    sLastBarMin = vMin;
    sLastBarMax = vMax;

    const int labelX = THERMAL_DISPLAY_W + 14;   // bên phải color bar
    char buf[8];
    tft.setTextSize(1);
    tft.setTextColor(ST77XX_WHITE, ST77XX_BLACK);

    snprintf(buf, sizeof(buf), "%2d", constrain(vMax, -9, 99));
    tft.setCursor(labelX, THERMAL_DISPLAY_Y + 2);
    tft.print(buf);

    snprintf(buf, sizeof(buf), "%2d", constrain(vMin, -9, 99));
    tft.setCursor(labelX, THERMAL_DISPLAY_Y + THERMAL_DISPLAY_H - 10);
    tft.print(buf);
}

static void drawThermalImage() {
    float tempMin = findGlobalMinTemp(mlxFrame);
    float tempMax = findGlobalMaxTemp(mlxFrame);

    if (tempMax - tempMin < 2.0f) {
        float center = (tempMax + tempMin) / 2.0f;
        tempMin = center - 1.0f;
        tempMax = center + 1.0f;
    }
    drawColorBarLabels(tempMin, tempMax);

    for (int mlxY = 0; mlxY < MLX_HEIGHT; mlxY++) {
        for (int mlxX = 0; mlxX < MLX_WIDTH; mlxX++) {
            int idx = mlxY * MLX_WIDTH + mlxX;
            uint8_t  colorIdx = tempToColorIndex(mlxFrame[idx], tempMin, tempMax);
            uint16_t color    = getIronbowColor(colorIdx);

            for (int sx = 0; sx < THERMAL_SCALE_X; sx++) {
                int bufX = mlxX * THERMAL_SCALE_X + sx;
                if (bufX < THERMAL_DISPLAY_W) {
                    lineBuffer[bufX] = color;
                }
            }
        }

        int displayY = THERMAL_DISPLAY_Y + mlxY * THERMAL_SCALE_Y;
        for (int sy = 0; sy < THERMAL_SCALE_Y; sy++) {
            if (displayY + sy < TFT_HEIGHT) {
                tft.drawRGBBitmap(THERMAL_DISPLAY_X, displayY + sy,
                                  lineBuffer, THERMAL_DISPLAY_W, 1);
            }
        }
    }

    // Khung ROI
    int roiDispX = THERMAL_DISPLAY_X + ROI_X_START * THERMAL_SCALE_X;
    int roiDispY = THERMAL_DISPLAY_Y + ROI_Y_START * THERMAL_SCALE_Y;
    int roiDispW = (ROI_X_END - ROI_X_START + 1) * THERMAL_SCALE_X;
    int roiDispH = (ROI_Y_END - ROI_Y_START + 1) * THERMAL_SCALE_Y;
    tft.drawRect(roiDispX, roiDispY, roiDispW, roiDispH, ST77XX_GREEN);

    // Dấu + tại hotspot
    int hsDispX = THERMAL_DISPLAY_X + hotspotX * THERMAL_SCALE_X + THERMAL_SCALE_X / 2;
    int hsDispY = THERMAL_DISPLAY_Y + hotspotY * THERMAL_SCALE_Y + THERMAL_SCALE_Y / 2;
    tft.drawLine(hsDispX - 3, hsDispY, hsDispX + 3, hsDispY, ST77XX_WHITE);
    tft.drawLine(hsDispX, hsDispY - 3, hsDispX, hsDispY + 3, ST77XX_WHITE);
}

static void drawColorBar() {
    int barX = THERMAL_DISPLAY_W + 2;
    int barY = THERMAL_DISPLAY_Y;
    int barW = 10;
    int barH = THERMAL_DISPLAY_H;

    for (int y = 0; y < barH; y++) {
        uint8_t  colorIdx = 255 - (y * 255 / barH);
        uint16_t color    = getIronbowColor(colorIdx);
        tft.drawFastHLine(barX, barY + y, barW, color);
    }

    // Nhãn min/max được vẽ theo từng frame trong drawColorBarLabels()
    sLastBarMin = sLastBarMax = INT32_MIN;
}

static void drawInfoBar() {
    char buf[20];

    tft.fillRect(0, INFO_AREA_Y, TFT_WIDTH, INFO_AREA_H, ST77XX_BLACK);
    tft.setTextSize(1);

    // Dòng 1: Nhiệt độ da
    tft.setCursor(2, INFO_AREA_Y + 2);
    tft.setTextColor(ST77XX_CYAN, ST77XX_BLACK);
    tft.print(F("Da:"));
    // Không có trẻ => không hiển thị nhiệt nền như thể là nhiệt độ da/lõi
    if (childPresent) dtostrf(calibratedTemp, 4, 1, buf);
    else              strcpy(buf, "--.-");
    tft.print(buf);
    tft.print(F("C"));

    // Nhiệt độ lõi ước lượng
    tft.setCursor(70, INFO_AREA_Y + 2);
    tft.setTextColor(ST77XX_YELLOW, ST77XX_BLACK);
    tft.print(F("Loi:"));
    if (childPresent) dtostrf(estimatedCoreTempVal, 4, 1, buf);
    else              strcpy(buf, "--.-");
    tft.print(buf);
    tft.print(F("C"));

    // FPS
    tft.setCursor(145, INFO_AREA_Y + 2);
    tft.setTextColor(ST77XX_WHITE, ST77XX_BLACK);
    dtostrf(fps, 2, 0, buf);
    tft.print(buf);

    // Dòng 2: Trạng thái cảnh báo
    tft.setCursor(2, INFO_AREA_Y + 14);
    if (!childPresent) {
        tft.setTextColor(ST77XX_ORANGE, ST77XX_BLACK);
        tft.print(F("KHONG THAY TRE"));
    } else {
        tft.setTextColor(getAlertColor(currentAlert), ST77XX_BLACK);
        tft.print(getAlertName(currentAlert));
    }

    // Nhiệt độ phòng
    tft.setCursor(95, INFO_AREA_Y + 14);
    tft.setTextColor(ST77XX_WHITE, ST77XX_BLACK);
    tft.print(F("Ph:"));
    dtostrf(ambientTemp, 4, 1, buf);
    tft.print(buf);
    tft.print(F("C"));
}

/**
 * MỚI: Nhãn trạng thái mạng (3 ký tự) ở khoảng trống bên phải color bar
 *   CFG = đang chờ cấu hình Wi-Fi | ... = đang kết nối | ON = đã lên Blynk
 *   OTA = đang cập nhật firmware  | RST = đang xóa cấu hình | ERR = lỗi
 * Chỉ ĐỌC BlynkState, vẽ lại khi trạng thái thay đổi.
 */
static void drawNetStatus() {
    static const char*    labels[] = { "OFF", "CFG", "...", "ON ", "OTA", "RST", "ERR" };
    static const uint16_t colors[] = { 0x7BEF, ST77XX_YELLOW, ST77XX_CYAN, ST77XX_GREEN,
                                       ST77XX_MAGENTA, ST77XX_RED, ST77XX_RED };
    int idx;
    switch (BlynkState::get()) {
        case MODE_WAIT_CONFIG:
        case MODE_CONFIGURING:      idx = 1; break;
        case MODE_CONNECTING_NET:
        case MODE_CONNECTING_CLOUD: idx = 2; break;
        case MODE_RUNNING:          idx = 3; break;
        case MODE_OTA_UPGRADE:      idx = 4; break;
        case MODE_RESET_CONFIG:     idx = 5; break;
        case MODE_ERROR:            idx = 6; break;
        default:                    idx = 0; break;
    }
    if (idx == sLastNetLabelIdx) return;
    sLastNetLabelIdx = idx;

    tft.setTextSize(1);
    tft.setTextColor(colors[idx], ST77XX_BLACK);
    tft.setCursor(THERMAL_DISPLAY_W + 14, 44);
    tft.print(labels[idx]);
}

// =============================================================================
// CẢNH BÁO LED + BUZZER (logic giữ nguyên, chỉ thay tone() bằng buzzerTone())
// =============================================================================

static void processAlert(AlertLevel level) {
    unsigned long now = millis();

    if (level == ALERT_NONE) {
        buzzerOff();
        digitalWrite(LED_ALERT_PIN, LOW);
        buzzerActive = false;
        return;
    }

    if (level >= ALERT_WARNING) {
        digitalWrite(LED_ALERT_PIN, (now / 500) % 2 ? HIGH : LOW);
    }

    if (now - lastAlertTime >= ALERT_COOLDOWN_MS || level >= ALERT_DANGER) {
        switch (level) {
            case ALERT_COLD:
                if (!buzzerActive) {
                    buzzerTone(1000, 200);
                    buzzerActive  = true;
                    lastAlertTime = now;
                }
                break;

            case ALERT_WARNING:
                if (!buzzerActive) {
                    buzzerTone(ALERT_BUZZER_FREQ, ALERT_BUZZER_DURATION);
                    buzzerActive  = true;
                    lastAlertTime = now;
                }
                break;

            case ALERT_DANGER:
                buzzerTone(2500, 300);
                buzzerActive  = true;
                lastAlertTime = now;
                break;

            case ALERT_CRITICAL:
                buzzerTone(3000);
                buzzerActive  = true;
                lastAlertTime = now;   // tránh kẹt tiếng kêu liên tục khi hạ mức
                break;

            default:
                break;
        }
    } else {
        if (buzzerActive && (now - lastAlertTime > ALERT_BUZZER_DURATION)) {
            buzzerOff();
            buzzerActive = false;
        }
    }
}

// =============================================================================
// SERIAL DEBUG & CHUẨN ĐỘ
// =============================================================================

static void printSerialData() {
    static unsigned long lastPrint = 0;
    if (millis() - lastPrint < 1000) return;
    lastPrint = millis();

    Serial.println(F("========================================"));
    Serial.print(F("  T_raw (max ROI):    ")); Serial.print(currentMaxTemp, 2);       Serial.println(F(" C"));
    Serial.print(F("  T_avg (ROI):        ")); Serial.print(currentAvgTemp, 2);       Serial.println(F(" C"));
    Serial.print(F("  T_filtered:         ")); Serial.print(filteredTemp, 2);         Serial.println(F(" C"));
    Serial.print(F("  T_calibrated:       ")); Serial.print(calibratedTemp, 2);       Serial.println(F(" C"));
    Serial.print(F("  T_core (est):       ")); Serial.print(estimatedCoreTempVal, 2); Serial.println(F(" C"));
    Serial.print(F("  T_ambient:          ")); Serial.print(ambientTemp, 2);          Serial.println(F(" C"));
    Serial.print(F("  Hotspot:            (")); Serial.print(hotspotX); Serial.print(F(", ")); Serial.print(hotspotY); Serial.println(F(")"));
    Serial.print(F("  Alert:              ")); Serial.println(getAlertName(currentAlert));
    Serial.print(F("  FPS:                ")); Serial.println(fps, 1);
    Serial.println(F("========================================"));
}

static void printCalibrationGuide() {
    Serial.println();
    Serial.println(F("=========================================================="));
    Serial.println(F("  HUONG DAN CHUAN DO (CALIBRATION GUIDE)                  "));
    Serial.println(F("=========================================================="));
    Serial.println();
    Serial.println(F("  BUOC 1: CHUAN DO EMISSIVITY"));
    Serial.println(F("  - Dat nhiet ke tiep xuc len tran tre em"));
    Serial.println(F("  - Doc nhiet do T_ref tu nhiet ke"));
    Serial.println(F("  - Doc nhiet do T_measured tu he thong"));
    Serial.println(F("  - Tinh: epsilon = (T_measured/T_ref)^4"));
    Serial.println(F("  - Cap nhat EMISSIVITY_SKIN trong config.h"));
    Serial.println();
    Serial.println(F("  BUOC 2: CHUAN DO KHOANG CACH"));
    Serial.println(F("  - Do nhiet do o 60, 70, 80, 90, 100cm"));
    Serial.println(F("  - So sanh voi nhiet ke tiep xuc"));
    Serial.println(F("  - Fit tuyen tinh: delta = a + b*distance"));
    Serial.println(F("  - Cap nhat DISTANCE_OFFSET va DISTANCE_COEFF"));
    Serial.println();
    Serial.println(F("  BUOC 3: CHUAN DO NHIET DO MOI TRUONG"));
    Serial.println(F("  - Do trong phong 20C, 25C, 30C"));
    Serial.println(F("  - Cap nhat AMBIENT_COEFF"));
    Serial.println();
    Serial.println(F("  BUOC 4: CHUAN DO T_SURFACE -> T_CORE"));
    Serial.println(F("  - Do nhiet do be mat (he thong) va nhiet do"));
    Serial.println(F("    ngo tai (nhiet ke y te) dong thoi"));
    Serial.println(F("  - Tinh SURFACE_TO_CORE_OFFSET trung binh"));
    Serial.println();
    Serial.println(F("  Lenh (go roi Enter): calib | raw | rfilter | thermal | help"));
    Serial.println(F("=========================================================="));
    Serial.println();
}

static void printRawFrame() {
    Serial.println(F("--- RAW THERMAL FRAME 32x24 ---"));
    for (int y = 0; y < MLX_HEIGHT; y++) {
        for (int x = 0; x < MLX_WIDTH; x++) {
            Serial.print(mlxFrame[y * MLX_WIDTH + x], 1);
            if (x < MLX_WIDTH - 1) Serial.print(F(","));
        }
        Serial.println();
    }
    Serial.println(F("--- END FRAME ---"));
}

// =============================================================================
// THÂN TASK
// =============================================================================

static void thermalTask(void* pvParameters) {
    (void)pvParameters;
    ThermalSnapshot snap = {};

    // ---- 1. TFT ----
    initTFT();
    vTaskDelay(pdMS_TO_TICKS(500));

    // ---- 2. MLX90640: thử lại VÔ HẠN, giãn dần 5s -> 30s (L8) ----
    // Cắm lại dây cảm biến là hệ thống tự chạy tiếp, không cần reset ESP32.
    uint32_t retryDelayMs = MLX_INIT_RETRY_MS;
    while (!initMLX90640(true)) {
        Serial.print(F("[MLX] Thu lai sau ")); Serial.print(retryDelayMs / 1000); Serial.println(F("s"));

        // Chia nhỏ thời gian chờ để vẫn công bố snapshot mỗi giây
        // (IoT không coi là "task treo", app luôn hiện LỖI CẢM BIẾN)
        for (uint32_t waited = 0; waited < retryDelayMs; waited += 1000) {
            snap.sensorOk    = false;
            snap.timestampMs = millis();
            publishSnapshot(snap);
            vTaskDelay(pdMS_TO_TICKS(1000));
        }
        retryDelayMs = (retryDelayMs * 2 > MLX_INIT_RETRY_MAX_MS) ? MLX_INIT_RETRY_MAX_MS : retryDelayMs * 2;
    }
    vTaskDelay(pdMS_TO_TICKS(500));

    // ---- 3. LED + buzzer ----
    initAlert();

    // ---- 4. Màn hình chính ----
    tft.fillScreen(ST77XX_BLACK);
    drawColorBar();
    sLastNetLabelIdx = -1;
    drawNetStatus();

    printCalibrationGuide();
    Serial.println(F("[SYSTEM] San sang! Bat dau giam sat..."));

    snap.sensorOk = true;
    lastFrameTime = millis();
    uint32_t consecutiveFail = 0;

    for (;;) {
        unsigned long loopStart = millis();

        // ---- BƯỚC 1: ĐỌC FRAME ----
        if (mlx.getFrame(mlxFrame) != 0) {
            Serial.println(F("[MLX] Loi doc frame!"));
            consecutiveFail++;
            if (consecutiveFail >= MLX_FAIL_THRESHOLD) {
                snap.sensorOk    = false;
                snap.timestampMs = millis();
                publishSnapshot(snap);

                // L7: tắt buzzer/LED (tránh kẹt tiếng kêu liên tục từ mức
                // CRITICAL) và báo lỗi rõ ràng trên TFT thay vì giữ frame cũ.
                if (!sensorFaultShown) {
                    sensorFaultShown = true;
                    buzzerOff();
                    buzzerActive = false;
                    digitalWrite(LED_ALERT_PIN, LOW);

                    tft.fillRect(0, INFO_AREA_Y, TFT_WIDTH, INFO_AREA_H, ST77XX_BLACK);
                    tft.setTextSize(1);
                    tft.setTextColor(ST77XX_RED, ST77XX_BLACK);
                    tft.setCursor(2, INFO_AREA_Y + 2);
                    tft.print(F("LOI CAM BIEN NHIET!"));
                    tft.setCursor(2, INFO_AREA_Y + 14);
                    tft.print(F("Kiem tra MLX90640"));
                }

                // L8: MLX có thể đã bị reset (sụt áp) / bus I2C kẹt => đọc lỗi mãi.
                // Định kỳ khởi tạo lại; thành công thì frame kế tiếp tự hồi phục.
                if (consecutiveFail % MLX_REINIT_EVERY_FAILS == 0) {
                    Serial.println(F("[MLX] Khoi tao lai cam bien..."));
                    if (initMLX90640(false)) {
                        Serial.println(F("[MLX] Khoi tao lai thanh cong"));
                    }
                }
            }
            drawNetStatus();
            vTaskDelay(pdMS_TO_TICKS(100));
            continue;
        }
        consecutiveFail = 0;
        if (sensorFaultShown) {
            sensorFaultShown = false;
            Serial.println(F("[MLX] Cam bien hoat dong tro lai"));
        }

        ambientTemp = findGlobalMinTemp(mlxFrame);

        // ---- BƯỚC 2: ROI ----
        findROIMaxTemp(mlxFrame, &currentMaxTemp, &hotspotX, &hotspotY);
        currentAvgTemp = calcROIAvgTemp(mlxFrame);

        // ---- L8: PHÁT HIỆN CÓ TRẺ (có trễ để không nhấp nháy) ----
        bool  wasPresent = childPresent;
        float contrast   = currentMaxTemp - ambientTemp;
        // Phòng nóng: nền gần bằng nhiệt độ da => hạ yêu cầu độ chênh
        bool  hotRoom    = (ambientTemp >= PRESENCE_HOT_AMBIENT);
        float onDelta    = hotRoom ? PRESENCE_HOT_ON_DELTA  : PRESENCE_ON_DELTA;
        float offDelta   = hotRoom ? PRESENCE_HOT_OFF_DELTA : PRESENCE_OFF_DELTA;
        if (childPresent) childPresent = (contrast >= offDelta && currentMaxTemp >= PRESENCE_OFF_TEMP);
        else              childPresent = (contrast >= onDelta  && currentMaxTemp >= PRESENCE_ON_TEMP);
        if (childPresent && !wasPresent) {
            // Trẻ vừa xuất hiện lại: xóa các mẫu nhiệt nền cũ trong bộ lọc,
            // tránh vài frame đầu bị kéo thấp => báo nhầm "quá lạnh".
            tempFilter.reset();
        }
        if (childPresent != wasPresent) {
            Serial.println(childPresent ? F("[ROI] Phat hien tre")
                                        : F("[ROI] Khong thay tre trong vung ROI"));
        }

        // ---- BƯỚC 3: LỌC ----
        filteredTemp = tempFilter.addSample(currentMaxTemp);

        // ---- BƯỚC 4: HIỆU CHỈNH ----
        calibratedTemp = calibrateTemperature(filteredTemp, ambientTemp, DEFAULT_DISTANCE_CM);

        // ---- BƯỚC 5: NHIỆT ĐỘ LÕI ----
        estimatedCoreTempVal = estimateCoreTemp(calibratedTemp, ambientTemp);

        // ---- BƯỚC 6: MỨC CẢNH BÁO ----
        // Không có trẻ => không cảnh báo (tránh báo "quá lạnh" do nhiệt nền)
        // Có vùng trễ (ALERT_HYSTERESIS) để không nhảy mức liên tục quanh ngưỡng
        currentAlert = childPresent ? getAlertLevelHyst(calibratedTemp, currentAlert) : ALERT_NONE;

        // ---- MỚI: CÔNG BỐ KẾT QUẢ CHO BLYNK (cùng giá trị với TFT/buzzer) ----
        snap.valid        = true;
        snap.sensorOk     = true;
        snap.childPresent = childPresent;
        snap.rawMaxTemp   = currentMaxTemp;
        snap.avgTemp      = currentAvgTemp;
        snap.filteredTemp = filteredTemp;
        snap.skinTemp     = calibratedTemp;
        snap.coreTemp     = estimatedCoreTempVal;
        snap.ambientTemp  = ambientTemp;
        snap.fps          = fps;
        snap.hotspotX     = hotspotX;
        snap.hotspotY     = hotspotY;
        snap.alert        = currentAlert;
        snap.frameId++;
        snap.timestampMs  = millis();
        publishSnapshot(snap);

        // ---- BƯỚC 7: HIỂN THỊ ----
        drawThermalImage();
        drawInfoBar();
        drawNetStatus();

        // ---- BƯỚC 8: CẢNH BÁO TẠI CHỖ ----
        processAlert(currentAlert);

        // ---- BƯỚC 9: SERIAL ----
        printSerialData();
        if (gRequestRawDump) {
            gRequestRawDump = false;
            printRawFrame();
        }
        if (gRequestFilterReset) {
            gRequestFilterReset = false;
            tempFilter.reset();
            Serial.println(F("[FILTER] Da reset bo loc nhiet do"));
        }

        // ---- FPS ----
        frameCount++;
        unsigned long elapsed = millis() - lastFrameTime;
        if (elapsed >= 1000) {
            fps = (float)frameCount * 1000.0f / (float)elapsed;
            frameCount    = 0;
            lastFrameTime = millis();
        }

        // ---- Nhường CPU ----
        unsigned long loopTime = millis() - loopStart;
        if (loopTime < MAIN_LOOP_DELAY_MS) {
            vTaskDelay(pdMS_TO_TICKS(MAIN_LOOP_DELAY_MS - loopTime));
        } else {
            vTaskDelay(1);
        }
    }
}

/** Khởi động task nhiệt - gọi trong setup() */
inline void startThermalTask() {
    xTaskCreatePinnedToCore(thermalTask, "thermal", THERMAL_TASK_STACK, nullptr,
                            THERMAL_TASK_PRIORITY, &sThermalTaskHandle, THERMAL_TASK_CORE);
}

#endif // THERMAL_TASK_H
