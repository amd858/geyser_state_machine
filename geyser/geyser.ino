#define coil 3
#define led 5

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
bool print_message = false;
void setup() {
  pinMode(led, OUTPUT);
  pinMode(coil, INPUT_PULLUP);
  digitalWrite(led, LOW);
  Serial.begin(9600);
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

    case COIL_ON_PUMP_100:

      if (!geyserCoil) {
        geyser_state = BOUNCING_BEFORE_COIL_OFF;
        bounce_count = 0;
      }
      geyser_state = COIL_ON_PUMP_100;

      break;
    case COIL_ON:
      serial_print_message("COIL_ON");

      if (!geyserCoil) {
        geyser_state = BOUNCING_BEFORE_COIL_OFF;
        bounce_count = 0;
      }



      break;
    case SPEED_SETTING_STATE:
      if (!geyserCoil) {
        geyser_state = BOUNCING_BEFORE_COIL_OFF;
        bounce_count = 0;
      }


      break;
    case LOGGING_STATE:
      if (!geyserCoil) {
        geyser_state = BOUNCING_BEFORE_COIL_OFF;
        bounce_count = 0;
      }

      break;


    case BOUNCING_BEFORE_COIL_ON:
      serial_print_message("BOUNCING_BEFORE_COIL_ON");

      if (geyserCoil) {
        if (bounce_count > 2) {
          geyser_state = COIL_ON_PUMP_100;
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

void loop() {
  bool geyserCoil = !digitalRead(coil);
  print_message = true;
  geyser_processing(geyserCoil);
  delay(100);
}