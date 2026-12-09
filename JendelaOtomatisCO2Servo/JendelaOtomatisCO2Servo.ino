// Jendela Otomatis CO2 + Servo — ESP32 + MH-Z19 + Servo SG90 + LCD I2C
//
// Kamar kos pengap padahal jendela tertutup? Alat kecil ini yang
// membukakan jendelanya. Sensor MH-Z19 mengukur kadar karbon dioksida
// (CO2) di udara ruangan; begitu CO2 tembus 1000 PPM, servo SG90
// memutar dan membuka jendela 90 derajat supaya udara segar masuk.
// Begitu CO2 turun di bawah 800 PPM, servo menutup jendela lagi.
// Lampu merah menyala selama jendela terbuka, LCD menampilkan angka
// PPM beserta status jendela (BUKA/TUTUP).
//
// Sensor MH-Z19 memakai sinar inframerah (NDIR): udara masuk ke ruang
// ukur, sensor mengukur seberapa banyak sinar inframerah yang diserap
// molekul CO2, lalu mengubahnya jadi angka PPM (0-5000). ESP32 meminta
// data lewat UART (9600 baud) dengan perintah baca 0x86; sensor membalas
// paket 9 byte yang berisi nilai PPM plus ceksum. ESP32 memeriksa
// ceksumnya dulu — paket yang ceksumnya salah dibuang, tidak dipakai.
//
// Ambang (pedoman kualitas udara dalam ruangan yang umum dipakai):
//   CO2 naik di atas 1000 PPM  = jendela DIBUKA (servo 90 derajat)
//   CO2 turun di bawah 800 PPM = jendela DITUTUP (servo 0 derajat)
// Di antara 800-1000 PPM jendela bertahan pada posisi terakhirnya
// (histeresis), supaya servo tidak buka-tutup terus di sekitar ambang.
//
// Pin (sama persis dengan schematic.png):
//   MH-Z19 TX -> GPIO16 (RX2 ESP32), RX -> GPIO17 (TX2 ESP32)
//   MH-Z19 Vin -> 5V, GND -> GND (sensor butuh 5V, logika UART 3V3)
//   Servo SG90 sinyal (oranye) -> GPIO13, merah -> 5V, coklat -> GND
//   LCD I2C SDA -> GPIO21, SCL -> GPIO22, VCC -> 5V, GND -> GND
//   LED merah    -> GPIO25, lewat resistor 220 ohm ke GND
//
// Catatan: biarkan sensor menyala sekitar 3 menit pertama supaya
// pemanas inframerahnya stabil sebelum mempercayai angka yang tampil.
// Jangan hubungkan pin TX/RX sensor ke GPIO1/GPIO3 (dipakai Serial
// monitor USB); Serial2 (GPIO16/17) sengaja dipilih supaya bebas.
// Servo SG90 dicatu 5V dari adaptor USB yang sama — jangan pakai servo
// yang lebih besar (mis. MG996R) tanpa catu 5V sendiri yang lebih kuat.

#include <ESP32Servo.h>
#include <LiquidCrystal_I2C.h>
#include <Wire.h>

// ---------- Pin ----------
const uint8_t PIN_MHZ_TX = 17;    // TX2 ESP32 -> RX sensor MH-Z19
const uint8_t PIN_MHZ_RX = 16;    // RX2 ESP32 <- TX sensor MH-Z19
const uint8_t PIN_SERVO = 13;     // sinyal PWM servo SG90
const uint8_t PIN_LED_MERAH = 25; // lampu jendela terbuka, resistor 220 ohm

// ---------- Konstanta ----------
const uint32_t BAUD_MHZ = 9600;              // baud UART MH-Z19 (tetap)
const uint8_t PANJANG_PAKET = 9;             // paket MH-Z19 selalu 9 byte
const uint8_t PERINTAH_BACA = 0x86;          // perintah minta kadar CO2
const uint16_t AMBANG_BUKA_PPM = 1000;       // CO2 di atas ini = buka jendela
const uint16_t AMBANG_TUTUP_PPM = 800;       // CO2 di bawah ini = tutup jendela
const uint8_t SUDUT_JENDELA_TUTUP = 0;       // servo 0 derajat = jendela tutup
const uint8_t SUDUT_JENDELA_BUKA = 90;       // servo 90 derajat = jendela buka
const uint16_t INTERVAL_BACA_MS = 2000;      // minta data tiap 2 detik
const uint16_t BATAS_TUNGGU_RESPON_MS = 500; // tunggu balasan sensor 0,5 dtk
const uint8_t MAKSIMAL_ULANG_BACA = 3;       // ulang kirim perintah bila gagal

// Perintah baca MH-Z19: FF 01 86 00 00 00 00 00 79 (ceksum tetap 0x79)
const uint8_t PERINTAH_BACA_MHZ[PANJANG_PAKET] = {
  0xFF, 0x01, PERINTAH_BACA, 0x00, 0x00, 0x00, 0x00, 0x00, 0x79
};

// ---------- Status ----------
LiquidCrystal_I2C lcd(0x27, 16, 2);  // LCD 16x2, alamat I2C 0x27
Servo servoJendela;                   // servo penggerak jendela
int16_t ppmTerakhir = -1;             // PPM terakhir yang valid (-1 = belum ada)
bool jendelaTerbuka = false;          // true selama jendela terbuka
unsigned long waktuBacaBerikutnya = 0;  // jadwal minta data berikutnya
uint32_t jumlahPaketValid = 0;        // total paket lolos ceksum
uint32_t jumlahPaketRusak = 0;        // total paket gagal ceksum

// ---------- Fungsi ----------

// Hitung ceksum paket MH-Z19: 0xFF dikurangi jumlah byte 1-7, tambah 1.
uint8_t hitungCeksum(const uint8_t *paket) {
  uint8_t jumlah = 0;
  for (uint8_t i = 1; i < PANJANG_PAKET - 1; i++) {
    jumlah += paket[i];
  }
  return (uint8_t)(0xFF - jumlah + 1);
}

// Minta satu pembacaan CO2 ke sensor. Mengembalikan PPM (0-5000),
// atau -1 bila sensor tidak menjawab / ceksum paket salah.
int16_t bacaCO2() {
  // Kosongkan sisa byte lama supaya balasan yang dibaca adalah yang baru.
  while (Serial2.available()) {
    Serial2.read();
  }
  Serial2.write(PERINTAH_BACA_MHZ, PANJANG_PAKET);

  // Tunggu sampai 9 byte balasan lengkap, atau sampai batas waktu.
  unsigned long batasWaktu = millis() + BATAS_TUNGGU_RESPON_MS;
  while (Serial2.available() < PANJANG_PAKET) {
    if ((long)(millis() - batasWaktu) >= 0) {
      return -1;  // sensor tidak menjawab tepat waktu
    }
    delay(5);
  }

  uint8_t paket[PANJANG_PAKET];
  Serial2.readBytes(paket, PANJANG_PAKET);

  // Balasan harus diawali 0xFF 0x86, kalau tidak, paket ini bukan balasan baca.
  if (paket[0] != 0xFF || paket[1] != PERINTAH_BACA) {
    return -1;
  }
  // Ceksum byte ke-9 harus cocok, kalau tidak, datanya tidak bisa dipercaya.
  if (paket[PANJANG_PAKET - 1] != hitungCeksum(paket)) {
    return -1;
  }
  return (int16_t)((paket[2] << 8) | paket[3]);
}

// Atur posisi jendela dari PPM terakhir yang valid, dengan histeresis:
// buka hanya kalau tembus ambang buka, tutup hanya kalau sudah di bawah
// ambang tutup; di antaranya posisi bertahan seperti semula.
void aturJendela(int16_t ppm) {
  if (ppm < 0) {
    return;  // belum ada data valid, jangan gerakkan servo
  }
  if (!jendelaTerbuka && ppm >= AMBANG_BUKA_PPM) {
    jendelaTerbuka = true;
    servoJendela.write(SUDUT_JENDELA_BUKA);
    digitalWrite(PIN_LED_MERAH, HIGH);  // lampu menyala = jendela terbuka
    Serial.println("CO2 tinggi, jendela DIBUKA.");
  } else if (jendelaTerbuka && ppm < AMBANG_TUTUP_PPM) {
    jendelaTerbuka = false;
    servoJendela.write(SUDUT_JENDELA_TUTUP);
    digitalWrite(PIN_LED_MERAH, LOW);  // lampu mati = jendela tertutup
    Serial.println("CO2 sudah turun, jendela DITUTUP.");
  }
}

// Tampilkan PPM + status jendela di LCD (baris 1 angka, baris 2 status).
// Kedua baris dipangkas ke 16 karakter supaya tidak meluber ke baris lain.
void tampilkanLcd(int16_t ppm, bool terbuka) {
  char baris1[17];
  char baris2[17];
  if (ppm < 0) {
    snprintf(baris1, sizeof(baris1), "CO2: ---- ppm");
  } else {
    snprintf(baris1, sizeof(baris1), "CO2: %d ppm", ppm);
  }
  snprintf(baris2, sizeof(baris2), "Jendela: %s", terbuka ? "BUKA" : "TUTUP");
  lcd.setCursor(0, 0);
  lcd.print(baris1);
  lcd.setCursor(0, 1);
  lcd.print(baris2);
}

void setup() {
  Serial.begin(115200);
  Serial2.begin(BAUD_MHZ, SERIAL_8N1, PIN_MHZ_RX, PIN_MHZ_TX);

  pinMode(PIN_LED_MERAH, OUTPUT);
  digitalWrite(PIN_LED_MERAH, LOW);

  servoJendela.attach(PIN_SERVO);
  servoJendela.write(SUDUT_JENDELA_TUTUP);  // jendela mulai tertutup

  lcd.init();
  lcd.backlight();
  lcd.setCursor(0, 0);
  lcd.print("Jendela Otomatis");
  lcd.setCursor(0, 1);
  lcd.print("CO2 siap...");
  delay(1500);
  lcd.clear();

  Serial.println("Jendela Otomatis CO2 mulai.");
  Serial.println("Tunggu ~3 menit supaya sensor stabil.");
}

void loop() {
  unsigned long sekarang = millis();

  // --- Minta data baru tiap 2 detik ---
  if ((long)(sekarang - waktuBacaBerikutnya) >= 0) {
    waktuBacaBerikutnya = sekarang + INTERVAL_BACA_MS;

    int16_t ppm = -1;
    for (uint8_t ulang = 0; ulang < MAKSIMAL_ULANG_BACA && ppm < 0; ulang++) {
      ppm = bacaCO2();
    }

    if (ppm >= 0) {
      ppmTerakhir = ppm;
      jumlahPaketValid++;
    } else {
      jumlahPaketRusak++;
    }

    aturJendela(ppmTerakhir);
    tampilkanLcd(ppmTerakhir, jendelaTerbuka);

    Serial.print("CO2: ");
    if (ppmTerakhir < 0) {
      Serial.print("----");
    } else {
      Serial.print(ppmTerakhir);
    }
    Serial.print(" ppm  jendela: ");
    Serial.print(jendelaTerbuka ? "BUKA" : "TUTUP");
    Serial.print("  valid: ");
    Serial.print(jumlahPaketValid);
    Serial.print("  rusak: ");
    Serial.println(jumlahPaketRusak);
  }
}
