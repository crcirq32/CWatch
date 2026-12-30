// Bluetooth: the watch acts as a media remote, so phones and computers can pair
// with it from their normal Bluetooth settings.
#include <Arduino.h>
#include <BLEDevice.h>
#include <BLEHIDDevice.h>
#include <BLESecurity.h>
#include <BLEServer.h>
#include "hw.h"

static BLEHIDDevice *hid;
static BLECharacteristic *keys;
static volatile bool linked = false;
static bool on = false;

static uint8_t reportMap[] = {
    0x05, 0x0C, 0x09, 0x01, 0xA1, 0x01, 0x85, 0x01,  // Consumer control, report 1
    0x15, 0x00, 0x25, 0x01, 0x75, 0x01, 0x95, 0x05,  // five one-bit buttons:
    0x09, 0xB5, 0x09, 0xB6, 0x09, 0xCD,              // next, previous, play/pause
    0x09, 0xE9, 0x09, 0xEA, 0x81, 0x02,              // volume up, volume down
    0x95, 0x03, 0x81, 0x03, 0xC0,                    // padding
};

class Link : public BLEServerCallbacks {
  void onConnect(BLEServer *) override { linked = true; }
  void onDisconnect(BLEServer *) override {
    linked = false;
    if (on) BLEDevice::startAdvertising();
  }
};

void hwBluetooth(bool wanted) {
  if (wanted == on) return;
  on = wanted;
  if (!on) {
    BLEDevice::deinit(false);
    linked = false;
    delete hid;
    hid = nullptr;
    keys = nullptr;
    return;
  }
  BLEDevice::init("CWatch");
  static BLESecurity security;
  security.setCapability(ESP_IO_CAP_NONE);
  security.setAuthenticationMode(true, false, true);  // remember the pairing
  static Link link;
  BLEServer *server = BLEDevice::createServer();
  server->setCallbacks(&link);
  hid = new BLEHIDDevice(server);
  hid->manufacturer()->setValue("CWatch");
  hid->pnp(0x02, 0x303A, 0x0001, 0x0100);
  hid->hidInfo(0x00, 0x01);
  hid->reportMap(reportMap, sizeof(reportMap));
  keys = hid->inputReport(1);
  int battery = hwBattery();
  hid->setBatteryLevel(battery < 0 ? 100 : battery);
  hid->startServices();
  BLEAdvertising *ads = BLEDevice::getAdvertising();
  ads->setAppearance(0x0180);  // generic remote control
  ads->addServiceUUID(hid->hidService()->getUUID());
  ads->setScanResponse(true);
  BLEDevice::startAdvertising();
}

bool hwBluetoothLinked() { return on && linked; }

void hwRemoteKey(RemoteKey key) {
  if (!hwBluetoothLinked() || !keys) return;
  uint8_t report = key;
  keys->setValue(&report, 1);
  keys->notify();
  delay(15);
  report = 0;
  keys->setValue(&report, 1);
  keys->notify();
}
