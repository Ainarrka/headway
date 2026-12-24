/*
  HeadWay, проверка 3: датчик чувствует движение?
  Рисует три линии в Serial Plotter:
    Povorot  поворот влево-вправо, градусы в секунду (вправо = вверх)
    Kivok    кивок, градусы в секунду (подбородок вверх = вверх)
    Naklon   наклон к плечу, градусы (к правому плечу = вверх)

  Первые 2 секунды после запуска датчик должен лежать неподвижно:
  светодиод часто мигает, идёт калибровка.

  Держите датчик плашмя, чипом вверх, стрелкой Y от себя, как она будет
  смотреть на голове: вперёд. Оси и знаки те же, что в HeadWayMouse.ino.
  Плата в Arduino IDE: ESP32 Dev Module. Скорость Serial Plotter: 115200.
*/

#include <Wire.h>

const int PIN_SDA = 21;
const int PIN_SCL = 22;
const int PIN_LED = 2;
const uint8_t MPU_ADDR = 0x68;

float zero[3] = {0, 0, 0};   // что гироскоп показывает в покое

void writeRegister(uint8_t reg, uint8_t value) {
  Wire.beginTransmission(MPU_ADDR);
  Wire.write(reg);
  Wire.write(value);
  Wire.endTransmission();
}

// acc: ускорение в g, gyro: скорость поворота в градусах в секунду
bool readSensor(float acc[3], float gyro[3]) {
  Wire.beginTransmission(MPU_ADDR);
  Wire.write(0x3B);
  if (Wire.endTransmission(false) != 0) return false;
  if (Wire.requestFrom((int)MPU_ADDR, 14) != 14) return false;
  int16_t raw[7];
  for (int i = 0; i < 7; i++) {
    int high = Wire.read();
    int low = Wire.read();
    raw[i] = (int16_t)((high << 8) | low);
  }
  for (int i = 0; i < 3; i++) {
    acc[i] = raw[i] / 16384.0;
    gyro[i] = raw[4 + i] / 65.5;      // raw[3] это температура
  }
  return true;
}

bool startSensor() {
  Wire.begin(PIN_SDA, PIN_SCL);
  Wire.setClock(400000);
  Wire.beginTransmission(MPU_ADDR);
  if (Wire.endTransmission() != 0) return false;
  writeRegister(0x6B, 0x01);          // проснуться
  delay(50);
  writeRegister(0x1A, 0x03);          // фильтр от дрожи
  writeRegister(0x1B, 0x08);          // гироскоп до 500 градусов в секунду
  writeRegister(0x1C, 0x00);          // акселерометр до 2g
  delay(50);
  return true;
}

// Запоминаем показания в покое, чтобы потом их вычитать
void calibrate() {
  float sum[3] = {0, 0, 0};
  int count = 0;
  for (int i = 0; i < 400; i++) {
    float acc[3], gyro[3];
    if (readSensor(acc, gyro)) {
      for (int k = 0; k < 3; k++) sum[k] += gyro[k];
      count++;
    }
    digitalWrite(PIN_LED, (i / 10) % 2);
    delay(5);
  }
  if (count > 0) for (int k = 0; k < 3; k++) zero[k] = sum[k] / count;
  digitalWrite(PIN_LED, HIGH);
}

void setup() {
  Serial.begin(115200);
  pinMode(PIN_LED, OUTPUT);
  while (!startSensor()) {
    Serial.println("Датчик не найден. Вернитесь к проверке 2.");
    delay(2000);
  }
  calibrate();
}

void loop() {
  float acc[3], gyro[3];
  if (readSensor(acc, gyro)) {
    float turn = -(gyro[2] - zero[2]);
    float nod = gyro[0] - zero[0];
    float length = sqrtf(acc[0] * acc[0] + acc[1] * acc[1] + acc[2] * acc[2]);
    float tilt = 0;
    if (length > 0.1f) tilt = -asinf(constrain(acc[0] / length, -1.0f, 1.0f)) * 57.2958f;
    Serial.printf("Povorot:%.1f,Kivok:%.1f,Naklon:%.1f\n", turn, nod, tilt);
  }
  delay(40);
}
