# Thiết Kế HMI, IoT & Quy Trình Đánh Giá Khả Năng Duy Trì Thông Số Đặt (`PLC_House`)

Tài liệu này bổ sung cho [HUONG_DAN_PLC_HOUSE.md](./HUONG_DAN_PLC_HOUSE.md), đồng bộ với [plc_s7_1200_house.scl](../plc_s7_1200_house.scl) và [esp32_house.ino](../esp32_house/esp32_house.ino).

---

## 1. Bảng Tag HMI (`DB_HMI_House`) nối với `FB_Greenhouse_Control`

Trong TIA Portal V16, tạo một Global Data Block tên **`DB_HMI_House`** chứa các biến sau để gắn lên màn hình HMI (WinCC / Weintek) và nối trực tiếp vào các chân của khối `FB_Greenhouse_Control`:

| Nhóm | Tên Tag trong `DB_HMI_House` | Kiểu | Giá trị mặc định | Nối vào chân `FB_Greenhouse_Control` | Chức năng trên HMI |
| :--- | :--- | :--- | :--- | :--- | :--- |
| **Chế độ** | `AutoMode` | `Bool` | `TRUE` | `i_AutoMode` (hoặc OR với `I0.1`) | Chọn Auto / Manual |
| **Manual** | `ManFan`, `ManPump`, `ManMist`, `ManLight` | `Bool` | `FALSE` | `i_ManFan..i_ManLight` | Nút bật/tắt tay từng tải |
| **Ngưỡng** | `SetTempHigh` | `Real` | `30.0` | `i_SetTempHigh` | Nhiệt độ bật quạt ($^\circ\text{C}$) |
| | `SetTempHyst` | `Real` | `2.0` | `i_SetTempHyst` | Độ trễ tắt quạt ($^\circ\text{C}$) |
| | `AlarmTempMax` / `Min` | `Real` | `36.0` / `15.0` | `i_AlarmTempMax` / `Min` | Ngưỡng báo quá nhiệt / quá lạnh |
| | `SetSoilLow` / `High` | `Int` | `40` / `65` | `i_SetSoilLow` / `High` | Ngưỡng bật / tắt bơm tưới (`%`) |
| | `SetHumLow` / `High` | `Real` | `60.0` / `75.0` | `i_SetHumLow` / `High` | Ngưỡng bật / tắt phun sương (`%`) |
| | `SetLuxLow` / `High` | `Int` | `500` / `1200` | `i_SetLuxLow` / `High` | Ngưỡng bật / tắt đèn (`lx`) |
| **PI Nhiệt** | `PidEnable` | `Bool` | `FALSE` | `i_PidEnable` | `0`: ON/OFF; `1`: PI PWM `10s` |
| | `PidSetpoint` | `Real` | `28.0` | `i_PidSetpoint` | Nhiệt độ mục tiêu PI ($^\circ\text{C}$) |
| | `PidKp` / `PidTi` | `Real` | `25.0` / `120.0` | `i_PidKp` / `i_PidTi` | Tham số bộ PI ($K_p$, $T_i$) |
| **Lịch tưới** | `Sched1En`, `Sched1Hour`, `Sched1Min` | `Bool/Int` | `TRUE, 7, 0` | `i_Sched1En/Hour/Min` | Khung giờ tưới sáng (`07:00`) |
| | `Sched2En`, `Sched2Hour`, `Sched2Min` | `Bool/Int` | `TRUE, 17, 0` | `i_Sched2En/Hour/Min` | Khung giờ tưới chiều (`17:00`) |
| | `SchedDurationS` / `PumpMaxRunS` | `Int` | `15` / `40` | `i_SchedDurationS/PumpMaxRunS` | Thời lượng tưới / Bảo vệ timeout |
| **Reset** | `AlarmReset` / `EvalReset` | `Bool` | `FALSE` | `i_AlarmReset` / `i_EvalReset` | Reset lỗi bơm / Reset bộ đánh giá |

---

## 2. Đề xuất 5 Màn hình HMI Chuẩn Đồ Án

1. **Màn hình 1 — Giám sát tổng quan (Overview):**
   - Sơ đồ nhà kính trực quan, hiển thị `q_Temp1_C`, `q_Hum1_Pct`, `q_Temp2_C`, `q_Hum2_Pct`, `q_TempDiff_C` ($\Delta T$), `q_Soil_Pct`, `q_Lux`.
   - Đèn báo trạng thái: `q_Fan`, `q_Pump`, `q_Mist`, `q_Light`, mức nước `I0.0`, trạng thái `q_EspOnline` và đồng hồ `q_RtcHour : q_RtcMin`.
2. **Màn hình 2 — Điều khiển Auto / Manual:**
   - Công tắc chuyển chế độ `Auto` / `Manual`.
   - 4 nút nhấn giữ/đảo trạng thái cho Quạt, Bơm, Phun sương, Đèn (ẩn hoặc khóa khi đang ở chế độ `Auto`).
   - Hiển thị khóa liên động phao `CTP5`: nếu `I0.0 = 0`, báo đỏ *"Cạn nước - Khóa bơm & phun sương"*.
3. **Màn hình 3 — Cài đặt Ngưỡng, Lịch tưới & PI:**
   - Các ô I/O Field nhập ngưỡng Nhiệt độ, Độ ẩm không khí, Độ ẩm đất, Ánh sáng.
   - Bảng bật/tắt 2 khung giờ tưới RTC và thời gian tưới (`s`).
   - Công tắc chọn **ON/OFF Hysteresis** vs **PI PWM 10s** kèm ô nhập `Setpoint`, `Kp`, `Ti`, thanh hiển thị `q_PiOutputPct` (`0..100%`).
4. **Màn hình 4 — Đồ thị & Đánh giá (Trends & Evaluation):**
   - `Trend View` vẽ 3 đường: `q_Temp1_C` (trong nhà), `q_Temp2_C` (ngoài môi trường), `Setpoint` theo thời gian.
   - Hiển thị chỉ số `q_EvalInBandPct` (`%` thời gian nhiệt độ nằm trong dải đạt chuẩn) và nút `EvalReset`.
5. **Màn hình 5 — Cảnh báo bất thường (Alarms):**
   - `Alarm View` hiển thị 6 mã lỗi từ PLC: `q_AlarmNoWater`, `q_AlarmOverTemp`, `q_AlarmUnderTemp`, `q_AlarmEspOffline`, `q_AlarmSensor`, `q_AlarmPumpMax` kèm nút `AlarmReset`.

---

## 3. Quy trình Thực nghiệm & Đánh giá Khả năng Duy trì Thông số Đặt

1. **Chuẩn bị:** Kết nối ESP32 vào cùng Wi-Fi Router với PLC (`192.168.0.2`), mở trang Web của ESP32 (`http://<IP_ESP32>`), bấm **Xóa Log đo mới** và kích hoạt **EvalReset** trên PLC.
2. **Kịch bản 1 — Đối chứng trong/ngoài (30–60 phút):**
   - Đặt `DHT22 #1` trong hộp nhà kính, `DHT22 #2` bên ngoài hộp (hoặc bật nguồn nhiệt/đèn).
   - Đặt `PidSetpoint = 28.0°C`, `PidEnable = TRUE` (hoặc `SetTempHigh = 30.0°C`, `Hyst = 2.0°C`).
   - Quan sát đồ thị trên Web ESP32 và bấm **Tải File CSV Danh gia** (`greenhouse_log.csv`).
3. **Kịch bản 2 — So sánh ON/OFF Hysteresis vs PI Time-Proportional:**
   - Chạy mỗi chế độ 20–30 phút trong cùng điều kiện nhiệt độ môi trường, xuất 2 file CSV riêng biệt.
4. **Các chỉ tiêu tính từ file CSV đưa vào báo cáo:**
   - **Độ chênh nhiệt độ ($\Delta T = T_{\text{ngoài}} - T_{\text{trong}}$):** Chứng minh hiệu quả cách ly và làm mát.
   - **Sai số xác lập ($e_{ss} = \frac{1}{N}\sum |T_{\text{trong}}(k) - T_{\text{đặt}}|$):** So sánh độ bám sát Setpoint giữa ON/OFF và PI.
   - **Tỷ lệ thời gian duy trì đạt chuẩn (`InBand_Pct`):** Phần trăm thời gian giữ được $T_{\text{trong}} \in [T_{\text{đặt}} - 1.5^\circ\text{C},\; T_{\text{đặt}} + 1.5^\circ\text{C}]$.
   - **Thời gian đáp ứng tưới:** Thời gian từ lúc độ ẩm đất xuống dưới ngưỡng khô đến khi bơm `RS385` tưới đạt ngưỡng dừng và khóa an toàn phao `CTP5`.

