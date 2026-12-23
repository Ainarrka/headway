/*
  HeadWay, проверка 2: плата видит датчик MPU6050?
  Каждые 3 секунды ищет датчик и пишет в Serial Monitor, что нашла
  и какой провод проверить, если не нашла.

  Провода (подключать, когда плата отключена от USB):
    VCC -> 3V3,  GND -> GND,  SCL -> 22,  SDA -> 21
  Плата в Arduino IDE: ESP32 Dev Module. Скорость Serial Monitor: 115200.
*/

#include <Wire.h>

const int PIN_SDA = 21;
const int PIN_SCL = 22;

// Ищет датчик на двух пинах. Возвращает его адрес или 0, если никто не ответил.
// У MPU6050 адрес 0x68, а если пин AD0 соединён с 3V3, то 0x69.
int findSensor(int sda, int scl) {
  Wire.end();
  Wire.begin(sda, scl);
  Wire.setClock(100000);
  Wire.setTimeOut(50);
  for (int address = 0x68; address <= 0x69; address++) {
    Wire.beginTransmission(address);
    if (Wire.endTransmission() == 0) return address;
  }
  return 0;
}

// Датчик спрашивают: "Кто ты?" Настоящий MPU6050 отвечает 0x68.
int whoAmI(int address) {
  Wire.beginTransmission(address);
  Wire.write(0x75);
  if (Wire.endTransmission(false) != 0) return -1;
  if (Wire.requestFrom(address, 1) != 1) return -1;
  return Wire.read();
}

// На модуле датчика линии SDA и SCL подтянуты к питанию. Если провод на месте
// и питание есть, на пине будет HIGH, даже когда плата слабо тянет его вниз.
bool lineAlive(int pin) {
  pinMode(pin, INPUT_PULLDOWN);
  delay(5);
  bool high = digitalRead(pin) == HIGH;
  pinMode(pin, INPUT);
  return high;
}

void explainFailure() {
  Wire.end();
  bool sda = lineAlive(PIN_SDA);
  bool scl = lineAlive(PIN_SCL);
  Serial.println("ДАТЧИК НЕ НАЙДЕН");
  if (!sda && !scl) {
    Serial.println("  Похоже, у датчика нет питания.");
    Serial.println("  Проверьте VCC -> 3V3 и GND -> GND.");
  } else if (!sda) {
    Serial.println("  Нет связи по проводу SDA. Проверьте SDA -> 21.");
  } else if (!scl) {
    Serial.println("  Нет связи по проводу SCL. Проверьте SCL -> 22.");
  } else {
    Serial.println("  Провода SDA и SCL на месте, но датчик молчит.");
    Serial.println("  Проверьте GND -> GND и пайку ножек датчика.");
  }
}

void setup() {
  Serial.begin(115200);
  delay(1000);
}

void loop() {
  Serial.println();
  int address = findSensor(PIN_SDA, PIN_SCL);

  if (address != 0) {
    int id = whoAmI(address);
    if (address == 0x68) {
      Serial.println("ДАТЧИК НАЙДЕН, адрес 0x68. Всё правильно!");
    } else {
      Serial.println("Датчик найден, но адрес 0x69, а нужен 0x68.");
      Serial.println("  Отсоедините провод от пина AD0, если он там есть.");
    }
    Serial.printf("  Номер чипа: 0x%02X", id & 0xFF);
    Serial.println(id == 0x68 ? " (MPU6050)" : " (не 0x68: возможно, другой чип, запомните номер)");
  } else if (findSensor(PIN_SCL, PIN_SDA) != 0) {
    Serial.println("SDA и SCL ПЕРЕПУТАНЫ");
    Serial.println("  Отключите USB и поменяйте эти два провода местами.");
  } else {
    explainFailure();
  }

  delay(3000);
}
