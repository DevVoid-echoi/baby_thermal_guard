/**
 * =============================================================================
 *  TÍCH HỢP BLYNK IoT - đồng bộ nhiệt độ & trạng thái lên điện thoại
 * =============================================================================
 *  - Chạy trong loop() (cùng ngữ cảnh với BlynkEdgent.run()).
 *  - Chỉ ĐỌC ThermalSnapshot do task nhiệt công bố, không tự tính lại
 *    => trạng thái trên app luôn khớp TFT / LED / buzzer.
 *  - Trạng thái (V3/V4/V5) gửi NGAY khi thay đổi; nhiệt độ gửi mỗi 2 giây.
 *  - Khi vừa kết nối (hoặc kết nối lại) gửi đồng bộ toàn bộ.
 *  - Thông báo đẩy (Blynk Event) chỉ gửi khi trạng thái bất thường kéo dài
 *    >= IOT_EVENT_CONFIRM_MS để tránh spam khi nhiệt độ dao động quanh ngưỡng,
 *    và nhắc lại sau IOT_EVENT_REPEAT_MS nếu vẫn bất thường.
 *
 *  YÊU CẦU: include sau "BlynkEdgent.h".
 * =============================================================================
 */

#ifndef BLYNK_IOT_H
#define BLYNK_IOT_H

#include "config.h"
#include "shared_state.h"

static BlynkTimer iotTimer;

static bool       sIotWasConnected = false;
static bool       sIotNeedFullSync = true;
static bool       sIotHasSent      = false;
static IotState   sIotSentState    = IOT_STATE_NORMAL;
static AlertLevel sIotSentAlert    = ALERT_NONE;

static bool       sIotTracking     = false;
static IotState   sIotTrackState   = IOT_STATE_NORMAL;
static uint32_t   sIotTrackSince   = 0;
static bool       sIotEventSent    = false;
static uint32_t   sIotLastEventMs  = 0;
static AlertLevel sIotEventAlert   = ALERT_NONE;   // Mức cảnh báo của lần thông báo gần nhất
static IotState   sIotCandState    = IOT_STATE_NORMAL; // Trạng thái tức thời gần nhất
static uint32_t   sIotCandSince    = 0;                // ... bắt đầu từ lúc nào

static inline float round1(float v) { return roundf(v * 10.0f) / 10.0f; }

/** Trạng thái IoT suy ra từ snapshot (thêm phát hiện task nhiệt bị treo) */
static IotState iotComputeState(const ThermalSnapshot& s, uint32_t now) {
    if (!s.sensorOk) return IOT_STATE_SENSOR_ERROR;
    // So sánh có dấu: nếu snapshot mới hơn 'now' (task nhiệt vừa chen vào)
    // thì hiệu số âm, không bị tràn uint32_t thành số rất lớn (lỗi L5).
    if (s.valid && (int32_t)(now - s.timestampMs) > (int32_t)IOT_SENSOR_TIMEOUT_MS)
        return IOT_STATE_SENSOR_ERROR;
    if (s.valid && !s.childPresent) return IOT_STATE_NO_CHILD;
    return alertToIotState(s.alert);
}

static void iotSendTelemetry(const ThermalSnapshot& s) {
    if (!s.valid || !s.sensorOk) return;
    // Không gửi số liệu cũ khi task nhiệt bị treo
    if ((int32_t)(millis() - s.timestampMs) > (int32_t)IOT_SENSOR_TIMEOUT_MS) return;
    Blynk.virtualWrite(VPIN_AMBIENT_TEMP, round1(s.ambientTemp));
    // Không có trẻ trong ROI => giá trị "da/lõi" chỉ là nhiệt chăn/gối/nền,
    // không gửi để tránh làm bẩn biểu đồ lịch sử trên app.
    if (!s.childPresent) return;
    Blynk.virtualWrite(VPIN_SKIN_TEMP,    round1(s.skinTemp));
    Blynk.virtualWrite(VPIN_CORE_TEMP,    round1(s.coreTemp));
}

static void iotSendState(IotState st, const ThermalSnapshot& s) {
    char text[64];
    if (st == IOT_STATE_HOT) {
        snprintf(text, sizeof(text), "%s (%s)", iotStateName(st), alertDetailVi(s.alert));
    } else {
        snprintf(text, sizeof(text), "%s", iotStateName(st));
    }
    Blynk.virtualWrite(VPIN_STATE, (int)st);
    Blynk.virtualWrite(VPIN_STATUS_TEXT, text);
    Blynk.setProperty(VPIN_STATUS_TEXT, "color", iotStateColor(st));
    Blynk.virtualWrite(VPIN_ALERT_LEVEL, (int)s.alert);
}

static void iotLogEvent(IotState st, const ThermalSnapshot& s) {
    char msg[128];
    switch (st) {
        case IOT_STATE_COLD:
            snprintf(msg, sizeof(msg), "Nhiệt độ da %.1f°C - quá lạnh (ngưỡng < %.1f°C)",
                     s.skinTemp, TEMP_COLD_WARNING);
            Blynk.logEvent(EVENT_CODE_COLD, msg);
            break;
        case IOT_STATE_HOT:
            snprintf(msg, sizeof(msg), "Nhiệt độ da %.1f°C - %s (lõi ước lượng %.1f°C)",
                     s.skinTemp, alertDetailVi(s.alert), s.coreTemp);
            Blynk.logEvent(EVENT_CODE_HOT, msg);
            break;
        case IOT_STATE_SENSOR_ERROR:
            snprintf(msg, sizeof(msg), "Không đọc được camera nhiệt MLX90640");
            Blynk.logEvent(EVENT_CODE_SENSOR, msg);
            break;
        case IOT_STATE_NO_CHILD:
            snprintf(msg, sizeof(msg), "Không thấy trẻ trong vùng camera hơn %lu phút - hãy kiểm tra trẻ",
                     (unsigned long)(IOT_NO_CHILD_CONFIRM_MS / 60000UL));
            Blynk.logEvent(EVENT_CODE_NO_CHILD, msg);
            break;
        default:
            return;
    }
    Serial.print(F("[BLYNK] Event: "));
    Serial.println(msg);
}

/** Chạy mỗi IOT_STATE_CHECK_MS: đồng bộ trạng thái + gửi thông báo */
static void iotStateTick() {
    ThermalSnapshot s = readSnapshot();
    uint32_t now = millis();                       // Lấy SAU khi đọc snapshot (L5)
    if (s.timestampMs == 0) return;                // Task nhiệt chưa công bố gì (L6)

    IotState st = iotComputeState(s, now);

    // Theo dõi thời gian giữ trạng thái (kể cả khi offline)
    // - Trạng thái tức thời (candidate) và thời điểm nó bắt đầu
    if (st != sIotCandState) {
        sIotCandState = st;
        sIotCandSince = now;
    }
    // - Bộ theo dõi (track) dùng để quyết định gửi thông báo:
    //   * Đang BÌNH THƯỜNG -> sang bất thường: chuyển NGAY (không trễ cảnh báo)
    //   * Đang bất thường -> trạng thái khác: chỉ chuyển khi trạng thái mới giữ
    //     ổn định >= IOT_STATE_CLEAR_MS. Nhờ vậy nhiệt độ dao động quanh ngưỡng
    //     (NÓNG <-> BÌNH THƯỜNG vài giây một lần) không reset bộ đếm 10s,
    //     thông báo vẫn được gửi.
    bool switchTrack = false;
    uint32_t newSince = now;
    if (!sIotTracking) {
        switchTrack = true;
    } else if (st != sIotTrackState) {
        if (sIotTrackState == IOT_STATE_NORMAL) {
            switchTrack = true;
        } else if ((now - sIotCandSince) >= IOT_STATE_CLEAR_MS) {
            switchTrack = true;
            newSince    = sIotCandSince;   // tính thời gian từ lúc trạng thái mới bắt đầu
        }
    }
    if (switchTrack) {
        sIotTracking   = true;
        sIotTrackState = st;
        sIotTrackSince = newSince;
        sIotEventSent  = false;
        sIotEventAlert = ALERT_NONE;
    }

    bool connected = Blynk.connected();
    if (connected && !sIotWasConnected) {
        sIotNeedFullSync = true;
        Serial.println(F("[BLYNK] Da ket noi - dong bo du lieu"));
    }
    sIotWasConnected = connected;
    if (!connected) return;

    // 1) Đồng bộ trạng thái ngay khi đổi
    if (sIotNeedFullSync || !sIotHasSent || st != sIotSentState || s.alert != sIotSentAlert) {
        iotSendState(st, s);
        if (sIotNeedFullSync) iotSendTelemetry(s);
        sIotSentState    = st;
        sIotSentAlert    = s.alert;
        sIotHasSent      = true;
        sIotNeedFullSync = false;
    }

    // 2) Thông báo đẩy khi bất thường kéo dài
    //    KHÔNG_THẤY_TRẺ cũng gửi (trẻ có thể bị chăn trùm, rời giường, quá lạnh
    //    hoặc phòng quá nóng nên không còn phân biệt được với nền) nhưng chờ lâu
    //    hơn (IOT_NO_CHILD_CONFIRM_MS) để không báo mỗi khi bế trẻ ra ngoài chốc lát.
    //    Chỉ gửi khi trạng thái tức thời TRÙNG bộ theo dõi (không gửi đúng lúc
    //    đang chớp về BÌNH THƯỜNG, tránh nội dung thông báo sai lệch).
    uint32_t confirmMs = (sIotTrackState == IOT_STATE_NO_CHILD) ? IOT_NO_CHILD_CONFIRM_MS : IOT_EVENT_CONFIRM_MS;
    if (sIotTrackState != IOT_STATE_NORMAL && st == sIotTrackState &&
        (now - sIotTrackSince) >= confirmMs) {
        // Sốt nặng lên (SỐT NHẸ -> SỐT CAO -> NGUY HIỂM) cùng là IOT_STATE_HOT
        // nên không reset bộ theo dõi; phải gửi thông báo mới ngay khi mức tăng.
        bool escalated = sIotEventSent && (s.alert > sIotEventAlert);
        if (!sIotEventSent || escalated || (now - sIotLastEventMs) >= IOT_EVENT_REPEAT_MS) {
            iotLogEvent(st, s);
            sIotEventSent   = true;
            sIotLastEventMs = now;
            sIotEventAlert  = s.alert;
        }
    }
}

/** Chạy mỗi IOT_TELEMETRY_INTERVAL_MS: gửi nhiệt độ */
static void iotTelemetryTick() {
    if (!Blynk.connected()) return;
    iotSendTelemetry(readSnapshot());
}

#if USE_EDGENT_CONSOLE_COMMANDS
static void iotRegisterConsoleCommands() {
    edgentConsole.addCommand("calib",   []() { printCalibrationGuide(); });
    edgentConsole.addCommand("raw",     []() { gRequestRawDump = true; });
    edgentConsole.addCommand("rfilter", []() { gRequestFilterReset = true; });
    edgentConsole.addCommand("thermal", []() {
        ThermalSnapshot s = readSnapshot();
        IotState st = iotComputeState(s, millis());
        Serial.print(F("Skin: "));    Serial.print(s.skinTemp, 2);
        Serial.print(F(" | Core: ")); Serial.print(s.coreTemp, 2);
        Serial.print(F(" | Amb: "));  Serial.print(s.ambientTemp, 2);
        Serial.print(F(" | Alert: ")); Serial.print(getAlertName(s.alert));
        Serial.print(F(" | IoT state: ")); Serial.print((int)st);
        Serial.print(F(" | Blynk: ")); Serial.println(Blynk.connected() ? F("ONLINE") : F("OFFLINE"));
    });
}
#endif

/** Gọi 1 lần trong setup(), sau BlynkEdgent.begin() */
inline void iotSetup() {
    iotTimer.setInterval(IOT_STATE_CHECK_MS,        iotStateTick);
    iotTimer.setInterval(IOT_TELEMETRY_INTERVAL_MS, iotTelemetryTick);
#if USE_EDGENT_CONSOLE_COMMANDS
    iotRegisterConsoleCommands();
#endif
}

#endif // BLYNK_IOT_H
