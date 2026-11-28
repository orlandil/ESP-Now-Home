// ESP-NOW Home — firmware "hmi" (scheletro, vedi CLAUDE.md per il piano)
#include <Arduino.h>
#include "protocol.h"

void setup() {
  Serial.begin(115200);
  Serial.println("ESP-NOW Home: hmi avviato");
}

void loop() {
  delay(10);
}
