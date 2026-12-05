# Baby Thermal Guard – Giám sát nhiệt độ trẻ khi ngủ (ESP32 + MLX90640 + Blynk IoT)

Thiết bị đặt cách nôi 60–100 cm, dùng camera nhiệt **MLX90640** để đo nhiệt độ bề mặt da mặt trẻ **không tiếp xúc**, ước lượng nhiệt độ lõi, cảnh báo tại chỗ (buzzer, LED, màn hình TFT) và gửi dữ liệu + thông báo đẩy lên điện thoại qua **Blynk IoT**.

> ⚠️ **Đây là đồ án học tập, KHÔNG phải thiết bị y tế.** Nhiệt độ đo bằng hồng ngoại từ xa chỉ mang tính tham khảo, cần chuẩn độ với nhiệt kế y tế. Không dùng thay cho việc người lớn trông trẻ.

---

## Tính năng

- Ảnh nhiệt 32×24 hiển thị trên TFT 1.8" (bảng màu Ironbow), khung vùng mặt (ROI) và điểm nóng nhất.
- Nhiệt độ da (đã hiệu chỉnh khoảng cách + nhiệt độ phòng) và nhiệt độ lõi ước lượng.
- 5 mức cảnh báo: **Bình thường / Quá lạnh / Sốt nhẹ / Sốt cao / Nguy hiểm**, có vùng trễ chống nhảy trạng thái quanh ngưỡng.
- Tự phát hiện **có / không có trẻ** trong vùng ROI, tự thích nghi khi phòng nóng.
- Cảnh báo tại chỗ bằng buzzer + LED, **chạy độc lập với mạng**: mất Wi-Fi hay đang cấu hình vẫn đo và cảnh báo bình thường.
- Blynk IoT: biểu đồ nhiệt độ, trạng thái có màu, thông báo đẩy khi lạnh, sốt, lỗi cảm biến, hoặc không thấy trẻ quá 5 phút.
- Blynk.Edgent: cấu hình Wi-Fi qua app Blynk (không cần sửa code), cập nhật firmware từ xa (OTA qua Blynk.Air).
- Tự phục hồi: cắm lại cảm biến là chạy tiếp, mất mạng tự kết nối lại, không reboot làm gián đoạn đo.

---

## Phần cứng

| Linh kiện | Ghi chú |
|---|---|
| ESP32 DevKit v1 | |
| MLX90640 **BAB** (FOV 55°×35°) | Cấp **3.3V**, không cấp 5V |
| TFT ST7735 1.8" 160×128 (SPI) | |
| Buzzer (thụ động/active đều được) | |
| LED cảnh báo + điện trở 220Ω | |
| LED trạng thái mạng + điện trở 220Ω | |
| Nút nhấn CONFIG/RESET | Nối GPIO27 ↔ GND, dùng pull-up nội |

### Sơ đồ nối dây

| Thiết bị | Chân thiết bị | ESP32 |
|---|---|---|
| MLX90640 | SDA | GPIO21 |
| | SCL | GPIO22 |
| | VCC / GND | 3.3V / GND |
| TFT ST7735 | CS | GPIO5 |
| | DC (A0) | GPIO2 |
| | RST | GPIO4 |
| | SDA (MOSI) | GPIO23 |
| | SCK | GPIO18 |
| | LED (đèn nền) | 3.3V |
| | VCC / GND | 3.3V / GND |
| Buzzer | + | GPIO15 |
| LED cảnh báo | Anode (qua 220Ω) | GPIO13 |
| LED trạng thái Wi-Fi/Blynk | Anode (qua 220Ω) | GPIO26 |
| Nút CONFIG/RESET | 1 chân / chân kia | GPIO27 / GND |

> GPIO2, GPIO5, GPIO15 là chân strapping của ESP32. Nếu không nạp được code, thử rút dây TFT/buzzer khi nạp.

Toàn bộ chân cấu hình trong [`config.h`](config.h) (Phần 1 và Phần 9).

---

## Kiến trúc phần mềm

```
┌──────────── thermalTask (FreeRTOS, core 1) ────────────┐
│ MLX90640 → ROI → lọc trung bình → hiệu chỉnh → mức     │
│ cảnh báo → TFT / LED / buzzer                          │──► ThermalSnapshot
└────────────────────────────────────────────────────────┘        │ (chỉ đọc)
┌──────────────────────── loop() ────────────────────────┐        │
│ BlynkEdgent.run(): Wi-Fi, cấu hình, nút RESET, OTA     │◄───────┘
│ iotTimer: gửi V0..V5 + Event lên Blynk                 │
└────────────────────────────────────────────────────────┘
```

| File | Nội dung |
|---|---|
| `baby_thermal_guard.ino` | `setup()` / `loop()`, thông tin Blynk Template |
| `config.h` | **Mọi cấu hình**: chân, ngưỡng nhiệt, hiệu chỉnh, IoT |
| `thermal_processing.h` | Công thức hiệu chỉnh, ROI, bộ lọc, mức cảnh báo, bảng màu |
| `thermal_task.h` | Task đo nhiệt, vẽ TFT, điều khiển LED/buzzer |
| `shared_state.h` | Dữ liệu dùng chung giữa task nhiệt và phần IoT |
| `blynk_iot.h` | Gửi dữ liệu, trạng thái, thông báo đẩy lên Blynk |
| `buzzer.h` | Driver buzzer trên kênh LEDC riêng (không xung đột LED Edgent) |
| `BlynkEdgent.h`, `ConfigMode.h`, `ConfigStore.h`, `Console.h`, `Indicator.h`, `OTA.h`, `ResetButton.h`, `BlynkState.h`, `Settings.h` | Khung Blynk.Edgent (đã chỉnh: chân nút/LED riêng, không tự reboot khi lỗi mạng) |

---

## Cài đặt

### 1. Arduino IDE

1. Cài **Arduino IDE 2.x**.
2. Thêm board ESP32: *Boards Manager* → `esp32` by Espressif (core **2.x hoặc 3.x** đều được).
3. Cài thư viện qua *Library Manager*:
   - **Blynk** (>= 1.3.2)
   - **Adafruit GFX Library**
   - **Adafruit ST7735 and ST7789 Library**
   - **Adafruit MLX90640**
   - (Adafruit BusIO sẽ được cài kèm)

### 2. Tải mã nguồn

```bash
git clone https://github.com/DevVoid-echoi/baby_thermal_guard.git
```

Mở `baby_thermal_guard/baby_thermal_guard.ino`. Repo đã có sẵn đủ các file Edgent, và khối "custom board" trong `Settings.h` đã được sửa sẵn (nút GPIO27, LED GPIO26), **không cần** tạo lại từ ví dụ Edgent_ESP32.

### 3. Cấu hình board

*Tools* →
- **Board:** ESP32 Dev Module
- **Partition Scheme:** `Minimal SPIFFS (1.9MB APP with OTA/190KB SPIFFS)`
  (KHÔNG chọn "Huge APP … No OTA" vì Blynk.Edgent cần phân vùng OTA)

---

## Cấu hình Blynk

### 1. Tạo Template

Trên [blynk.cloud](https://blynk.cloud): *Developer Zone → My Templates → New Template* (Hardware: ESP32, Connection: WiFi).

Mở tab **Info**, chép `BLYNK_TEMPLATE_ID` và `BLYNK_TEMPLATE_NAME` vào đầu file `.ino`:

```cpp
#define BLYNK_TEMPLATE_ID       "TMPLxxxxxxxx"
#define BLYNK_TEMPLATE_NAME     "Child Thermal Monitor"
```

Không khai báo `BLYNK_AUTH_TOKEN`: mỗi thiết bị nhận token riêng khi cấp phát qua app.

### 2. Datastreams (tab Datastreams → Virtual Pin)

| Pin | Tên | Kiểu | Đơn vị | Min–Max | Ý nghĩa |
|---|---|---|---|---|---|
| V0 | Skin Temp | Double | °C | 0–50, 1 số lẻ | Nhiệt độ da đã hiệu chỉnh |
| V1 | Core Temp | Double | °C | 0–50, 1 số lẻ | Nhiệt độ lõi ước lượng |
| V2 | Ambient Temp | Double | °C | 0–50, 1 số lẻ | Nhiệt độ nền (ước lượng phòng) |
| V3 | State | Integer | | 0–4 | 0 Lạnh, 1 Bình thường, 2 Nóng, 3 Lỗi cảm biến, 4 Không thấy trẻ |
| V4 | Status Text | String | | | Chuỗi trạng thái (tự đổi màu) |
| V5 | Alert Level | Integer | | 0–4 | 0 Bình thường, 1 Lạnh, 2 Sốt nhẹ, 3 Sốt cao, 4 Nguy hiểm |

### 3. Events (tab Events & Notifications)

Tạo 4 event, **Event Code phải gõ chính xác**, và bật *Notifications → Push → Device Owner* cho từng event:

| Event Code | Khi nào gửi |
|---|---|
| `temp_cold` | Quá lạnh kéo dài ≥ 10 giây |
| `temp_hot` | Sốt kéo dài ≥ 10 giây; gửi ngay khi sốt nặng lên |
| `sensor_error` | Camera nhiệt lỗi ≥ 10 giây |
| `no_child` | Không thấy trẻ trong vùng camera ≥ 5 phút |

Mỗi thông báo được nhắc lại sau 30 phút nếu tình trạng vẫn còn. Nếu event có ô *Limit*, đặt ≤ 1 lần/phút để không chặn mất lần nhắc lại.

Bấm **Save** để lưu template.

### 4. Web/Mobile Dashboard

Gợi ý: Gauge hoặc Value cho V0/V1/V2, Chart cho V0 + V1, Label cho V4 (màu tự đổi theo trạng thái).

---

## Nạp code và kết nối lần đầu

1. Nạp firmware, mở Serial Monitor **115200 baud**.
2. Thiết bị chưa có Wi-Fi sẽ phát điểm truy cập tên `Blynk Child Thermal Monitor-XXXX`; TFT hiện **CFG**.
3. Mở app **Blynk IoT** trên điện thoại → *Add device* → *Find devices nearby* → làm theo hướng dẫn, nhập Wi-Fi nhà.
4. Khi TFT hiện **ON** là đã kết nối Blynk.

Trong suốt quá trình trên, đo nhiệt và cảnh báo tại chỗ **vẫn hoạt động**.

---

## Sử dụng

### Màn hình TFT

```
┌──────────────────────────┬────┐
│                          │▓ 37│  ← nhãn max thang màu
│      Ảnh nhiệt 32×24     │▓   │
│   (khung xanh = ROI,     │▓ ON│  ← trạng thái mạng
│    dấu + = điểm nóng)    │▓   │
│                          │▓ 24│  ← nhãn min thang màu
├──────────────────────────┴────┤
│ Da:34.8C  Loi:36.8C        2  │  ← da / lõi / FPS
│ BINH THUONG       Ph:24.5C    │  ← trạng thái / nền
└───────────────────────────────┘
```

Nhãn mạng: `CFG` chờ cấu hình · `...` đang kết nối · `ON` đã lên Blynk · `OTA` đang cập nhật · `RST` đang xóa cấu hình · `ERR` lỗi mạng · `OFF` chưa khởi động.

### Nút CONFIG/RESET (GPIO27)

- Giữ **> 3 giây**: LED trạng thái nháy chậm báo hiệu.
- Giữ **> 10 giây rồi thả**: xóa cấu hình Wi-Fi/Blynk, quay lại chế độ cấp phát.

### LED trạng thái mạng (GPIO26)

| Kiểu nháy | Ý nghĩa |
|---|---|
| Chớp ngắn, thưa | Chờ cấu hình / đang kết nối Wi-Fi |
| Chớp nhanh đều | Đang cấu hình / đang kết nối Blynk |
| Sáng dần – tắt dần ("thở") | Đã kết nối Blynk |
| Chớp rất nhanh | Đang OTA |
| Chớp đôi | Lỗi |

### Cảnh báo tại chỗ

| Mức | Buzzer | LED cảnh báo |
|---|---|---|
| Quá lạnh | Bíp 1 kHz ngắn, mỗi 30 giây | – |
| Sốt nhẹ | Bíp 2 kHz, mỗi 30 giây | Nháy |
| Sốt cao | Bíp 2.5 kHz liên tục từng hồi | Nháy |
| Nguy hiểm | Kêu 3 kHz liên tục | Nháy |

Tiếng bíp test khi khởi động chỉ phát lúc **cấp nguồn**; khởi động lại do OTA hay lệnh reboot sẽ không kêu (tránh làm trẻ thức giấc).

### Lệnh Serial (gõ rồi Enter, 115200 baud)

| Lệnh | Chức năng |
|---|---|
| `thermal` | In nhiệt độ hiện tại, mức cảnh báo, trạng thái Blynk |
| `raw` | In toàn bộ khung nhiệt 32×24 (CSV) để phân tích |
| `rfilter` | Reset bộ lọc nhiệt độ |
| `calib` | In hướng dẫn chuẩn độ |
| `status` | Uptime, bộ nhớ, … |
| `wifi` / `wifi scan` | Thông tin Wi-Fi / quét mạng |
| `config erase` | Xóa cấu hình Wi-Fi/Blynk |
| `reboot` | Khởi động lại |

---

## Ngưỡng nhiệt độ

Cảnh báo dựa trên **nhiệt độ da** đã hiệu chỉnh; nhiệt độ lõi ước lượng = da + 2.0°C.

| Mức | Da (°C) | Lõi tương ứng (°C) |
|---|---|---|
| Quá lạnh | < 31.0 | < 33.0 |
| Bình thường | 31.0 – 35.5 | 33.0 – 37.5 |
| Sốt nhẹ | ≥ 35.5 | ≥ 37.5 |
| Sốt cao | ≥ 36.5 | ≥ 38.5 |
| Nguy hiểm | ≥ 37.5 | ≥ 39.5 |

Vào mức cảnh báo ngay tại ngưỡng, nhưng chỉ thoát khi vượt qua ngưỡng thêm 0.3°C (`ALERT_HYSTERESIS`).

Các thông số chính trong [`config.h`](config.h):

| Hằng số | Mặc định | Ý nghĩa |
|---|---|---|
| `TEMP_COLD_WARNING`, `TEMP_WARNING`, `TEMP_DANGER`, `TEMP_CRITICAL` | 31.0 / 35.5 / 36.5 / 37.5 | Ngưỡng da |
| `SURFACE_TO_CORE_OFFSET` | 2.0 | Da → lõi. Đổi giá trị này thì chỉnh lại các ngưỡng da |
| `DISTANCE_OFFSET`, `DISTANCE_COEFF`, `DEFAULT_DISTANCE_CM` | 0.5 / 0.005 / 80 | Bù khoảng cách |
| `AMBIENT_COEFF` | 0.05 | Bù nhiệt độ phòng |
| `ROI_X_START..ROI_Y_END` | 8–24 × 4–20 | Vùng mặt trẻ trên ma trận 32×24 |
| `PRESENCE_*` | xem file | Phát hiện có/không có trẻ |
| `ALERT_HYSTERESIS` | 0.3 | Vùng trễ mức cảnh báo |
| `IOT_EVENT_CONFIRM_MS`, `IOT_NO_CHILD_CONFIRM_MS` | 10 s / 5 phút | Thời gian chờ trước khi gửi thông báo |

---

## Chuẩn độ

Gõ `calib` trong Serial Monitor để xem hướng dẫn đầy đủ. Tóm tắt:

1. **Khoảng cách:** đo ở 60, 70, 80, 90, 100 cm, so với nhiệt kế tiếp xúc, fit tuyến tính → `DISTANCE_OFFSET`, `DISTANCE_COEFF`.
2. **Nhiệt độ phòng:** đo ở phòng 20, 25, 30°C → `AMBIENT_COEFF`.
3. **Da → lõi:** đo đồng thời hệ thống và nhiệt kế y tế (tai/nách) → `SURFACE_TO_CORE_OFFSET`, rồi cập nhật lại các ngưỡng da.
4. **Vị trí ROI:** dùng lệnh `raw`, xác định vùng mặt trẻ trên ma trận và chỉnh `ROI_*`.

---

## Hạn chế đã biết

- **Hệ số phát xạ:** thư viện Adafruit MLX90640 dùng ε = 0.95 cố định; hằng số `EMISSIVITY_SKIN` hiện chưa được áp dụng. Sai lệch nhỏ này được gộp vào `DISTANCE_OFFSET` khi chuẩn độ.
- **"Nhiệt độ phòng"** thực chất là pixel lạnh nhất trong khung hình; cửa sổ hoặc tường lạnh có thể làm giá trị thấp hơn nhiệt độ không khí.
- Lấy **điểm nóng nhất** trong ROI: vật nóng khác (bình nước ấm, tay người lớn) lọt vào ROI có thể gây báo sốt nhầm.
- Sau khi bế trẻ ra, vệt ấm trên ga giường có thể gây báo lạnh nhầm vài phút.
- Trẻ bị chăn trùm kín mặt sẽ được báo là "Không thấy trẻ" (thông báo sau 5 phút), không đo được nhiệt.

---

## Xử lý sự cố

| Hiện tượng | Cách xử lý |
|---|---|
| Màn hình đỏ "Khong tim thay MLX90640" | Kiểm tra SDA/SCL/3.3V/GND; hệ thống tự thử lại, cắm lại là chạy tiếp |
| Màu TFT sai / lệch hình | Đổi `INITR_BLACKTAB` thành `INITR_GREENTAB` hoặc `INITR_REDTAB` trong `thermal_task.h` |
| Lỗi biên dịch về partition / OTA | Chọn đúng Partition Scheme ở mục Cài đặt |
| Lỗi biên dịch `edgentConsole` | Đặt `USE_EDGENT_CONSOLE_COMMANDS 0` trong `config.h` |
| Serial có `[BLYNK] Event:` nhưng điện thoại không nhận | Kiểm tra Event Code, bật Notifications cho event, cấp quyền thông báo cho app Blynk |
| Luôn hiện "Không thấy trẻ" | Kiểm tra ROI bằng lệnh `raw`; phòng rất nóng thì giảm `PRESENCE_HOT_*_DELTA` |
| Không nạp được code | Rút dây nối GPIO2/GPIO15 khi nạp, hoặc giữ nút BOOT |
