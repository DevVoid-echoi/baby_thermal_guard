/**
 * =============================================================================
 *  XỬ LÝ NHIỆT ĐỘ VÀ HIỆU CHỈNH
 *  Thermal Processing & Calibration Module
 * =============================================================================
 *  Chứa các công thức tính toán, hiệu chỉnh nhiệt độ
 *  và tạo bảng màu ảnh nhiệt
 *  IDE: Arduino IDE 2.x
 * =============================================================================
 */

#ifndef THERMAL_PROCESSING_H
#define THERMAL_PROCESSING_H

#include <Arduino.h>
#include "config.h"

// =============================================================================
// BẢNG MÀU IRONBOW (256 mức) - RGB565 cho TFT
// =============================================================================

/**
 * Tạo màu RGB565 từ RGB888
 * TFT ST7735 sử dụng format 16-bit: RRRRR GGGGGG BBBBB
 */
inline uint16_t rgb565(uint8_t r, uint8_t g, uint8_t b) {
    return ((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3);
}

/**
 * Bảng màu Ironbow (nhiệt) - chuyển giá trị 0-255 sang màu RGB565
 * Gradient: Đen -> Xanh tím -> Đỏ -> Vàng -> Trắng
 */
uint16_t getIronbowColor(uint8_t value) {
    uint8_t r, g, b;

    if (value < 32) {
        r = 0;
        g = 0;
        b = value * 4;
    } else if (value < 96) {
        r = (value - 32) * 4;
        g = 0;
        b = 128 + (value - 32);
    } else if (value < 160) {
        r = 255;
        g = (value - 96) * 4;
        b = 192 - (value - 96) * 3;
    } else if (value < 224) {
        r = 255;
        g = 255;
        b = (value - 160) * 2;
    } else {
        r = 255;
        g = 255;
        b = 128 + (value - 224) * 4;
    }

    return rgb565(r, g, b);
}

/**
 * Chuyển nhiệt độ sang chỉ số màu (0-255)
 * colorIndex = (T - T_min) / (T_max - T_min) * 255
 */
uint8_t tempToColorIndex(float temp, float tempMin, float tempMax) {
    if (temp <= tempMin) return 0;
    if (temp >= tempMax) return 255;
    return (uint8_t)(((temp - tempMin) / (tempMax - tempMin)) * 255.0f);
}

// =============================================================================
// CÁC CÔNG THỨC HIỆU CHỈNH NHIỆT ĐỘ
// =============================================================================

/**
 * CÔNG THỨC 1: HIỆU CHỈNH PHÁT XẠ (EMISSIVITY CORRECTION)
 *
 *   T_corrected = (T_measured^4 / ε_actual)^(1/4)
 *
 *   P = ε · σ · A · T⁴  (Định luật Stefan-Boltzmann)
 *
 * LƯU Ý: Thư viện Adafruit MLX90640 đã tích hợp emissivity trong
 * hàm getFrame(). Chỉ cần truyền đúng giá trị ε khi gọi.
 */
float correctEmissivity(float T_measured, float emissivity) {
    float T_K = T_measured + 273.15f;
    float T_corrected_K = pow(pow(T_K, 4) / emissivity, 0.25f);
    return T_corrected_K - 273.15f;
}

/**
 * CÔNG THỨC 2: BÙ KHOẢNG CÁCH (DISTANCE COMPENSATION)
 *
 *   ΔT = OFFSET + COEFF × d
 *   T_compensated = T_measured + ΔT
 *
 *   Mô hình Beer-Lambert (nâng cao): T_actual = T_measured × e^(α×d)
 */
float compensateDistance(float T_measured, float distance_cm) {
    float delta = DISTANCE_OFFSET + DISTANCE_COEFF * distance_cm;
    return T_measured + delta;
}

/**
 * CÔNG THỨC 3: BÙ NHIỆT ĐỘ MÔI TRƯỜNG (AMBIENT COMPENSATION)
 *
 *   T_corrected = T_measured + k × (T_ref - T_ambient)
 */
float compensateAmbient(float T_measured, float T_ambient) {
    return T_measured + AMBIENT_COEFF * (AMBIENT_REF_TEMP - T_ambient);
}

/**
 * CÔNG THỨC 4: ƯỚC LƯỢNG NHIỆT ĐỘ LÕI CƠ THỂ
 *
 *   T_core = T_surface + SURFACE_TO_CORE_OFFSET
 *   (T_surface đã được bù khoảng cách + nhiệt độ phòng)
 */
float estimateCoreTemp(float T_surface, float T_ambient) {
    // Mô hình tuyến tính đơn giản: T_core = T_surface + OFFSET.
    // KHÔNG nhân hệ số (a=1.05 cũ tự cộng thêm ~1.8°C) và KHÔNG bù T_ambient
    // lần nữa (đã bù trong calibrateTemperature()). Nhờ vậy ngưỡng da trong
    // config.h = ngưỡng lõi y tế - OFFSET => trạng thái luôn khớp số lõi hiển thị.
    (void)T_ambient;
    return T_surface + SURFACE_TO_CORE_OFFSET;
}

/**
 * PIPELINE HIỆU CHỈNH TỔNG HỢP
 * 1. Emissivity (đã xử lý trong thư viện)
 * 2. Bù khoảng cách
 * 3. Bù nhiệt độ môi trường
 */
float calibrateTemperature(float T_raw, float T_ambient, float distance_cm) {
    float T = T_raw;
    T = compensateDistance(T, distance_cm);
    T = compensateAmbient(T, T_ambient);
    return T;
}

// =============================================================================
// XỬ LÝ VÙNG QUAN TÂM (ROI)
// =============================================================================

/**
 * Tìm nhiệt độ cao nhất trong vùng ROI (mặt trẻ em)
 */
void findROIMaxTemp(float* frame, float* maxTemp, int* maxX, int* maxY) {
    *maxTemp = -999.0f;
    *maxX = 0;
    *maxY = 0;

    for (int y = ROI_Y_START; y <= ROI_Y_END; y++) {
        for (int x = ROI_X_START; x <= ROI_X_END; x++) {
            int idx = y * MLX_WIDTH + x;
            if (frame[idx] > *maxTemp) {
                *maxTemp = frame[idx];
                *maxX = x;
                *maxY = y;
            }
        }
    }
}

/**
 * Tính nhiệt độ trung bình trong vùng ROI
 */
float calcROIAvgTemp(float* frame) {
    float sum = 0;
    int count = 0;

    for (int y = ROI_Y_START; y <= ROI_Y_END; y++) {
        for (int x = ROI_X_START; x <= ROI_X_END; x++) {
            int idx = y * MLX_WIDTH + x;
            if (frame[idx] > 15.0f && frame[idx] < 50.0f) {
                sum += frame[idx];
                count++;
            }
        }
    }

    return (count > 0) ? (sum / count) : 0.0f;
}

float findGlobalMaxTemp(float* frame) {
    float maxT = -999.0f;
    for (int i = 0; i < MLX_PIXELS; i++) {
        if (frame[i] > maxT) maxT = frame[i];
    }
    return maxT;
}

float findGlobalMinTemp(float* frame) {
    float minT = 999.0f;
    for (int i = 0; i < MLX_PIXELS; i++) {
        if (frame[i] < minT) minT = frame[i];
    }
    return minT;
}

// =============================================================================
// LỌC NHIỆT ĐỘ (TEMPORAL FILTERING)
// =============================================================================

/**
 * Bộ lọc trung bình trượt (Moving Average Filter)
 *   T_filtered[n] = (1/N) × Σ(T[n-i]) với i = 0..N-1
 */
class TemperatureFilter {
private:
    float samples[TEMP_AVG_SAMPLES];
    int sampleIndex;
    int sampleCount;
    float sum;

public:
    TemperatureFilter() : sampleIndex(0), sampleCount(0), sum(0) {
        for (int i = 0; i < TEMP_AVG_SAMPLES; i++) {
            samples[i] = 0;
        }
    }

    float addSample(float newSample) {
        sum -= samples[sampleIndex];
        samples[sampleIndex] = newSample;
        sum += newSample;
        sampleIndex = (sampleIndex + 1) % TEMP_AVG_SAMPLES;
        if (sampleCount < TEMP_AVG_SAMPLES) sampleCount++;
        return sum / sampleCount;
    }

    float getAverage() {
        return (sampleCount > 0) ? (sum / sampleCount) : 0;
    }

    void reset() {
        sampleIndex = 0;
        sampleCount = 0;
        sum = 0;
        for (int i = 0; i < TEMP_AVG_SAMPLES; i++) {
            samples[i] = 0;
        }
    }
};

// =============================================================================
// XÁC ĐỊNH MỨC CẢNH BÁO
// =============================================================================

enum AlertLevel {
    ALERT_NONE = 0,
    ALERT_COLD,
    ALERT_WARNING,
    ALERT_DANGER,
    ALERT_CRITICAL
};

AlertLevel getAlertLevel(float skinTemp) {
    if (skinTemp < TEMP_COLD_WARNING)  return ALERT_COLD;
    if (skinTemp >= TEMP_CRITICAL)     return ALERT_CRITICAL;
    if (skinTemp >= TEMP_DANGER)       return ALERT_DANGER;
    if (skinTemp >= TEMP_WARNING)      return ALERT_WARNING;
    return ALERT_NONE;
}

/** Thứ tự mức cảnh báo theo nhiệt độ: LẠNH(0) < BÌNH THƯỜNG(1) < NHẸ < CAO < NGUY HIỂM(4) */
inline int alertTempRank(AlertLevel level) {
    switch (level) {
        case ALERT_COLD:     return 0;
        case ALERT_NONE:     return 1;
        case ALERT_WARNING:  return 2;
        case ALERT_DANGER:   return 3;
        case ALERT_CRITICAL: return 4;
        default:             return 1;
    }
}

/**
 * Mức cảnh báo CÓ VÙNG TRỄ (hysteresis), dựa trên mức của frame trước (prev).
 *  - Chuyển sang mức BẤT THƯỜNG HƠN (nóng lên khi đang nóng, lạnh đi, từ bình
 *    thường sang lạnh/nóng): áp dụng NGAY tại ngưỡng, không trễ cảnh báo.
 *  - Chuyển về phía BÌNH THƯỜNG: chỉ khi nhiệt độ đã vượt qua ngưỡng thêm
 *    ALERT_HYSTERESIS. VD đang SỐT NHẸ (>= 35.5) chỉ về BÌNH THƯỜNG khi < 35.2.
 */
AlertLevel getAlertLevelHyst(float skinTemp, AlertLevel prev) {
    AlertLevel raw = getAlertLevel(skinTemp);
    int rp = alertTempRank(prev);
    int rr = alertTempRank(raw);
    if (rr == rp) return raw;

    // Đang nóng mà giảm, hoặc đang lạnh mà tăng => đang đi về phía bình thường
    bool towardNormal = (rp > 1 && rr < rp) || (rp < 1 && rr > rp);
    if (!towardNormal) return raw;

    // Dời nhiệt độ ngược chiều thay đổi một khoảng ALERT_HYSTERESIS rồi xét lại
    AlertLevel shifted = getAlertLevel(rp > 1 ? skinTemp + ALERT_HYSTERESIS
                                              : skinTemp - ALERT_HYSTERESIS);
    int rs = alertTempRank(shifted);
    bool keepPrev = (rp > 1) ? (rs >= rp) : (rs <= rp);
    return keepPrev ? prev : shifted;
}

const char* getAlertName(AlertLevel level) {
    switch (level) {
        case ALERT_NONE:     return "BINH THUONG";
        case ALERT_COLD:     return "QUA LANH!";
        case ALERT_WARNING:  return "SOT NHE!";
        case ALERT_DANGER:   return "SOT CAO!";
        case ALERT_CRITICAL: return "NGUY HIEM!";
        default:             return "???";
    }
}

uint16_t getAlertColor(AlertLevel level) {
    switch (level) {
        case ALERT_NONE:     return rgb565(0, 255, 0);
        case ALERT_COLD:     return rgb565(0, 128, 255);
        case ALERT_WARNING:  return rgb565(255, 255, 0);
        case ALERT_DANGER:   return rgb565(255, 128, 0);
        case ALERT_CRITICAL: return rgb565(255, 0, 0);
        default:             return rgb565(255, 255, 255);
    }
}

#endif // THERMAL_PROCESSING_H
