#include "USB.h"
#include "USBHIDKeyboard.h"
#include "Preferences.h"

#define INPUT_1 1
#define INPUT_2 2
#define INPUT_3 3
#define INPUT_4 4
#define INPUT_COUNT 4
#define DEBOUNCE_MS 25

USBHIDKeyboard Keyboard;
Preferences preferences;

const uint8_t inputPins[INPUT_COUNT] = {
  INPUT_1, INPUT_2, INPUT_3, INPUT_4
};

// USB HID usage codes:
// 44 = Space, 40 = Enter, 76 = Delete, 43 = Tab
uint8_t keyCodes[INPUT_COUNT] = {44, 40, 76, 43};

// 1 = press once; 2 = hold while pressed
uint8_t inputModes[INPUT_COUNT] = {1, 1, 1, 1};

bool lastReading[INPUT_COUNT] = {HIGH, HIGH, HIGH, HIGH};
bool stableState[INPUT_COUNT] = {HIGH, HIGH, HIGH, HIGH};
unsigned long lastChange[INPUT_COUNT] = {0, 0, 0, 0};
bool keyIsDown[INPUT_COUNT] = {false, false, false, false};

void loadSettings() {
  preferences.begin("switchcfg", false);
  for (int i = 0; i < INPUT_COUNT; i++) {
    String keyName = "key" + String(i);
    String modeName = "mode" + String(i);
    keyCodes[i] = preferences.getUChar(
      keyName.c_str(), keyCodes[i]
    );
    inputModes[i] = preferences.getUChar(
      modeName.c_str(), inputModes[i]
    );
    if (keyCodes[i] == 0 || keyCodes[i] > 0xE7) {
      keyCodes[i] = 44;
    }
    if (inputModes[i] != 1 && inputModes[i] != 2) {
      inputModes[i] = 1;
    }
  }
}

void saveSetting(int inputNumber) {
  String keyName = "key" + String(inputNumber - 1);
  String modeName = "mode" + String(inputNumber - 1);
  preferences.putUChar(
    keyName.c_str(), keyCodes[inputNumber - 1]
  );
  preferences.putUChar(
    modeName.c_str(), inputModes[inputNumber - 1]
  );
}

void sendConfiguration() {
  Serial.print("CFG");
  for (int i = 0; i < INPUT_COUNT; i++) {
    Serial.print(",");
    Serial.print(keyCodes[i]);
    Serial.print(",");
    Serial.print(inputModes[i]);
  }
  Serial.println();
}

void processCommand(String command) {
  command.trim();
  if (command == "GET") {
    sendConfiguration();
    return;
  }

  if (command.startsWith("SET,")) {
    int firstComma = command.indexOf(',');
    int secondComma = command.indexOf(',', firstComma + 1);
    int thirdComma = command.indexOf(',', secondComma + 1);
    if (secondComma < 0 || thirdComma < 0) {
      Serial.println("ERROR");
      return;
    }

    int inputNumber = command.substring(
      firstComma + 1, secondComma
    ).toInt();
    int newKey = command.substring(
      secondComma + 1, thirdComma
    ).toInt();
    int newMode = command.substring(
      thirdComma + 1
    ).toInt();

    if (inputNumber < 1 || inputNumber > INPUT_COUNT ||
        newKey < 1 || newKey > 0xE7 ||
        (newMode != 1 && newMode != 2)) {
      Serial.println("ERROR");
      return;
    }

    int index = inputNumber - 1;
    if (keyIsDown[index]) {
      Keyboard.releaseRaw(keyCodes[index]);
      keyIsDown[index] = false;
    }
    keyCodes[index] = newKey;
    inputModes[index] = newMode;
    saveSetting(inputNumber);

    Serial.print("OK,");
    Serial.print(inputNumber);
    Serial.print(",");
    Serial.print(newKey);
    Serial.print(",");
    Serial.println(newMode);
    return;
  }

  Serial.println("ERROR");
}

void setup() {
  for (int i = 0; i < INPUT_COUNT; i++) {
    pinMode(inputPins[i], INPUT_PULLUP);
  }
  loadSettings();
  Keyboard.begin();
  USB.begin();
  Serial.begin(115200);
}

void loop() {
  while (Serial.available()) {
    String command = Serial.readStringUntil('\n');
    processCommand(command);
  }

  unsigned long now = millis();
  for (int i = 0; i < INPUT_COUNT; i++) {
    bool reading = digitalRead(inputPins[i]);
    if (reading != lastReading[i]) {
      lastChange[i] = now;
      lastReading[i] = reading;
    }
    if ((now - lastChange[i]) >= DEBOUNCE_MS &&
        reading != stableState[i]) {
      stableState[i] = reading;
      if (inputModes[i] == 1) {
        // Press once when activated.
        if (stableState[i] == LOW) {
          Keyboard.pressRaw(keyCodes[i]);
          delay(10);
          Keyboard.releaseRaw(keyCodes[i]);
        }
      } else {
        // Hold key while switch is activated.
        if (stableState[i] == LOW && !keyIsDown[i]) {
          Keyboard.pressRaw(keyCodes[i]);
          keyIsDown[i] = true;
        } else if (stableState[i] == HIGH && keyIsDown[i]) {
          Keyboard.releaseRaw(keyCodes[i]);
          keyIsDown[i] = false;
        }
      }
    }
  }
}
