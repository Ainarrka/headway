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
    - Держать наклон влево 1,2 секунды -> режим прокрутки. Верните голову прямо:
      подбородок вниз листает вниз, вверх листает вверх. Любой наклон к плечу = выход.
    Наклон считается от положения головы при калибровке, поэтому всё это
    рассчитано и на человека сидя, и полулёжа, и лёжа на спине.
  Кнопка BOOT на плате (для помощника):
    - Короткое нажатие -> перекалибровка (держите голову прямо и неподвижно)
    - Долгое (1 с)     -> пауза / включить

  Светодиод на плате (GPIO2):
    - Быстро мигает   -> калибровка, не двигайтесь
    - Медленно мигает -> ждёт подключения по Bluetooth
    - Горит           -> подключено, работает
    - Короткие вспышки раз в 2 с -> пауза
    - Часто мигает     -> режим прокрутки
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

// Прокрутка: держать наклон влево TILT_MAX_MS, потом кивать вверх или вниз
bool  SCROLL_ENABLED      = true;
float SCROLL_DEADZONE_DEG = 6.0;   // такой кивок ещё не листает
float SCROLL_SPEED        = 0.4;   // щелчков колеса в секунду на каждый градус кивка
float SCROLL_MAX          = 8.0;   // не больше стольких щелчков в секунду
int   SCROLL_SIGN         = 1;     // поменяйте на -1, если листает в обратную сторону
unsigned long SCROLL_IDLE_MS = 10000; // не листали столько = прокрутка сама выключится

// Если голова неподвижно лежит в новом положении столько времени (например, подняли
// изголовье кровати), это положение становится новым "прямо".
unsigned long RECENTER_MS = 8000;

// Оси. Значения по умолчанию — плата лежит плашмя на макушке ободка,
// чипом вверх, ось Y датчика (стрелка на модуле) смотрит вперёд, к лицу.
// Если курсор едет не туда — включите DEBUG_AXES и смотрите монитор порта (115200).
//   0 = X, 1 = Y, 2 = Z
int   YAW_AXIS   = 2;   // поворот головы влево/вправо (гироскоп)
int   PITCH_AXIS = 0;   // кивок вверх/вниз (гироскоп)
int   ROLL_ACC_AXIS = 0; // ось "ухо-ухо", по ней считается наклон к плечу
int   UP_ACC_AXIS   = 2; // ось, которая смотрит к макушке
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
float vx = 0, vy = 0;                    // сглаженная скорость
float accX = 0, accY = 0;                // дробные остатки пикселей
bool paused = false;
bool wasConnected = false;

// Поворот головы от положения "прямо": столбцы матрицы = оси датчика сейчас,
// записанные в осях датчика при калибровке.
float R[3][3] = {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}};
float g0[3] = {0, 0, 1};                 // куда был "верх" при калибровке
unsigned long stillSince = 0;            // с какого момента голова неподвижна, 0 = движется

// состояние прокрутки
bool scrolling = false;
bool scrollReady = false;                // голова вернулась прямо, можно листать
float scrollZero = 0;                    // кивок в начале прокрутки
float scrollAcc = 0;
unsigned long scrollLast = 0;

unsigned long flashStart = 0;            // подтверждение вспышками
bool flashing = false;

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

// ---------- Положение головы ----------

float dot3(const float a[3], const float b[3]) {
  return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
}

void cross3(const float a[3], const float b[3], float out[3]) {
  out[0] = a[1] * b[2] - a[2] * b[1];
  out[1] = a[2] * b[0] - a[0] * b[2];
  out[2] = a[0] * b[1] - a[1] * b[0];
}

bool normalize3(float v[3]) {
  float n = sqrtf(dot3(v, v));
  if (n < 0.001f) return false;
  for (int k = 0; k < 3; k++) v[k] /= n;
  return true;
}

// Текущее положение головы становится "прямо"
void setNeutral(const float acc[3]) {
  for (int i = 0; i < 3; i++)
    for (int j = 0; j < 3; j++) R[i][j] = (i == j) ? 1 : 0;
  float a[3] = {acc[0], acc[1], acc[2]};
  if (normalize3(a)) for (int k = 0; k < 3; k++) g0[k] = a[k];
  stillSince = 0;
}

// Наклон к плечу: насколько ось "ухо-ухо" ушла вверх или вниз относительно макушки.
// Просто поворот головы вбок на этот угол не влияет ни сидя, ни лёжа.
float tiltAngle() {
  return ROLL_SIGN * asinf(constrain(R[UP_ACC_AXIS][ROLL_ACC_AXIS], -1.0f, 1.0f)) * 57.2958f;
}

// Кивок: больше нуля = подбородок вверх
float nodAngle() {
  int fwd = 3 - ROLL_ACC_AXIS - UP_ACC_AXIS;
  return asinf(constrain(R[UP_ACC_AXIS][fwd], -1.0f, 1.0f)) * 57.2958f;
}

// Гироскоп ведёт положение головы, акселерометр не даёт ему уплыть.
void updateHead(const float acc[3], const float gc[3], float dt) {
  float w[3];                                   // рад/с, в осях датчика
  for (int k = 0; k < 3; k++) w[k] = gc[k] * 0.0174533f;

  float a[3] = {acc[0], acc[1], acc[2]};
  float len = sqrtf(dot3(a, a));
  if (len > 0.85f && len < 1.15f) {             // нет рывка, акселерометру можно верить
    normalize3(a);
    float expected[3], err[3];
    for (int k = 0; k < 3; k++)
      expected[k] = R[0][k] * g0[0] + R[1][k] * g0[1] + R[2][k] * g0[2];
    cross3(a, expected, err);
    for (int k = 0; k < 3; k++) w[k] += 1.0f * err[k];
  }

  // Поворот вокруг вертикали акселерометр не видит. Лёжа это как раз наклон к плечу,
  // поэтому, пока голова спокойна, очень медленно возвращаем его к нулю.
  bool still = fabsf(gc[0]) < 2 && fabsf(gc[1]) < 2 && fabsf(gc[2]) < 2;
  if (still && fabsf(tiltAngle()) < TILT_RELEASE_DEG) {
    float ear[3] = {R[0][ROLL_ACC_AXIS], R[1][ROLL_ACC_AXIS], R[2][ROLL_ACC_AXIS]};
    float c[3];
    cross3(g0, ear, c);
    float rate = -0.1f * ear[UP_ACC_AXIS] * c[UP_ACC_AXIS];
    for (int k = 0; k < 3; k++)
      w[k] += rate * (R[0][k] * g0[0] + R[1][k] * g0[1] + R[2][k] * g0[2]);
  }

  for (int i = 0; i < 3; i++) {                 // R = R * (I + [w]*dt)
    float r0 = R[i][0], r1 = R[i][1], r2 = R[i][2];
    R[i][0] = r0 + (r1 * w[2] - r2 * w[1]) * dt;
    R[i][1] = r1 + (r2 * w[0] - r0 * w[2]) * dt;
    R[i][2] = r2 + (r0 * w[1] - r1 * w[0]) * dt;
  }
  normalize3(R[0]);                             // держим матрицу поворота ровной
  float d = dot3(R[0], R[1]);
  for (int k = 0; k < 3; k++) R[1][k] -= d * R[0][k];
  normalize3(R[1]);
  cross3(R[0], R[1], R[2]);

  // Голова долго и неподвижно лежит наклонённой: значит, изменилась сама поза.
  unsigned long now = millis();
  if (!still || paused || fabsf(tiltAngle()) < TILT_RELEASE_DEG) {
    stillSince = 0;
  } else if (stillSince == 0) {
    stillSince = now;
  } else if (now - stillSince > RECENTER_MS) {
    setNeutral(acc);
    Serial.println("Новое положение головы принято за прямо");
  }
}

// ---------- Светодиод ----------

void ledUpdate() {
  unsigned long t = millis();
  bool on;
  if (flashing && t - flashStart > 480) flashing = false;
  if (flashing)                     on = ((t - flashStart) % 160) < 80;
  else if (paused)                  on = (t % 2000) < 80;
  else if (scrolling)               on = (t % 250) < 125;
  else if (!bleMouse.isConnected()) on = (t % 1000) < 500;
  else                              on = true;
  digitalWrite(PIN_LED, on);
}

// ---------- Калибровка ----------

void calibrate() {
  Serial.println("Калибровка: держите голову прямо и неподвижно...");
  const int N = 300;                 // ~1.5 секунды
  float sumG[3] = {0, 0, 0};
  float sumA[3] = {0, 0, 0};
  int got = 0;
  for (int i = 0; i < N; i++) {
    float a[3], g[3];
    if (mpuRead(a, g)) {
      for (int k = 0; k < 3; k++) { sumG[k] += g[k]; sumA[k] += a[k]; }
      got++;
    }
    digitalWrite(PIN_LED, (i / 10) % 2);   // быстрое мигание
    delay(5);
  }
  if (got > 0) {
    for (int k = 0; k < 3; k++) gyroBias[k] = sumG[k] / got;
    setNeutral(sumA);                      // важно только направление
  }
  vx = vy = accX = accY = 0;
  tiltDir = 0;
  scrolling = false;
  Serial.printf("Готово. Смещение гироскопа: %.2f %.2f %.2f\n",
                gyroBias[0], gyroBias[1], gyroBias[2]);
}

void setPaused(bool p) {
  paused = p;
  vx = vy = 0;
  Serial.println(paused ? "Пауза" : "Курсор включён");
  // три вспышки как подтверждение; без delay, чтобы не терять движение головы
  flashing = true;
  flashStart = millis();
}

void setScrolling(bool on) {
  scrolling = on;
  scrollReady = false;
  scrollAcc = 0;
  scrollLast = millis();
  vx = vy = 0;
  Serial.println(on ? "Прокрутка: верните голову прямо и кивайте" : "Прокрутка выключена");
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
bool handleTilt(float d) {
  if (!TILT_CLICK_ENABLED) return false;
  unsigned long now = millis();

  if (tiltDir == 0) {
    if (fabs(d) > TILT_CLICK_DEG) {
      tiltDir = d > 0 ? 1 : -1;
      tiltStart = now;
      tiltPauseDone = false;
      if (scrolling) {                        // наклон в прокрутке = только выход
        setScrolling(false);
        tiltPauseDone = true;
      }
    }
    return fabs(d) > TILT_RELEASE_DEG;
  }

  unsigned long held = now - tiltStart;

  // долгий наклон вправо = пауза/включение (работает и во время паузы)
  if (tiltDir == 1 && !tiltPauseDone && held > TILT_PAUSE_MS) {
    setPaused(!paused);
    tiltPauseDone = true;
  }

  // долгий наклон влево = прокрутка
  if (tiltDir == -1 && !tiltPauseDone && !paused && SCROLL_ENABLED
      && held > TILT_MAX_MS && bleMouse.isConnected()) {
    setScrolling(true);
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

// ---------- Прокрутка ----------

void handleScroll(float dt) {
  unsigned long now = millis();
  if (!scrollReady) {                      // первый раз после возврата головы
    scrollReady = true;
    scrollZero = nodAngle();
    scrollLast = now;
  }
  float d = nodAngle() - scrollZero;
  float over = fabs(d) - SCROLL_DEADZONE_DEG;
  if (over <= 0) {
    scrollAcc = 0;
    if (now - scrollLast > SCROLL_IDLE_MS) setScrolling(false);
    return;
  }
  scrollLast = now;
  float speed = min(over * SCROLL_SPEED, SCROLL_MAX);
  scrollAcc += (d > 0 ? speed : -speed) * dt;
  int steps = (int)scrollAcc;
  if (steps != 0) {
    scrollAcc -= steps;
    bleMouse.move(0, 0, SCROLL_SIGN * steps);   // плюс = вверх
  }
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
  float dt = min((now - last) / 1000.0f, 0.05f);
  last = now;

  handleButton();

  float a[3], g[3], gc[3];
  if (!mpuRead(a, g)) return;
  for (int k = 0; k < 3; k++) gc[k] = g[k] - gyroBias[k];
  trackBias(g, gc);
  updateHead(a, gc, dt);

  if (DEBUG_AXES) {
    static unsigned long lastPrint = 0;
    if (now - lastPrint > 100) {
      lastPrint = now;
      Serial.printf("gyro X:%7.1f Y:%7.1f Z:%7.1f | acc X:%5.2f Y:%5.2f Z:%5.2f | tilt:%6.1f nod:%6.1f\n",
                    gc[0], gc[1], gc[2], a[0], a[1], a[2], tiltAngle(), nodAngle());
    }
  }

  bool connected = bleMouse.isConnected();
  if (connected && !wasConnected) Serial.println("Подключено!");
  if (!connected && wasConnected) Serial.println("Отключено, жду подключения...");
  wasConnected = connected;

  ledUpdate();

  if (!connected && scrolling) setScrolling(false);
  bool tilting = handleTilt(tiltAngle());
  if (!connected || paused || tilting) {
    vx = vy = 0;
    return;
  }
  if (scrolling) {
    handleScroll(dt);
    return;
  }
  moveCursor(YAW_SIGN * gc[YAW_AXIS], PITCH_SIGN * gc[PITCH_AXIS]);
}
