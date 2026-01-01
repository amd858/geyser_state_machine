
#include <OneWire.h>
#include <DallasTemperature.h>
#include <TM1637Display.h>
#define coil 9
#define led 5                      // think twice
#define START_PUMP_100_ON_TIME 50  //SECONDS
#define TEMPERATURE_READ_INTERVAL 0
#define SPEED_CHANGE_INTERVAL 1
#define ONE_WIRE_BUS 4  // think twice
#define TEMPERATURE_DIFFERENCE_FOR_NORMAL_INCREMENT 3
#define TARGET_TEMPERATURE 32
#define dip_switch_a 14
#define dip_switch_b 15
#define dip_switch_c 16
#define dip_switch_d 17
#define AC_LOAD 2
#define DIO 19
#define CLK 18
#include <math.h>


int starting_index_global = 0;
int ending_index_global = 0;
int default_index_global = 0;



TM1637Display display(CLK, DIO);
OneWire oneWire(ONE_WIRE_BUS);
DallasTemperature sensors(&oneWire);
int deviceCount = 0;
float tempC;



int pump_curent_speed_global = 0;
// Output to Opto Triac pin
int dimming = 128;  // Dimming level (0-128)  0 = ON, 128 = OFF
// int values_aray[] = { 10000, 6310, 5641, 5000, 4359, 3690, 2952, 0 };
int values_aray[] = { 10000, 6891, 6521, 6172, 5837, 5511, 5191, 4872, 4552, 4228, 3895, 3549, 3184, 2789, 0 };
//22  , 27 , 32 , 37 , 42 , 47 , 52 , 57 , 62 , 67 , 72 , 77 , 82
//6891,6521,6172,5837,5511,5191,4872,4552,4228,3895,3549,3184,2789


enum HeaterStates {
  START,
  COIL_ON,
  BOUNCING_BEFORE_COIL_ON,
  COIL_OFF,
  BOUNCING_BEFORE_COIL_OFF,
  RESETING,
  COIL_ON_PUMP_100,
  SPEED_SETTING_STATE,
  LOGGING_STATE
};

int bounce_count = 0;
unsigned char geyser_state = START;
unsigned char old_geyser_state;
bool print_message = false;
void setup() {
  pinMode(led, OUTPUT);
  pinMode(coil, INPUT_PULLUP);
  pinMode(dip_switch_a, INPUT_PULLUP);
  pinMode(dip_switch_b, INPUT_PULLUP);
  pinMode(dip_switch_c, INPUT_PULLUP);
  pinMode(dip_switch_d, INPUT_PULLUP);


  display.setBrightness(0x0f);
  digitalWrite(led, LOW);
  Serial.begin(115200);
  pinMode(AC_LOAD, OUTPUT);
  attachInterrupt(1, zero_crosss_int, RISING);
  sensors.begin();
  deviceCount = sensors.getDeviceCount();
  Serial.print(deviceCount, DEC);
  Serial.println(" devices.");
  dipSwitchSpeedOffset();
  display.clear();
}





void dipSwitchSpeedOffset() {
  int offset = readDipSwitch();

  starting_index_global = offset + 1;
  ending_index_global = offset + 7;
  default_index_global = offset + 4;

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

  Serial.println(result);
  return result;
}

void zero_crosss_int()  //function to be fired at the zero crossing to dim the light
{
  // Firing angle calculation : 1 full 50Hz wave =1/50=20ms
  // Every zerocrossing thus: (50Hz)-> 10ms (1/2 Cycle)
  // For 60Hz => 8.33ms (10.000/120)
  // 10ms=10000us
  // (10000us - 10us) / 128 = 75 (Approx) For 60Hz =>65

  // int dimtime = (75 * dimming);  // For 60Hz =>65
  int dimtime = dimming;  // For 60Hz =>65

  if (dimming > 7952) {
    digitalWrite(AC_LOAD, LOW);
    return;  // Don't turn on
  }
  if (dimming < 2789) {
    // Don't turn off
    digitalWrite(AC_LOAD, HIGH);  // Fire the TRIAC
    return;
  }
  delayMicroseconds(dimtime);   // Wait till firing the TRIAC
  digitalWrite(AC_LOAD, HIGH);  // Fire the TRIAC
  delayMicroseconds(10);        // triac On propogation delay                              // (for 60Hz use 8.33) Some Triacs need a longer period
  digitalWrite(AC_LOAD, LOW);   // No longer trigger the TRIAC (the next zero crossing will swith it off) TRIAC
}


void pumpSpeedSetter(int speed) {
  pump_curent_speed_global = speed;
  dimming = values_aray[speed];
}
void ActionOnTemperature() {
  int pump_curent_speed_local = pump_curent_speed_global;
  sensors.requestTemperatures();
  float temp2 = sensors.getTempCByIndex(1);
  float excess_temp = temp2 - TARGET_TEMPERATURE;

  if (abs(excess_temp) >= 0.5) {
    if (excess_temp > 0) {
      pump_curent_speed_local -= (abs(excess_temp) > TEMPERATURE_DIFFERENCE_FOR_NORMAL_INCREMENT) ? 4 : 1;
    } else {
      pump_curent_speed_local += (abs(excess_temp) > TEMPERATURE_DIFFERENCE_FOR_NORMAL_INCREMENT) ? 4 : 1;
    }
    pump_curent_speed_local = constrain(pump_curent_speed_local, starting_index_global, ending_index_global);
  }
  pumpSpeedSetter(pump_curent_speed_local);
}

void geyser_processing(bool geyserCoil) {
  static int speed_set_state_time_counter = 0;
  switch (geyser_state) {
    case START:
      serial_print_message("IN START");
      if (geyserCoil) {
        serial_print_message("Going To BOUNCING_BEFORE_COIL_ON");
        geyser_state = BOUNCING_BEFORE_COIL_ON;
        bounce_count = 0;
      } else {
        serial_print_message("Going COIL_OFF");
        pumpSpeedSetter(0);
        geyser_state = COIL_OFF;
      }
      break;
    case COIL_ON_PUMP_100:
      serial_print_message("IN COIL_ON_PUMP_100");
      if (geyserCoil) {
        if (bounce_count >= START_PUMP_100_ON_TIME) {
          serial_print_message("Going COIL_ON");
          geyser_state = COIL_ON;
          dipSwitchSpeedOffset();
          pumpSpeedSetter(default_index_global);
          bounce_count = 0;
        } else {
          bounce_count++;
        }
      } else {
        serial_print_message("Going COIL_OFF");
        geyser_state = BOUNCING_BEFORE_COIL_OFF;
        bounce_count = 0;
      }
      break;
    case COIL_ON:
      serial_print_message("IN COIL_ON");
      if (!geyserCoil) {
        serial_print_message("Going BOUNCING_BEFORE_COIL_OFF");
        geyser_state = BOUNCING_BEFORE_COIL_OFF;
        speed_set_state_time_counter = 0;
        bounce_count = 0;
      } else {
        if (bounce_count >= TEMPERATURE_READ_INTERVAL) {
          serial_print_message("going LOGGING_STATE");
          geyser_state = LOGGING_STATE;
          bounce_count = 0;
        } else {
          bounce_count++;
        }
      }

      break;
    case LOGGING_STATE:

      serial_print_message("IN LOGGING_STATE");
      if (!geyserCoil) {
        geyser_state = BOUNCING_BEFORE_COIL_OFF;
        serial_print_message("Going BOUNCING_BEFORE_COIL_OFF");
        speed_set_state_time_counter = 0;
        bounce_count = 0;
      } else {
        if (speed_set_state_time_counter >= SPEED_CHANGE_INTERVAL) {
          serial_print_message("Going SPEED_SETTING_STATE");
          geyser_state = SPEED_SETTING_STATE;
          speed_set_state_time_counter = 0;
        } else {
          speed_set_state_time_counter++;
          serial_print_message("Going COIL_ON");
          geyser_state = COIL_ON;
        }
      }
      break;
    case SPEED_SETTING_STATE:
      serial_print_message("IN SPEED SETTING STATE");
      if (!geyserCoil) {
        serial_print_message("Going To The Bouncing Before Coil ");
        geyser_state = BOUNCING_BEFORE_COIL_OFF;
        bounce_count = 0;
      } else {
        dipSwitchSpeedOffset();
        ActionOnTemperature();
        serial_print_message("Going COIL_ON");
        geyser_state = COIL_ON;
      }

      break;
    case BOUNCING_BEFORE_COIL_ON:
      serial_print_message("IN BOUNC_B_COIL_ON");
      if (geyserCoil) {
        if (bounce_count > 0) {
          geyser_state = COIL_ON_PUMP_100;
          serial_print_message("going to COIL_ON_PUMP_100");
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
      serial_print_message("IN COIL_OFF");
      // pumpSpeedSetter(0);
      if (geyserCoil) {
        bounce_count = 0;
        serial_print_message("Going BOUNCING_BEFORE_COIL_OFF");
        geyser_state = BOUNCING_BEFORE_COIL_ON;
      }
      break;

    case BOUNCING_BEFORE_COIL_OFF:
      serial_print_message("IN BOUNCING_BEFORE_COIL_OFF");
      if (!geyserCoil) {
        bounce_count++;
        if (bounce_count > 1) {
          digitalWrite(led, HIGH);  //power cut
          serial_print_message("going to RESETING");
          geyser_state = RESETING;
          bounce_count = 0;
          pumpSpeedSetter(0);
        }
      } else {
        geyser_state = COIL_ON;
      }
      break;
    case RESETING:
      serial_print_message("IN RESETING");
      bounce_count++;
      if (bounce_count > 10) {
        digitalWrite(led, LOW); //power restore
        serial_print_message("going to COIL_OFF  from BOUNCING_BEFORE_COIL_OFF");
        geyser_state = COIL_OFF;
        pumpSpeedSetter(0);

        bounce_count = 0;
      }
      break;
  }
}
float new_temperature_error_check(float new_temperature, float old_temperature) {
  if (new_temperature > -20) {
    return new_temperature;
  } else {
    return old_temperature;
  }
}
void serial_print_message(const char* finalstr) {
  static float temp1 = 0;
  static float temp2 = 0;
  static int pump_speed_old = 0;
  if (print_message) {
    if (old_geyser_state != geyser_state || pump_curent_speed_global != pump_speed_old) {
      old_geyser_state = geyser_state;
      pump_speed_old = pump_curent_speed_global;
      // Serial.println(message);
      sensors.requestTemperatures();
      temp1 = new_temperature_error_check(sensors.getTempCByIndex(0), temp1);
      temp2 = new_temperature_error_check(sensors.getTempCByIndex(1), temp2);
      Serial.print(temp1);
      Serial.print(",");
      Serial.print(temp2);
      Serial.print(",");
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
      int temperature_int = round(temp2);
      display.showNumberDec(temperature_int, 0, 2, 0);
      display.showNumberHexEx(pump_curent_speed_global, 0, false, 1, 3);
    }
  }
}

void loop() {
  bool geyserCoil = !digitalRead(coil);
  print_message = true;
  // print_message = false;

  geyser_processing(geyserCoil);
  delay(100);
}