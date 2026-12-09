# Jendela Otomatis CO2 + Servo — ESP32 + MH-Z19 + Servo SG90

Kamar kos pengap padahal jendela tertutup? Alat kecil ini yang
membukakan jendelanya. Sensor MH-Z19 mengukur kadar karbon dioksida
(CO2) di udara ruangan; begitu CO2 tembus 1000 PPM, servo SG90 memutar
dan membuka jendela 90 derajat supaya udara segar masuk. Begitu CO2
turun di bawah 800 PPM, servo menutup jendela lagi. Lampu merah menyala
selama jendela terbuka, dan LCD menampilkan angka PPM beserta status
jendela (BUKA/TUTUP).

Video penjelasan (60 detik):
https://youtube.com/shorts/yE1z-eyBG8w

## Komponen

| Bagian | Keterangan |
|---|---|
| ESP32 DevKit | Otak alat |
| Modul sensor MH-Z19 | Sensor CO2 NDIR, rentang 0-5000 PPM, UART 9600 baud, catu 5V |
| Servo SG90 | Penggerak jendela, PWM 50 Hz, catu 5V |
| LCD 16x2 I2C (alamat 0x27) | Menampilkan angka PPM + status jendela |
| LED merah + resistor 220 ohm | Menyala saat jendela terbuka |
| Catu USB 5V | Adaptor atau port laptop |

## Wiring

| Dari | Ke |
|---|---|
| MH-Z19 TX | ESP32 GPIO16 (RX2) |
| MH-Z19 RX | ESP32 GPIO17 (TX2) |
| MH-Z19 Vin | 5V |
| MH-Z19 GND | GND |
| Servo SG90 SIG (oranye) | ESP32 GPIO13 |
| Servo SG90 VCC (merah) | 5V |
| Servo SG90 GND (coklat) | GND |
| LCD SDA | ESP32 GPIO21 |
| LCD SCL | ESP32 GPIO22 |
| LCD VCC | 5V |
| LCD GND | GND |
| LED merah anoda | ESP32 GPIO25, lewat resistor 220 ohm ke GND |
| USB 5V | ESP32 VIN (lewat konektor USB board) |
| Semua GND | Digabung (sensor, servo, LCD, ESP32, LED, USB -) |

Skema lengkap: [schematic.png](schematic.png)

Perhatian daya: modul MH-Z19 dicatu 5V, tapi logika UART-nya 3V3 —
langsung cocok dengan pin GPIO ESP32. Servo SG90 dicatu 5V dari
adaptor USB yang sama — jangan pakai servo yang lebih besar (mis.
MG996R) tanpa catu 5V sendiri yang lebih kuat. Jangan hubungkan pin
TX/RX sensor ke GPIO1/GPIO3 (dipakai Serial monitor USB); sketch ini
memakai Serial2 (GPIO16/17) supaya bebas.

## Cara kerja

ESP32 mengirim perintah baca (0x86) ke MH-Z19 lewat UART (9600 baud)
tiap 2 detik. Sensor membalas paket 9 byte yang berisi nilai CO2
(2 byte) plus ceksum. ESP32 memeriksa ceksumnya dulu (0xFF dikurangi
jumlah byte 1-7, tambah 1) — paket yang ceksumnya salah dibuang, tidak
dipakai angkanya. Dari paket yang valid, diambil nilai PPM-nya.

Sensor MH-Z19 memakai sinar inframerah (NDIR): udara masuk ke ruang
ukur, sensor mengukur seberapa banyak sinar inframerah yang diserap
molekul CO2, lalu mengubahnya jadi angka PPM (0-5000).

Jendela mengikuti ambang kualitas udara dalam ruangan yang umum
dipakai, dengan histeresis supaya servo tidak buka-tutup terus di
sekitar ambang: CO2 naik di atas 1000 PPM, servo memutar ke 90 derajat
dan jendela terbuka (lampu merah menyala); CO2 turun di bawah 800 PPM,
servo kembali ke 0 derajat dan jendela tertutup (lampu mati). Di antara
800-1000 PPM jendela bertahan pada posisi terakhirnya. LCD menampilkan
angka PPM beserta status jendela. Setiap paket yang lolos atau gagal
ceksum dihitung dan bisa dipantau lewat Serial Monitor (115200 baud).

Biarkan sensor menyala sekitar 3 menit pertama supaya pemanas
inframerahnya stabil sebelum mempercayai angka yang tampil.

## Konfigurasi (di awal sketch)

- `AMBANG_BUKA_PPM` (1000) — CO2 di atas ini, jendela dibuka.
- `AMBANG_TUTUP_PPM` (800) — CO2 di bawah ini, jendela ditutup.
- `SUDUT_JENDELA_BUKA` (90) — sudut servo saat jendela terbuka.
- `SUDUT_JENDELA_TUTUP` (0) — sudut servo saat jendela tertutup.
- `INTERVAL_BACA_MS` (2000) — minta data tiap 2 detik.
- `MAKSIMAL_ULANG_BACA` (3) — ulang kirim perintah bila sensor tidak menjawab.

Kalau jendela terlalu mudah terbuka, naikkan `AMBANG_BUKA_PPM`;
kalau mau tahu angka pastinya setiap saat, buka Serial Monitor —
PPM dan status jendela dicetak setiap pembacaan.

## Library yang dibutuhkan

- ESP32Servo 3.2.1 (servo SG90 via PWM).
- LiquidCrystal_I2C 1.1.2 (LCD 16x2 via backpack PCF8574).

Keduanya ada di folder [libraries](libraries/) (ZIP, folder library
di top-level zip — ekstrak ke folder libraries Arduino).

Tidak perlu library khusus MH-Z19 — sketch ini membaca dan memeriksa
paket UART-nya sendiri (driver NDIR ditulis langsung di sketch),
supaya tidak bergantung pada library tambahan.

## Compile

```sh
arduino-cli compile --fqbn esp32:esp32:esp32 JendelaOtomatisCO2Servo
```

Terverifikasi 9 Des 2026: sketch 327.779 byte (25% flash),
RAM 25.004 byte (7%), ESP32 core 4.0.0.

## Lisensi

MIT — lihat [LICENSE](LICENSE).
