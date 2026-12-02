/*
  LOLIN-S2-MINI four-input USB-C adaptive switch interface
  Input 01 = GPIO 1; Input 02 = GPIO 2
  Input 03 = GPIO 3; Input 04 = GPIO 4
  Wire each normally-open switch between its GPIO pin and GND.

  Enable USB CDC On Boot in Arduino IDE. USB keyboard output and USB CDC
  serial configuration are both used by the Foot Pedal Configuration page.

  Serial protocol at 115200 baud:
    GET -> CFG,<usage1>,<mode1>,<usage2>,<mode2>,<usage3>,<mode3>,<usage4>,<mode4>
    SET,<input 1-4>,<HID usage>,<mode> -> OK,<input>,<usage>,<mode>
  mode 1 = press once; mode 2 = hold while pressed.
  Assignments are saved in ESP32 Preferences.
*/
#include <USB.h>
#include <USBHIDKeyboard.h>
#include <Preferences.h>

#define INPUT_01_PIN 1
#define INPUT_02_PIN 2
#define INPUT_03_PIN 3
#define INPUT_04_PIN 4

USBHIDKeyboard Keyboard;
Preferences preferences;

struct InputConfig { uint8_t usage; uint8_t mode; };
struct InputState {
  bool rawReleased;
  bool stableReleased;
  unsigned long changedAt;
};

const uint8_t inputPins[4] = { INPUT_01_PIN, INPUT_02_PIN, INPUT_03_PIN, INPUT_04_PIN };
InputConfig config[4] = {
  { 44, 1 }, // Space
  { 40, 1 }, // Enter
  { 76, 1 }, // Delete
  { 43, 1 }  // Tab
};
InputState inputs[4] = {
  { true, true, 0 }, { true, true, 0 },
  { true, true, 0 }, { true, true, 0 }
};
const unsigned long debounceMs = 25;

bool validUsage(uint8_t usage) {
  return (usage >= 4 && usage <= 101) || (usage >= 224 && usage <= 231);
}
void tapKey(uint8_t usage) {
  Keyboard.pressRaw(usage);
  delay(12);
  Keyboard.releaseRaw(usage);
}
void inputPressed(uint8_t index) {
  if (config[index].mode == 1) tapKey(config[index].usage);
  else Keyboard.pressRaw(config[index].usage);
}
void inputReleased(uint8_t index) {
  if (config[index].mode == 2) Keyboard.releaseRaw(config[index].usage);
}
void printConfig() {
  Serial.printf("CFG,%u,%u,%u,%u,%u,%u,%u,%u\n",
    config[0].usage, config[0].mode,
    config[1].usage, config[1].mode,
    config[2].usage, config[2].mode,
    config[3].usage, config[3].mode);
}
void handleCommand(String line) {
  line.trim();
  if (line == "GET") { printConfig(); return; }

  if (line.startsWith("SET,")) {
    int inputNumber=0, usage=0, mode=0;
    if (sscanf(line.c_str(), "SET,%d,%d,%d", &inputNumber, &usage, &mode) != 3 ||
        inputNumber < 1 || inputNumber > 4 || usage < 0 || usage > 255 ||
        !validUsage((uint8_t)usage) || (mode != 1 && mode != 2)) {
      Serial.println("ERR,INVALID");
      return;
    }
    const uint8_t index = (uint8_t)(inputNumber - 1);
    if (!inputs[index].stableReleased && config[index].mode == 2)
      Keyboard.releaseRaw(config[index].usage);

    config[index].usage = (uint8_t)usage;
    config[index].mode = (uint8_t)mode;
    const char *keyNames[4] = {"key1","key2","key3","key4"};
    const char *modeNames[4] = {"mode1","mode2","mode3","mode4"};
    preferences.putUChar(keyNames[index], config[index].usage);
    preferences.putUChar(modeNames[index], config[index].mode);
    Serial.printf("OK,%d,%u,%u\n", inputNumber, config[index].usage, config[index].mode);
    return;
  }
  if (line == "HELP") {
    Serial.println("COMMANDS: GET; SET,<input 1-4>,<HID usage>,<mode 1-2>");
    return;
  }
  Serial.println("ERR,UNKNOWN_COMMAND");
}
void setup() {
  for (uint8_t i=0;i<4;i++) pinMode(inputPins[i], INPUT_PULLUP);
  Serial.begin(115200);
  preferences.begin("switchcfg", false);

  const char *keyNames[4] = {"key1","key2","key3","key4"};
  const char *modeNames[4] = {"mode1","mode2","mode3","mode4"};
  const uint8_t defaults[4] = {44,40,76,43};
  for (uint8_t i=0;i<4;i++) {
    config[i].usage = preferences.getUChar(keyNames[i], defaults[i]);
    config[i].mode = preferences.getUChar(modeNames[i], 1);
    if (!validUsage(config[i].usage)) config[i].usage = defaults[i];
    if (config[i].mode != 1 && config[i].mode != 2) config[i].mode = 1;
  }

  USB.begin();
  Keyboard.begin();
  for (uint8_t i=0;i<4;i++) {
    const bool released = digitalRead(inputPins[i]) == HIGH;
    inputs[i].rawReleased = released;
    inputs[i].stableReleased = released;
    inputs[i].changedAt = millis();
    if (!released) inputPressed(i);
  }
}
void loop() {
  static String command;
  while (Serial.available()) {
    const char ch = (char)Serial.read();
    if (ch == '\n' || ch == '\r') {
      if (command.length()) { handleCommand(command); command = ""; }
    } else if (command.length() < 80) command += ch;
    else { command = ""; Serial.println("ERR,COMMAND_TOO_LONG"); }
  }

  const unsigned long now = millis();
  for (uint8_t i=0;i<4;i++) {
    const bool released = digitalRead(inputPins[i]) == HIGH;
    if (released != inputs[i].rawReleased) {
      inputs[i].rawReleased = released;
      inputs[i].changedAt = now;
    }
    if ((now - inputs[i].changedAt) >= debounceMs &&
        inputs[i].stableReleased != inputs[i].rawReleased) {
      inputs[i].stableReleased = inputs[i].rawReleased;
      if (!inputs[i].stableReleased) inputPressed(i);
      else inputReleased(i);
    }
  }
}
