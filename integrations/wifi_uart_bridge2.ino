#include <WiFi.h>
#include <lwip/sockets.h>
#include <errno.h>

#if __has_include("wifi_secrets.h")
#include "wifi_secrets.h"
#endif
#ifndef WIFI_SSID
#define WIFI_SSID ""
#endif
#ifndef WIFI_PASSWORD
#define WIFI_PASSWORD ""
#endif

// STM32 diagnostic stream only: PA9 -> GPIO16; no TCP -> UART path.
static WiFiServer server(2324);
static WiFiClient client;
static uint8_t pending[512];
static size_t pendingSize = 0, pendingOffset = 0;
static bool serverStarted = false;

static void resetClient() {
  client.stop();
  pendingSize = pendingOffset = 0;
}

void setup() {
  Serial1.setRxBufferSize(8192);
  Serial1.begin(921600, SERIAL_8N1, 16, -1);
  // No UART writes anywhere in the sketch. Leave ESP32 TX physically unconnected.
  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(true);
  if (WIFI_SSID[0] != '\0') WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
}

void loop() {
  if (WiFi.status() != WL_CONNECTED) {
    if (serverStarted) {
      resetClient();
      server.stop();
      serverStarted = false;
    }
  } else {
    if (!serverStarted) {
      server.begin();
      serverStarted = true;
    }
    if (client && !client.connected()) resetClient();
    if (server.hasClient()) {
      WiFiClient incoming = server.available();
      if (!client || !client.connected()) {
        resetClient();
        client = incoming;
        client.setNoDelay(true);
      } else {
        incoming.stop();
      }
    }
  }

  if (client && client.connected()) {
    // Reject incoming application data; never send bytes to STM32.
    uint8_t discard[128];
    int n = recv(client.fd(), discard, sizeof(discard), MSG_DONTWAIT);
    if (n == 0 || (n < 0 && errno != EAGAIN && errno != EWOULDBLOCK && errno != EINTR)) {
      resetClient();
    }
  }

  if (client && client.connected()) {
    if (pendingOffset == pendingSize) {
      pendingSize = 0;
      pendingOffset = 0;
      while (Serial1.available() && pendingSize < sizeof(pending)) {
        int value = Serial1.read();
        if (value < 0) break;
        pending[pendingSize++] = (uint8_t)value;
      }
    }
    if (pendingOffset < pendingSize) {
      int n = send(client.fd(), pending + pendingOffset, pendingSize - pendingOffset, MSG_DONTWAIT);
      if (n > 0) pendingOffset += (size_t)n;
      else if (n == 0 || (errno != EAGAIN && errno != EWOULDBLOCK && errno != EINTR)) resetClient();
    }
  } else {
    // No receiver: discard bounded chunks; reconnect starts at a fresh stream position.
    resetClient();
    for (size_t i = 0; i < sizeof(pending) && Serial1.available(); ++i) Serial1.read();
  }
  // No WiFi wait loop or delay while draining; yield to the ESP32 network tasks.
  yield();
}
