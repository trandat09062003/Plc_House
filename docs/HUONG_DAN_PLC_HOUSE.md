# Hướng Dẫn Đấu Nối, Nạp Code & Vận Hành Nhà Kính Thông Minh (`PLC_House`)

Đồng bộ 100% giữa phần cứng thực tế, firmware ESP32 ([esp32_house.ino](../esp32_house/esp32_house.ino)), sơ đồ nguyên lý schematic ([so_do_dau_noi.html](../so_do_dau_noi.html)), PLC Siemens S7-1200 ([plc_s7_1200_house.scl](../plc_s7_1200_house.scl)) và tài liệu HMI ([HMI_VA_DANH_GIA_MO_HINH.md](./HMI_VA_DANH_GIA_MO_HINH.md)).

---

## 1. Thông số PLC thực tế của bạn (TIA Portal V17)
- **PLC:** `CPU 1214C DC/DC/DC`
- **Article number:** `6ES7 214-1AG40-0XB0`
- **Firmware:** `V4.3.1`
- **IP Address:** `192.168.0.2` (Subnet `255.255.255.0`)

---

## 2. Đấu nối phần cứng tóm tắt & Lưu ý kiểm tra mô hình thực tế

### A. Khối nguồn & PLC S7-1200
1. **Nguồn tổ ong `24VDC` ($\ge 3\text{A}$):**
   - Cấp vào cụm **`24VDC` ngoài cùng bên trái** trên PLC: `L+` $\leftarrow +24\text{V}$, `M` $\leftarrow 0\text{V}$.
   - Cấp vào **`3L+` (`+24V`)** và **`3M` (`0V`)** ở cụm `X12` (`24VDC OUTPUTS`, góc dưới bên phải PLC).
   - Cấp vào `IN+` / `IN-` của **Buck `LM2596HVS`** $\rightarrow$ chỉnh VOM ra đúng **`12.0V`** trước khi nối tải.
   - Cấp vào **Hạ áp `5V`** $\rightarrow$ cấp chân **`VIN`** (`+5V`) và **`GND`** của **ESP32**.
   - **Nối chung mass (`0V / GND`)** giữa nguồn `24V`, `12V`, `5V` và `GND` ESP32.
2. **Ngõ vào số PLC (`1M = 0V`):**
   - **Phao mực nước `CTP5`:** 1 dây $\rightarrow +24\text{V}$, 1 dây $\rightarrow$ **`I0.0`** (đủ nước = `1`, cạn nước = `0` để khóa bơm).
   - **Công tắc `Auto / Manual`:** 1 dây $\rightarrow +24\text{V}$, 1 dây $\rightarrow$ **`I0.1`** (hoặc gán Tag HMI `DB_HMI_House.AutoMode`).
3. **Ngõ ra số PLC qua Module Relay đóng tải `12V` (3 kênh: Quạt, Bơm, Đèn LED — không dùng phun sương):**
   - **Lưu ý cực kỳ quan trọng với module relay màu đỏ trên DIN rail của bạn:** Kiểm tra chữ in trên lưng cục relay màu xanh dương (`05VDC`, `12VDC` hay `24VDC`). Nếu là loại `05VDC`/`12VDC`, **KHÔNG cấp thẳng +24V** từ PLC vào chân `VCC/IN` của mạch đỏ (sẽ cháy opto/relay) — phải cấp đúng `5V/12V` cho mạch relay và dùng tầng đệm trở/opto hoặc đổi sang relay `24VDC`.
   - Khi đóng tải `12V`: chân `COM` của các relay nối `+12V` (`LM2596HVS`), chân `NO` nối cực `(+)` tải, cực `(-)` tải về `0V`.
   - `Q0.0`: **Quạt `12V`** (+ Diode `1N5819`) | `Q0.1`: **Bơm `RS385`** *(bắt buộc hàn Diode `1N5819/1N4007` ngược cực + tụ gốm `100nF` sát motor)* | `Q0.2`: *(bỏ trống)* | `Q0.3`: **Đèn LED**.

### B. Cảm biến đấu vào ESP32 (Bus nguồn `5V`, tín hiệu về ESP32 `≤ 3.3V`)
| Thiết bị | Chân trên ESP32 | Nguồn nuôi | Ghi chú |
| :--- | :--- | :--- | :--- |
| **DHT22 #1 (Trong nhà)** | `GPIO 4` | `5V` & `GND` | Dùng mạch kéo lên `3.3V` hoặc phân áp `10k/20k` ở DATA |
| **DHT22 #2 (Ngoài / Vùng 2)** | `GPIO 18` | `5V` & `GND` | Nt — đọc nhiệt độ / độ ẩm vùng 2 |
| **BH1750FVI (Ánh sáng)** | `SDA=GPIO 21`, `SCL=GPIO 22` | `5V` & `GND` | Module GY-302 có ổn áp `3.3V`; `ADDR → GND` (`0x23`) |
| **Độ ẩm đất V2.0 / V1.2** | `GPIO 34` (`ADC1`) | **`5V` & `GND`** | Đấu `AOUT` qua **cầu phân áp `10kΩ + 10kΩ`** xuống `GPIO 34` để bảo vệ ADC |

---

## 3. Nạp code ESP32 & Cấu hình Wi-Fi / PLC / IoT
```powershell
# 1. Biên dịch & nạp code ESP32 (không cần cài thêm thư viện ngoài)
arduino-cli compile --fqbn esp32:esp32:esp32 C:\Users\Public\Documents\Altium\08052026\PLC_House\esp32_house
arduino-cli upload -p COM3 --fqbn esp32:esp32:esp32 C:\Users\Public\Documents\Altium\08052026\PLC_House\esp32_house

# 2. Mở Serial Monitor (115200 baud) hoặc kết nối Wi-Fi "ESP32-HOUSE-SETUP" (pass: 12345678 -> http://192.168.4.1):
STATUS
SET_WIFI:TenWifi,MatKhau
SET_PLC:192.168.0.2,502
CAL_DRY                   # Chốt giá trị 0% khi cảm biến đất để khô
CAL_WET                   # Chốt giá trị 100% khi nhúng nước / đất bão hòa
```
Trên giao diện Web ESP32 (`http://<IP_ESP32>`), bạn có thêm:
- **Đồ thị thời gian thực + Nút tải `greenhouse_log.csv`** (lưu sẵn 60 phút gần nhất, 10s/mẫu).
- **Cấu hình IoT (tùy chọn):** MQTT Broker/Topic và Telegram Bot Token/Chat ID để nhận cảnh báo từ xa.

---

## 4. Nạp khối `MB_SERVER` & `FB_Greenhouse_Control` trên TIA Portal V17
1. Đưa PLC **`CPU 1214C DC/DC/DC` (`6ES7 214-1AG40-0XB0`, `V4.3`, IP `192.168.0.2`)** vào Project (`Online access` $\rightarrow$ `Upload device as new station` hoặc `Devices & networks` $\rightarrow$ `Hardware catalog`).
2. Import **1 file duy nhất** [plc_s7_1200_house.scl](../plc_s7_1200_house.scl) vào **External source files $\rightarrow$ Chuột phải $\rightarrow$ Generate blocks from source** $\rightarrow$ TIA sẽ **tự động sinh ra cả 4 khối**:
   - **`DB_Modbus_House`** *(đã tự tắt `Optimized block access` và khai báo `HR : Array[0..19] of Word`)*
   - **`DB_MB_Conn`** *(đã điền sẵn `Cfg : TCON_IP_v4` với `LocalPort = 502`)*
   - **`DB_HMI_House`** *(đầy đủ biến cài đặt ngưỡng, PI, lịch tưới)*
   - **`FB_Greenhouse_Control`** *(khối logic điều khiển hoàn chỉnh)*
3. Trong **`Main [OB1]`**:
   - Gọi **`MB_SERVER`**: `DISCONNECT := FALSE`, `MB_HOLD_REG := "DB_Modbus_House".HR`, `CONNECT := "DB_MB_Conn".Cfg`.
   - Gọi **`FB_Greenhouse_Control`**: nối `i_FloatOk := "I0.0"`, `i_AutoMode := "DB_HMI_House".AutoMode`, các ngõ ra `q_Fan := "Q0.0"`, `q_Pump := "Q0.1"`, `q_Light := "Q0.3"`, `io_HR := "DB_Modbus_House".HR`, và các thông số cài đặt từ `"DB_HMI_House"`.
4. Bấm **Compile $\rightarrow$ Download to device** (`PN/IE` $\rightarrow$ `USB2.0 Ethernet Adapter #2` $\rightarrow$ chọn PLC `192.168.0.2` $\rightarrow$ **Load** $\rightarrow$ tích **Start module** $\rightarrow$ **Finish**).
5. *(Lưu ý cho Lịch tưới RTC)*: Vào **Online & diagnostics $\rightarrow$ Functions $\rightarrow$ Set time of day** trong TIA Portal V17 để đồng bộ giờ thực của PLC đúng với giờ máy tính.
