/**
 * =============================================================================
 *  DRIVER BUZZER (LEDC kênh riêng + hẹn giờ tắt bằng esp_timer)
 * =============================================================================
 *  Thay thế tone()/noTone() của bản gốc, giữ nguyên hành vi:
 *    buzzerTone(freq, ms)  ~ tone(pin, freq, ms)   (tự tắt sau ms)
 *    buzzerTone(freq)      ~ tone(pin, freq)       (kêu liên tục)
 *    buzzerOff()           ~ noTone(pin)
 *  Lý do: tránh tranh chấp timer LEDC với LED trạng thái PWM của Blynk.Edgent.
 *  Hỗ trợ cả ESP32 Arduino core 2.x và 3.x.
 * =============================================================================
 */

#ifndef BUZZER_H
#define BUZZER_H

#include <Arduino.h>
#include "esp_timer.h"
#include "config.h"

#if defined(ESP_ARDUINO_VERSION_MAJOR) && (ESP_ARDUINO_VERSION_MAJOR >= 3)
  #define BUZZER_CORE_V3 1
#else
  #define BUZZER_CORE_V3 0
#endif

static esp_timer_handle_t sBuzzerStopTimer = nullptr;

static void buzzerHwWrite(uint32_t freq) {
#if BUZZER_CORE_V3
    ledcWriteTone(BUZZER_PIN, freq);
#else
    ledcWriteTone(BUZZER_LEDC_CHANNEL, freq);
#endif
}

static void buzzerStopCallback(void* arg) {
    (void)arg;
    buzzerHwWrite(0);
}

/** Khởi tạo buzzer - gọi 1 lần trong setup() */
inline void buzzerInit() {
#if BUZZER_CORE_V3
    ledcAttachChannel(BUZZER_PIN, ALERT_BUZZER_FREQ, BUZZER_LEDC_RES_BITS, BUZZER_LEDC_CHANNEL);
#else
    ledcSetup(BUZZER_LEDC_CHANNEL, ALERT_BUZZER_FREQ, BUZZER_LEDC_RES_BITS);
    ledcAttachPin(BUZZER_PIN, BUZZER_LEDC_CHANNEL);
#endif
    buzzerHwWrite(0);

    esp_timer_create_args_t args = {};
    args.callback = &buzzerStopCallback;
    args.arg      = nullptr;
    args.name     = "buzzer_stop";
    esp_timer_create(&args, &sBuzzerStopTimer);
}

/** Phát âm tần số freq. durationMs = 0 => kêu liên tục đến khi buzzerOff() */
inline void buzzerTone(uint32_t freq, uint32_t durationMs = 0) {
    if (sBuzzerStopTimer) esp_timer_stop(sBuzzerStopTimer);  // hủy hẹn giờ cũ (nếu có)
    buzzerHwWrite(freq);
    if (durationMs > 0 && sBuzzerStopTimer) {
        esp_timer_start_once(sBuzzerStopTimer, (uint64_t)durationMs * 1000ULL);
    }
}

/** Tắt buzzer */
inline void buzzerOff() {
    if (sBuzzerStopTimer) esp_timer_stop(sBuzzerStopTimer);
    buzzerHwWrite(0);
}

#endif // BUZZER_H
