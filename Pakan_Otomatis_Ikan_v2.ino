#include <Wire.h>
#include <LiquidCrystal_I2C.h>
#include <ESP32Servo.h>
#include <OneWire.h>
#include <DallasTemperature.h>

#define BLYNK_TEMPLATE_ID "TMPL6taXIkyhb"
#define BLYNK_TEMPLATE_NAME "Sistem Pakan Otomatis"
#define BLYNK_AUTH_TOKEN "40PpL0Yo1ChQyVvgEackT_3hSw69LGqt"

#include <WiFi.h>
#include <WiFiClient.h>
#include <BlynkSimpleEsp32.h>

// ============================
// PIN DEFINISI
// ============================
#define TRIG_PIN 5
#define ECHO_PIN 18
#define BUZZER_PIN 4
#define SERVO_PIN 19
#define ONE_WIRE_BUS 32
#define PH_PIN 34

// ============================
// OBJEK / VARIABEL
// ============================
LiquidCrystal_I2C lcd(0x27, 16, 2);
Servo servoPakan;
OneWire oneWire(ONE_WIRE_BUS);
DallasTemperature sensors(&oneWire);

float distance;
float suhuAir;
float phValue;
float pakanPercent;

int posBuka = 90;
int posTutup = 0;
bool servoBuka = false;
unsigned long servoStartMillis = 0;

bool pakanHabisFlag = false;
bool notifPakan = false;
bool notifPh = false;
bool notifSuhu = false;

unsigned long lastBeepMillis = 0;
const unsigned long beepInterval = 200;

// ===== Jadwal Makan 3x Sehari =====
int jadwalDetik[3] = {0, 0, 0};
bool sudahMakan[3] = {false, false, false};

// WiFi
char ssid[] = "realme 6";
char pass[] = "18012005";

// ============================
// AMBIL JAM SEKARANG (detik)
// ============================
int getTimeNowSeconds() {
  struct tm timeInfo;
  if (!getLocalTime(&timeInfo)) return -1;

  return timeInfo.tm_hour * 3600 +
         timeInfo.tm_min * 60 +
         timeInfo.tm_sec;
}

// ============================
// INPUT JADWAL MAKAN DARI BLYNK
// ============================

// Jadwal 1 (V4)
BLYNK_WRITE(V4) {
  TimeInputParam t(param);
  if (t.hasStartTime()) {
    jadwalDetik[0] = t.getStartHour()*3600 + t.getStartMinute()*60;
    Serial.println("Jadwal Makan 1 diset");
  }
}

// Jadwal 2 (V5)
BLYNK_WRITE(V5) {
  TimeInputParam t(param);
  if (t.hasStartTime()) {
    jadwalDetik[1] = t.getStartHour()*3600 + t.getStartMinute()*60;
    Serial.println("Jadwal Makan 2 diset");
  }
}

// Jadwal 3 (V6)
BLYNK_WRITE(V6) {
  TimeInputParam t(param);
  if (t.hasStartTime()) {
    jadwalDetik[2] = t.getStartHour()*3600 + t.getStartMinute()*60;
    Serial.println("Jadwal Makan 3 diset");
  }
}

void setup() {
  Serial.begin(115200);

  Blynk.begin(BLYNK_AUTH_TOKEN, ssid, pass);

  // Waktu Indonesia GMT+7
  configTime(7 * 3600, 0, "pool.ntp.org");

  Wire.begin(21, 22);
  lcd.init();
  lcd.backlight();

  pinMode(TRIG_PIN, OUTPUT);
  pinMode(ECHO_PIN, INPUT);
  pinMode(BUZZER_PIN, OUTPUT);

  servoPakan.attach(SERVO_PIN);
  servoPakan.write(posTutup);

  sensors.begin();

  lcd.setCursor(0,0);
  lcd.print("Sistem Monitoring");
  lcd.setCursor(0,1);
  lcd.print("Menghubungkan...");
  delay(2000);
  lcd.clear();
}

void loop() {
  Blynk.run();
  unsigned long currentMillis = millis();

  // ====================================================
  // ULTRASONIC
  // ====================================================
  digitalWrite(TRIG_PIN, LOW);
  delayMicroseconds(2);
  digitalWrite(TRIG_PIN, HIGH);
  delayMicroseconds(10);
  digitalWrite(TRIG_PIN, LOW);

  long duration = pulseIn(ECHO_PIN, HIGH, 25000);
  distance = (duration * 0.0343) / 2;

  if (duration == 0) distance = 0;

  float jarakMax = 30.0;
  if (distance >= jarakMax) pakanPercent = 0;
  else if (distance <= 0) pakanPercent = 100;
  else pakanPercent = (1 - (distance / jarakMax)) * 100;

  pakanHabisFlag = (distance >= jarakMax);
if (servoBuka) {
    pakanHabisFlag = false;  // jangan tampilkan Pakan Habis saat servo buka
}

  // ====================================================
  // BACA SUHU & PH
  // ====================================================
  sensors.requestTemperatures();
  suhuAir = sensors.getTempCByIndex(0);

  phValue = 7.0;  // dummy
  bool phTidakNormal = !(phValue >= 6.5 && phValue <= 8.0);

  // ====================================================
  // STATUS IKAN & DURASI SERVO
  // ====================================================
  String statusIkan;
  int durasiMakan;

  if (suhuAir >= 26 && suhuAir <= 30) {
    statusIkan = "Normal";
    durasiMakan = 2000;
  } else if (suhuAir < 26) {
    statusIkan = "Dingin";
    durasiMakan = 1500;
  } else {
    statusIkan = "Panas";
    durasiMakan = 3000;
  }

  // ====================================================
  // SERVO CLOSE TIMER
  // ====================================================
  if (servoBuka && (currentMillis - servoStartMillis >= durasiMakan)) {
    servoPakan.write(posTutup);
    servoBuka = false;
  }

  // ====================================================
  // JADWAL MAKAN 3x PER HARI
  // ====================================================
  int nowSec = getTimeNowSeconds();

  if (nowSec >= 0) {  // waktu valid
    for (int i = 0; i < 3; i++) {

      if (jadwalDetik[i] == 0) continue;  // jadwal belum diset

      if (abs(nowSec - jadwalDetik[i]) <= 1 && !sudahMakan[i]) {

        if (!pakanHabisFlag) {

          servoPakan.write(posBuka);
          servoStartMillis = millis();
          servoBuka = true;

          Serial.printf("Pemberian pakan ke-%d\n", i + 1);

          String notifMsg = "Pemberian pakan ke-" + String(i+1) + " berhasil!";
          Blynk.logEvent("pemberian_pakan", notifMsg);

          sudahMakan[i] = true;
        }
      }

      if (nowSec > jadwalDetik[i] + 5) {
        sudahMakan[i] = false;
      }
    }
  }

  // ====================================================
  // LCD
  // ====================================================
  lcd.clear();
  lcd.setCursor(0,0);
  lcd.print("S:");
  lcd.print(suhuAir,1);
  lcd.print((char)223);
  lcd.print("C ");
  lcd.print(statusIkan);

  lcd.setCursor(0,1);
  if (phTidakNormal) lcd.print("pH Error!");
  else if (pakanHabisFlag) lcd.print("Pakan Habis!");
  else {
    lcd.print("pH:");
    lcd.print(phValue,1);
    lcd.print(" ");
    lcd.print((int)pakanPercent);
    lcd.print("%");
  }

  // ====================================================
  // BUZZER
  // ====================================================
  if (phTidakNormal) digitalWrite(BUZZER_PIN, HIGH);
  else if (pakanHabisFlag) {
    if (currentMillis - lastBeepMillis >= beepInterval) {
      digitalWrite(BUZZER_PIN, !digitalRead(BUZZER_PIN));
      lastBeepMillis = currentMillis;
    }
  } else {
    digitalWrite(BUZZER_PIN, LOW);
  }

  // ====================================================
  // KIRIM KE BLYNK
  // ====================================================
  Blynk.virtualWrite(V0, suhuAir);
  Blynk.virtualWrite(V1, phValue);
  Blynk.virtualWrite(V2, pakanPercent);

  // ====================================================
  // NOTIFIKASI BLYNK
  // ====================================================
  if (pakanHabisFlag && !notifPakan) {
    Blynk.logEvent("pakan_ikan_habis", "Pakan Ikan Habis!");
    notifPakan = true;
  }
  if (!pakanHabisFlag) notifPakan = false;

  if (phTidakNormal && !notifPh) {
    Blynk.logEvent("ph_tidak_normal", "pH Air Tidak Normal!");
    notifPh = true;
  }
  if (!phTidakNormal) notifPh = false;

  if ((suhuAir < 26 || suhuAir > 30) && !notifSuhu) {
    Blynk.logEvent("suhu_tidak_normal", "Suhu Air Tidak Normal!");
    notifSuhu = true;
  }
  if (suhuAir >= 26 && suhuAir <= 30) notifSuhu = false;

  delay(200);
}
