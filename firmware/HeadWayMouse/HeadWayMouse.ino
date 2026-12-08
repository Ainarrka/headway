/*
  HeadWay — головная мышь на ESP32 + MPU6050
  -------------------------------------------
  Повороты головы двигают курсор, наклон головы к плечу = клик.
  Устройство видно по Bluetooth (BLE) как обычная мышь с именем "HeadWay".
  Работает с Android, iPhone/iPad (через AssistiveTouch), Windows, macOS, Linux.

  Плата:  ESP32 DevKit V1 (ESP32-WROOM-32). Подойдут также ESP32-S3 и ESP32-C3
          (у них тоже есть BLE), но поменяйте пины I2C ниже.
  Датчик: MPU6050 (модуль GY-521).

  Подключение (ESP32 DevKit V1):
    MPU6050 VCC -> 3V3
    MPU6050 GND -> GND
    MPU6050 SDA -> GPIO21
    MPU6050 SCL -> GPIO22

  Библиотеки (Arduino IDE):
    - Плата: "esp32 by Espressif Systems" ВЕРСИИ 2.0.17
      (с версией 3.x библиотека BleMouse не компилируется).
    - Библиотека ESP32-BLE-Mouse (T-vK): https://github.com/T-vK/ESP32-BLE-Mouse
      Скачать ZIP -> Скетч -> Подключить библиотеку -> Добавить .ZIP библиотеку.
    - Датчик читается напрямую через Wire, отдельная библиотека MPU6050 не нужна.

  Управление без рук:
    - Наклон головы вправо и обратно  -> левый клик (тап)
    - Наклон головы влево и обратно   -> правый клик (на Android это "Назад")
    - Держать наклон вправо 2 секунды -> пауза / снова включить курсор
  Кнопка BOOT на плате (для помощника):
    - Короткое нажатие -> перекалибровка (держите голову прямо и неподвижно)
    - Долгое (1 с)     -> пауза / включить

  Светодиод на плате (GPIO2):
    - Быстро мигает   -> калибровка, не двигайтесь
    - Медленно мигает -> ждёт подключения по Bluetooth
    - Горит           -> подключено, работает
    - Короткие вспышки раз в 2 с -> пауза
*/

#include <Wire.h>
#include <BleMouse.h>

// ======================= НАСТРОЙКИ =======================

// Пины
const int PIN_SDA    = 21;   // ESP32-C3 Super Mini: 8,  ESP32-S3: 8
const int PIN_SCL    = 22;   // ESP32-C3 Super Mini: 9,  ESP32-S3: 9
const int PIN_LED    = 2;    // встроенный светодиод (у C3 Super Mini: 8 — тогда смените SDA)
const int PIN_BUTTON = 0;    // кнопка BOOT

// Скорость курсора: больше = быстрее. Начните с 0.35 и подберите под человека.
float SENSITIVITY_X = 0.35;
float SENSITIVITY_Y = 0.30;

// Ускорение: при быстром повороте курсор летит дальше, при медленном — точнее.
// 1.0 = без ускорения, 1.3–1.6 = комфортно.
float ACCEL_POWER = 1.4;

// Мёртвая зона, градусы в секунду. Мелкое дрожание головы ниже этого порога игнорируется.
// Если курсор "плывёт" сам — увеличьте (до 6–8). Если трудно сдвинуть на 1 пиксель — уменьшите.
float DEADZONE_DPS = 3.0;

// Сглаживание 0..1: меньше = плавнее, но с задержкой. 0.35 — хороший баланс.
float SMOOTHING = 0.35;

// Клик наклоном к плечу
bool  TILT_CLICK_ENABLED = true;
float TILT_CLICK_DEG     = 20.0;   // насколько наклонить голову для клика (градусы)
float TILT_RELEASE_DEG   = 10.0;   // вернуться ближе этого угла = наклон закончен
unsigned long TILT_MIN_MS   = 120;  // короче — это случайное движение, игнор
unsigned long TILT_MAX_MS   = 1200; // дольше — не клик
unsigned long TILT_PAUSE_MS = 2000; // держать наклон вправо столько = пауза

// Оси. Значения по умолчанию — плата лежит плашмя на макушке ободка,
// чипом вверх, ось Y датчика (стрелка на модуле) смотрит вперёд, к лицу.
// Если курсор едет не туда — включите DEBUG_AXES и смотрите монитор порта (115200).
//   0 = X, 1 = Y, 2 = Z
int   YAW_AXIS   = 2;   // поворот головы влево/вправо (гироскоп)
int   PITCH_AXIS = 0;   // кивок вверх/вниз (гироскоп)
int   ROLL_ACC_AXIS = 0; // наклон к плечу (акселерометр, ось "ухо-ухо")
int   UP_ACC_AXIS   = 2; // ось, которая смотрит вверх (акселерометр)
float YAW_SIGN   = -1.0; // поменяйте на +1.0, если курсор едет в обратную сторону
float PITCH_SIGN = -1.0;
float ROLL_SIGN  = -1.0; // поменяйте, если правый и левый наклон перепутаны

// Печатать сырые данные осей в монитор порта (для настройки)
bool DEBUG_AXES = false;

// =========================================================

BleMouse bleMouse("HeadWay", "HeadWay", 100);

const uint8_t MPU_ADDR = 0x68;           // если AD0 подключён к 3.3V — 0x69
const float GYRO_LSB_PER_DPS = 65.5;     // диапазон ±500 °/с
const unsigned long LOOP_MS = 10;        // 100 раз в секунду

float gyroBias[3] = {0, 0, 0};
float rollZero = 0;                      // угол наклона "голова прямо"
float vx = 0, vy = 0;                    // сглаженная скорость
float accX = 0, accY = 0;                // дробные остатки пикселей
bool paused = false;
bool wasConnected = false;

// состояние наклона
int tiltDir = 0;                         // 0 нет, +1 вправо, -1 влево
unsigned long tiltStart = 0;
bool tiltPauseDone = false;

// ---------- MPU6050 ----------

void mpuWrite(uint8_t reg, uint8_t val) {
  Wire.beginTransmission(MPU_ADDR);
  Wire.write(reg);
  Wire.write(val);
  Wire.endTransmission();
}

bool mpuInit() {
  Wire.begin(PIN_SDA, PIN_SCL);
  Wire.setClock(400000);
  Wire.beginTransmission(MPU_ADDR);
  if (Wire.endTransmission() != 0) return false;
  mpuWrite(0x6B, 0x01);  // проснуться, тактирование от гироскопа
  delay(50);
  mpuWrite(0x1A, 0x03);  // цифровой фильтр ~44 Гц, убирает дрожь
  mpuWrite(0x1B, 0x08);  // гироскоп ±500 °/с
  mpuWrite(0x1C, 0x00);  // акселерометр ±2g
  return true;
}

// acc в g, gyro в °/с
bool mpuRead(float acc[3], float gyro[3]) {
  Wire.beginTransmission(MPU_ADDR);
  Wire.write(0x3B);
  if (Wire.endTransmission(false) != 0) return false;
  if (Wire.requestFrom((int)MPU_ADDR, 14) != 14) return false;
  int16_t raw[7];
  for (int i = 0; i < 7; i++) raw[i] = (Wire.read() << 8) | Wire.read();
  for (int i = 0; i < 3; i++) {
    acc[i]  = raw[i] / 16384.0;
    gyro[i] = raw[4 + i] / GYRO_LSB_PER_DPS;   // raw[3] — температура
  }
  return true;
}

float rollAngle(const float acc[3]) {
  return ROLL_SIGN * atan2(acc[ROLL_ACC_AXIS], acc[UP_ACC_AXIS]) * 57.2958;
}

// ---------- Светодиод ----------

void ledUpdate() {
  unsigned long t = millis();
  bool on;
  if (paused)                       on = (t % 2000) < 80;
  else if (!bleMouse.isConnected()) on = (t % 1000) < 500;
  else                              on = true;
  digitalWrite(PIN_LED, on);
}

// ---------- Калибровка ----------

void calibrate() {
  Serial.println("Калибровка: держите голову прямо и неподвижно...");
  const int N = 300;                 // ~1.5 секунды
  float sumG[3] = {0, 0, 0};
  float sumRoll = 0;
  int got = 0;
  for (int i = 0; i < N; i++) {
    float a[3], g[3];
    if (mpuRead(a, g)) {
      for (int k = 0; k < 3; k++) sumG[k] += g[k];
      sumRoll += rollAngle(a);
      got++;
    }
    digitalWrite(PIN_LED, (i / 10) % 2);   // быстрое мигание
    delay(5);
  }
  if (got > 0) {
    for (int k = 0; k < 3; k++) gyroBias[k] = sumG[k] / got;
    rollZero = sumRoll / got;
  }
  vx = vy = accX = accY = 0;
  tiltDir = 0;
  Serial.printf("Готово. Смещение гироскопа: %.2f %.2f %.2f, наклон: %.1f°\n",
                gyroBias[0], gyroBias[1], gyroBias[2], rollZero);
}

void setPaused(bool p) {
  paused = p;
  vx = vy = 0;
  Serial.println(paused ? "Пауза" : "Курсор включён");
  // три вспышки как подтверждение
  for (int i = 0; i < 3; i++) {
    digitalWrite(PIN_LED, HIGH); delay(80);
    digitalWrite(PIN_LED, LOW);  delay(80);
  }
}

// ---------- Кнопка BOOT ----------

void handleButton() {
  static unsigned long pressedAt = 0;
  static bool longDone = false;
  bool down = digitalRead(PIN_BUTTON) == LOW;
  if (down && pressedAt == 0) { pressedAt = millis(); longDone = false; }
  if (down && !longDone && millis() - pressedAt > 1000) {
    setPaused(!paused);
    longDone = true;
  }
  if (!down && pressedAt != 0) {
    if (!longDone && millis() - pressedAt > 30) calibrate();
    pressedAt = 0;
  }
}

// ---------- Клик наклоном ----------

// Возвращает true, пока голова наклонена (тогда курсор замораживаем,
// чтобы клик попал туда, куда человек целился).
bool handleTilt(float roll) {
  if (!TILT_CLICK_ENABLED) return false;
  float d = roll - rollZero;
  unsigned long now = millis();

  if (tiltDir == 0) {
    if (fabs(d) > TILT_CLICK_DEG) {
      tiltDir = d > 0 ? 1 : -1;
      tiltStart = now;
      tiltPauseDone = false;
    }
    return fabs(d) > TILT_RELEASE_DEG;
  }

  unsigned long held = now - tiltStart;

  // долгий наклон вправо = пауза/включение (работает и во время паузы)
  if (tiltDir == 1 && !tiltPauseDone && held > TILT_PAUSE_MS) {
    setPaused(!paused);
    tiltPauseDone = true;
  }

  if (fabs(d) < TILT_RELEASE_DEG) {           // голова вернулась
    if (!paused && !tiltPauseDone && held >= TILT_MIN_MS && held <= TILT_MAX_MS
        && bleMouse.isConnected()) {
      if (tiltDir == 1) { bleMouse.click(MOUSE_LEFT);  Serial.println("Клик"); }
      else              { bleMouse.click(MOUSE_RIGHT); Serial.println("Правый клик"); }
    }
    tiltDir = 0;
    return false;
  }
  return true;
}

// ---------- Движение курсора ----------

float shape(float rate) {
  float a = fabs(rate);
  if (a < DEADZONE_DPS) return 0;
  a -= DEADZONE_DPS;
  float v = pow(a, ACCEL_POWER) * 0.1;     // 0.1 приводит масштаб к разумному
  return rate > 0 ? v : -v;
}

void moveCursor(float yawRate, float pitchRate) {
  float tx = shape(yawRate)   * SENSITIVITY_X;
  float ty = shape(pitchRate) * SENSITIVITY_Y;
  vx += SMOOTHING * (tx - vx);
  vy += SMOOTHING * (ty - vy);

  accX += vx;
  accY += vy;
  int dx = (int)accX;
  int dy = (int)accY;
  accX -= dx;
  accY -= dy;
  dx = constrain(dx, -127, 127);
  dy = constrain(dy, -127, 127);
  if (dx != 0 || dy != 0) bleMouse.move(dx, dy);
}

// Медленно подстраиваем ноль гироскопа, когда голова неподвижна,
// чтобы курсор не уплывал при нагреве датчика.
void trackBias(const float g[3], const float gc[3]) {
  if (fabs(gc[0]) < 1.0 && fabs(gc[1]) < 1.0 && fabs(gc[2]) < 1.0) {
    for (int k = 0; k < 3; k++) gyroBias[k] += 0.002 * (g[k] - gyroBias[k]);
  }
}

// ---------- setup / loop ----------

void setup() {
  Serial.begin(115200);
  pinMode(PIN_LED, OUTPUT);
  pinMode(PIN_BUTTON, INPUT_PULLUP);

  if (!mpuInit()) {
    Serial.println("MPU6050 не найден! Проверьте провода SDA/SCL и питание 3.3V.");
    while (true) {                       // SOS-мигание: ошибка датчика
      for (int i = 0; i < 6; i++) { digitalWrite(PIN_LED, i % 2 == 0); delay(150); }
      delay(800);
    }
  }
  delay(500);
  calibrate();
  bleMouse.begin();
  Serial.println("Bluetooth включён, ищите устройство \"HeadWay\".");
}

void loop() {
  static unsigned long last = 0;
  unsigned long now = millis();
  if (now - last < LOOP_MS) return;
  last = now;

  handleButton();

  float a[3], g[3], gc[3];
  if (!mpuRead(a, g)) return;
  for (int k = 0; k < 3; k++) gc[k] = g[k] - gyroBias[k];
  trackBias(g, gc);

  if (DEBUG_AXES) {
    static unsigned long lastPrint = 0;
    if (now - lastPrint > 100) {
      lastPrint = now;
      Serial.printf("gyro X:%7.1f Y:%7.1f Z:%7.1f | acc X:%5.2f Y:%5.2f Z:%5.2f | roll:%6.1f\n",
                    gc[0], gc[1], gc[2], a[0], a[1], a[2], rollAngle(a) - rollZero);
    }
  }

  bool connected = bleMouse.isConnected();
  if (connected && !wasConnected) Serial.println("Подключено!");
  if (!connected && wasConnected) Serial.println("Отключено, жду подключения...");
  wasConnected = connected;

  ledUpdate();

  bool tilting = handleTilt(rollAngle(a));
  if (!connected || paused || tilting) {
    vx = vy = 0;
    return;
  }
  moveCursor(YAW_SIGN * gc[YAW_AXIS], PITCH_SIGN * gc[PITCH_AXIS]);
}
