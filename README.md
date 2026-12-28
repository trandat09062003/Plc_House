# Mô Hình Nhà Kính Thông Minh Điều Khiển Nhiệt Độ, Độ Ẩm Và Tưới Tự Động (PLC S7-1200 & HMI)

Dự án thiết kế và xây dựng mô hình nhà kính mini điều khiển tự động các thông số môi trường (nhiệt độ, độ ẩm không khí, độ ẩm đất, cường độ ánh sáng) sử dụng **PLC Siemens S7-1200**, giao diện **HMI**, cầu nối thu thập cảm biến & giám sát từ xa **ESP32 (Modbus TCP + Web Dashboard + IoT)**, kèm tính năng lưu dữ liệu CSV để đánh giá khả năng duy trì thông số đặt.

---

## 1. Mục tiêu và chức năng hệ thống

- **Đo lường đa thông số môi trường:**
  - 2 cảm biến nhiệt độ & độ ẩm không khí **DHT22** (đặt trong nhà kính và ngoài môi trường/vùng 2 để tính độ chênh $\Delta T = T_{\text{ngoài}} - T_{\text{trong}}$).
  - Cảm biến cường độ ánh sáng **BH1750FVI** (giao tiếp I2C, đơn vị Lux).
  - Cảm biến độ ẩm đất điện dung **Capacitive Soil Moisture V2.0 / V1.2** (nuôi `5V`, qua cầu phân áp `10kΩ/10kΩ` vào `GPIO 34` dải `0–3.3V`, hiệu chuẩn điểm khô/ướt ra `0–100%`).
  - Công tắc phao mực nước **CTP5** đấu trực tiếp về ngõ vào số PLC.
- **Điều khiển 3 cơ cấu chấp hành qua Relay cách ly:**
  - Quạt thông gió / làm mát 12V (`Q0.0`).
  - Bơm nước tưới đất **RS385** 6–12VDC (`Q0.1`).
  - Đèn LED bổ sung ánh sáng (`Q0.3`). *(Không dùng phun sương, bỏ trống `Q0.2`.)*
- **Các chế độ vận hành & thuật toán trên PLC:**
  - Chế độ **Auto / Manual** (chuyển đổi và điều khiển tay qua HMI).
  - Đặt ngưỡng bật/tắt kèm độ trễ **Hysteresis** tránh đóng ngắt relay liên tục.
  - Tùy chọn điều khiển **PI nhiệt độ (Time-Proportional PWM chu kỳ `10s`)** có chống bão hòa tích phân (anti-windup) và vùng chết bảo vệ tiếp điểm relay.
  - **Lịch tưới tự động theo đồng hồ thực PLC (RTC `RD_LOC_T`)**: 2 khung giờ mỗi ngày (`07:00` và `17:00`), tùy chỉnh thời lượng tưới, tự bỏ qua khi đất đã đủ ẩm.
  - **Khóa liên động an toàn & cảnh báo bất thường:** cạn nước bể chứa (`CTP5`), quá nhiệt / quá lạnh, bơm chạy quá thời gian an toàn (`40s` chống tuột ống hoặc hỏng cảm biến), lỗi từng cảm biến, mất kết nối Modbus với ESP32 (`Watchdog 5s`).
- **Giám sát từ xa & Đánh giá thông số đặt:**
  - Web Dashboard tích hợp trên ESP32 vẽ đồ thị thời gian thực (60 phút gần nhất), hiển thị `ΔT`, `%` công suất PI, tỷ lệ `%` thời gian giữ được nhiệt độ trong dải đặt, và cho phép tải trực tiếp file `greenhouse_log.csv`.
  - Hỗ trợ đẩy telemetry qua **MQTT** và gửi cảnh báo tức thời qua **Telegram Bot** khi phát sinh lỗi.

---

## 2. Cấu trúc thư mục

```text
Plc_House/
├── esp32_house/
│   └── esp32_house.ino                 # Firmware ESP32: đọc 4 cảm biến, Modbus TCP, Web UI, CSV, MQTT/Telegram
├── House_PLC_Ready_V17/
│   └── House_PLC_Ready_V17.ap17        # Project TIA Portal V17 đã cấu hình đầy đủ (CPU 1214C, OB1, FB, DB)
├── docs/
│   ├── HUONG_DAN_PLC_HOUSE.md          # Hướng dẫn đấu nối phần cứng và cấu hình tổng thể
│   ├── HMI_VA_DANH_GIA_MO_HINH.md      # Bảng Tag HMI, thiết kế 5 màn hình & quy trình đánh giá thông số đặt
│   └── HUONG_DAN_NAP_TIA_V16_KHI_BI_LAG.md # Khắc phục treo TIA & nạp code qua TIA Openness V17
├── plc_s7_1200_house.scl               # Mã nguồn SCL: FB_Greenhouse_Control và các Data Block
├── so_do_dau_noi.html                  # Sơ đồ nguyên lý schematic tương tác (Pin-to-Pin + Netlist + chế độ in)
├── TiaHouseBuilder.cs                  # Công cụ C# (TIA Openness V17) tạo project TIA V17 không qua Catalog UI
└── TiaDeploy.cs                        # Công cụ C# (TIA Openness V17) sinh OB1, biên dịch và nạp xuống PLC
```

---

## 3. Kiến trúc phân vai phần cứng

```text
[2x DHT22 (GPIO 4, 18)] ──┐
[BH1750FVI (SDA 21/22)] ──┼──► [ESP32 Gateway] ──(Wi-Fi)──► [Web UI / CSV / MQTT / Telegram]
[Soil V2.0 (GPIO 34)]   ──┘           │
                          Modbus TCP (Port 502)
                                      ▼
[Phao CTP5 (I0.0)] ───────────► [PLC S7-1200 1214C] ◄──(PROFINET)──► [HMI]
                                      │
                     DO: Q0.0, Q0.1, Q0.3 (24VDC)
                                      ▼
[Nguồn 24V → LM2596HVS 12V] ──► [3 Relay] ──► [Quạt 12V | Bơm RS385 | Đèn LED]
```

**Nguyên tắc thiết kế:**
- **PLC S7-1200** giữ toàn quyền xử lý logic điều khiển thời gian thực, khóa liên động phao nước, lịch tưới RTC, PI nhiệt độ và bảo vệ an toàn. Dù mất Wi-Fi hoặc ESP32 gặp sự cố, PLC vẫn tự ngắt tải an toàn sau `5s` Watchdog và vẫn vận hành chế độ Manual bình thường qua HMI.
- **ESP32** làm cầu nối đọc 4 cảm biến chuẩn dân dụng (1-Wire, I2C, Analog 3.3V) gửi vào vùng nhớ `DB_Modbus_House.HR` của PLC, đồng thời nhận lại trạng thái/cảnh báo/chỉ số đánh giá để phục vụ IoT và xuất CSV.

---

## 4. Danh sách linh kiện & Sơ đồ đấu nối

Xem bản vẽ nguyên lý tương tác chi tiết từng chân tại file [so_do_dau_noi.html](so_do_dau_noi.html) (mở trực tiếp bằng trình duyệt, hỗ trợ lọc tuyến dây và chuyển nền giấy trắng để in).

### 4.1. Khối PLC S7-1200 (`CPU 1214C DC/DC/DC` — `6ES7 214-1AG40-0XB0`, Firmware `V4.3.1`)
| Cổng / Chân PLC | Kết nối tới | Mức áp / Ghi chú |
| :--- | :--- | :--- |
| `L+` / `M` (X10) | Nguồn tổ ong `24VDC` (`+V` / `-V`) | Nguồn chính qua MCB 2P 6A |
| `1M` (X10) | `0V` chung (`-V`) | Đấu kiểu Sink cho ngõ vào số |
| `I0.0` (X10) | Công tắc phao `CTP5` (dây kia nối `+24V`) | Đủ nước = `1`, Cạn nước = `0` (khóa bơm) |
| `3L+` / `3M` (X12) | `+24V` / `0V` | Cấp nguồn cho cụm ngõ ra số |
| `Q0.0` (X12) | Relay Quạt → Quạt 12V | Gắn Diode `1N5819` ngược cực tại quạt |
| `Q0.1` (X12) | Relay Bơm → Bơm nước `RS385` | Bắt buộc hàn Diode `1N5819` + tụ `100nF` sát motor |
| `Q0.2` (X12) | *(Để trống)* | Không dùng phun sương |
| `Q0.3` (X12) | Relay Đèn → Đèn LED chiếu sáng | Tách tiếp điểm riêng nếu dùng đèn 220VAC |
| `X1` (PROFINET) | Switch / Router LAN | IP thực tế: `192.168.1.200` (hoặc `192.168.0.2`) |

> **Lưu ý kiểm tra module Relay:** Nếu sử dụng module 4 relay mạch Arduino loại cuộn `5VDC` hoặc `12VDC`, không cấp thẳng `+24VDC` từ `Q0.x` vào chân `VCC/IN` mà phải cấp đúng áp `5V/12V` và dùng tầng đệm opto/trở hoặc thay sang relay `24VDC`.

### 4.2. Khối Cảm biến & ESP32 DevKit V1 (Toàn bộ dùng bus nguồn `5V`)
| Thiết bị | Chân trên ESP32 | Nguồn nuôi | Ghi chú |
| :--- | :--- | :--- | :--- |
| **DHT22 #1** (Trong nhà) | `GPIO 4` | `5V` & `GND` | Đặt thoáng khí; dùng module/cầu phân áp `10k/20k` để mức DATA `≤ 3.3V` |
| **DHT22 #2** (Ngoài / Vùng 2) | `GPIO 18` | `5V` & `GND` | Đặt ngoài hộp đo đối chứng $\Delta T$; bảo vệ mức `≤ 3.3V` |
| **BH1750FVI** (Ánh sáng) | `SDA = GPIO 21`, `SCL = GPIO 22` | `5V` & `GND` | Mạch GY-302 có ổn áp `3.3V` nội; nối `ADDR → GND` (`0x23`) |
| **Soil Moisture V2.0** | `GPIO 34` (`ADC1_CH6`) | **`5V` & `GND`** | Đưa `AOUT` qua **cầu phân áp `10kΩ + 10kΩ`** về `GPIO 34` (`≤ 3.3V`) |
| **Nguồn ESP32** | `VIN` (`5V`) & `GND` | Buck `24V → 5V` | Gắn tụ hóa `470µF/10V` ở `VIN–GND`, nối chung `0V` |

---

## 5. Bản đồ thanh ghi Modbus TCP (`DB_Modbus_House.HR[0..19]`)

PLC đóng vai trò **Modbus TCP Server** (Port `502`, Unit ID `1`), ESP32 đóng vai trò **Modbus TCP Client** đọc/ghi mỗi `500 ms`:

| Thanh ghi | Hướng | Kiểu | Ý nghĩa |
| :--- | :--- | :--- | :--- |
| `HR[0]` | ESP32 → PLC | `INT` | Nhiệt độ 1 (trong nhà) $\times 10$ (VD: `285` = `28.5 °C`) |
| `HR[1]` | ESP32 → PLC | `UINT` | Độ ẩm không khí 1 $\times 10$ (VD: `723` = `72.3 %`) |
| `HR[2]` | ESP32 → PLC | `INT` | Nhiệt độ 2 (ngoài môi trường / vùng 2) $\times 10$ |
| `HR[3]` | ESP32 → PLC | `UINT` | Độ ẩm không khí 2 $\times 10$ |
| `HR[4]` | ESP32 → PLC | `UINT` | Cường độ ánh sáng (`0..65535 lx`) |
| `HR[5]` | ESP32 → PLC | `UINT` | Độ ẩm đất sau hiệu chuẩn (`0..100 %`) |
| `HR[6]` | ESP32 → PLC | `UINT` | Giá trị ADC thô của cảm biến đất (`0..4095`) |
| `HR[7]` | ESP32 → PLC | `WORD` | Cờ trạng thái cảm biến (`b0`: DHT1, `b1`: DHT2, `b2`: BH1750, `b3`: Soil) |
| `HR[8]` | ESP32 → PLC | `UINT` | Heartbeat tăng mỗi giây (Watchdog `5s` trên PLC) |
| `HR[10]` | PLC → ESP32 | `WORD` | Trạng thái (`b0`: Quạt, `b1`: Bơm, `b3`: Đèn LED, `b4`: Phao, `b5`: Auto, `b6`: PI, `b7`: Lịch tưới) |
| `HR[11]` | PLC → ESP32 | `WORD` | Cảnh báo (`b0`: Cạn nước, `b1`: Quá nhiệt, `b2`: Mất ESP32, `b3`: Lỗi cảm biến, `b4`: Timeout bơm, `b5`: Quá lạnh) |
| `HR[12]` | PLC → ESP32 | `UINT` | Công suất điều khiển PI Quạt (`0..100 %`) |
| `HR[13]` | PLC → ESP32 | `INT` | Độ chênh nhiệt độ $\Delta T = (T_2 - T_1) \times 10$ |
| `HR[14]` | PLC → ESP32 | `INT` | Nhiệt độ mục tiêu hiện tại $\times 10$ |
| `HR[15]` | PLC → ESP32 | `UINT` | Tỷ lệ `%` thời gian duy trì nhiệt độ trong dải đặt $\times 10$ |

---

## 6. Hướng dẫn cài đặt, nạp code và vận hành

### 6.1. Nạp firmware ESP32 (không cần cài thêm thư viện ngoài)
Yêu cầu đã cài core `esp32:esp32` trong Arduino IDE hoặc `arduino-cli`:

```powershell
arduino-cli compile --fqbn esp32:esp32:esp32 .\esp32_house
arduino-cli upload -p COM3 --fqbn esp32:esp32:esp32 .\esp32_house
```

### 6.2. Cấu hình Wi-Fi, PLC và hiệu chuẩn cảm biến đất
1. Kết nối vào Wi-Fi phát từ ESP32: **`ESP32-HOUSE-SETUP`** (mật khẩu: **`12345678`**), mở trình duyệt tại **`http://192.168.4.1`**.
2. Nhập **Wi-Fi SSID / Password** (cùng Router với PLC), **IP PLC** (ví dụ `192.168.0.2` hoặc `192.168.1.200`), Port `502`, tùy chọn **MQTT Broker** và **Telegram Bot Token / Chat ID** → bấm **Lưu & Kết nối lại**.
3. Hiệu chuẩn cảm biến độ ẩm đất V2.0 ngay trên Web Dashboard (hoặc qua Serial `115200 baud`):
   - Đặt đầu dò khô ngoài không khí → bấm **Chốt điểm KHÔ (`0%`)** (`CAL_DRY`).
   - Nhúng đầu dò vào nước đến vạch giới hạn → bấm **Chốt điểm ƯỚT (`100%`)** (`CAL_WET`).

### 6.3. Nạp chương trình PLC S7-1200
- **Cách chuẩn:** Mở [House_PLC_Ready_V17/House_PLC_Ready_V17.ap17](House_PLC_Ready_V17/House_PLC_Ready_V17.ap17) bằng TIA Portal V17, kiểm tra địa chỉ IP của PLC phù hợp với lớp mạng Router, vào `Online & diagnostics -> Functions -> Set time of day` để đồng bộ giờ thực cho lịch tưới, sau đó Compile và Download (`Ctrl + L`).
- **Nếu muốn tạo mới project hoặc nạp tự động từ dòng lệnh qua TIA Openness V17:** Xem chi tiết tại [docs/HUONG_DAN_NAP_TIA_V16_KHI_BI_LAG.md](docs/HUONG_DAN_NAP_TIA_V16_KHI_BI_LAG.md).

---

## 7. Đánh giá khả năng duy trì thông số đặt

Trên giao diện Web của ESP32 (mục 2), dữ liệu môi trường được lưu vòng 60 phút gần nhất (chu kỳ `10s`/mẫu) và xuất ra file `greenhouse_log.csv` tại endpoint `/api/history.csv` gồm đầy đủ cột: `Time_s, T1_C, H1_Pct, T2_C, H2_Pct, Lux, Soil_Pct, Fan, Pump, Mist, Light, FloatOk, Auto, PI_Pct, InBand_Pct, AlarmsHex`.

Từ file CSV và các màn hình HMI thiết kế theo [docs/HMI_VA_DANH_GIA_MO_HINH.md](docs/HMI_VA_DANH_GIA_MO_HINH.md), có thể đánh giá định lượng:
- Độ chênh nhiệt độ giữa ngoài trời và trong nhà kính ($\Delta T = T_2 - T_1$).
- So sánh sai số xác lập $e_{ss}$ và tần suất đóng cắt relay giữa **ON/OFF Hysteresis** và **PI Time-Proportional (`10s`)**.
- Tỷ lệ phần trăm thời gian hệ thống duy trì được nhiệt độ nằm trong dải cho phép (`InBand_Pct`, mặc định $\pm 1.5^\circ\text{C}$ quanh Setpoint).

