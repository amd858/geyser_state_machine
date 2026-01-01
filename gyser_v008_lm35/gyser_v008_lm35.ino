
#include <EEPROM.h>
#include <CRC8.h>
#include <math.h>
#include <OneWire.h>
#include <DallasTemperature.h>
#include <TM1637Display.h>
#include <avr/wdt.h>
#include <TimerOne.h>
#define coil 9
#define battery_cut_pin 5
#define led_blinker 6
#define TEMPERATURE_READ_INTERVAL 0
#define SPEED_CHANGE_INTERVAL 15  // 15
#define ONE_WIRE_BUS 4            // think twice
#define TEMPERATURE_DIFFERENCE_FOR_NORMAL_INCREMENT 3
#define TARGET_TEMPERATURE 33
#define dip_switch_a 14
#define dip_switch_b 15
#define dip_switch_c 16
#define dip_switch_d 17
#define AC_LOAD 2
#define DIO 19
#define CLK 18

TM1637Display display(CLK, DIO);
OneWire oneWire(ONE_WIRE_BUS);

class FakeSensor {
public:
  float dummyTemp = 35.0;
  int fakeDeviceCount = 2;

  void setDummy(float t) {
    dummyTemp = t;
  }

  void setDeviceCount(int count) {
    fakeDeviceCount = count;
  }

  void begin() {
    // do nothing (pretend sensor started)
  }

  int getDeviceCount() {
    return fakeDeviceCount;
  }

  void requestTemperatures() {
    // do nothing
  }

  float getTempCByIndex(int index) {
    return dummyTemp;
  }
};

#define USE_FAKE_SENSOR  // <-- remove this line to use real sensor

#ifdef USE_FAKE_SENSOR
FakeSensor sensors;
#else
DallasTemperature sensors(&oneWire);
#endif




const byte INTERRUPT_PIN = 3;
const byte TRIAC_PULSE_MICROS = 30;
volatile bool triacOn;

int starting_index_global = 0;
int ending_index_global = 0;
int default_index_global = 0;


int deviceCount = 0;
float tempC;




int pump_curent_speed_global = 0;
// Output to Opto Triac pin
int dimming = 128;  // Dimming level (0-128)  0 = ON, 128 = OFF

const int values_aray[] = { 9800, 6891, 6740, 6593, 6450, 6309, 5969, 5640, 5318, 5000, 4488, 3963, 3406, 2789, 0 };
//                        {   0%,   22%, 24%,  26%,  28%,  30%,  35%,  40%,  45%,  50%,  58%,  66%,  74%,  82%, 100%}



// const int values_aray[] = { 10000, 6891, 6740, 6593, 6450, 6309, 5969, 5640, 5318, 5000, 4488, 3963, 3406, 2789, 0 };
// //                        {   0%,   22%, 24%,  26%,  28%,  30%,  35%,  40%,  45%,  50%,  58%,  66%,  74%,  82%, 100%}



enum HeaterStates {
  START,
  COIL_ON,
  BOUNCING_BEFORE_COIL_ON,
  COIL_OFF,
  BOUNCING_BEFORE_COIL_OFF,
  RESETING,
  COIL_ON_PUMP_100,
  SPEED_SETTING_STATE,
  LOGGING_STATE,
  TEMPERATURE_ACTION_STATE
};



unsigned char old_geyser_state;
bool print_message = false;
void setup() {
  pinMode(battery_cut_pin, OUTPUT);
  pinMode(led_blinker, OUTPUT);
  pinMode(coil, INPUT_PULLUP);
  pinMode(dip_switch_a, INPUT_PULLUP);
  pinMode(dip_switch_b, INPUT_PULLUP);
  pinMode(dip_switch_c, INPUT_PULLUP);
  pinMode(dip_switch_d, INPUT_PULLUP);
  display.setBrightness(0x0f);
  digitalWrite(battery_cut_pin, LOW);
  Serial.begin(115200);
  pinMode(AC_LOAD, OUTPUT);
  sensors.begin();
  // Use 1.1 V reference for ADC measurements
  analogReference(INTERNAL);
  deviceCount = sensors.getDeviceCount();
  //  sensors.setWaitForConversion(false);
  Serial.print(deviceCount, DEC);
  Serial.println(" devices.");
  dipSwitchSpeedOffset();
  display.clear();
  wdt_enable(WDTO_8S);
  Serial.println("welcome");

  // pinMode(TRIAC_PIN, OUTPUT);
  delay(1000);
  attachInterrupt(digitalPinToInterrupt(INTERRUPT_PIN), zero_crosss_int, RISING);

  // attachInterrupt(1, zero_crosss_int, RISING);
  Timer1.initialize();
  Timer1.attachInterrupt(triacPulse);
}

// void zeroCrossing() {
void zero_crosss_int() {
  int dimtime = dimming;
  triacOn = false;
  if (dimtime == 0) {
    digitalWrite(AC_LOAD, HIGH);
  } else {
    if (dimtime >= 9800) {
      digitalWrite(AC_LOAD, LOW);
      // Do nothing - don't turn on
  } else {
    // digitalWrite(AC_LOAD, LOW);
    Timer1.setPeriod(dimtime);  // to call triacPulse() after off period
    }
  }
}
void triacPulse() {
  // digitalWrite(AC_LOAD, HIGH);  // Fire the TRIAC
  // delayMicroseconds(10);        // triac On propogation delay                              // (for 60Hz use 8.33) Some Triacs need a longer period
  // digitalWrite(AC_LOAD, LOW);   // No longer trigger the TRIAC (the next zero crossing will swith it off) TRIAC
  // Timer1.stop();

  if (triacOn) {  // stop pulse
    digitalWrite(AC_LOAD, LOW);
    Timer1.stop();
  } else {  // start pulse
    digitalWrite(AC_LOAD, HIGH);
    triacOn = true;
    Timer1.setPeriod(TRIAC_PULSE_MICROS);
  }
}

uint8_t calculateCRC(uint8_t error_data) {
  CRC8 crc;
  crc.add(error_data);
  return crc.calc();
}

void setDefaultSpeedInEeprom(uint8_t default_speed_index) {
  EEPROM.put(0, default_speed_index);
  EEPROM.put(1, calculateCRC(default_speed_index));
}

bool checkDefaultSpeedInEeprom() {
  uint8_t storedIndex;
  uint8_t storedCRC;
  EEPROM.get(0, storedIndex);
  EEPROM.get(1, storedCRC);
  CRC8 crc;
  crc.add(storedIndex);
  uint8_t recalculatedCRC = crc.calc();
  if (storedCRC == recalculatedCRC) {
    default_index_global = storedIndex;
    return true;
  } else {
    return false;
  }
}


void dipSwitchSpeedOffset() {
  int offset = readDipSwitch();

  starting_index_global = offset + 1;
  ending_index_global = offset + 7;
  if (checkDefaultSpeedInEeprom()) {
    default_index_global = constrain(default_index_global, starting_index_global, ending_index_global);
  } else {
    default_index_global = offset + 4;
  }

  if (!digitalRead(dip_switch_d)) {
    starting_index_global = ending_index_global;
    default_index_global = ending_index_global;
  }
}

int readDipSwitch() {
  int result = 0;
  if (!digitalRead(dip_switch_c)) {
    result += 1;
  }
  result <<= 1;
  if (!digitalRead(dip_switch_b)) {
    result += 1;
  }
  result <<= 1;
  if (!digitalRead(dip_switch_a)) {
    result += 1;
  }

  result = constrain(result, 0, 7);

  // Serial.println(result);
  return result;
}

// void zero_crosss_int()  //function to be fired at the zero crossing to dim the light
// {
//   int dimtime = dimming;
//   if (dimming > 7952) {
//     digitalWrite(AC_LOAD, LOW);
//     return;  // Don't turn on
//   }
//   if (dimming < 2789) {
//     // Don't turn off
//     digitalWrite(AC_LOAD, HIGH);  // Fire the TRIAC
//     return;
//   }
//   delayMicroseconds(dimtime);   // Wait till firing the TRIAC
//   digitalWrite(AC_LOAD, HIGH);  // Fire the TRIAC
//   delayMicroseconds(10);        // triac On propogation delay                              // (for 60Hz use 8.33) Some Triacs need a longer period
//   digitalWrite(AC_LOAD, LOW);   // No longer trigger the TRIAC (the next zero crossing will swith it off) TRIAC
// }


void pumpSpeedSetter(int speed) {
  pump_curent_speed_global = speed;
  dimming = values_aray[speed];
}
void ActionOnTemperature() {
  int pump_curent_speed_local = pump_curent_speed_global;
  sensors.requestTemperatures();
  float temp2 = sensors.getTempCByIndex(1);
  if (temp2 > 0 && temp2 < 85) {
    float excess_temp = temp2 - TARGET_TEMPERATURE;
    if (abs(excess_temp) >= 0.25) {
      if (excess_temp > 0) {
        pump_curent_speed_local -= (abs(excess_temp) > TEMPERATURE_DIFFERENCE_FOR_NORMAL_INCREMENT) ? 2 : 1;
      } else {
        pump_curent_speed_local += (abs(excess_temp) > TEMPERATURE_DIFFERENCE_FOR_NORMAL_INCREMENT) ? 1 : 1;
      }
      pump_curent_speed_local = constrain(pump_curent_speed_local, starting_index_global, ending_index_global);
    }
    setDefaultSpeedInEeprom(pump_curent_speed_local);
    pumpSpeedSetter(pump_curent_speed_local);
  } else {
    return;
  }
}
void ActionOnHighTemperature() {
  int pump_curent_speed_local = pump_curent_speed_global;
  sensors.requestTemperatures();
  float temp2 = sensors.getTempCByIndex(1);

  if (temp2 > 0 && temp2 < 85) {
    float excess_temp = temp2 - TARGET_TEMPERATURE;
    if (abs(excess_temp) >= 0.25) {
      if (excess_temp > 0) {
        pump_curent_speed_local -= (abs(excess_temp) > TEMPERATURE_DIFFERENCE_FOR_NORMAL_INCREMENT) ? 2 : 1;
      } else {
        return;
      }
      pump_curent_speed_local = constrain(pump_curent_speed_local, starting_index_global, ending_index_global);
    }
    setDefaultSpeedInEeprom(pump_curent_speed_local);
    pumpSpeedSetter(pump_curent_speed_local);
  } else {
    return;
  }
}

unsigned char geyser_processing(unsigned char geyser_state, bool geyserCoil) {
  static int bounce_count = 0;
  static int start_pump_100_on_time = 10;

  switch (geyser_state) {
    case START:
      serial_print_message(geyser_state, "IN START");
      if (geyserCoil) {
        geyser_state = BOUNCING_BEFORE_COIL_ON;
        serial_print_message(geyser_state, "Going To BOUNCING_BEFORE_COIL_ON");
        bounce_count = 0;
      } else {
        pumpSpeedSetter(0);
        geyser_state = COIL_OFF;
        serial_print_message(geyser_state, "Going COIL_OFF");
      }
      break;
    case COIL_ON_PUMP_100:
      serial_print_message(geyser_state, "IN COIL_ON_PUMP_100");
      if (geyserCoil) {
          if (bounce_count >= start_pump_100_on_time) {
            dipSwitchSpeedOffset();
            pumpSpeedSetter(default_index_global);
            geyser_state = COIL_ON;
            serial_print_message(geyser_state, "Going COIL_ON");
            bounce_count = 0;
          } else {
            bounce_count++;
        }
      } else {
        geyser_state = BOUNCING_BEFORE_COIL_OFF;
        serial_print_message(geyser_state, "Going COIL_OFF");
        bounce_count = 0;
      }
      break;
    case COIL_ON:
      serial_print_message(geyser_state, "IN COIL_ON");
      if (!geyserCoil) {
        geyser_state = BOUNCING_BEFORE_COIL_OFF;
        serial_print_message(geyser_state, "Going BOUNCING_BEFORE_COIL_OFF");
        bounce_count = 0;
      }
      break;
    case BOUNCING_BEFORE_COIL_ON:
      serial_print_message(geyser_state, "IN BOUNC_B_COIL_ON");
      if (geyserCoil) {
        if (bounce_count > 0) {
          geyser_state = COIL_ON_PUMP_100;
          serial_print_message(geyser_state, "going to COIL_ON_PUMP_100");
          pumpSpeedSetter(14);  // max speed
          bounce_count = 0;
        }
        bounce_count++;
      } else {
        geyser_state = COIL_OFF;
        pumpSpeedSetter(0);
      }
      break;

    case COIL_OFF:
      serial_print_message(geyser_state, "IN COIL_OFF");
      if (geyserCoil) {
        bounce_count = 0;
        geyser_state = BOUNCING_BEFORE_COIL_ON;
        serial_print_message(geyser_state, "Going BOUNCING_BEFORE_COIL_OFF");
      }
      break;

    case BOUNCING_BEFORE_COIL_OFF:
      serial_print_message(geyser_state, "IN BOUNCING_BEFORE_COIL_OFF");
      if (!geyserCoil) {
        bounce_count++;
        if (bounce_count > 1) {
          digitalWrite(battery_cut_pin, HIGH);  //power cut
          geyser_state = RESETING;
          serial_print_message(geyser_state, "going to RESETING");
          bounce_count = 0;
          pumpSpeedSetter(0);
        }
      } else {
        geyser_state = COIL_ON;
      }
      break;
    case RESETING:
      serial_print_message(geyser_state, "IN RESETING");
      bounce_count++;
      if (bounce_count > 2) {
        digitalWrite(battery_cut_pin, LOW);  //power restore
        geyser_state = COIL_OFF;
        serial_print_message(geyser_state, "going to COIL_OFF  from BOUNCING_BEFORE_COIL_OFF");
        pumpSpeedSetter(0);

        bounce_count = 0;
      }
      break;

    default:
      geyser_state = COIL_OFF;
      pumpSpeedSetter(0);
      serial_print_message(geyser_state, "default state");
  }
  return geyser_state;
}

void serial_print_message(unsigned char geyser_state, const char* finalstr) {
  static float temp1 = 0;
  static float temp2 = 0;
  static int pump_speed_old = 0;


  if (print_message) {
    if (old_geyser_state != geyser_state || pump_curent_speed_global != pump_speed_old) {
      old_geyser_state = geyser_state;
      pump_speed_old = pump_curent_speed_global;
      Serial.print(starting_index_global);
      Serial.print(",");
      Serial.print(ending_index_global);
      Serial.print(",");
      Serial.print(default_index_global);
      Serial.print(",");
      Serial.print(pump_curent_speed_global);
      Serial.print(",");
      Serial.print(finalstr);
      Serial.println();
      display.showNumberDec(geyser_state, 0, 1, 2);
      display.showNumberHexEx(pump_curent_speed_global, 0, false, 1, 3);
    }
  }
}
void print_temperature() {
  static int counter_tic = 0;
  if (++counter_tic > 10) {
    int reading = analogRead(A6);
    float voltage = reading * 1.1 / 1024.0;
    float temperatureC = voltage * 100;
    int temperature_int = round(temperatureC);
    display.showNumberDec(temperature_int, 0, 2, 0);
    counter_tic = 0;
  }
}
void loop() {
  static unsigned char geyser_state = COIL_ON;
  wdt_reset();
  bool geyserCoil = !digitalRead(coil);
  if (geyserCoil) {
    display.setBrightness(7);

  } else {
    display.setBrightness(1);
  print_temperature();
  }
  print_message = true;
  digitalWrite(led_blinker, !digitalRead(led_blinker));
  geyser_state = geyser_processing(geyser_state, geyserCoil);
  delay(500);
}