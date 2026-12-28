# Hướng Dẫn Nạp PLC S7-1200 Bằng TIA Portal V16 Khi Bị Lag / Treo Catalog

Tài liệu ghi lại toàn bộ cách xử lý khi **TIA Portal V16** (đặc biệt bản gốc `1600.0.3102.1`) bị treo cứng (`Not Responding`, `CPU = 0%`) trên Windows 11 / CPU Intel thế hệ 12–14 lúc mở mục chọn CPU (`Add new device`, `Unspecified CPU 1200`, hoặc `Hardware catalog`), và cách dùng **TIA Openness** để tạo project + nạp thẳng code xuống PLC mà không cần đụng tới giao diện bị treo.

---

## 1. Dấu hiệu & Nguyên nhân gốc

- **Biểu hiện:** Mở Portal View / Project View / Online & diagnostics bình thường, nhưng cứ bấm mở `CPU 1214C DC/DC/DC`, `Unspecified CPU 1200` hoặc gõ tìm kiếm trong `Hardware catalog` là cửa sổ TIA đứng im mãi.
- **Nguyên nhân:**
  1. Xung đột render giao diện WPF/WinForms (`HwcnMetaService`) của TIA V16 bản cũ trên Windows 11 Build mới (`24H2`/`26300`) và CPU Intel nhân lai (P-core/E-core).
  2. Mỗi lần đóng ngang bằng nút *End task* thông thường trong Task Manager, tiến trình nền `Siemens.Automation.Portal.exe` hoặc `Siemens.Automation.ObjectFrame.FileStorage.Server.exe` vẫn còn chạy kẹt và giữ khóa thư mục cache `hwcn`.

---

## 2. Bước 1: Dọn sạch tiến trình TIA bị treo & reset cache `hwcn`

Trước khi thao tác lại, chạy PowerShell để tắt sạch các tiến trình Siemens đang kẹt và đổi tên cache phần cứng cũ (để TIA tạo lại cache sạch):

```powershell
Stop-Process -Name "Siemens.Automation.Portal","Siemens.Automation.ObjectFrame.FileStorage.Server" -Force -ErrorAction SilentlyContinue

$hwcnCache = "C:\ProgramData\Siemens\Automation\Portal V16\data\hwcn\33fc840c"
if (Test-Path $hwcnCache) {
    Rename-Item $hwcnCache ("33fc840c.bak_" + (Get-Date -Format "HHmmss"))
}
```

Sau bước này bạn có thể mở lại TIA một lần để kiểm tra xem `Hardware catalog` đã hết treo chưa. Nếu vẫn treo khi chọn CPU `6ES7`, chuyển thẳng sang **Bước 3** dùng TIA Openness.

---

## 3. Bước 2: Dùng sẵn Project đã tạo hoặc tạo lại qua TIA Openness

Trong repo này đã có sẵn thư mục [House_PLC_Ready_V17/House_PLC_Ready_V17.ap17](../House_PLC_Ready_V17/House_PLC_Ready_V17.ap17) chứa đủ `CPU 1214C DC/DC/DC` (`6ES7 214-1AG40-0XB0`, `V4.3`, IP `192.168.0.2`), `Main [OB1]`, `MB_SERVER_DB`, `FB_Greenhouse_Control` và các `DB`. Nếu máy bạn mở được `.ap17` lên bằng TIA Portal V17 mà không chạm vào *Hardware Catalog* thì chỉ việc bấm Compile và Download (`Ctrl + L`).

Nếu muốn **tạo mới project và nạp thẳng xuống PLC từ dòng lệnh** (không cần mở giao diện TIA Portal):

### 3.1. Cấp quyền nhóm `Siemens TIA Openness` (chỉ làm 1 lần)
1. Mở **Command Prompt (Run as administrator)** và chạy:
   ```cmd
   net localgroup "Siemens TIA Openness" %USERNAME% /add
   ```
2. **Sign out (Đăng xuất) Windows rồi Sign in lại** để Windows cập nhật token nhóm quyền mới. (Kiểm tra lại bằng `whoami /groups | findstr Openness`).

### 3.2. Lưu ý kỹ thuật khi viết script Openness cho TIA V17 (và V16)
- Không gọi trực tiếp `Assembly.LoadFrom` trong `AppDomain.AssemblyResolve` của PowerShell mà không chống đệ quy (dễ gây `StackOverflowException` khi tìm file `.resources.dll`).
- Hàm `Main` bắt buộc gắn `[STAThread]` (do đó nên biên dịch bằng `csc.exe` thành file `.exe` x64).
- Địa chỉ I/O vật lý trong mã SCL của `Main [OB1]` viết dạng tuyệt đối không dấu ngoặc kép: `%I0.0`, `%Q0.0`, `%Q0.1`, `%Q0.2`, `%Q0.3`.

### 3.3. Biên dịch & chạy tạo Project + Nạp xuống PLC
Mở PowerShell tại thư mục gốc của repo (`Plc_House`):

```powershell
# 1. Tạo project House_PLC_Ready_V17.ap17 (CPU 1214C, IP 192.168.0.2, import FB & DB)
$api = "C:\Program Files\Siemens\Automation\Portal V17\PublicAPI\V17"
C:\Windows\Microsoft.NET\Framework64\v4.0.30319\csc.exe /nologo /platform:x64 /out:TiaHouseBuilder.exe /r:"$api\Siemens.Engineering.dll" TiaHouseBuilder.cs
.\TiaHouseBuilder.exe

# 2. Sinh Main [OB1] (gọi MB_SERVER + FB_Greenhouse_Control), biên dịch và Download xuống PLC
C:\Windows\Microsoft.NET\Framework64\v4.0.30319\csc.exe /nologo /platform:x64 /out:TiaDeploy.exe /r:"$api\Siemens.Engineering.dll" TiaDeploy.cs
.\TiaDeploy.exe
# Hoặc nạp vào mô phỏng S7-PLCSIM V17:
.\TiaDeploy.exe PLCSIM
```

> Trong quá trình chạy, nếu hộp thoại **TIA Portal Openness Firewall** hiện lên hỏi quyền truy cập, bấm **Yes to all**.

*(Lưu ý: Nếu card mạng Ethernet trên máy khác tên `USB2.0 Ethernet Adapter`, mở file [TiaDeploy.cs](../TiaDeploy.cs) sửa chuỗi tìm kiếm `"USB2.0"` đúng theo tên card mạng của bạn).*

---

## 4. Bước 3: Xử lý lỗi không kết nối được PLC khi Download (`Connect to module PLC_1 failed`)

Sau khi Sign out/Sign in hoặc rút cắm lại cáp mạng, card USB-to-Ethernet trên Windows thường mất IP tạm thời và tự nhận dải APIPA `169.254.x.x`, khiến `TiaDeploy.exe` không tìm thấy PLC `192.168.0.2`.

Kiểm tra và đặt lại IP tĩnh cho card mạng dây (thay `"Ethernet 2"` bằng tên adapter thực tế):

```powershell
# Kiểm tra tên adapter và IP hiện tại
Get-NetAdapter | Where-Object {$_.Status -eq 'Up'}
Get-NetIPAddress -InterfaceAlias "Ethernet 2" -AddressFamily IPv4

# Đặt IP tĩnh cùng lớp 192.168.0.x với PLC (cần quyền Administrator)
netsh interface ip set address name="Ethernet 2" static 192.168.0.100 255.255.255.0

# Kiểm tra ping và cổng S7 (102)
Test-Connection 192.168.0.2 -Count 2
```

---

## 5. Bước 4: Kiểm tra xác nhận cổng Modbus TCP `502` sau khi nạp

Sau khi `TiaDeploy.exe` báo `DOWNLOAD_STATE=Success Errors=0`, kiểm tra trực tiếp bằng PowerShell xem PLC đã mở cổng `502` và trả lời hàm đọc `FC03` chưa:

```powershell
$c = New-Object System.Net.Sockets.TcpClient
$c.ReceiveTimeout = 1500
$c.Connect('192.168.0.2', 502)
$s = $c.GetStream()
[byte[]]$req = 0x00,0x01, 0x00,0x00, 0x00,0x06, 0x01, 0x03, 0x00,0x0A, 0x00,0x06
$s.Write($req, 0, $req.Length)
$buf = New-Object byte[] 64
$n = $s.Read($buf, 0, 64)
Write-Output ("Connected=" + $c.Connected + " Bytes=" + $n + " Hex=" + (($buf[0..($n-1)] | ForEach-Object { $_.ToString('X2') }) -join ' '))
$c.Close()
```

Nếu nhận được `Bytes=21` (ví dụ `00 01 00 00 00 0F 01 03 0C ...`), PLC đã chạy `MB_SERVER` và sẵn sàng nhận dữ liệu từ ESP32.

