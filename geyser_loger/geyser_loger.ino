#include <OneWire.h>
#include <DallasTemperature.h>
#include <SPI.h>
#include <SD.h>
#include "RTClib.h"
#define coil 3
#define led 13  // pin number 5
#define ONE_WIRE_BUS 5

RTC_DS1307 rtc;
File myFile;
OneWire oneWire(ONE_WIRE_BUS);
DallasTemperature sensors(&oneWire);
int deviceCount = 0;
float tempC;


// will store last time LED was updated

const long interval = 300000;
// const long interval = 60000;

enum HeaterStates {
  START,
  COIL_ON,
  BOUNCING_BEFORE_COIL_ON,
  COIL_OFF,
  BOUNCING_BEFORE_COIL_OFF,
  RESETING

};
int bounce_count = 0;

unsigned char geyser_state = START;
bool print_message = false;
void setup() {
  pinMode(led, OUTPUT);
  pinMode(coil, INPUT_PULLUP);
  digitalWrite(led, LOW);
  Serial.begin(115200);
  sensors.begin();
  rtc.begin();
  SD.begin(4);
  deviceCount = sensors.getDeviceCount();
  Serial.print(deviceCount, DEC);
  Serial.println(" devices.");
  logger();
}

void geyser_processing(bool geyserCoil) {
  switch (geyser_state) {
    case START:
      serial_print_message("START");
      if (geyserCoil) {
        geyser_state = BOUNCING_BEFORE_COIL_ON;
        bounce_count = 0;
      } else {
        geyser_state = COIL_OFF;
      }
      break;

    case COIL_ON:
      serial_print_message("COIL_ON");

      if (!geyserCoil) {
        geyser_state = BOUNCING_BEFORE_COIL_OFF;
        bounce_count = 0;
      }
      break;

    case BOUNCING_BEFORE_COIL_ON:
      serial_print_message("BOUNCING_BEFORE_COIL_ON");

      if (geyserCoil) {
        if (bounce_count > 2) {
          geyser_state = COIL_ON;
          bounce_count = 0;
        }
        bounce_count++;
      } else {
        geyser_state = COIL_OFF;
      }
      break;

    case COIL_OFF:
      serial_print_message("COIL_OFF");

      if (geyserCoil) {
        bounce_count = 0;
        geyser_state = BOUNCING_BEFORE_COIL_ON;
      }

      break;

    case BOUNCING_BEFORE_COIL_OFF:
      serial_print_message("BOUNCING_BEFORE_COIL_OFF");

      if (!geyserCoil) {
        if (bounce_count > 5) {
          digitalWrite(led, HIGH);
          geyser_state = RESETING;
          bounce_count = 0;
        }
        bounce_count++;
      } else {
        geyser_state = COIL_ON;
      }
      break;

    case RESETING:
      serial_print_message("RESETING");

      if (bounce_count > 10) {
        digitalWrite(led, LOW);
        geyser_state = COIL_OFF;
        bounce_count = 0;
      }
      bounce_count++;
      break;
  }
}
void serial_print_message(String message) {
  if (print_message) {
    Serial.println(message);
  }
}

void logger(){
sensors.requestTemperatures();
    DateTime now = rtc.now();
    myFile = SD.open("test.txt", FILE_WRITE);
    myFile.print(String(now.unixtime()) + ",");
    for (int i = 0; i < deviceCount; i++) {
      Serial.print("Sensor ");
      Serial.print(i + 1);
      Serial.print(" : ");
      tempC = sensors.getTempCByIndex(i);
      Serial.print(tempC);
      Serial.println("C  |  ");
      myFile.print(tempC);
      if (i < (deviceCount - 1)) {
        myFile.print(",");
      }
    }
    myFile.println();
    myFile.close();
    Serial.println("");
    myFile = SD.open("test.txt");
    if (myFile) {
      Serial.println("test.txt:");
      while (myFile.available()) {
        Serial.write(myFile.read());
      }
      myFile.close();
    } else {
      Serial.println("error opening test.txt");
    }
}
void loop() {
  static unsigned long previousMillis = 0;
  bool geyserCoil = !digitalRead(coil);
  print_message = true;
  geyser_processing(geyserCoil);
  delay(100);
  if ((millis() - previousMillis) >= interval) {
    logger();
    previousMillis = millis();
  }
    digitalWrite(LED_BUILTIN,!digitalRead(LED_BUILTIN));
    
}