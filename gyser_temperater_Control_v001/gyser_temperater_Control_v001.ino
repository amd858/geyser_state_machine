
#include <OneWire.h>
#include <DallasTemperature.h>

#define coil 9
#define led 5                      // think twice
#define START_PUMP_100_ON_TIME 50  //SECONDS
#define TEMPERATURE_READ_INTERVAL 0
#define SPEED_CHANGE_INTERVAL 1
#define ONE_WIRE_BUS 4  // think twice
#define TEMPERATURE_DIFFERENCE_FOR_NORMAL_INCREMENT 5
#define TARGET_TEMPERATURE 34

OneWire oneWire(ONE_WIRE_BUS);
DallasTemperature sensors(&oneWire);
int deviceCount = 0;
float tempC;
int pump_curent_speed_global = 0;
int AC_LOAD = 2;    // Output to Opto Triac pin
int dimming = 128;  // Dimming level (0-128)  0 = ON, 128 = OFF
// int values_aray[] = { 10000, 6310, 5641, 5000, 4359, 3690, 2952, 0 };
int values_aray[] = { 10000, 6891, 5641, 5000, 4359, 3690, 2952, 0 };
//0	36.9	43.59	50	56.41	63.1	70.48	100
//0	1	    2	    3	  4	    5	    7	    8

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
  digitalWrite(led, LOW);
  Serial.begin(115200);
  pinMode(AC_LOAD, OUTPUT);
  attachInterrupt(1, zero_crosss_int, RISING);
  sensors.begin();
  deviceCount = sensors.getDeviceCount();
  Serial.print(deviceCount, DEC);
  Serial.println(" devices.");
  // Serial.print(DateTime(F(__DATE__), F(__TIME__)));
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
  if (dimming < 2952) {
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
  sensors.requestTemperatures();
  float temp1 = sensors.getTempCByIndex(0);
  float temp2 = sensors.getTempCByIndex(1);

  float temperature_difference_target_postive = TARGET_TEMPERATURE - temp2;
  float temperature_difference_target_negative = temp2 - TARGET_TEMPERATURE;
  temperature_difference_target_postive = max(temperature_difference_target_postive, 0);
  temperature_difference_target_negative = max(temperature_difference_target_negative, 0);
  if (temperature_difference_target_postive >= 0.5 || temperature_difference_target_negative >= 0.5) {

    if (temperature_difference_target_postive) {
      if (temperature_difference_target_postive <= TEMPERATURE_DIFFERENCE_FOR_NORMAL_INCREMENT) {
        if (pump_curent_speed_global < 8) {
          pump_curent_speed_global += 1;
        }
      } else if (temperature_difference_target_postive > TEMPERATURE_DIFFERENCE_FOR_NORMAL_INCREMENT) {
        if (pump_curent_speed_global < 7) {
          pump_curent_speed_global += 2;
        } else if (pump_curent_speed_global < 8) {
          pump_curent_speed_global += 1;
        }
      }
    }
    if (temperature_difference_target_negative) {
      if (temperature_difference_target_negative <= TEMPERATURE_DIFFERENCE_FOR_NORMAL_INCREMENT) {
        if (pump_curent_speed_global > 1) {
          pump_curent_speed_global -= 1;
        }
      } else if (temperature_difference_target_negative > TEMPERATURE_DIFFERENCE_FOR_NORMAL_INCREMENT) {
        if (pump_curent_speed_global > 2) {
          pump_curent_speed_global -= 2;
        } else if (pump_curent_speed_global > 1) {
          pump_curent_speed_global -= 1;
        }
      }
    }
  }
  pumpSpeedSetter(pump_curent_speed_global);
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
          pumpSpeedSetter(2);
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
        ActionOnTemperature();
        serial_print_message("Going COIL_ON");
        geyser_state = COIL_ON;
      }

      break;
    case BOUNCING_BEFORE_COIL_ON:
      serial_print_message("IN BOUNC_B_COIL_ON");
      if (geyserCoil) {
        if (bounce_count > 1) {
          geyser_state = COIL_ON_PUMP_100;
          serial_print_message("going to COIL_ON_PUMP_100");
          pumpSpeedSetter(8);  // max speed
          bounce_count = 0;
        }
        bounce_count++;
      } else {
        geyser_state = COIL_OFF;
      }
      break;

    case COIL_OFF:
      serial_print_message("IN COIL_OFF");
      pumpSpeedSetter(0);
      if (geyserCoil) {
        bounce_count = 0;
        serial_print_message("Going BOUNCING_BEFORE_COIL_OFF");
        geyser_state = BOUNCING_BEFORE_COIL_ON;
      }
      break;

    case BOUNCING_BEFORE_COIL_OFF:
      serial_print_message("IN BOUNCING_BEFORE_COIL_OFF");
      if (!geyserCoil) {
        if (bounce_count > 2) {
          digitalWrite(led, HIGH);
          serial_print_message("going to RESETING");
          geyser_state = RESETING;
          bounce_count = 0;
          pumpSpeedSetter(0);
        }
        bounce_count++;
      } else {
        geyser_state = COIL_ON;
      }
      break;
    case RESETING:
      serial_print_message("IN RESETING");
      if (bounce_count > 10) {
        digitalWrite(led, LOW);
        serial_print_message("going to COIL_OFF  from BOUNCING_BEFORE_COIL_OFF");
        geyser_state = COIL_OFF;
        bounce_count = 0;
      }
      bounce_count++;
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
void serial_print_message(String message) {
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
      char temp1_string[6];
      char temp2_string[6];
      dtostrf(temp1, 4, 2, temp1_string);
      dtostrf(temp2, 4, 2, temp2_string);
      char data_line[100];
      // Serial.println(DateTime(F(__DATE__), F(__TIME__)));
      sprintf(data_line, "%d,%s,%s,%d,%s", TARGET_TEMPERATURE, temp1_string, temp2_string, pump_curent_speed_global, message.c_str());
      Serial.print("log string = ");
      Serial.println(data_line);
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