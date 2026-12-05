/**
 * =============================================================================
 *  DỮ LIỆU DÙNG CHUNG GIỮA TASK NHIỆT VÀ TASK IoT
 *  Shared state between thermal task and IoT (Blynk) task
 * =============================================================================
 *  - Task nhiệt (core 1) là nơi DUY NHẤT tính toán nhiệt độ và mức cảnh báo.
 *  - Sau mỗi frame, task nhiệt "chụp" kết quả vào ThermalSnapshot.
 *  - Phần Blynk chỉ ĐỌC snapshot này => dữ liệu trên điện thoại luôn trùng
 *    với kết quả đang hiển thị trên TFT và đang điều khiển LED/buzzer.
 * =============================================================================
 */

#ifndef SHARED_STATE_H
#define SHARED_STATE_H

#include <Arduino.h>
#include "config.h"
#include "thermal_processing.h"

// -----------------------------------------------------------------------------
// 3 trạng thái hiển thị trên Blynk (+1 trạng thái lỗi cảm biến)
// -----------------------------------------------------------------------------
enum IotState : uint8_t {
    IOT_STATE_COLD         = 0,   // Lạnh   -> cảnh báo
    IOT_STATE_NORMAL       = 1,   // Bình thường -> không cảnh báo
    IOT_STATE_HOT          = 2,   // Nóng   -> cảnh báo
    IOT_STATE_SENSOR_ERROR = 3,   // Không đọc được camera nhiệt
    IOT_STATE_NO_CHILD     = 4    // Không phát hiện trẻ trong vùng ROI
};

/**
 * Ánh xạ 5 mức cảnh báo của thiết bị -> 3 trạng thái trên Blynk
 *   ALERT_COLD                              -> LẠNH
 *   ALERT_NONE                              -> BÌNH THƯỜNG
 *   ALERT_WARNING / DANGER / CRITICAL       -> NÓNG
 * Dùng chung đúng giá trị AlertLevel mà getAlertLevel() đã tính
 * => không có ngưỡng thứ hai, không thể lệch với thiết bị.
 */
inline IotState alertToIotState(AlertLevel level) {
    switch (level) {
        case ALERT_COLD: return IOT_STATE_COLD;
        case ALERT_NONE: return IOT_STATE_NORMAL;
        default:         return IOT_STATE_HOT;
    }
}

inline const char* iotStateName(IotState s) {
    switch (s) {
        case IOT_STATE_COLD:   return "LẠNH - CẢNH BÁO";
        case IOT_STATE_NORMAL: return "BÌNH THƯỜNG";
        case IOT_STATE_HOT:    return "NÓNG - CẢNH BÁO";
        case IOT_STATE_NO_CHILD: return "KHÔNG THẤY TRẺ";
        default:               return "LỖI CẢM BIẾN";
    }
}

inline const char* iotStateColor(IotState s) {
    switch (s) {
        case IOT_STATE_COLD:   return "#2196F3";  // xanh dương
        case IOT_STATE_NORMAL: return "#23C48E";  // xanh lá
        case IOT_STATE_HOT:    return "#D3435C";  // đỏ
        case IOT_STATE_NO_CHILD: return "#FFB300"; // vàng cam
        default:               return "#9E9E9E";  // xám
    }
}

/** Mô tả chi tiết (tiếng Việt có dấu) cho app, tương ứng getAlertName() trên TFT */
inline const char* alertDetailVi(AlertLevel level) {
    switch (level) {
        case ALERT_NONE:     return "Bình thường";
        case ALERT_COLD:     return "Quá lạnh";
        case ALERT_WARNING:  return "Sốt nhẹ";
        case ALERT_DANGER:   return "Sốt cao";
        case ALERT_CRITICAL: return "Nguy hiểm - sốt rất cao";
        default:             return "Không xác định";
    }
}

// -----------------------------------------------------------------------------
// Ảnh chụp kết quả xử lý của 1 frame
// -----------------------------------------------------------------------------
struct ThermalSnapshot {
    bool       valid;         // Đã có ít nhất 1 frame xử lý xong
    bool       sensorOk;      // Camera nhiệt đang hoạt động
    bool       childPresent;  // Có trẻ trong ROI (đủ nóng + đủ chênh so với nền)
    float      rawMaxTemp;    // T_raw (max ROI)
    float      avgTemp;       // T_avg (ROI)
    float      filteredTemp;  // T_filtered
    float      skinTemp;      // T_calibrated  (dùng để cảnh báo)
    float      coreTemp;      // T_core (ước lượng)
    float      ambientTemp;   // T_ambient
    float      fps;
    int        hotspotX;
    int        hotspotY;
    AlertLevel alert;         // Mức cảnh báo thiết bị đang dùng
    uint32_t   frameId;
    uint32_t   timestampMs;   // millis() lúc cập nhật
};

static portMUX_TYPE    gSnapshotMux = portMUX_INITIALIZER_UNLOCKED;
static ThermalSnapshot gSnapshot    = {};

/** Ghi snapshot (gọi từ task nhiệt) */
inline void publishSnapshot(const ThermalSnapshot& s) {
    portENTER_CRITICAL(&gSnapshotMux);
    gSnapshot = s;
    portEXIT_CRITICAL(&gSnapshotMux);
}

/** Đọc bản sao snapshot (gọi từ task IoT / console) */
inline ThermalSnapshot readSnapshot() {
    ThermalSnapshot copy;
    portENTER_CRITICAL(&gSnapshotMux);
    copy = gSnapshot;
    portEXIT_CRITICAL(&gSnapshotMux);
    return copy;
}

// Cờ yêu cầu từ console -> task nhiệt thực hiện (tránh truy cập chéo dữ liệu)
static volatile bool gRequestRawDump     = false;
static volatile bool gRequestFilterReset = false;

#endif // SHARED_STATE_H
