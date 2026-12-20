# ROBOT CONTROL LINK V1
## Kontrakt komunikacji Android / Exynos ↔ STM32

**Status:** kontrakt aplikacyjny V1; komunikaty sterujące i dispatcher/controller boundary są zaimplementowane. Motion Controller jest związany z firmware i wykonywany kooperacyjnie, ale readiness pozostaje false, adapter nie jest inicjalizowany, a fizyczne wykonanie ruchu pozostaje fail-closed.  
**Warstwa transportowa:** CZAR V1  
**Warstwa aplikacyjna:** wspólny nagłówek ROBOT MOTION PAYLOAD V1 + komunikaty sterujące + PLATFORM TELEMETRY V1  
**Interfejs:** USB CDC-ACM  
**Węzły:** Android / Exynos oraz STM32F405

---

## 1. Cel i podział odpowiedzialności

Komunikacja ma realizować dwa niezależne strumienie funkcjonalne:

1. **Sterowanie ruchem:** komendy ruchu, zmiany kierunku, zatrzymanie i potwierdzanie przyjęcia komend.
2. **Telemetria:** IMU_BATCH i wyniki analizy oraz polled PLATFORM_TELEMETRY_REQUEST/PLATFORM_TELEMETRY dla stanu napędu i sprzężenia zwrotnego.

Oba strumienie korzystają z tego samego transportu USB CDC, ale mają oddzielne kolejki logiczne i priorytety. PLATFORM_TELEMETRY_REQUEST/PLATFORM_TELEMETRY jest polled request/response, P2; nie definiuje niezależnego asynchronicznego push.

### Android / Exynos

Odpowiada za:
- pozyskiwanie danych IMU;
- przetwarzanie obrazu i YOLO;
- wyznaczanie intencji ruchu;
- generowanie ograniczonych żądań ruchu i żądań peryferiów;
- wysyłanie heartbeat;
- obsługę odpowiedzi STM32;
- prezentację stanu i wyników decyzji STM32; Android nie steruje przekaźnikiem E-STOP ani nie odcina samodzielnie zasilania MAINBOARD.

Android nie realizuje bezpośrednio regulacji PWM, komutacji silników ani lokalnej detekcji przeciążenia.

### STM32F405

Odpowiada za:
- sterowanie silnikami i wyjściami PWM;
- estymacja prędkości kół z jednokanałowych optycznych czujników impulsowych (kierunek jest wnioskowany z komendy H-bridge, nie mierzony kwadraturowo);
- nadzór prądowy przez przypisane INA226: main brush i vacuum; brak przypisanego kanału prądu trakcji;
- lokalną ocenę danych IMU;
- kontrolę aktualnego stanu ruchu;
- kontrolowane przejścia między kierunkami i trybami ruchu;
- lokalną reakcję na kolizję, przeciążenie i inne warunki awaryjne;
- watchdog łącza Android;
- wygasanie dzierżawy komendy ruchu.

STM32 pozostaje jedynym właścicielem decyzji wykonawczej. Android przekazuje żądanie lub obserwację, a STM32 sprawdza ją na podstawie lokalnego FB, aktualności danych, stanu maszyny, lease, fault latch i wszystkich wymaganych interlocków. ACCEPTED nie może być zwrócone wyłącznie dlatego, że komunikat jest poprawnie zakodowany.

---

## 2. Warstwa transportowa

Obowiązuje istniejący CZAR V1 bez zmian.

Nie zmienia się:
- MAGIC;
- VERSION;
- REQUEST / RESPONSE;
- SESSION_ID;
- SEQUENCE;
- PAYLOAD_LEN;
- znaczniki czasu;
- CRC-32/ISO-HDLC;
- limity długości;
- reguły parsowania strumienia;
- istniejący mechanizm ACK i retransmisji odpowiedzi.

Każdy CZAR REQUEST zawiera dokładnie jeden kompletny komunikat aplikacyjny w PAYLOAD.

Każda CZAR RESPONSE zawiera dokładnie jeden komunikat aplikacyjny albo status błędu transportowego.

Potwierdzenie CZAR `FF 41 43 4B` pozostaje potwierdzeniem odebrania i zweryfikowania odpowiedzi transportowej. Nie jest potwierdzeniem wykonania polecenia ruchu.

---

## 3. Rejestr komunikatów aplikacyjnych

Wspólny nagłówek aplikacyjny pozostaje zgodny z ROBOT MOTION PAYLOAD V1.

| MESSAGE_TYPE | Nazwa | Kierunek | Funkcja |
|---|---|---|---|
| 0x01 | IMU_BATCH | Android → STM32 | Dane czujników |
| 0x02 | MOTION_RESULT | STM32 → Android | Wynik analizy IMU |
| 0x03 | MOTION_STATUS | STM32 → Android | Status sterownika i odpowiedź na komendę |
| 0x10 | HEARTBEAT | Android → STM32 | Kontrola żywotności łącza |
| 0x11 | MOTION_COMMAND | Android → STM32 | Żądanie zmiany stanu ruchu |
| 0x12 | PERIPHERAL_COMMAND | Android → STM32 | Żądanie stanu lokalnego aktuatora |
| 0x13 | PERIPHERAL_STATUS | STM32 → Android | Wynik żądania i stan wyjścia |
| 0x14 | DRIVE_PRESET | Android → STM32 | Żądanie lokalnego presetu ruchu |
| 0x15 | PLATFORM_TELEMETRY_REQUEST | Android → STM32 | Żądanie aktualnego snapshotu telemetrii |
| 0x16 | PLATFORM_TELEMETRY | STM32 → Android | Skorelowana odpowiedź z telemetrią platformy |
| 0x20 | VISION_EVENT | Android → STM32 | Rezerwacja/proposal; brak kompletnego kontraktu |

Istniejące typy 0x01 i 0x02 pozostają bez zmian.

Typy 0x03 oraz 0x10–0x14 mają definicje body w tym dokumencie i/lub istniejące kodeki. Typy 0x15/0x16 są zdefiniowane w [PLATFORM_TELEMETRY_V1.md](PLATFORM_TELEMETRY_V1.md), a ich literalne golden vectors znajdują się w [PLATFORM_TELEMETRY_V1_GOLDEN_VECTORS.md](PLATFORM_TELEMETRY_V1_GOLDEN_VECTORS.md); kodeki i runtime pozostają do wykonania. Żaden z tych dodatków nie zmienia wspólnego nagłówka ani istniejących golden vectors. VISION_EVENT (0x20) pozostaje propozycją do czasu kompletnego body contract, codeców, golden vectors i ścieżki producent/odbiorca.

---

## 4. Priorytety komunikacji

Obowiązuje następująca hierarchia:

| Priorytet | Klasa | Komunikaty |
|---|---|---|
| P0 | STOP | MOTION_COMMAND / STOP |
| P1 | Sterowanie | MOTION_COMMAND / SET_MOTION |
| P1 | Żywotność łącza | HEARTBEAT |
| P2 | Telemetria | IMU_BATCH, PLATFORM_TELEMETRY_REQUEST; VISION_EVENT remains reserved/proposal |

P0 ma pierwszeństwo przed wszystkimi oczekującymi komunikatami.

P1 ma pierwszeństwo przed telemetrią.

P2 jest obsługiwane w dostępnych oknach transmisji.

Priorytet dotyczy komunikatów oczekujących w kolejce. Nie oznacza przerywania rozpoczętego transferu USB ani uszkadzania aktualnej ramki.

### Zasady kolejkowania

- Komendy sterujące i telemetria mają oddzielne kolejki logiczne.
- Kolejka sterująca nie może oczekiwać za nieograniczoną liczbą IMU_BATCH.
- STOP usuwa z kolejki niewysłane, nieaktualne komendy ruchu.
- Nowsza niewysłana komenda SET_MOTION może zastąpić starszą komendę tego samego rodzaju.
- STOP nie może zostać zastąpiony przez SET_MOTION.
- Telemetria nie może blokować generowania ani kolejkowania komend sterujących.
- Kolejki są ograniczone pojemnościowo.
- Przepełnienie kolejki telemetrii musi być widoczne w licznikach utraconych komunikatów.
- Przepełnienie kolejki sterującej musi być jawnie zgłoszone, a nie powodować cichego pominięcia komendy.

Dane IMU, które utraciły użyteczność z powodu nadmiernego wieku, nie powinny być bez końca przesyłane kosztem aktualnych danych i komend.

---

## 5. Właściciele transportu i workery

Kolejki aplikacyjne nie mogą samodzielnie wykonywać operacji USB.

### Android

Docelowy podział odpowiedzialności:

- IMU Producer: odbiera próbki i buduje IMU_BATCH.
- Command Producer: tworzy komendy sterujące.
- Priority Scheduler: wybiera następny komunikat z kolejek aplikacyjnych.
- USB TX Owner: jedyny właściciel kolejkowania transferów OUT.
- USB Completion Dispatcher: jedyny wątek wywołujący `UsbDeviceConnection.requestWait()` i rozdzielający completion zarówno IN, jak i OUT.
- USB RX Delivery Worker: odbiera gotowe porcje danych z kolejki RX i przekazuje je do parsera; nie oczekuje bezpośrednio na completion USB.
- Każda porcja RX przenosi znacznik czasu zarejestrowany bezpośrednio po zwróceniu completion przez `requestWait()`. Czas oczekiwania workera na kolejkę jest mierzony oddzielnie i nie zastępuje znacznika completion.
- CZAR Parser: składa strumień bajtów i waliduje ramki.
- Response Dispatcher: rozdziela odpowiedzi do odpowiednich modułów.

Command Producer i IMU Producer mogą działać niezależnie. Producenci nie wykonują operacji USB. Wszystkie zapisy przechodzą przez jednego właściciela TX, a odbiór ma jednego właściciela RX.

### Stan bieżący transportu Android

Aktualna aplikacja USB Probe używa asynchronicznego `UsbRequest`, a nie dawnej ścieżki
`bulkTransfer()`. Jeden TX Owner jest jedynym właścicielem zapisów OUT. Jeden USB
Completion Dispatcher odbiera completion requestów IN i OUT przez `requestWait()`.
RX Delivery Worker przekazuje odebrane porcje do parsera; nie wywołuje samodzielnie
`requestWait()`. Bufor aktywnego requestu pozostaje własnością transferu do completion.

Aplikacja utrzymuje jeden oczekujący CZAR request/response. Scheduler P0/P1/P2 wybiera
następny komunikat przed wysłaniem. STOP może wyprzedzić komunikaty oczekujące w kolejce,
ale nie przerywa transferu USB już będącego w toku. Nie należy utożsamiać priorytetu
kolejki z gwarantowanym czasem fizycznego zatrzymania.

Starsze pomiary `USB_TIMEOUT_MS` i `RX_TIMEOUT_MS` dotyczyły poprzedniej implementacji
`bulkTransfer()`; nie są parametrami obecnej ścieżki `UsbRequest` ani wymaganiami
protokołu. Aktualne budżety completion, odpowiedzi CZAR i ACK są osobnymi parametrami
implementacji i wymagają pomiarów.

### Kierunek rozwoju

Dodawanie komend ruchu i telemetrii nie może tworzyć drugiego writera USB. Wszystkie
komunikaty, w tym PLATFORM_TELEMETRY_REQUEST, przechodzą przez istniejący scheduler
i TX Owner. Polling telemetrii jest P2 i nie może opóźniać STOP ani P1.

### STM32

Proponowany podział:

- USB CDC RX: odbiór bajtów do istniejącego ring buffer.
- CZAR Parser: składanie ramek i walidacja CRC.
- Application Dispatcher: rozpoznawanie komunikatów aplikacyjnych.
- Control Queue: obsługa komend sterujących.
- Telemetry/Input Queue: obsługa danych IMU i innych obserwacji.
- Motion Controller: wykonanie zaakceptowanych poleceń.
- USB TX Owner: pojedynczy właściciel wysyłania odpowiedzi.

Obsługa parsera nie może bezpośrednio wykonywać długotrwałej analizy ani blokować ścieżki sterowania silnikami.

Nie wprowadza się kilku niezależnych writerów wykonujących równolegle zapisy do tego samego strumienia USB.

RX i TX pozostają oddzielnymi ścieżkami. Jednoczesny odbiór i nadawanie nie oznacza jednak, że można dowolnie wysyłać kilka niezależnych CZAR REQUEST bez określenia reguł korelacji i odpowiedzi.

---

## 6. MOTION_COMMAND

**MESSAGE_TYPE: 0x11**  
**Kierunek: Android → STM32**

Komunikat przekazuje intencję ruchu, a nie bezpośrednie wartości PWM.

### Body

| Offset | Rozmiar | Typ | Pole |
|---:|---:|---|---|
| 0 | 4 | u32 | COMMAND_ID |
| 4 | 1 | u8 | COMMAND_CODE |
| 5 | 1 | u8 | COMMAND_FLAGS |
| 6 | 2 | u16 | VALID_FOR_MS |
| 8 | 4 | i32 | LINEAR_VELOCITY_MM_S |
| 12 | 4 | i32 | ANGULAR_VELOCITY_MRAD_S |

Całość: 16 bajtów.

Wszystkie pola wielobajtowe są little-endian.

### COMMAND_CODE

| Wartość | Nazwa | Znaczenie |
|---:|---|---|
| 0x01 | SET_MOTION | Ustaw żądany ruch |
| 0x02 | STOP | Żądanie zatrzymania |

### SET_MOTION

- LINEAR_VELOCITY_MM_S określa żądaną prędkość liniową.
- ANGULAR_VELOCITY_MRAD_S określa żądaną prędkość kątową.
- Znak wartości określa kierunek.
- VALID_FOR_MS określa maksymalny czas ważności przyjętej komendy.
- STM32 samodzielnie sprawdza zakresy, ograniczenia i aktualny stan maszyny.

Zmiana znaku prędkości nie oznacza bezpośredniego odwrócenia wyjść silników. STM32 realizuje kontrolowane przejście kierunku według własnej maszyny stanów.

### STOP

- COMMAND_CODE = 0x02.
- Prędkość liniowa i kątowa muszą wynosić zero.
- VALID_FOR_MS = 0.
- Komenda ma pierwszeństwo przed oczekującymi komendami SET_MOTION.
- Jej przyjęcie powoduje przejście STM32 do procedury zatrzymania.

STOP jest idempotentny: powtórzenie tej samej komendy nie może uruchomić nowej procedury ruchu ani przywrócić poprzedniego celu.

### COMMAND_ID

- Generowany przez Android.
- Niezależny od CZAR SEQUENCE i aplikacyjnego MESSAGE_ID.
- Zwiększany dla każdej nowej komendy.
- Powtórzenie COMMAND_ID nie może powodować ponownego wykonania tej samej operacji.
- Powtórzona komenda powinna otrzymać poprzedni wynik albo aktualny status jej obsługi.

---

## 7. MOTION_STATUS

**MESSAGE_TYPE: 0x03**  
**Kierunek: STM32 → Android**

MOTION_STATUS jest aplikacyjnym potwierdzeniem obsługi komendy oraz raportem aktualnego stanu STM32.

### Body

| Offset | Rozmiar | Typ | Pole |
|---:|---:|---|---|
| 0 | 4 | u32 | IN_REPLY_TO_MESSAGE_ID |
| 4 | 4 | u32 | COMMAND_ID |
| 8 | 1 | u8 | COMMAND_RESULT |
| 9 | 1 | u8 | MOTION_STATE |
| 10 | 2 | u16 | STATUS_FLAGS |
| 12 | 4 | u32 | ACTIVE_COMMAND_ID |
| 16 | 4 | u32 | FAULT_FLAGS |

Całość: 20 bajtów.

### COMMAND_RESULT

| Wartość | Nazwa | Znaczenie |
|---:|---|---|
| 0x00 | NONE | Brak odpowiedzi dotyczącej nowej komendy |
| 0x01 | ACCEPTED | Komenda przyjęta przez STM32 |
| 0x02 | REJECTED_BAD_STATE | Niedozwolona w aktualnym stanie |
| 0x03 | REJECTED_RANGE | Parametry poza dopuszczalnym zakresem |
| 0x04 | REJECTED_EXPIRED | Komenda utraciła ważność |
| 0x05 | REJECTED_INTERLOCK | Blokada wynikająca z lokalnych warunków |

### MOTION_STATE

| Wartość | Nazwa |
|---:|---|
| 0x00 | SAFE_STANDBY |
| 0x01 | READY |
| 0x02 | MOVING |
| 0x03 | STOPPING |
| 0x04 | STOPPED |
| 0x05 | FAULT |

Dokładna maszyna stanów i przejścia zostaną opisane w kontrakcie Motion Controller.

### Semantyka potwierdzenia

`ACCEPTED` oznacza, że STM32 odebrał, zweryfikował i zaakceptował komendę.

Nie oznacza automatycznie, że:
- silniki osiągnęły żądaną prędkość;
- procedura zmiany kierunku została zakończona;
- fizyczne zatrzymanie zostało zakończone.

Rzeczywisty stan wykonania jest raportowany w MOTION_STATE.

Pole FAULT_FLAGS korzysta ze wspólnego rejestru `ROBOT_FAULT_FLAGS_V1.md`; nie przypisuj bitom znaczeń spoza tego dokumentu.

IN_REPLY_TO_MESSAGE_ID wskazuje aplikacyjny MESSAGE_ID komunikatu, na który odpowiada STM32.

COMMAND_ID = 0 oraz COMMAND_RESULT = NONE oznaczają zwykły raport stanu, np. odpowiedź na HEARTBEAT.

---

## 8. HEARTBEAT

**MESSAGE_TYPE: 0x10**  
**Kierunek: Android → STM32**

Heartbeat informuje STM32 o żywotności warstwy sterowania Android.

### Body

| Offset | Rozmiar | Typ | Pole |
|---:|---:|---|---|
| 0 | 4 | u32 | HEARTBEAT_COUNTER |
| 4 | 1 | u8 | ANDROID_STATE |
| 5 | 1 | u8 | FLAGS |
| 6 | 2 | u16 | RESERVED |

Całość: 8 bajtów.

HEARTBEAT_COUNTER zwiększa się przy każdym nowym komunikacie HEARTBEAT.

Heartbeat:
- jest wysyłany niezależnie od YOLO i częstotliwości przetwarzania obrazu;
- nie może być uzależniony od zakończenia transakcji analizy IMU;
- nie przedłuża dzierżawy komendy ruchu;
- może przenosić aktualny stan aplikacji Android.

Odpowiedź STM32 zawiera MOTION_STATUS.

---

## 9. Dzierżawa komendy i watchdog

Są to dwa oddzielne mechanizmy.

### Link watchdog

Kontroluje, czy Android nadal komunikuje się ze STM32.

Odświeżany po otrzymaniu i poprawnej walidacji HEARTBEAT.

### Command lease

Kontroluje, jak długo STM32 może wykonywać ostatnią zaakceptowaną komendę ruchu.

Odświeżany wyłącznie przez nową, poprawną i zaakceptowaną komendę SET_MOTION.

Heartbeat nie może przedłużać command lease.

Oba mechanizmy mierzone są zegarem STM32.

W przypadku wygaśnięcia command lease STM32 nie kontynuuje bezterminowo ostatniego ruchu.

Utrata łącza lub wygaśnięcie komendy prowadzi do lokalnego przejścia w SAFE_STANDBY.

Ponowne pojawienie się komunikacji nie może automatycznie wznowić poprzedniego ruchu.

---

## 9A. Local ARM and manual reset policy

V1 has no Android ARM message and no remote path that can set the controller to ARMED.
The current controller exposes a local `RobotMotionController_Arm()` API; the firmware
application does not yet instantiate or call it.

For the first physical motion stage, re-arming is a deliberate local operator action
after a manual reset/rearm procedure. The current hardware allocation is PC13 `LOCAL_ARM_BTN`, using the WeAct board's built-in USER KEY (active HIGH, GPIO input with pull-down). The `.ioc` assigns the pin; firmware debounce and ARM invocation remain to be implemented. A reset, USB reconnect, new CZAR session, HEARTBEAT or cleared
event latch must not automatically resume motion or energize the drive. The controller
must start in SAFE_STANDBY/DISARMED, require fresh local readiness/interlock checks, and
accept a fresh motion command only after a separate successful local ARM action.

A latched FAULT is not cleared by an Android command. The current `RobotMotionController_Arm()` rejects the FAULT state and there is no dedicated fault-clear API. PC13 `LOCAL_ARM_BTN` is an ARM request input, not an unconditional fault-clear signal. The recovery/reset procedure and which fault classes may be reset without power cycling must be specified in the local controller/platform contract before implementation. No automatic re-arm is permitted
after STOP, E-STOP, MCU reset, watchdog expiry, link loss or fault.

## 10. Obsługa STOP i potwierdzanie

STOP jest komendą o priorytecie P0.

Przebieg:

1. Android tworzy MOTION_COMMAND / STOP.
2. Scheduler umieszcza go przed oczekującą telemetrią i komendami ruchu.
3. USB TX Owner wysyła CZAR REQUEST.
4. STM32 waliduje ramkę, sesję, sekwencję i komunikat aplikacyjny.
5. STM32 sprawdza lokalne warunki i przyjmuje żądanie zatrzymania.
6. STM32 odpowiada CZAR RESPONSE zawierającym MOTION_STATUS z COMMAND_RESULT = ACCEPTED.
7. Android weryfikuje odpowiedź i wysyła istniejący CZAR ACK.
8. Kolejne raporty MOTION_STATUS mogą potwierdzić przejście do STOPPED.

### Timeout STOP

Android posiada osobny, krótki limit oczekiwania na prawidłowe potwierdzenie komendy STOP.

Jeżeli Android nie otrzyma poprawnej, zgodnej z COMMAND_ID odpowiedzi, zgłasza utratę potwierdzenia i prezentuje stan nieznany/niepotwierdzony. Nie przełącza samodzielnie wyjścia E-STOP ani nie steruje przekaźnikiem. STM32 lokalnie wykonuje STOP na podstawie własnej polityki; niezależny fizyczny NC E-STOP odcina zasilanie cewki przekaźnika.

Brak odpowiedzi, niepoprawna odpowiedź lub niezgodność identyfikatora nie mogą być interpretowane jako potwierdzenie zatrzymania.

Dodatkowy limit potwierdzenia fizycznego przejścia do STOPPED może być określony jako osobny parametr.

Fizyczny tor odcięcia jest poza protokołem CZAR i poza komunikatem MOTION_COMMAND. Aktualna architektura prototypu: moduł przekaźnika Songle SRD-05VDC-SL-C otrzymuje +5 V z domeny USB/STM32 przez fizyczny styk NC E-STOP; jego GND jest wspólną masą logiki, a PC1 STM32 steruje bezpośrednio wejściem S (3,3 V). Wbudowany tranzystor Q1 modułu steruje cewką. Styk NO przekaźnika rozłącza zasilanie baterii MAINBOARD. MOSFET CH4 nie uczestniczy w E-STOP. PC1 jest żądaniem zezwolenia, nie sprzężeniem zwrotnym położenia styku.

STM32 realizuje lokalne zatrzymanie na podstawie własnych warunków, niezależnie od komunikacji z Android. Utrata USB/Android nie może utrzymywać ani przywracać zezwolenia wykonawczego.

---

## 11. Kolejność i korelacja komunikatów

Obowiązują trzy niezależne identyfikatory:

- CZAR SEQUENCE: identyfikuje ramkę transportową.
- Application MESSAGE_ID: identyfikuje komunikat aplikacyjny.
- COMMAND_ID: identyfikuje polecenie ruchu.

Nie wolno używać ich zamiennie.

Powtórzenie ramki CZAR z tym samym SESSION_ID i SEQUENCE jest retransmisją tego samego żądania.

Powtórzenie COMMAND_ID nie może powodować ponownego wykonania operacji.

Nowa komenda otrzymuje nowy COMMAND_ID.

Komenda ze starszym identyfikatorem lub z niewłaściwą kolejnością musi być odrzucona zgodnie z polityką sesji.

Po zmianie SESSION_ID stare komendy i ich retransmisje nie mogą zostać wykonane.

---

## 12. Zachowanie kolejek przy przeciążeniu

### Kolejka sterująca

- STOP ma pierwszeństwo.
- Oczekujące komendy SET_MOTION mogą zostać zastąpione nowszą komendą, jeżeli nie zostały jeszcze wysłane.
- STOP anuluje oczekujące, nieaktualne komendy ruchu.
- Komendy już przyjęte przez STM32 podlegają lokalnej maszynie stanów.
- Nie wolno po STOP automatycznie odtworzyć starej komendy RUN.

### Kolejka telemetrii

- Jest ograniczona pojemnościowo.
- Nie blokuje kolejki sterującej.
- Przy przeciążeniu może odrzucać najstarsze oczekujące IMU_BATCH na rzecz nowszych danych.
- Oczekujące PLATFORM_TELEMETRY_REQUEST mogą być koaleskowane do najnowszego żądania; odpowiedź zawsze pozostaje skorelowana z wysłanym MESSAGE_ID.
- Każde odrzucenie musi zwiększać odpowiedni licznik.
- MESSAGE_ID i SAMPLE_SEQUENCE zachowują semantykę istniejącego V1, dzięki czemu utrata danych pozostaje wykrywalna.

---

## 13. Lokalne reakcje STM32

STM32 nie oczekuje na Android w przypadku lokalnych zdarzeń wymagających reakcji.

Do lokalnej oceny należą:
- prądy nadzorowane przez przypisane kanały INA226 (aktualnie brak aktywnej ścieżki akwizycji w firmware);
- prędkości kół estymowane z jednokanałowych optycznych czujników impulsowych;
- dane IMU;
- aktualny stan ruchu;
- błędy sterowników;
- wykryte zdarzenia kolizji i przeciążenia.

Lokalne warunki bezpieczeństwa mają pierwszeństwo przed normalnymi komendami ruchu.

Komenda Android nie może wyłączać ani omijać lokalnych blokad STM32.

---

## 14. Parametry wymagające uruchomienia i pomiarów

Poniższe wartości nie są zamrażane w kontrakcie bez testów na docelowym sprzęcie:

| Parametr | Znaczenie |
|---|---|
| T_STOP_ACK | Limit oczekiwania na potwierdzenie STOP |
| T_STOP_COMPLETE | Maksymalny czas potwierdzenia fizycznego zatrzymania |
| T_HEARTBEAT | Okres heartbeat |
| T_LINK_WATCHDOG | Timeout utraty łącza |
| T_COMMAND_LEASE | Maksymalny czas ważności komendy |
| T_IMU_RESPONSE | Limit oczekiwania na odpowiedź transakcji IMU |
| Q_CONTROL | Pojemność kolejki sterującej |
| Q_TELEMETRY | Pojemność kolejki telemetrii |
| V_MAX | Maksymalna prędkość liniowa |
| W_MAX | Maksymalna prędkość kątowa |

Parametry obserwowane w Android USB Probe należy rozdzielać według operacji i etapu implementacji:

| Parametr | Wartość / obserwacja | Status |
|---|---:|---|
| IMU batch window | 25 ms | Okres grupowania próbek w testowanej aplikacji |
| `USB_TIMEOUT_MS` | 2500 ms | Timeout operacji USB TX w aktualnym kodzie diagnostycznym |
| `RX_TIMEOUT_MS` | 1200 ms | Timeout RX w bazowej wersji `bulkTransfer()`; nie jest docelowym budżetem RX |
| `RX_TIMEOUT_MS` w eksperymencie | 100 ms | Wartość testowa; nadal obserwowano sporadyczne długie zatrzymania |
| Docelowy punkt odniesienia RX | 30 ms | Cel do weryfikacji po migracji; nie jest jeszcze zatwierdzoną gwarancją czasową |

W testach z `RX_TIMEOUT_MS = 100` zaobserwowano 0 utraconych pakietów w badanej serii, ale sporadyczne zatrzymanie nadal występowało, z częstością około jednego przypadku na 300–400 batchy. Wcześniej, przy timeout 1200 ms, długie zatrzymania obserwowano mniej więcej co 600–1000 batchy. Przyczyna nie została jednoznacznie zlokalizowana. Zmiana timeoutu ograniczyła czas pojedynczego oczekiwania, ale nie usunęła samego zjawiska.

Wynik 0 utraconych pakietów dotyczy wyłącznie wykonanych testów i nie stanowi dowodu braku strat w każdych warunkach. Podobnie zaobserwowana poprawa po zmianie koordynacji/blokowania TX i RX jest obserwacją eksperymentalną, a nie jeszcze potwierdzonym wyjaśnieniem przyczyny.

Wartość 30 ms jest celem pomiarowym dla nowej ścieżki RX, wynikającym z potrzeby ograniczenia blokowania i utrzymania krótkiego cyklu obsługi przy batch window 25 ms. Nie należy utożsamiać jej z timeoutem ACK, T_STOP_ACK ani timeoutem watchdogów.

Istniejący 100 ms timeout ACK w STM32 dotyczy potwierdzenia wysłanej CZAR RESPONSE. Nie jest to T_STOP_ACK ani timeout odbioru Android RX.

---

## 15. Zasady zgodności i wersjonowania

- CZAR V1 pozostaje zamrożony.
- Wspólny nagłówek ROBOT MOTION V1 oraz istniejące IMU_BATCH/MOTION_RESULT pozostają zamrożone.
- Dodatkowe rodziny wiadomości V1 mają osobne kontrakty: ROBOT_CONTROL_LINK_V1.md oraz PLATFORM_TELEMETRY_V1.md.
- Nowe komunikaty korzystają z istniejącego wspólnego nagłówka aplikacyjnego.
- Nowe typy otrzymują własne definicje pól i golden vectors.
- Java i C muszą używać identycznych offsetów, długości, endianowości i semantyki.
- Kodowanie nie może zależeć od natywnego układu struktur C.
- Komunikaty muszą być walidowane przed przekazaniem do logiki ruchu.
- Zmiana istniejących pól V1 wymaga nowej wersji schematu.

---

## 16. Status implementacji

Ten dokument definiuje docelowy kontrakt komunikacji, a nie deklaruje, że wszystkie funkcje są już zaimplementowane.

Aktualny stan repozytorium obejmuje:
- CZAR V1;
- CRC i parser strumienia;
- transportowy ACK/retry odpowiedzi;
- Android USB CDC transport oparty na `UsbRequest`: pojedynczy request IN, dedykowany TX Owner z ograniczoną kolejką OUT oraz jeden Completion Dispatcher dla IN/OUT;
- IMU_BATCH i MOTION_RESULT;
- bounded sample queue Android oraz rozdzielony collector/TX worker z dwoma buforami batchy N/N+1;
- monotoniczne znaczniki czasu próbki od SensorEvent przez callback i kolejkę Android do completion USB IN oraz feedback STM32;
- pomiary USB OUT completion, USB IN completion, RX queue residence i przekazania do parsera;
- C i Java codecs dla MOTION_COMMAND, MOTION_STATUS, HEARTBEAT, DRIVE_PRESET, PERIPHERAL_COMMAND i PERIPHERAL_STATUS;
- osobny kontrakt polled PLATFORM_TELEMETRY_REQUEST (0x15) / PLATFORM_TELEMETRY (0x16) oraz literalne golden vectors; C/Java codecs i runtime pozostają do wykonania;
- Android runtime response dispatch dla HEARTBEAT i MOTION_COMMAND: odpowiedź musi mieć typ MOTION_STATUS, dokładną długość 32 B oraz zgodne IN_REPLY_TO_MESSAGE_ID i COMMAND_ID; dla HEARTBEAT oczekiwany COMMAND_ID wynosi zero;
- runtime HEARTBEAT producer w Android: osobny scheduler czasowy oferuje P1 do wspólnego RobotControlPriorityScheduler, a pojedynczy TX Owner nadaje go przez istniejącą transakcję CZAR; MESSAGE_ID i HEARTBEAT_COUNTER są przydzielane dopiero przy wysyłaniu;
- HEARTBEAT producer pracuje niezależnie od IMU collector i częstotliwości analizy; oczekujące heartbeat są koaleskowane przez scheduler, nie tworzą nieograniczonej kolejki;
- tymczasowa częstotliwość testowa Android wynosi 500 ms; nie jest to zdefiniowany próg watchdog ani gwarancja czasu reakcji STM32;
- ANDROID_STATE jest obecnie wysyłany jako 0x00 (wartość nieokreślona), ponieważ kontrakt nie definiuje jeszcze enumeracji tego pola; FLAGS pozostaje 0;
- testy Java korelacji MOTION_STATUS obejmujące zgodne identyfikatory, błędny IN_REPLY_TO_MESSAGE_ID, błędny COMMAND_ID i heartbeat z COMMAND_ID=0;
- STM32 `RobotApplicationRouter` validates the common application header and request direction before dispatch; `RobotControlDispatcher` handles HEARTBEAT, MOTION_COMMAND and DRIVE_PRESET separately from IMU analysis, tracks session-scoped heartbeat progression, and provides a bounded P0 STOP / P1 latest-wins SET_MOTION handoff. The firmware now instantiates `RobotMotionController`, binds it to the dispatcher and vacuum-adapter `RobotMotionPlatformOps`, and paces it from the fixed-phase STM32 `RobotControlScheduler` (initial 1 ms period / 250 µs start-lateness budget). The binding remains fail-closed: adapter Init is withheld, controller limits are zero, no local ARM path exists and dispatcher readiness remains false. HEARTBEAT reports SAFE_STANDBY; P0 STOP is accepted and consumed independently of readiness, while SET_MOTION remains REJECTED_BAD_STATE. No motor output or physical stop qualification is enabled;
- literalne golden vectors dla komunikatów control-link, w tym DRIVE_PRESET i PERIPHERAL_COMMAND/PERIPHERAL_STATUS; nie traktować samej obecności fixture jako dowodu pełnego pokrycia testami każdego kodeka;
- SWD-visible STM32 detector lifecycle trace: SAMPLE_INGRESS, TRIGGER_MARKED, WINDOW_READY, CLASSIFICATION_DONE oraz znaczniki wysłania i zakończenia feedbacku.

Do wykonania pozostają:
- Brakuje osobnej zakładki manual motion-control w istniejącym USB Probe. Ma ona używać istniejącego USB session, bounded priority scheduler, TX Owner i response dispatcher; nie tworzyć drugiego połączenia ani writera. Android-side HEARTBEAT/STOP/SET_MOTION producers i korelacja odpowiedzi już istnieją, ale nie są jeszcze podpięte do pełnego UI ruchu;
- wykonanie i testy runtime ścieżki komend po spełnieniu warunków ARM/readiness; obecnie kontroler jest związany z dispatcherem, ale readiness pozostaje fail-closed i nie przyjmuje poleceń do wykonania;
- runtime obsługa MOTION_COMMAND powiązana z rzeczywistą maszyną stanów Motion Controllera; obecne odrzucenie SAFE_STANDBY jest celowym bezpiecznym stubem;
- runtime enforcement of STM32 link watchdog and command lease, including selection and validation of the production watchdog timeout; dispatcher timing APIs exist, but no production timeout or automatic safety transition is enabled yet;
- definicja body VISION_EVENT, a następnie jego kodery, dekodery i golden vectors;
- integracja z rzeczywistym sterowaniem silnikami;
- pomiar i zatwierdzenie limitów czasowych;
- długotrwała walidacja nowej ścieżki `UsbRequest` na docelowym telefonie i STM32;
- testy przeciążenia i utraty komunikacji.

Golden vectors nowych komunikatów: `protocol/ROBOT_CONTROL_LINK_V1_GOLDEN_VECTORS.md`.


---

## 17. Notatka techniczna: ustalenia transportowe Android USB

### 17.1. Obserwacje z dawnej implementacji bulkTransfer (nie opisują aktualnego transportu)

1. Dotychczasowa aplikacja była asynchroniczna na poziomie architektury aplikacji: odbiór działał w osobnym workerze, więc UI i producent IMU nie musiały czekać na `bulkTransfer()`.
2. Sama operacja `bulkTransfer()` pozostawała synchronicznym, blokującym wywołaniem wewnątrz workera RX.
3. W bazowej implementacji parametry `USB_TIMEOUT_MS = 2500` i `RX_TIMEOUT_MS = 1200` były odrębne. Po migracji TX completion, oczekiwanie na odpowiedź CZAR i wysłanie ACK mają osobne budżety: `USB_TX_COMPLETION_TIMEOUT_MS`, `CZAR_RESPONSE_TIMEOUT_MS` i `RESPONSE_ACK_TX_TIMEOUT_MS`.
4. Zmniejszenie `RX_TIMEOUT_MS` do 100 ms skróciło maksymalny czas pojedynczego oczekiwania RX, ale nie usunęło sporadycznych zatrzymań.
5. W testowanej serii nie odnotowano utraty pakietów. Jednocześnie nadal pojawiały się sporadyczne zatrzymania co około 300–400 batchy. Przyczyna nie została zlokalizowana.
6. Wcześniejsza częstość zatrzymań przy RX timeout 1200 ms wynosiła około jednego zdarzenia na 600–1000 batchy.
7. Migracja na `UsbRequest` została już wykonana w aktualnej aplikacji USB Probe. Obecna architektura i jej właściciele są opisani w sekcji 5 oraz README aplikacji.
8. Historyczne obserwacje zachowano dla śledzenia pochodzenia problemu; nie są aktualnym opisem runtime.

### 17.2. Schemat logiczny docelowej architektury Android

```mermaid
flowchart LR
    IMU[IMU Producer] --> IBQ[IMU / Telemetry Queue]
    CMD[Command Producer] --> CQ[Control Queue]
    CQ --> SCH[Priority Scheduler]
    IBQ --> SCH

    SCH --> TXO[USB TX Owner]
    TXO --> OUT[UsbRequest OUT]
    OUT <--> USB[USB CDC-ACM]
    USB <--> IN[UsbRequest IN]
    USB <--> COMP[USB Completion Dispatcher]
    COMP --> RXO[USB RX Delivery Worker]
    RXO --> PARSER[CZAR Stream Parser]
    PARSER --> DISP[Response Dispatcher]

    DISP --> MOTION[MOTION / STOP Handler]
    DISP --> DIAG[IMU / Diagnostic Handler]

    STOP[STOP P0] -. priority .-> CQ
    SET[SET_MOTION P1] -. priority .-> CQ
    HB[HEARTBEAT P1] -. priority .-> CQ
    IMU --> IBQ
```

Schemat przedstawia rozdzielenie producentów, kolejek aplikacyjnych, schedulera oraz pojedynczych właścicieli transferów. RX i TX są osobnymi ścieżkami logicznymi, ale korzystają z jednego połączenia USB CDC.

### 17.3. Cykl życia requestów

```mermaid
sequenceDiagram
    participant App as Producer / Scheduler
    participant TX as USB TX Owner
    participant RX as USB RX Delivery Worker
    participant DISP as USB Completion Dispatcher
    participant USB as USB CDC Device
    participant Parser as CZAR Parser

    App->>TX: enqueue message
    TX->>TX: choose by priority
    TX->>USB: UsbRequest.queue(OUT buffer)
    RX->>USB: UsbRequest.queue(IN buffer)
    DISP->>USB: requestWait() on one completion thread
    USB-->>DISP: OUT or IN request completion
    alt OUT completion
        DISP->>TX: publish OUT result
        TX->>TX: release/reuse buffer
    else IN completion
        DISP->>DISP: copy completed bytes; requeue IN
        DISP->>RX: publish completed chunk
        RX->>Parser: pass received bytes
        Parser->>Parser: frame assembly + CRC validation
    end
```

### 17.4. Granice priorytetu i synchronizacji

- Scheduler może zmienić kolejność tylko komunikatów, które nie zostały jeszcze przekazane do aktywnego requestu OUT.
- Priorytet STOP nie przerywa automatycznie transferu już zakolejkowanego do USB. Nie wolno przypisywać schedulerowi gwarancji preempcji aktywnego transferu.
- Bufor aktywnego requestu nie może być współdzielony do zapisu przez producenta ani ponownie użyty przed zakończeniem requestu.
- Jeden USB Completion Dispatcher odbiera completion IN i OUT. USB RX Delivery Worker konsumuje wyłącznie gotowe porcje danych z kolejki RX.
- Pojedynczy request IN i pojedynczy request OUT są punktem startowym do pomiarów, a nie stwierdzeniem, że jest to maksymalna możliwa przepustowość.
- W pierwszym etapie nie zwiększamy liczby równoległych requestów i nie zmieniamy formatu CZAR. Najpierw mierzymy stabilność i opóźnienia podstawowej konfiguracji.

### 17.5. Plan weryfikacji po migracji

Rejestrować co najmniej:
- czas od zakolejkowania requestu do jego completion;
- czas obsługi completion i przekazania bajtów do parsera;
- znacznik czasu completion IN przekazany dalej do parsera, oddzielony od czasu oczekiwania RX Delivery Worker na kolejkę;
- odstępy między batchami IMU;
- liczbę poprawnych ramek, błędów CRC, timeoutów i utraconych pakietów;
- maksymalny czas obsługi RX oraz rozkład P50/P95/P99/max;
- liczbę i czas opóźnień TX oraz RX;
- wiek danych IMU w chwili wysłania;
- liczbę dropów i zastąpień komunikatów w kolejkach.

Test ma objąć długą serię batchy, obciążenie jednoczesnym TX/RX oraz sytuacje, w których kolejka sterująca konkuruje z telemetrią. Wyniki powinny być porównane z bazowym testem `bulkTransfer()`. Sam brak utraconych pakietów nie wystarcza: kryterium obejmuje również rozkład opóźnień i brak długich zatrzymań.

### 17.6. Etapy implementacji

1. Utworzono pierwszy transport `UsbRequest` dla istniejącej aplikacji IMU, bez zmian w protokole; weryfikacja sprzętowa pozostaje otwarta.
2. Implementacja ma osobny TX Owner, jeden Completion Dispatcher dla IN/OUT, ograniczone kolejki oraz propagację znacznika czasu completion RX.
2. Zweryfikować cykl życia buforów, kolejność bajtów, parser, CRC i korelację odpowiedzi.
3. Wykonać testy długotrwałe i pomiary RX/TX.
4. Po stabilizacji transportu zintegrowano bounded Control/Telemetry Priority Scheduler z jedynym Android TX Ownerem; kolejka IMU telemetry ma pojemność 1, a kontrolna 8 plus dedykowany slot STOP.
5. Dodać runtime producentów MOTION_COMMAND i HEARTBEAT, dekodowanie MOTION_STATUS oraz obsługę STOP i UI.
6. Zweryfikować priorytet STOP, timeout T_STOP_ACK i niezależny sprzętowy tor odcięcia napędów.

### 17.7. Android IMU N/N+1 buffering and sample lifecycle trace

The Android IMU path now separates batch collection from USB transaction execution.

- AndroidImuReader continues to timestamp the sensor event and the reader callback.
- MainActivity.onSample() captures sample_ready_ns when the immutable sample enters the application queue.
- A dedicated batch collector consumes the bounded sample queue and prepares an immutable ImuBatchWork.
- The sample queue remains bounded at 512 samples. The scheduler telemetry queue has capacity 1. Together with the batch currently being transmitted/awaiting STM32 feedback, this provides two batch buffers: N in flight and N+1 being collected or waiting. If that waiting telemetry slot is already occupied, the scheduler drops the oldest queued batch and retains the newest one.
- The sensor callback never waits for the collector, ready-batch queue, USB TX or STM32 response. If the bounded sample queue fills, the existing drop counter is incremented.
- Scheduler telemetry enqueue is non-blocking. If its one waiting slot is occupied, the oldest queued IMU batch is dropped and the newest batch is retained; the drop is counted separately from sample-queue drops. The Android sensor callback never waits for scheduler capacity.
- The TX worker remains the sole owner of CZAR transaction sequencing and serializes IMU batches with configuration transactions. Application MESSAGE_ID and CZAR SEQUENCE are allocated at TX time, not during collection, so buffered batches cannot make wire-order identifiers go backwards.

Monotonic lifecycle markers are recorded for:

| Marker | Meaning |
|---|---|
| sensor_event_ns | Timestamp supplied by Android SensorEvent |
| reader_callback_ns | Timestamp captured by AndroidImuReader on sensor callback entry |
| app_ready_ns | Timestamp captured when MainActivity receives the sample |
| IMU_BATCH_READY | Immutable batch has been prepared and offered to the scheduler telemetry queue; carries scheduler_enqueued_ns and is correlated with BATCH_SEND_BEGIN/END by batch_token |
| TX_SCHEDULER_DEQUEUE | TX Owner removes the selected entry and records scheduler queue residence from Entry.enqueuedAtNs |
| BATCH_SEND_BEGIN | Batch TX/response transaction begins; includes scheduler enqueue/dequeue timestamps and queue residence |
| USB_OUT_QUEUE_ENQUEUE | OUT payload enters the transport TX queue |
| USB_OUT_REQUEST_START | TX owner begins handling the payload |
| USB_OUT_REQUEST_QUEUED | OUT UsbRequest.queue() has been submitted |
| USB_OUT_COMPLETE | Completion dispatcher receives OUT completion |
| USB_IN_REQUEST_QUEUED | Timestamp of the active IN request submission, carried with its completion |
| USB_IN_COMPLETE | Completion dispatcher receives IN completion |
| USB_RX_QUEUE_ENQUEUE / USB_RX_QUEUE_DEQUEUE | RX chunk enters/leaves the application completion queue |
| USB_RX_PARSER_DELIVERY | RX data reaches the CZAR parser |
| STM32_FB_SAMPLE_LIFECYCLE | STM32 result is correlated to its trigger sensor/sample sequence and the sample's app-ready timestamp |

Each prepared batch receives a local batch_token. IMU_SAMPLE_READY, IMU_BATCH_READY, BATCH_SEND_BEGIN and BATCH_SEND_END carry that token, so collection and transmission can be correlated without consuming a protocol MESSAGE_ID early. The sample correlation cache is bounded to 4096 entries and keyed by (sensor_id, sample_sequence). Each cached sample also retains its batch_token. When the STM32 response identifies its trigger sample, the trace reports both:

- app_ready_to_feedback_ns: application sample-ready to USB IN completion;
- sensor_event_to_feedback_ns: Android sensor event timestamp to USB IN completion.

A missing correlation is explicitly logged as STM32_FB_SAMPLE_TRACE_MISS; it is not silently treated as a zero-age sample.

All timestamps are Android monotonic nanoseconds. USB_RX_DELIVERY_WORKER_WAIT remains a worker wait/poll duration and must not be interpreted as RX queue residence or USB transfer latency. Actual queue residence is measured separately by USB_RX_QUEUE_ENQUEUE and USB_RX_QUEUE_DEQUEUE.

This is application/host-side timing. It does not expose the exact instant at which the STM32 firmware first received each individual sample. The current MOTION_RESULT feedback identifies the trigger sample, not every record in the batch. Per-sample STM32 ingress timing would require an explicit firmware-side timestamp/echo field or a diagnostic event; CZAR V1 and the existing IMU payload remain unchanged.
### 17.8. Runtime HEARTBEAT producer

Android starts a periodic HEARTBEAT producer after the initial STM32 configuration exchange succeeds and stops it when capture stops.

- The producer runs on a dedicated scheduled executor. It does not depend on IMU callback cadence, batch collection, YOLO, or completion of an IMU analysis transaction.
- It only offers a P1 HEARTBEAT marker to the existing bounded priority scheduler. It never writes USB and never starts a CZAR transaction itself.
- The existing single TX Owner remains the only component that assigns application MESSAGE_ID / CZAR SEQUENCE and performs the USB transaction. HEARTBEAT_COUNTER is also incremented there, immediately before encoding the transmitted message.
- Pending HEARTBEAT entries are coalesced by the scheduler. A heartbeat already taken by the TX Owner or an active USB request cannot be preempted.
- The current bench period is 500 ms. This value is provisional and is not an STM32 link-watchdog timeout or a safety response-time guarantee.
- ANDROID_STATE is currently sent as 0x00 because the protocol has not assigned an enum to that field. FLAGS is sent as zero; flag semantics remain undefined.
- Android counts queued rejections, completed TX operations, and validated MOTION_STATUS replies. The session CSV includes HEARTBEAT_QUEUED, HEARTBEAT_SEND_BEGIN, HEARTBEAT_SEND_END and MOTION_STATUS records.

This stage exercises the end-to-end HEARTBEAT request/response path. The portable dispatcher and Motion Controller contain heartbeat freshness, link-watchdog and command-lease logic, but the firmware controller configuration is zero, the controller is not armed and readiness remains false. Therefore the watchdog/lease logic is not an active, target-qualified motion safety response. The current STM32 bench response is SAFE_STANDBY; this is not evidence that an active watchdog stop has been exercised.

### 17.9. Runtime STOP and SET_MOTION producers

Android exposes two non-USB command producer entry points while the capture session and USB connection are active:

- `requestMotionStop()` offers a STOP request to the dedicated P0 scheduler slot. The Android bench UI exposes this separately as `MOTION STOP`; it does not reuse the existing `STOP` capture button. A pending SET_MOTION is removed by the scheduler; repeated pending STOP requests replace the pending STOP payload.
- `requestSetMotion(linearVelocityMmS, angularVelocityMradS, validForMs, commandFlags)` offers a P1 SET_MOTION request. The scheduler retains only the newest pending SET_MOTION. A request rejected because the control queue is full or a STOP is still pending is reported and counted.
- Both methods only publish immutable request data to the bounded scheduler. They do not perform USB operations or start CZAR transactions.
- The single TX Owner dispatches STOP/SET_MOTION and allocates application MESSAGE_ID, COMMAND_ID and CZAR SEQUENCE immediately before encoding/transmission. Coalesced or removed requests therefore do not consume wire identifiers.
- The existing `executeCzar()` response path validates MOTION_STATUS type, exact payload length, IN_REPLY_TO_MESSAGE_ID and COMMAND_ID. A valid MOTION_STATUS with REJECTED_* is a successfully correlated response, not an accepted command.
- Session CSV records MOTION_STATUS details; sparse trace markers include queue offer/rejection, scheduler dequeue, command send begin/end, command result and reported motion state.

The current firmware initializes the Motion Controller, binds it to the dispatcher and paces `RobotMotionController_Step()` with the fixed-phase `RobotControlScheduler` in `RobotFirmwareApp_Service()`. The initial STM32 tick profile is 1,000 µs with 250 µs maximum start lateness; it has no catch-up bursts and a latched overrun causes local DISARM/STOP. `motion_controller_ready` remains false because controller configuration is zero and the platform adapter is not initialized. P0 STOP is nevertheless accepted independently of readiness and reaches the local controller STOP path; SET_MOTION remains REJECTED_BAD_STATE. This is a software stop path only: with the adapter uninitialized and L298N/PWM unattached, physical stopping is not qualified and motor energization is impossible. Android STOP priority applies to queued work and does not preempt a transaction already owned by the TX worker.

### 17.10. STM32 Application Dispatcher foundation

The STM32 application path now classifies each complete ROBOT MOTION V1 payload through the HAL-independent `robot_application_router.c/.h` before dispatch. `RobotMotionBench` remains the current CZAR/IMU bench adapter and delegates HEARTBEAT, MOTION_COMMAND and DRIVE_PRESET to `robot_control_dispatcher.c/.h`; PERIPHERAL_COMMAND, CONFIG_COMMAND and IMU_BATCH retain their separate handlers. PLATFORM_TELEMETRY_REQUEST is recognized by the router but remains unimplemented and is rejected as unsupported until its codecs and snapshot runtime exist.

- The dispatcher has no USB, HAL, GPIO, PWM, ADC or encoder dependencies. It runs synchronously in the existing main-loop application context and performs no blocking calls or dynamic allocation.
- A CZAR session change resets heartbeat progression, command replay state, queued commands and command lease state. Motion Controller readiness is preserved as a separately owned initialization state.
- HEARTBEAT reception time is captured from the STM32 TIM2 timestamp taken when the CZAR frame is accepted. A counter must advance modulo 32 bits to refresh `last_heartbeat_us`; duplicate or stale counters still receive a correlated MOTION_STATUS but do not refresh link liveness.
- `RobotControlDispatcher_IsLinkWatchdogExpired()` accepts a caller-supplied timeout. A timeout of zero disables the check. No production timeout is selected or enabled by the current bench integration; the API does not itself execute a stop.
- The command handoff has two fixed slots: dedicated P0 STOP and P1 SET_MOTION. STOP clears a pending SET_MOTION and is returned first. A newer pending SET_MOTION replaces the older pending SET_MOTION. SET_MOTION is rejected while STOP is pending.
- Command IDs are session-scoped and must advance modulo 32 bits. The most recent command result is cached: replay of the same COMMAND_ID and same command data returns the cached result without re-enqueueing; reuse of that ID with different data is rejected. Older IDs are rejected and never executed again.
- The command lease starts when SET_MOTION is accepted into the dispatcher. HEARTBEAT does not refresh it. The lease remains active while an accepted STOP is waiting in the P0 slot and is cleared when the Motion Controller takes that STOP. `RobotControlDispatcher_IsCommandLeaseExpired()` uses unsigned TIM2 elapsed-time arithmetic. A future Motion Controller must check the lease before applying a dequeued SET_MOTION; queue dequeue alone is not permission to energize an output.
- `motion_controller_ready` defaults to false. Firmware instantiates the controller and calls its Step function from the fixed-phase scheduler, but deliberately keeps readiness false because the controller config is zero and the platform adapter is not initialized. Runtime SET_MOTION continues to return REJECTED_BAD_STATE. P0 STOP is the exception: it is accepted while not-ready, consumed before platform feedback checks, and invokes the local stop callback. With the adapter uninitialized that callback is a no-output safe-state request, not physical stop evidence. Host tests cover this distinction.

These APIs establish routing, bounded handoff and timing state. The firmware-owned Motion Controller consumes STOP before feedback/readiness checks and runs on the fixed-phase STM32 scheduler. Dispatcher readiness remains false and the platform adapter is not initialized, so SET_MOTION remains rejected and no physical motor output is enabled. The next implementation steps are the bench-scoped ARM interface, adapter commissioning and manual Android motion console; loaded scheduler timing must be measured before traction is energized.



## 6A. DRIVE_PRESET (additive message type)

**MESSAGE_TYPE: 0x14**  
**Direction: Android → STM32**

This message requests one locally configured direction preset. It does not carry PWM, wheel duty, linear speed or angular speed. The motion profile is owned by STM32.

Body, 8 bytes:

| Offset | Size | Type | Field |
|---:|---:|---|---|
| 0 | 4 | u32 | COMMAND_ID |
| 4 | 1 | u8 | PRESET_ID |
| 5 | 1 | u8 | RESERVED, must be zero |
| 6 | 2 | u16 | VALID_FOR_MS |

PRESET_ID: 1 FORWARD, 2 BACKWARD, 3 TURN_LEFT, 4 TURN_RIGHT.

VALID_FOR_MS must be nonzero. The dispatcher maps the decoded preset into the existing bounded P1 motion-command slot. Session-scoped COMMAND_ID freshness/replay protection and lease behavior remain in force. STOP remains P0 and preempts pending motion work. HEARTBEAT does not extend this lease.

STM32 resolves the preset through its local configuration. FORWARD is positive linear velocity in mm/s, BACKWARD negative linear velocity, TURN_LEFT positive angular velocity in mrad/s and TURN_RIGHT negative angular velocity. These values are platform configuration, not protocol constants. Explicit ARM must fail if any preset is zero or exceeds the controller maximum.

The existing 16-byte MOTION_COMMAND body and its golden vectors are unchanged.


## 6B. PERIPHERAL_COMMAND

**MESSAGE_TYPE: 0x12**  
**Direction: Android → STM32**

This is an idempotent SET_STATE request. It is not a TOGGLE command.

Body, 8 bytes:

| Offset | Size | Type | Field |
|---:|---:|---|---|
| 0 | 4 | u32 | COMMAND_ID |
| 4 | 1 | u8 | ACTUATOR_ID |
| 5 | 1 | u8 | REQUESTED_STATE |
| 6 | 2 | u16 | VALID_FOR_MS |

ACTUATOR_ID: 1 MAIN_BRUSH, 2 SIDE_BRUSH_PAIR (both side-brush motors driven together), 3 VACUUM.

REQUESTED_STATE: 0 OFF, 1 ON. OFF requires VALID_FOR_MS=0. ON requires a nonzero bounded lease. COMMAND_ID is monotonic per actuator within the CZAR session. A duplicate COMMAND_ID must not refresh the lease.

ON is accepted only when the link watchdog is alive, the requested channel is physically available and its interlocks pass. OFF is always the preferred local action. Link loss or lease expiry forces an active output OFF.

## 6C. PERIPHERAL_STATUS

**MESSAGE_TYPE: 0x13**  
**Direction: STM32 → Android**

Body, 16 bytes:

| Offset | Size | Type | Field |
|---:|---:|---|---|
| 0 | 4 | u32 | IN_REPLY_TO_MESSAGE_ID |
| 4 | 4 | u32 | COMMAND_ID |
| 8 | 1 | u8 | ACTUATOR_ID |
| 9 | 1 | u8 | REQUESTED_STATE |
| 10 | 1 | u8 | OUTPUT_STATE |
| 11 | 1 | u8 | RESULT |
| 12 | 4 | u32 | FAULT_FLAGS |

OUTPUT_STATE: 0 OFF, 1 ON, 0xFF UNKNOWN/unavailable. OUTPUT_STATE is the adapter's output state/readback, not proof that a motor or fan is physically rotating.

RESULT: 1 ACCEPTED, 2 REJECTED_BAD_STATE, 3 REJECTED_RANGE, 4 REJECTED_EXPIRED, 5 REJECTED_INTERLOCK, 6 FAILED.


## 15. Zatwierdzona własność decyzji wykonawczej i E-STOP (2026-12-15)

Android jest źródłem ograniczonych żądań, obserwacji i interfejsem operatora. Nie jest właścicielem GPIO, PWM, wyjść MOSFET, przekaźnika E-STOP ani fizycznej decyzji o dopuszczeniu napędu. STM32 podejmuje decyzję ACCEPTED/REJECTED na podstawie lokalnego feedbacku (FB), aktualności i wiarygodności danych, interlocków, lokalnego ARM, stanu maszyny, command lease, watchdogów i aktywnych faultów. Każda komenda wykonawcza musi przejść lokalną walidację; Android nie może ominąć ani wyłączyć interlocków.

E-STOP power path (accepted prototype): relay-module + receives Android-host USB-side +5 V through the physical NC E-STOP contact; module - connects to common logic GND; PC1 `ESTOP_RELAY_EN` connects directly to module S (3.3 V); onboard Q1 drives the coil. Relay NO power contact is in series with the battery feed to MAINBOARD. MOSFET-module CH4 is unused. STM32 board logic is powered on the independent VCC domain while USB CDC remains connected to Android; on the inspected WeAct board USB-C VBUS and VCC are separated, SB3 is unpopulated and reverse-current protection is present. PC1 is a permit command, not contact feedback. Contact feedback and welded-contact detection are not yet implemented. No automatic re-arm after STOP, E-STOP, reset, watchdog, link loss or fault.

Historical inventory text about an available Omron 5 V AC/DC relay is superseded by the selected Songle SRD-05VDC-SL-C relay module documented in `docs/architecture/../contracts/VACUUM_TEST_PLATFORM_HARDWARE_2026-12-20.md`. This protocol does not define relay electrical ratings. Do not infer DC interruption suitability from an AC contact marking; verify the exact module/relay data and load conditions in the hardware commissioning record.

Accepted current-monitor assignment: INA226 `0x41` (A1=GND, A0=VS) = main-brush current; INA226 `0x44` (A1=VS, A0=GND) = vacuum-motor current. These are hardware assignments, not fields or semantics added to the V1 wire format.
