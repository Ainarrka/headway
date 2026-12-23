/*
  HeadWay, проверка 1: плата живая?
  Мигает синим светодиодом на плате и раз в секунду пишет строку в Serial Monitor.

  Плата в Arduino IDE: ESP32 Dev Module. Скорость Serial Monitor: 115200.
  Датчик и провода для этой проверки не нужны, только плата и кабель.
*/

const int PIN_LED = 2;   // встроенный светодиод на большинстве плат ESP32 DevKit

int seconds = 0;

void setup() {
  Serial.begin(115200);        // скорость разговора платы с компьютером
  pinMode(PIN_LED, OUTPUT);    // этим пином мы управляем сами
}

void loop() {
  digitalWrite(PIN_LED, HIGH); // включить светодиод
  delay(500);                  // подождать полсекунды
  digitalWrite(PIN_LED, LOW);  // выключить
  delay(500);

  seconds++;
  Serial.printf("Плата работает, секунд: %d\n", seconds);
}
