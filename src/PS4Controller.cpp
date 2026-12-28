#include "PS4Controller.h"
#include <esp_bt_defs.h>
#include <esp_bt_main.h>

extern "C" {
#include "esp_bt_device.h"
#include "ps4.h"
}
#define ESP_BD_ADDR_HEX_STR "%hhx:%hhx:%hhx:%hhx:%hhx:%hhx"
#define ESP_BD_ADDR_HEX_ARR(addr) addr[0], addr[1], addr[2], addr[3], addr[4], addr[5]
#define ESP_BD_ADDR_HEX_PTR(addr) \
  (uint8_t*)addr + 0, (uint8_t*)addr + 1, (uint8_t*)addr + 2, \
  (uint8_t*)addr + 3, (uint8_t*)addr + 4, (uint8_t*)addr + 5

PS4Controller::PS4Controller() {}

bool PS4Controller::begin() {
  ps4SetEventObjectCallback(this, &PS4Controller::_event_callback);
  ps4SetConnectionObjectCallback(this, &PS4Controller::_connection_callback);

  if (!btStarted() && !btStart()) {
    log_e("btStart failed");
    return false;
  }

  esp_bluedroid_status_t btState = esp_bluedroid_get_status();
  if (btState == ESP_BLUEDROID_STATUS_UNINITIALIZED) {
    if (esp_bluedroid_init()) {
      log_e("esp_bluedroid_init failed");
      return false;
    }
  }

  if (btState != ESP_BLUEDROID_STATUS_ENABLED) {
    if (esp_bluedroid_enable()) {
      log_e("esp_bluedroid_enable failed");
      return false;
    }
  }

  ps4Init();
  return true;
}

bool PS4Controller::begin(const char* mac) {
  esp_bd_addr_t addr;

  if (sscanf(mac, ESP_BD_ADDR_STR, ESP_BD_ADDR_HEX_PTR(addr)) != ESP_BD_ADDR_LEN) {
    log_e("Could not convert %s\n to a MAC address", mac);
    return false;
  }

  ps4SetBluetoothMacAddress(addr);

  return begin();
}

bool PS4Controller::end() {
  ps4Deinit();
  return true;
}

String PS4Controller::getAddress() {
  String address = "";

  if (btStarted()) {
    char mac[18];
    const uint8_t* addr = esp_bt_dev_get_address();
    sprintf(mac, ESP_BD_ADDR_STR, ESP_BD_ADDR_HEX_ARR(addr));
    address = String(mac);
  }
  
  return address;
}

bool PS4Controller::isConnected() {
  return ps4IsConnected();
}

void PS4Controller::setLed(uint8_t r, uint8_t g, uint8_t b) {
  output.r = r;
  output.g = g;
  output.b = b;
}

void PS4Controller::setRumble(uint8_t small, uint8_t large) {
  output.smallRumble = small;
  output.largeRumble = large;
}

void PS4Controller::setFlashRate(uint8_t onTime, uint8_t offTime) {
  output.flashOn = onTime;
  output.flashOff = offTime;
}

void PS4Controller::sendToController() {
  ps4SetOutput(output);
}

ps4_button_t PS4Controller::takePressed() {
  portENTER_CRITICAL(&_mux);
  ps4_button_t pressed = _pressed;
  _pressed = {};
  portEXIT_CRITICAL(&_mux);
  return pressed;
}

void PS4Controller::attach(callback_t callback) {
  _callback_event = callback;
}

void PS4Controller::attachOnConnect(callback_t callback) {
  _callback_connect = callback;
}

void PS4Controller::attachOnDisconnect(callback_t callback) {
  _callback_disconnect = callback;
}

void PS4Controller::_event_callback(
  void* object, ps4_t data, ps4_event_t event) {
  PS4Controller* This = (PS4Controller*)object;

  portENTER_CRITICAL(&This->_mux);
  memcpy(&This->data, &data, sizeof(ps4_t));
  memcpy(&This->event, &event, sizeof(ps4_event_t));

  const uint8_t* down = (const uint8_t*)&event.button_down;
  uint8_t* pressed = (uint8_t*)&This->_pressed;
  for (size_t i = 0; i < sizeof(ps4_button_t); i++) {
    pressed[i] |= down[i];
  }
  portEXIT_CRITICAL(&This->_mux);

  if (This->_callback_event) {
    This->_callback_event();
  }
}

void PS4Controller::_connection_callback(void* object, uint8_t isConnected) {
  PS4Controller* This = (PS4Controller*)object;

  if (isConnected) {
    delay(250);  // ToDo: figure out how to know when the channel is free again
                 // so this delay can be removed

    if (This->_callback_connect) {
      This->_callback_connect();
    }
  } else {
    // Leave all neutral before report, keeping the pointer to the package
    portENTER_CRITICAL(&This->_mux);
    uint8_t* packet = This->data.latestPacket;
    This->data = {};
    This->data.latestPacket = packet;
    This->event = {};
    This->_pressed = {};
    portEXIT_CRITICAL(&This->_mux);

    if (This->_callback_disconnect) {
      This->_callback_disconnect();
    }
  }
}

#if !defined(NO_GLOBAL_INSTANCES)
PS4Controller PS4;
#endif
