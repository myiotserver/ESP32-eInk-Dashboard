# Handoff: ESP32-eInk-Dashboard di Good Display ESP32-L(C02) + GDEY075T7 (PlatformIO)

Dokumen ini merangkum seluruh pekerjaan sebelumnya supaya agent lain bisa melanjutkan di VS Code pada perangkat berbeda. Bahasa pengguna: **Bahasa Indonesia**. Pengguna **tidak memakai Arduino IDE**; target flashing adalah **PlatformIO di VS Code** (ESP-IDF murni sudah dipertimbangkan dan ditolak, lihat bagian 4).

Tanggal pekerjaan: 19 November 2026.

---

## 1. Tujuan

Menjalankan repo https://github.com/VoIPshare/ESP32-eInk-Dashboard (dashboard e-paper berbasis ESP32 + GxEPD2) pada kit Good Display ESP32-L(C02) dengan panel GDEY075T7, dengan kabel e-paper disambung lewat **header pin kuning** (bukan header P5 "Connect with Connector Board"), karena enclosure pengguna tidak muat konektor P5.

## 2. Hardware dan wiring

**Perangkat**
- Kit: Good Display **ESP32-L(C02)** = mainboard ESP32-L (modul ESP32-WROOM-32D, USB Type-C 5V, USB-serial **CH340**, tombol Reset, font chip GT30L32S4W, flash W25Q16) + adapter **DESPI-C02**.
- Panel: **GDEY075T7**, 7.5" hitam-putih, 800x480 (dari `Display_EPD_W21.h` kode demo pengguna). IC controller diduga **UC8179** (dari pengetahuan umum, belum dicek ke datasheet panel).
- Di PDF kit, board dipilih sebagai **"WEMOS LOLIN32"**, upload 921600 baud.
- Switch DIP **RESE** di DESPI-C02: **0.47** untuk IC seri UC (UC8151D/UC8276/UC8179), **3** untuk seri SSD dan e-paper 4 warna (PDF kit). Untuk panel ini seharusnya 0.47; salah posisi membuat panel tidak refresh.
- Kabel dari DESPI-C02 ke header kuning sebaiknya pendek (sekitar 15 cm atau kurang).

**Pemetaan pin (sama dengan demo bawaan, hanya dipindah dari P5 ke header kuning)**

| Sinyal e-paper | Makro di demo | GPIO | Pin di header kuning |
|---|---|---|---|
| BUSY | `A14` | 13 | **T4** |
| RES | `A15` | 12 | **T5** |
| D/C | `A16` | 14 | **T6** |
| CS | `A17` | 27 | **T7** |
| SCK | SPI default | 18 | **SCK** |
| SDI (MOSI) | SPI default | 23 | **MOSI** |
| VCC | n/a | n/a | **3V3** (bukan 5V) |
| GND | n/a | n/a | **GND** |

Sumber kepercayaan data ini:
- Makro `A14`..`A17` berasal dari file pengguna `Display_EPD_W21_spi.h` (terverifikasi).
- Konversi `A14..A17` ke GPIO 13/12/14/27 berasal dari ingatan tentang varian LOLIN32 Arduino-ESP32 (**belum diverifikasi** dari `pins_arduino.h`). Hasilnya konsisten dengan label T4..T7 pada gambar board.
- Label header kuning ke GPIO hanya dibaca dari foto board pada dokumentasi kit, bukan dari skematik. **Cek dengan skematik atau multimeter (continuity) sebelum menyalakan.**
- Pada awal percakapan, tebakan GPIO default P5 sempat salah (dikoreksi setelah membaca kode demo). Jangan memakai nomor GPIO dari tebakan, hanya dari tabel di atas.

**Catatan pin ESP32 pada board ini**
- GPIO 6 sampai 11 (header P10: CLK, CMD, SD0..SD3) terhubung ke flash internal. **Jangan dipakai.**
- GPIO 34, 35, 36, 39 hanya input.
- GPIO 0, 2, 12, 15 adalah strapping pin. RES memakai GPIO12 (sama dengan demo bawaan, biasanya aman). Jika board gagal boot dengan e-paper terpasang, cabut kabel RES saat power-on.
- GPIO 1/3 adalah TX/RX (serial/USB), hindari.
- Karena e-paper disambung langsung ke 3V3 lewat DESPI-C02, jumper P3 tidak lagi berperan untuk daya papan adapter.

## 3. Hasil analisis repo (commit `8d0a66b`, 12 Oktober 2026)

Repo di-clone dan file-nya dibaca langsung.

- Stack: Arduino sketch (`ESP32-eInk-Dashboard.ino` + beberapa `.cpp`), **GxEPD2 1.6.8**, Adafruit GFX 1.12.5, Adafruit BusIO 1.17.4, ArduinoJson 7.4.3, PubSubClient 2.8, **Arduino-ESP32 core 3.3.7** (dari `sketch.yaml`).
- Driver layar: `GxEPD2_BW<GxEPD2_750_T7, HEIGHT>` (`USE_COLORDISPLAY 0`). Belum dites di hardware pengguna dengan GDEY075T7.
- Pin: `struct PinConfig {epdCs, epdDc, epdRst, epdBusy, epdSck, epdMosi, displayPower, battery, demoButton}`. Preset: Waveshare, ESP32 default, C6, C6 SuperMini, **Custom**. Custom disimpan di NVS (`Preferences`), form setup web sudah mendukung **semua** pin termasuk SCK/MOSI, kolom kosong = tidak dipakai.
- Preset bawaan "ESP32" memakai `{15,27,26,25,13,14,4,35,33}` (CS,DC,RST,BUSY,SCK,MOSI,power,battery,button). **Bentrok dengan wiring pengguna** (GPIO13/14 dipakai sebagai BUSY/D/C), jangan dipilih.
- Inisialisasi: `SPI.begin(sck, -1, mosi, cs)` lalu `display.init(115200, initialRefresh, 2, false)`.
- `displayPower` opsional: jika tidak diisi, pin tidak disentuh (`gpio_hold_en` hanya jika diisi). Pada kit ini daya panel langsung dari 3V3, jadi dikosongkan.
- Tombol (`demoButton`): `pinMode(INPUT_PULLUP)` dan level **HIGH dianggap ditekan**; wake dari deep sleep lewat `ext1` ANY_HIGH; tahan 2 detik = reboot, tahan 4 detik = mode setup AP. Akibatnya pin yang tidak tersambung akan terbaca "ditekan" dan masuk mode setup. Karena itu pada preset baru tombol **dikosongkan**. Jika kelak dipasang tombol: pakai modul TTP223 atau tombol ke 3V3 dengan resistor pull-down sekitar 4,7 kOhm; GPIO33 (header A5) cocok (pin RTC).
- Baterai (`battery`): opsional, dibaca dengan `analogReadMilliVolts`. Dikosongkan.
- `partitions.csv`: layout **4 MB** (`app0` di 0x10000 ukuran 0x360000, coredump sampai 0x400000). LOLIN32 punya 4 MB, cocok.
- Pola siklus: bangun, ambil data, refresh layar, `powerOff()` atau `hibernate()` (full refresh tiap `60*24` boot), deep sleep dengan timer.
- Setup awal (README): perangkat membuka AP Wi-Fi **`Dashboard-Setup`**, buka `http://192.168.4.1`, isi Wi-Fi, timezone (POSIX, mis. `WIB-7`, `WITA-8`, `WIT-9`), widget, dan **Pin Preset**.

## 4. Keputusan dan alasan

- **PlatformIO + framework Arduino dengan platform pioarduino**, bukan ESP-IDF murni: repo bergantung pada library Arduino (GxEPD2, Adafruit GFX, WebServer, Preferences, HTTPClient). ESP-IDF murni berarti menulis ulang sebagian besar kode.
- **pioarduino**, bukan platform `espressif32` resmi: repo butuh Arduino-ESP32 3.x, sedangkan platform resmi PlatformIO berhenti di 2.0.17. `platform-espressif32` rilis `55.03.37` ter-resolve ke core 3.3.7 (terverifikasi dari log).
- Menambah **preset pin baru** (bukan hanya mengandalkan form Custom) supaya pin langsung benar setelah flash tanpa input manual.
- Yang dikirim ke pengguna adalah **patch + platformio.ini**, bukan salinan seluruh repo (repo tidak memiliki file LICENSE).

## 5. Deliverable (isi lengkap, siap pakai)

### 5.1 `esp32l-gooddisplay.patch` (dibuat dengan `git diff` terhadap commit `8d0a66b`)

Menambah enum `Esp32GoodDisplay`, preset `{27, 14, 12, 13, 18, 23, -1, -1, -1}` (CS, DC, RST, BUSY, SCK, MOSI, power, battery, button), flag `-DDEFAULT_PIN_PRESET_ESP32_GOODDISPLAY`, dan menambahkannya ke dropdown dan daftar JS di halaman setup.

```diff
diff --git a/ESP32-eInk-Dashboard.ino b/ESP32-eInk-Dashboard.ino
index aabee2e..1fb80aa 100644
--- a/ESP32-eInk-Dashboard.ino
+++ b/ESP32-eInk-Dashboard.ino
@@ -147,6 +147,7 @@ const char* pinPresetValue(PinPreset preset) {
     case PinPreset::Esp32Default: return "esp32";
     case PinPreset::Esp32C6Default: return "esp32_c6";
     case PinPreset::Esp32C6SuperMini: return "esp32_c6_supermini";
+    case PinPreset::Esp32GoodDisplay: return "esp32_gooddisplay";
     case PinPreset::Custom:
     default: return "custom";
   }
@@ -158,6 +159,7 @@ const char* pinPresetLabel(PinPreset preset) {
     case PinPreset::Esp32Default: return "ESP32";
     case PinPreset::Esp32C6Default: return "ESP32 C6";
     case PinPreset::Esp32C6SuperMini: return "ESP32-C6 SuperMini";
+    case PinPreset::Esp32GoodDisplay: return "ESP32-L (Good Display C02)";
     case PinPreset::Custom:
     default: return "Custom";
   }
@@ -182,6 +184,7 @@ PinPreset parsePinPreset(const String& value) {
   if (value == "esp32") return PinPreset::Esp32Default;
   if (value == "esp32_c6") return PinPreset::Esp32C6Default;
   if (value == "esp32_c6_supermini" || value == "esp32_c6_mini") return PinPreset::Esp32C6SuperMini;
+  if (value == "esp32_gooddisplay") return PinPreset::Esp32GoodDisplay;
   if (value == "custom") return PinPreset::Custom;
   return DEFAULT_PIN_PRESET;
 }
@@ -379,6 +382,7 @@ String buildPage()
     PinPreset::Esp32Default,
     PinPreset::Esp32C6Default,
     PinPreset::Esp32C6SuperMini,
+    PinPreset::Esp32GoodDisplay,
     PinPreset::Custom
   };
   for (PinPreset preset : presets) {
@@ -392,13 +396,14 @@ String buildPage()
   }
 
   String pinPresetJs;
-  pinPresetJs.reserve(1400);
+  pinPresetJs.reserve(1700);
   appendFormat(pinPresetJs, R"rawliteral(
 const presetPins = {
   "esp32_waveshare": { epdCs:%d, epdDc:%d, epdRst:%d, epdBusy:%d, epdSck:%d, epdMosi:%d, displayPower:%d, battery:%d, demoButton:%d },
   "esp32": { epdCs:%d, epdDc:%d, epdRst:%d, epdBusy:%d, epdSck:%d, epdMosi:%d, displayPower:%d, battery:%d, demoButton:%d },
   "esp32_c6": { epdCs:%d, epdDc:%d, epdRst:%d, epdBusy:%d, epdSck:%d, epdMosi:%d, displayPower:%d, battery:%d, demoButton:%d },
-  "esp32_c6_supermini": { epdCs:%d, epdDc:%d, epdRst:%d, epdBusy:%d, epdSck:%d, epdMosi:%d, displayPower:%d, battery:%d, demoButton:%d }
+  "esp32_c6_supermini": { epdCs:%d, epdDc:%d, epdRst:%d, epdBusy:%d, epdSck:%d, epdMosi:%d, displayPower:%d, battery:%d, demoButton:%d },
+  "esp32_gooddisplay": { epdCs:%d, epdDc:%d, epdRst:%d, epdBusy:%d, epdSck:%d, epdMosi:%d, displayPower:%d, battery:%d, demoButton:%d }
 };
 let previousPinPreset = "%s";
   )rawliteral",
@@ -438,6 +443,15 @@ let previousPinPreset = "%s";
     makePinPreset(PinPreset::Esp32C6SuperMini).displayPower,
     makePinPreset(PinPreset::Esp32C6SuperMini).battery,
     makePinPreset(PinPreset::Esp32C6SuperMini).demoButton,
+    makePinPreset(PinPreset::Esp32GoodDisplay).epdCs,
+    makePinPreset(PinPreset::Esp32GoodDisplay).epdDc,
+    makePinPreset(PinPreset::Esp32GoodDisplay).epdRst,
+    makePinPreset(PinPreset::Esp32GoodDisplay).epdBusy,
+    makePinPreset(PinPreset::Esp32GoodDisplay).epdSck,
+    makePinPreset(PinPreset::Esp32GoodDisplay).epdMosi,
+    makePinPreset(PinPreset::Esp32GoodDisplay).displayPower,
+    makePinPreset(PinPreset::Esp32GoodDisplay).battery,
+    makePinPreset(PinPreset::Esp32GoodDisplay).demoButton,
     pinPresetValue(activePinPreset)
   );
 
diff --git a/configure.h b/configure.h
index 2174d2b..1c18a52 100644
--- a/configure.h
+++ b/configure.h
@@ -67,6 +67,7 @@ enum class PinPreset : uint8_t {
   Esp32Default,
   Esp32C6Default,
   Esp32C6SuperMini,
+  Esp32GoodDisplay,
   Custom
 };
 
@@ -80,6 +81,12 @@ inline constexpr PinConfig makePinPreset(PinPreset preset) {
       return PinConfig{4, 20, 21, 22, 7, 5, 1, PIN_UNASSIGNED, 2};
     case PinPreset::Esp32Default:
       return PinConfig{15, 27, 26, 25, 13, 14, 4, 35, 33};
+    case PinPreset::Esp32GoodDisplay:
+      // Good Display ESP32-L(C02) kit wired through the yellow headers:
+      // CS=T7(27) DC=T6(14) RST=T5(12) BUSY=T4(13) SCK=18 MOSI=23.
+      // Display power, battery and button are not used (button pin must stay unassigned
+      // unless a TTP223 / pulled-down button is wired, see README).
+      return PinConfig{27, 14, 12, 13, 18, 23, PIN_UNASSIGNED, PIN_UNASSIGNED, PIN_UNASSIGNED};
     case PinPreset::Custom:
     default:
       return PinConfig{
@@ -93,7 +100,9 @@ inline constexpr PinConfig makePinPreset(PinPreset preset) {
 // Example override before the display is first touched:
 //   applyPinPreset(PinPreset::Esp32Default);
 //   setCustomPinConfig({15, 27, 26, 25, 13, 14, 4, 35, PIN_UNASSIGNED});
-#if defined(DEFAULT_PIN_PRESET_ESP32_WAVESHARE)
+#if defined(DEFAULT_PIN_PRESET_ESP32_GOODDISPLAY)
+inline constexpr PinPreset DEFAULT_PIN_PRESET = PinPreset::Esp32GoodDisplay;
+#elif defined(DEFAULT_PIN_PRESET_ESP32_WAVESHARE)
 inline constexpr PinPreset DEFAULT_PIN_PRESET = PinPreset::Esp32Waveshare;
 #elif defined(DEFAULT_PIN_PRESET_ESP32)
 inline constexpr PinPreset DEFAULT_PIN_PRESET = PinPreset::Esp32Default;
```

### 5.2 `platformio.ini` (letakkan di root repo)

```ini
; PlatformIO project for ESP32-eInk-Dashboard on Good Display ESP32-L(C02) + GDEY075T7 (7.5" 800x480 B/W)
;
; NOTE: the repo needs Arduino-ESP32 core 3.x. The official "espressif32" platform stops at
; core 2.0.17, so this file uses the pioarduino fork (Arduino-ESP32 3.3.x).

[platformio]
src_dir = .
default_envs = esp32l_c02

[env:esp32l_c02]
platform = https://github.com/pioarduino/platform-espressif32/releases/download/55.03.37/platform-espressif32.zip
framework = arduino
; "WEMOS LOLIN32" as in the Good Display PDF (4 MB flash, matches partitions.csv)
board = lolin32
board_build.partitions = partitions.csv

monitor_speed = 115200
upload_speed = 921600

; Only compile the sketch + .cpp files in the repo root (skip .git, .pio, fonts/, images/ ...)
build_src_filter =
    -<*>lInfo.cpp>
    +<monthView.cpp>
    +<dash_zigbee.cpp>

build_flags =
    -DDEFAULT_PIN_PRESET_ESP32_GOODDISPLAY
    -DCORE_DEBUG_LEVEL=0

; Zigbee is only supported by the ESP32-C6 build in this project.
lib_ignore = Zigbee

lib_deps =
    zinggjm/GxEPD2@1.6.8
    adafruit/Adafruit GFX Library@1.12.5
    adafruit/Adafruit BusIO@1.17.4
    bblanchon/ArduinoJson@7.4.3
    knolleary/PubSubClient@2.8.0
```

## 6. Cara menerapkan

```bash
git clone https://github.com/VoIPshare/ESP32-eInk-Dashboard.git
cd ESP32-eInk-Dashboard
git checkout 8d0a66b
git apply esp32l-gooddisplay.patch     # simpan patch dari 5.1 di folder ini; jika repo sudah lebih baru: git apply --3way
# simpan platformio.ini dari 5.2 di root repo, lalu:
pio run -e esp32l_c02                  # build
pio run -e esp32l_c02 -t upload        # flash
pio device monitor -b 115200           # log serial
```

Di VS Code pasang ekstensi **PlatformIO IDE**, dan driver **CH340** pada OS (Windows) jika belum ada. Build pertama mengunduh core dan toolchain dalam jumlah besar.

## 7. Status verifikasi

**Sudah terbukti**
- Repo berhasil di-clone dan `configure.h`, `display.h`, `app.h`, `sketch.yaml`, `partitions.csv`, serta bagian relevan `.ino` dibaca.
- Patch dibuat dari `git diff` nyata; jumlah format specifier dan argumen `appendFormat` di blok JS preset cocok (46 dan 46).
- `platformio.ini` terbaca sebagai INI valid; pioarduino `55.03.37` terpasang dan meminta core 3.3.7.

- Build `pio run -e esp32l_c02` sudah berhasil di Windows setelah filter menyertakan `.ino.cpp` hasil konversi, library Zigbee dikecualikan, dan deklarasi JavaScript di sketch diubah menjadi arrow function agar konverter PlatformIO tidak menganggapnya sebagai prototipe C++.

**Belum terbukti**
- Flashing, tampilan layar, dan kecocokan `GxEPD2_750_T7` dengan GDEY075T7 belum dites di hardware.
- File `GDEY075T7_Arduino.ino` dari kode demo pengguna belum diperiksa (isinya tidak terlihat); belum dipastikan apakah memanggil `SPI.begin()` dengan pin custom.

## 8. Risiko dan langkah berikutnya (urut)

1. Jalankan `pio run -e esp32l_c02` untuk memastikan firmware terbentuk sebelum upload. Jika memakai checkout baru dengan patch di atas, terapkan juga perbaikan deklarasi JavaScript yang dijelaskan di bagian 7.
2. Jika nama atau versi library di registry PlatformIO tidak cocok (mis. `knolleary/PubSubClient@2.8.0`), sesuaikan `lib_deps`.
3. Flash lalu cek log serial: seharusnya tercetak `Pin preset: ESP32-L (Good Display C02)` dan daftar pin yang sama dengan tabel bagian 2. Layar menampilkan mode AP; sambungkan ke Wi-Fi `Dashboard-Setup`.
4. Jika upload gagal "Failed to connect", turunkan `upload_speed` ke 460800 atau 115200.
5. Jika layar kosong atau acak: cek posisi RESE = 0.47, urutan kabel sesuai label sinyal (bukan urutan fisik header), BUSY sesuai log. Cadangan: ganti kelas driver di `display.h` ke `GxEPD2_750_GDEY075T7` (pastikan file header-nya ada di versi GxEPD2 terpasang).
6. Jika board gagal boot saat e-paper tersambung: lepas kabel RES (GPIO12, strapping pin) saat power-on.
7. Pada firmware workspace terbaru, preset Good Display sudah menetapkan GPIO33 sebagai tombol setup. Pasang tombol normally open ke 3,3 V dan resistor pull-down 4,7 kΩ ke GND; tahan 4 detik untuk membuka portal tanpa factory reset. Patch awal di bagian 5.1 belum memuat perubahan tombol ini.
8. Setelah berhasil, patch bisa dirapikan untuk di-PR ke upstream (belum dilakukan).

## 9. Catatan untuk agent yang melanjutkan

- Jawab dalam Bahasa Indonesia, ringkas, dan jujur tentang apa yang sudah dan belum diverifikasi.
- Jangan menebak nomor GPIO; verifikasi dari skematik ESP32-L atau tabel di bagian 2.
- Minta pengguna mengirim log build/serial atau foto layar bila hasilnya tidak sesuai, lalu lanjutkan dari bagian 8.