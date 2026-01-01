
#include <TM1637Display.h>
#include <avr/wdt.h>

#define PUMP_SPEED_BIT_0 5
#define PUMP_SPEED_BIT_1 4
#define PUMP_SPEED_BIT_2 3
#define PUMP_SPEED_BIT_3 2

#define battery_cut_pin 7
#define led_blinker 6
#define TAP_OPEN_PIN 9

#define TEMPERATURE_SENSOR_IN A6
#define TEMPERATURE_SENSOR_OUT A7
#define TARGET_TEMPERATURE 33
#define dip_switch_a 14
#define dip_switch_b 15
#define dip_switch_c 16
#define dip_switch_d 17
#define CLK 18
#define DIO 19

TM1637Display display(CLK, DIO);

int dip_switch_index_global = 0;
int curent_input_temperature_global = 0;
int curent_output_temperature_global = 0;
int pump_curent_speed_global = 0;

int water_temperature_pump_speed_array[30] = { 13, 12, 12, 11, 11, 11, 10, 10, 9, 9, 8, 8, 8, 7, 7, 6, 6, 5, 5, 5, 4, 4, 3, 3, 3, 2, 2, 1, 1, 0 };

enum HeaterStates {
  START,
  TAP_STARTED,
  BOUNCING_BEFORE_TAP_STARTED,
  TAP_CLOSED,
  BOUNCING_BEFORE_TAP_CLOSED,
  RESETING,
  TAP_STARTED_PUMP_100
};


void setup() {
  pinMode(battery_cut_pin, OUTPUT);
  pinMode(led_blinker, OUTPUT);
  pinMode(TAP_OPEN_PIN, INPUT_PULLUP);
  pinMode(dip_switch_a, INPUT_PULLUP);
  pinMode(dip_switch_b, INPUT_PULLUP);
  pinMode(dip_switch_c, INPUT_PULLUP);
  pinMode(dip_switch_d, INPUT_PULLUP);
  pinMode(PUMP_SPEED_BIT_0, OUTPUT);
  pinMode(PUMP_SPEED_BIT_1, OUTPUT);
  pinMode(PUMP_SPEED_BIT_2, OUTPUT);
  pinMode(PUMP_SPEED_BIT_3, OUTPUT);
  display.setBrightness(0x0f);
  digitalWrite(battery_cut_pin, LOW);
  Serial.begin(115200);
  analogReference(INTERNAL);
  display.clear();
  wdt_enable(WDTO_8S);
  Serial.println("welcome");
  delay(1000);
}




int pump_speed_calculator() {
  int result = 0;
  int input_temperature_capped = 0;
  int output_temperature_offset = 0;
  int output_gap = 0;
  input_temperature_capped = constrain(curent_input_temperature_global, 0, 29);
  /* 
  +2 if x <= -7
  +1 if -7 < x <= -3
  0  if -3 < x <= +1
  -1 if +1 < x <= +3
  -2 if x >+3
  */
  output_gap = curent_output_temperature_global - TARGET_TEMPERATURE;
  if (output_gap <= -7) {
    output_temperature_offset = 2;
  } else if (output_gap > -7 && output_gap <= -3) {
    output_temperature_offset = 1;
  } else if (output_gap > -3 && output_gap <= 1) {
    output_temperature_offset = 0;
  } else if (output_gap > 1 && output_gap <= 3) {
    output_temperature_offset = -1;
  } else if (output_gap > 3) {
    output_temperature_offset = -2;
  }

result = water_temperature_pump_speed_array[input_temperature_capped] + (dip_switch_index_global - 7) + output_temperature_offset;
result = constrain(result, 0, 14);
return result;
}

int readDipSwitch() {
  int result = 0;
  if (!digitalRead(dip_switch_d)) {
    result += 1;
  }
  result <<= 1;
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

  return result;
}

void pumpSpeedSetter(int speed) {
  speed = constrain(speed, 0, 14);  // 0000–1111
  pump_curent_speed_global = speed;
  digitalWrite(PUMP_SPEED_BIT_0, (speed >> 0) & 1);  // LSB
  digitalWrite(PUMP_SPEED_BIT_1, (speed >> 1) & 1);
  digitalWrite(PUMP_SPEED_BIT_2, (speed >> 2) & 1);
  digitalWrite(PUMP_SPEED_BIT_3, (speed >> 3) & 1);  // MSB
  Serial.println(speed);
}

unsigned char geyser_processing(unsigned char geyser_state, bool geyserCoil) {
  static int bounce_count = 0;
  static int start_pump_100_on_time = 10;
  static int interval_for_check_temprature = 10;

  switch (geyser_state) {
    case START:
      if (geyserCoil) {
        geyser_state = BOUNCING_BEFORE_TAP_STARTED;
        bounce_count = 0;
      } else {
        pumpSpeedSetter(0);
        geyser_state = TAP_CLOSED;
      }
      break;
    case TAP_STARTED_PUMP_100:
      if (geyserCoil) {
        if (bounce_count >= start_pump_100_on_time) {
          pumpSpeedSetter(pump_speed_calculator());
          geyser_state = TAP_STARTED;
          bounce_count = 0;
        } else {
          bounce_count++;
        }
      } else {
        geyser_state = BOUNCING_BEFORE_TAP_CLOSED;
        bounce_count = 0;
      }
      break;
    case TAP_STARTED:
      if (geyserCoil) {
        if (bounce_count >= interval_for_check_temprature) {
          pumpSpeedSetter(pump_speed_calculator());
          bounce_count = 0;
        } else {
          bounce_count++;
        }
      } else {
        geyser_state = BOUNCING_BEFORE_TAP_CLOSED;
        bounce_count = 0;
      }

      break;
    case BOUNCING_BEFORE_TAP_STARTED:
      if (geyserCoil) {
        if (bounce_count > 0) {
          geyser_state = TAP_STARTED_PUMP_100;
          pumpSpeedSetter(14);  // max speed
          bounce_count = 0;
        }
        bounce_count++;
      } else {
        geyser_state = TAP_CLOSED;
        pumpSpeedSetter(0);
      }
      break;

    case TAP_CLOSED:
      if (geyserCoil) {
        bounce_count = 0;
        geyser_state = BOUNCING_BEFORE_TAP_STARTED;
      }
      break;

    case BOUNCING_BEFORE_TAP_CLOSED:
      if (!geyserCoil) {
        bounce_count++;
        if (bounce_count > 1) {
          digitalWrite(battery_cut_pin, HIGH);  //power cut
          geyser_state = RESETING;
          bounce_count = 0;
          pumpSpeedSetter(0);
        }
      } else {
        geyser_state = TAP_STARTED;
      }
      break;
    case RESETING:
      bounce_count++;
      if (bounce_count > 2) {
        digitalWrite(battery_cut_pin, LOW);  //power restore
        geyser_state = TAP_CLOSED;
        pumpSpeedSetter(0);
        bounce_count = 0;
      }
      break;

    default:
      geyser_state = TAP_CLOSED;
      pumpSpeedSetter(0);
  }
  return geyser_state;
}
void read_tempratures() {
  int adc_reading_water_in_temp = analogRead(TEMPERATURE_SENSOR_IN);
  int adc_reading_water_out_temp = analogRead(TEMPERATURE_SENSOR_OUT);

  float temperatureC_in = (adc_reading_water_in_temp * 1.1 / 1024.0) * 100;
  float temperatureC_out = (adc_reading_water_out_temp * 1.1 / 1024.0) * 100;

  static float average_in = temperatureC_in;
  static float average_out = temperatureC_out;

  average_in = (average_in * 0.8) + (temperatureC_in * 0.2);
  average_out = (average_out * 0.5) + (temperatureC_out * 0.5);
  curent_input_temperature_global = average_in;
  curent_output_temperature_global = average_out;
  dip_switch_index_global = readDipSwitch();
}
void print_temperature() {
  static int counter_tic = 0;
  if (++counter_tic > 2) {
    read_tempratures();
    display.showNumberDec(curent_output_temperature_global, 0, 2, 0);
    display.showNumberHexEx(dip_switch_index_global, 0, false, 1, 2);
    display.showNumberHexEx(pump_curent_speed_global, 0, false, 1, 3);
    counter_tic = 0;
  }
}
void loop() {
  static unsigned char geyser_state = TAP_STARTED;
  wdt_reset();
  print_temperature();
  bool geyserCoil = !digitalRead(TAP_OPEN_PIN);
  if (geyserCoil) {
    display.setBrightness(7);

  } else {
    display.setBrightness(1);
  }
  // Serial.println(geyser_state);
  digitalWrite(led_blinker, !digitalRead(led_blinker));
  geyser_state = geyser_processing(geyser_state, geyserCoil);

  delay(500);
}