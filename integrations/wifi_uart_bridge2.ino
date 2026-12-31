#include <WiFi.h>

const char* ssid = "realme C53";
const char* password = "14681468";

WiFiServer serverLantiq(2323);
WiFiServer serverQualcomm(2324);
WiFiClient clientLantiq;
WiFiClient clientQualcomm;

void setup() {
  // Zwiększamy sprzętowe bufory UART zanim je zainicjujemy. 
  // Domyślne 256 bajtów ESP32 potrafi się zapchać, jak SoC zrzuci cały log bootowania.
  Serial1.setRxBufferSize(1024);
  Serial2.setRxBufferSize(1024);

  Serial1.begin(115200, SERIAL_8N1, 16, 17);
  Serial2.begin(115200, SERIAL_8N1, 22, 23);

  WiFi.begin(ssid, password);
  while (WiFi.status() != WL_CONNECTED) { delay(500); }

  serverLantiq.begin();
  serverQualcomm.begin();
}

// Uniwersalna funkcja do obsługi mostka (Zero-copy na poziomie logiki aplikacji)
void handleBridge(WiFiServer& server, WiFiClient& client, HardwareSerial& serial) {
  // 1. Zarządzanie połączeniem
  if (server.hasClient()) {
    if (!client || !client.connected()) {
      if (client) client.stop();
      client = server.available();
      client.setNoDelay(true); // Wyłączamy algorytm Nagle'a - pakiety TCP idą natychmiast (krytyczne dla terminala!)
    } else {
      server.available().stop();
    }
  }

  // 2. WiFi -> UART (Zgrywamy bloki danych zamiast po bajcie)
  if (client && client.connected() && client.available()) {
    uint8_t buf[256];
    size_t len = client.read(buf, sizeof(buf));
    serial.write(buf, len); // Wrzucamy w sprzętowy bufor UART naraz
  }

  // 3. UART -> WiFi (Zgrywamy całą zawartość FIFO UART do bufora i wysyłamy jednym strzałem)
  if (serial.available()) {
    if (client && client.connected()) {
      uint8_t buf[1024];
      size_t len = 0;
      
      // Zrzucamy wszystko co siedzi w FIFO do pamięci SRAM
      while (serial.available() && len < sizeof(buf)) {
        buf[len++] = serial.read();
      }
      
      // Jeden pakiet TCP zamiast 1000 malutkich
      client.write(buf, len);
    } else {
      // Jeśli nikt nie nasłuchuje, czyścimy bufor UART żeby zapobiec przepełnieniu (flush RX)
      while (serial.available()) serial.read();
    }
  }
}

void loop() {
  handleBridge(serverQualcomm, clientQualcomm, Serial1);
  handleBridge(serverLantiq, clientLantiq, Serial2);
}
