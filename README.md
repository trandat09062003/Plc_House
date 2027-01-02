# Mô Hình Nhà Kính Thông Minh Điều Khiển Nhiệt Độ, Độ Ẩm Và Tưới Tự Động (PLC S7-1200 & HMI)

Dự án thiết kế và xây dựng mô hình nhà kính mini điều khiển tự động các thông số môi trường (nhiệt độ, độ ẩm không khí, độ ẩm đất, cường độ ánh sáng) sử dụng **PLC Siemens S7-1200 (`CPU 1214C DC/DC/DC`)**, màn hình **HMI Weinview `MT8071iE`**, và bộ thu thập cảm biến kiêm IoT Gateway **ESP32 (Modbus TCP + Web Dashboard + Hẹn giờ tưới NTP + Cài ngưỡng từ xa + Xuất CSV)**.

---

## 1. Kiến trúc hệ thống & Quy hoạch IP

```text
[2x DHT22 (GPIO 4, 18)] ──┐
[BH1750FVI (SDA 21/22)] ──┼──► [ESP32 (192.168.1.201)] ──(Wi-Fi / HTTP)──► [Web Dashboard / CSV / MQTT / Telegram]
[Soil V2.0 (GPIO 34)]   ──┘         │
                        Modbus TCP (Port 502)
                                    ▼
[Phao CTP5 (I0.0)] ───────► [PLC S7-1200 (192.168.1.200)] ◄──(LAN Switch + S7 Port 102)──► [HMI MT8071iE (192.168.1.100)]
                                    │
                     DO: Q0.0, Q0.1, Q0.3 (+24VDC)
                                    ▼
[STOP Nấm Đỏ (11-12 NC)] ─► [Bo 4 Relay 24V (IN1..IN3, Jumper HIGH)]
                                    ▲
                   Nguồn +12V vào COM1, COM2, COM3 (từ hạ áp LM2596 24V→12V)
                                    ▼
                 NO1 → Quạt 12V | NO2 → Bơm RS385 | NO3 → Đèn LED 12V
```

| Thiết bị | Địa chỉ IP / Truy cập | Cổng / Giao thức | Ghi chú |
| :--- | :--- | :--- | :--- |
| **Router / Gateway** | `192.168.1.1` (`VIETSET_TECH`) | Wi-Fi + LAN | Nối vào Switch 5 cổng (`TP-Link LS1005`) |
| **PLC Siemens S7-1200** | `192.168.1.200` | `502` (Modbus TCP), `102` (S7 HMI) | Bắt buộc bật `Permit access with PUT/GET communication` |
| **HMI Weinview `MT8071iE 1WV`** | `192.168.1.100` | `102` (S7 Ethernet), `8000 / 20248` (Nạp) | Driver: `Siemens S7-1200/S7-1500 (Absolute Addressing)` |
| **ESP32 DevKit V1** | `192.168.1.201` / `http://houseplc.local` | `80` (Web UI), `502` (Modbus Client) | Wi-Fi dự phòng: `ESP32-HOUSE-SETUP` (`12345678`) @ `192.168.4.1` |

---

## 2. Cấu trúc thư mục

```text
Plc_House/
├── esp32_house/
│   └── esp32_house.ino                 # Firmware ESP32: đọc 4 cảm biến, Modbus TCP, Web UI điều khiển/lịch/ngưỡng, NTP UTC+7, CSV
├── House_PLC_Ready_V17/
│   └── House_PLC_Ready_V17.ap17        # Project TIA Portal V17 hoàn chỉnh (CPU 1214C V4.3, OB1, FB, DB)
├── screen/
│   └── EBProject1.emtp                 # Project HMI EasyBuilder Pro cho Weinview MT8071iE
├── docs/
│   ├── HUONG_DAN_PLC_HOUSE.md          # Hướng dẫn đấu nối chi tiết
│   ├── HMI_VA_DANH_GIA_MO_HINH.md      # Bảng Tag HMI & đánh giá mô hình
│   └── HUONG_DAN_NAP_TIA_V16_KHI_BI_LAG.md # Hướng dẫn build/nạp qua TIA Openness V17
├── plc_s7_1200_house.scl               # Nguồn SCL: DB_Modbus_House, DB_MB_Conn, DB_HMI_House, FB_Greenhouse_Control
├── so_do_dau_noi.html                  # Sơ đồ nguyên lý schematic tương tác (mở trình duyệt, có lọc tuyến dây & bản in)
├── TiaHouseBuilder.cs                  # Tool C# tạo project TIA Portal V17 tự động
├── TiaDeploy.cs                        # Tool C# sinh Main [OB1], compile và download xuống PLC qua Openness V17 (`AUTO` adapter)
└── doi_mang_khach.bat                  # Script 1-click tự nhận dải Wi-Fi mới & đổi IP PLC thành <Subnet>.200
```

---

## 3. Sơ đồ đấu nối phần cứng chuẩn (đã kiểm chứng trên tủ thật)

> Xem bản vẽ tương tác từng chân tại [so_do_dau_noi.html](so_do_dau_noi.html) (mở bằng trình duyệt).

### 3.1. Khối nguồn & Cầu đấu `TB-1515`
- **MCB 2P 6A** → **Nguồn tổ ong `24VDC` (`≥ 3A`)**.
- **Bus `+24V` (tép 4–6 cầu đấu):** Cấp cho `L+` PLC, `3L+` PLC, `+24V` HMI (cụm `FG | - | +`), `IN+` 2 mạch hạ áp (`12V` và `5V`), 1 đầu Phao CTP5, nút nhấn và `DC+` bo Relay (qua nút STOP).
- **Bus `0V` chung (tép 7–10 cầu đấu):** Nối chung `-V` nguồn 24V, `M`, `1M`, `3M` của PLC, `-` của HMI, `DC-` bo Relay, `GND` hai mạch hạ áp, `GND` ESP32 + 4 cảm biến và cực âm `-` của Quạt, Bơm, Đèn 12V.
- **Bus `+12V` (tép 11–12 cầu đấu):** Từ `OUT+` hạ áp `24V → 12V` (`LM2596HVS`) cấp chung vào **`COM1`, `COM2`, `COM3`** trên bo Relay.
- **Hạ áp `5V`:** Cấp `VIN` ESP32 (`5V`) kèm tụ hóa `470µF/10V` lọc nhiễu ở `VIN–GND`, đồng thời cấp `5V` cho cả 4 cảm biến.

### 3.2. Hàng ốc trên PLC `CPU 1214C DC/DC/DC` (`6ES7 214-1AG40-0XB0`)
- **Hàng trên `X10` (20 ốc, từ TRÁI → PHẢI):**
  - Ốc 1–2 (`L+`, `M`): Nguồn nuôi PLC `+24V` / `0V`.
  - **Ốc 6 (`1M`):** Bắt buộc nối **`0V` chung** (nếu thiếu dây này toàn bộ ngõ vào `I0.x` sẽ không nhận tín hiệu).
  - **Ốc 7 (`DI a .0` = `I0.0`):** Nối 1 dây của **Phao CTP5** (dây còn lại của Phao nối `+24V`, không phân biệt chiều; lắp ngang thành bình chứa sao cho khi có nước nâng quả phao dưới lên thì đèn `.0` trên PLC sáng xanh = `DU NUOC`).
  - Ốc 8 (`I0.1`): Nút Tròn Xanh (`23-24 NO`) | Ốc 9 (`I0.2`): Nút Tròn Đỏ (`23-24 NO`).
- **Hàng dưới `X12` (12 ốc, ngay bên phải khe LAN, đếm từ TRÁI → PHẢI đúng tem trên PLC thật):**
  - **Ốc 1 (`3L+`):** Bắt buộc nối **`+24V`**
  - **Ốc 2 (`3M`):** Bắt buộc nối **`0V`**
  - **Ốc 3 (`DQ a .0` = `Q0.0`):** Nối vào **`IN1`** Relay (Quạt 12V)
  - **Ốc 4 (`DQ a .1` = `Q0.1`):** Nối vào **`IN2`** Relay (Bơm RS385)
  - **Ốc 5 (`DQ a .2` = `Q0.2`):** *(Để trống)*
  - **Ốc 6 (`DQ a .3` = `Q0.3`):** Nối vào **`IN3`** Relay (Đèn LED 12V)

### 3.3. Bo 4 Relay `24V` & Nút STOP nấm đỏ
- **Nút STOP nấm đỏ (`11-12 NC`):** `+24V` → chân `11`, chân `12` → **`DC+`** bo Relay; **`DC-`** bo Relay → `0V` chung. Nhấn nút STOP sẽ cắt cứng toàn bộ tải 12V ngay lập tức.
- **Jumper chọn mức kích trên bo Relay (cả 3 kênh 1–3):** Gạt hết sang bên **`H` (`HIGH`)** vì ngõ ra PLC xuất `+24V`.
- **Ngõ ra tải 12V:** `COM1..COM3` nhận `+12V`; **`NO1` → `+` Quạt**, **`NO2` → `+` Bơm**, **`NO3` → `+` Đèn LED** (`NC` bỏ trống; dây `-` của cả 3 thiết bị về `0V` chung; nhớ gắn diode `1N5819` ngược cực chống nhiễu cho Quạt và Bơm).

### 3.4. Cảm biến & ESP32 DevKit V1
| Cảm biến | Chân ESP32 | Nguồn | Ghi chú đấu nối |
| :--- | :--- | :--- | :--- |
| **DHT22 #1** (Trong nhà) | `GPIO 4` | `5V` & `GND` | Kiểm tra ngưỡng chịu nhiệt `< 80°C`, không chĩa khò nhiệt trực tiếp |
| **DHT22 #2** (Ngoài / Vùng 2) | `GPIO 18` | `5V` & `GND` | Đo chênh lệch nhiệt độ $\Delta T = T_2 - T_1$ |
| **BH1750FVI** (Ánh sáng) | `SDA=21`, `SCL=22` | `5V` & `GND` | Nối `ADDR → GND` (địa chỉ I2C `0x23`) |
| **Độ ẩm đất V2.0** | `GPIO 34` (`ADC1`) | `5V` & `GND` | `AOUT` qua **cầu phân áp `10kΩ + 10kΩ`** về `GPIO 34` (`≤ 3.3V`) |

---

## 4. Chức năng phần mềm & Bản đồ thanh ghi Modbus (`DB_Modbus_House.HR[0..19]`)

### 4.1. Logic điều khiển trên PLC & Web Dashboard
- **Khởi động an toàn:** Mỗi lần PLC bật nguồn hoặc chuyển `STOP → RUN` (`HR[17] = 0`), `Main [OB1]` tự đưa hệ thống về **`AUTO`** (`AutoMode := TRUE`) tránh giữ trạng thái `MANUAL` cũ.
- **Chế độ `AUTO` mặc định của PLC:**
  - **Quạt (`Q0.0`):** Bật khi `T1 ≥ 30.0°C`, tắt khi `T1 ≤ 28.0°C` *(hoặc chạy PI PWM `10s` nếu bật `PidEnable`)*.
  - **Bơm (`Q0.1`):** Bật khi đất `≤ 40%`, tắt khi `≥ 65%`, **khóa cứng bởi Phao `I0.0 = 1`** (chống chạy khô) và giới hạn chạy tối đa **`40 giây`** liên tục.
  - **Đèn LED (`Q0.3`):** Bật khi ánh sáng `≤ 500 Lux`, tắt khi `≥ 1200 Lux`.
- **Chức năng mở rộng trực tiếp trên Web Dashboard ESP32 (`http://192.168.1.201` / `http://houseplc.local`):**
  - **Điều khiển tay / Auto tức thì:** Chọn **`AUTO`** / **`MANUAL`**, bật/tắt độc lập **Quạt 12V**, **Bơm 12V** (vẫn khóa an toàn Phao), **Đèn LED 12V**, **Tắt hết**, **Reset cảnh báo**.
  - **Hẹn giờ tưới tự động (đồng hồ NTP `UTC+7` + đồng bộ giờ trình duyệt):** Mặc định Lịch 1 **`06:00`** sáng, Lịch 2 **`17:00`** chiều, thời gian tưới **`15 giây`** (tùy chỉnh `3–120s`, tự bỏ qua nếu đất đã `≥ 65%`), có nút **Tưới thử ngay theo lịch** và lưu vĩnh viễn vào Flash NVS ESP32.
  - **Cài đặt 6 ngưỡng tự động trực tiếp trên Web:** Đổi ngưỡng Bật/Tắt của **Quạt (`°C`)**, **Bơm (`%` đất)**, **Đèn (`Lux`)** → lưu Flash ESP32 và áp dụng ngay không cần nạp lại PLC; có nút khôi phục **Mặc định PLC (`30/28°C | 40/65% | 500/1200lx`)**.

### 4.2. Bản đồ thanh ghi Modbus TCP (`Port 502`, Unit ID `1`)
| Thanh ghi | Hướng | Ý nghĩa |
| :--- | :--- | :--- |
| `HR[0..5]` | ESP32 → PLC | `T1×10`, `H1×10`, `T2×10`, `H2×10`, `Lux`, `Soil_%` |
| `HR[6]` | ESP32 → PLC | Giá trị ADC thô của cảm biến đất (`0..4095`) |
| `HR[7]` | ESP32 → PLC | Cờ sensor OK (`b0`: DHT1, `b1`: DHT2, `b2`: BH1750, `b3`: Soil) |
| `HR[8]` | ESP32 → PLC | Heartbeat tăng mỗi giây (Watchdog `5s` trên PLC) |
| `HR[9]` | ESP32 → PLC | Lệnh từ Web Dashboard (`b0`: AutoMode, `b1`: ManFan, `b2`: ManPump, `b3`: ManLight, `b4`: AlarmReset, `b8..11`: Seq `1..15`) |
| `HR[10]` | PLC → ESP32 | Trạng thái (`b0`: Quạt, `b1`: Bơm, `b3`: Đèn LED, `b4`: Phao, `b5`: Auto, `b6`: PI, `b7`: Lịch tưới PLC) |
| `HR[11]` | PLC → ESP32 | Cảnh báo (`b0`: Cạn nước, `b1`: Quá nhiệt, `b2`: Mất ESP32, `b3`: Lỗi cảm biến, `b4`: Timeout bơm, `b5`: Quá lạnh) |
| `HR[12..15]` | PLC → ESP32 | `PI_%`, `ΔT×10`, `TargetTemp×10`, `InBand_%×10` |
| `HR[16..17]` | Nội bộ PLC | `HR[16]`: lưu `PrevWebSeq`; `HR[17]`: cờ khởi động lần đầu luôn về `AUTO` |

---

## 5. Hướng dẫn nạp code & cài đặt từng phần

### 5.1. Nạp firmware ESP32 (Arduino CLI / Arduino IDE)
```powershell
arduino-cli compile --fqbn esp32:esp32:esp32 .\esp32_house
arduino-cli upload -p COM5 --fqbn esp32:esp32:esp32 .\esp32_house
```
- Sau khi nạp xong, vào `http://192.168.1.201` (hoặc `http://houseplc.local`) để theo dõi thông số, hiệu chuẩn **`Chốt điểm KHÔ (0%)`** / **`Chốt điểm ƯỚT (100%)`**, tải **`greenhouse_log.csv`**, cài lịch tưới và ngưỡng điều khiển.

### 5.2. Nạp PLC S7-1200 (TIA Portal V17 / Openness)
- **Cách 1 (TIA Portal GUI):** Mở [House_PLC_Ready_V17/House_PLC_Ready_V17.ap17](House_PLC_Ready_V17/House_PLC_Ready_V17.ap17) → Compile → Download xuống `192.168.1.200`. *(Nếu dùng lịch RTC nội bộ PLC, vào `Online & diagnostics -> Functions -> Set time -> Take from PG/PC -> Apply`.)*
- **Cách 2 (Tự động qua CLI):** Đóng TIA Portal (hoặc bấm `Yes to all` khi hộp thoại Openness hiện lên) và chạy `TiaDeploy.exe USB2.0` (chi tiết tại [docs/HUONG_DAN_NAP_TIA_V16_KHI_BI_LAG.md](docs/HUONG_DAN_NAP_TIA_V16_KHI_BI_LAG.md)).

### 5.3. Nạp màn hình HMI Weinview `MT8071iE` (EasyBuilder Pro)
1. Mở [screen/EBProject1.emtp](screen/EBProject1.emtp) bằng **EasyBuilder Pro (`V6.10.02.497`)**.
2. Kiểm tra driver `Siemens S7-1200/S7-1500 (Absolute Addressing) (Ethernet)` trỏ về IP PLC **`192.168.1.200`**, Port **`102`**:
   - **Bit Lamp:** Phao (`I-0`), Quạt (`Q-0`), Bơm (`Q-1`), Đèn (`Q-3`). *(Trong tab `Label`, nhớ tích **`Use same label for all states`** để cả `State 0` và `State 1` hiển thị đúng tên nút.)*
   - **Numeric (`DB1` — `DB_Modbus_House`):** `T1` (`DB1-0`), `H1` (`DB1-2`), `T2` (`DB1-4`), `H2` (`DB1-6`), `Lux` (`DB1-8`), `Soil%` (`DB1-10`).
3. **Compile & Download:** Vào `Language & Font -> Font Management`, đổi mọi font biến thiên Windows 11 (như `Bahnschrift`) sang **`Arial`**, rồi bấm `Compile` → `Download (PC->HMI)` tới IP **`192.168.1.100`** (mật khẩu mặc định `111111`, Port `20248` hoặc `8000`).
   - *Nếu màn hình cũ báo `error : password error`:* Ngắt nguồn 24V HMI, mở nắp **`DIP SW`** sau lưng gạt **`SW1 = ON`** (`2,3,4 = OFF`), bật nguồn chạm các dấu `+` cân chỉnh cảm ứng và chọn `Yes` reset mật khẩu về `111111`, tắt nguồn gạt `SW1` về `OFF` rồi bật lại để nạp.

---

## 6. Xử lý nhanh các sự cố thường gặp & Đổi Wi-Fi khi mang đi demo

- **Web báo `BAT` nhưng Quạt / Bơm / Đèn ngoài mạch không chạy:**
  1. Kiểm tra **nút STOP nấm đỏ** có đang bị nhấn xuống không (xoay nhẹ theo mũi tên để nảy lên cho thông mạch `DC+` bo Relay).
  2. Kiểm tra 2 ốc đầu bên trái hàng `X12` PLC: **`3L+` (`+24V`)** và **`3M` (`0V`)**.
  3. Kiểm tra jumper kênh tương ứng trên bo Relay phải gạt sang **`H` (`HIGH`)**, dây `+12V` phải nối đủ cả **`COM1, COM2, COM3`**, và đúng cực **`+ / -`** của Quạt / Bơm / LED 12V.
- **Đất rất khô (`<= 40%`) nhưng Bơm không chạy:** Kiểm tra **Phao CTP5 (`I0.0`)** có đang báo `CAN NUOC` không (đèn `.0` hàng `DI a` trên PLC phải sáng xanh khi có nước, và chân `1M` phải nối `0V`).
- **Quạt Auto không quay dù trời nóng:** Kiểm tra dưới ô `DHT22 #1 (GPIO 4)` trên Web có hiện `GPIO4 OK` hay `LOI/CHUA CAM` (tránh thổi khò nhiệt trực tiếp quá `80°C` làm treo/hỏng cảm biến).
- **Chuyển sang Wi-Fi / mạng nhà khách mới (KHÔNG cần mua thêm Router — giải pháp `0đ`):**
  1. **Nối dây LAN:** Cắm 1 sợi dây mạng LAN từ Modem Wi-Fi sẵn có của nhà khách vào **Switch 5 cổng `LS1005`** trong tủ.
  2. **ESP32 (Tự động DHCP + Tự tìm PLC `.200`):**
     - Từ bản code mới nhất của [esp32_house.ino](esp32_house/esp32_house.ino), ESP32 mặc định chạy **DHCP** (tự nhận đúng lớp mạng của Wi-Fi nhà khách) và tự ghép đuôi **`.200`** của lớp mạng đó làm IP PLC (`Tu dong tim IP PLC (.200 theo mang Wi-Fi hien tai)`).
     - Bắt Wi-Fi **`ESP32-HOUSE-SETUP`** (`12345678`) → vào `http://192.168.4.1` → điền **Tên Wi-Fi + Mật khẩu nhà khách**, xóa trống ô `IP tĩnh` (hoặc bấm nút **`Che do Tu dong DHCP + PLC (.200)`**) → Lưu, rồi mở lại Web qua **`http://houseplc.local`**.
  3. **PLC S7-1200 & HMI (chỉ cần đổi nếu nhà khách KHÔNG phải dải `192.168.1.x`):**
     - *Nếu Modem nhà khách đang là `192.168.1.x` (đa số Viettel/FPT/VNPT):* **Giữ nguyên PLC & HMI, không cần làm gì thêm!**
     - *Nếu Modem nhà khách là dải khác (ví dụ `192.168.110.x`):* Chạy đúp file [doi_mang_khach.bat](doi_mang_khach.bat) (tự dò dải mạng đang kết nối và gọi `TiaDeploy.exe AUTO 192.168.<X>.200` đổi IP PLC trong 1 click), đồng thời đổi IP HMI sang `192.168.<X>.100` (bật DHCP trên màn hình cảm ứng) và trỏ IP PLC trong EasyBuilder Pro về `192.168.<X>.200`.
  - *(Tùy chọn thương mại nếu muốn giao ship xa không cần đụng Laptop bao giờ: gắn 1 cục Router Wi-Fi ~200k cố định trong tủ đặt sẵn `192.168.1.1` / `VIETSET_TECH` để cả PLC + HMI + ESP32 giữ nguyên mãi mãi.)*

---

## 7. File Log đánh giá CSV (`/api/history.csv`)

ESP32 lưu vòng **60 phút** gần nhất (`10s`/mẫu) và xuất file `greenhouse_log.csv` gồm các cột:
`Time_s, T1_C, H1_Pct, T2_C, H2_Pct, Lux, Soil_Pct, Fan, Pump, Light, FloatOk, Auto, PI_Pct, InBand_Pct, AlarmsHex`.
