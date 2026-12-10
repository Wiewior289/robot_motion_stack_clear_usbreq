# STM32 LCD2004 Observer Interface Contract V1

**Status:** kontrakt architektoniczny do implementacji  
**Platforma:** STM32F405  
**Wyświetlacz:** LCD2004, 20×4, interfejs I2C, typowy adapter PCF8574  
**Warstwa aplikacyjna:** niezależna od ROBOT CONTROL LINK V1  
**Zasada nadrzędna:** LCD jest pasywnym odbiornikiem informacji. Nie uczestniczy w sterowaniu, akwizycji ani detekcji.

---

## 1. Cel i granice odpowiedzialności

Moduł LCD2004 ma prezentować operatorowi aktualny stan robota i wybrane zdarzenia diagnostyczne, w szczególności:

- zdarzenia detekcji IMU, w tym LATCH, TRIGGER, REARM;
- aktualny stan detektora;
- aktualny stan Motion Controller;
- przyjęcie lub odrzucenie komendy ruchu;
- stan łącza Android ↔ STM32;
- aktywne błędy i blokady;
- wybrane dane diagnostyczne PWM, enkoderów i ADC, gdy te moduły zostaną zaimplementowane.

Moduł LCD **nie może**:

- sterować silnikami;
- zmieniać PWM;
- inicjować lub synchronizować pomiarów ADC;
- obsługiwać enkoderów;
- uczestniczyć w detekcji zdarzeń;
- zmieniać stanu detektora;
- potwierdzać ani warunkować wykonania komendy;
- blokować parsera CZAR;
- blokować Application Dispatcher;
- blokować Motion Controller;
- blokować regulatorów;
- oczekiwać na zakończenie transmisji I2C w kodzie wywołującym;
- wykonywać operacji I2C z przerwania.

LCD jest warstwą prezentacji, a nie elementem sterowania.

## 2. Bezwzględna zasada izolacji

Obowiązuje następujący kierunek przepływu danych:

`ŹRÓDŁA STANU / ZDARZEŃ → DIAGNOSTIC EVENT INTERFACE → LCD RENDERER → I2C DRIVER → LCD2004`

Przepływ jest jednokierunkowy.

LCD nie może wywoływać funkcji źródłowych modułów sterowania ani detekcji. Nie może odczytywać ich wewnętrznych struktur bezpośrednio.

Każdy moduł publikuje dane przez jawny interfejs diagnostyczny.

Błąd LCD, brak odpowiedzi PCF8574, timeout I2C, zajęty interfejs lub przepełnienie kolejki diagnostycznej nie mogą propagować się do modułów sterowania.

**Awaria LCD nie może spowodować zatrzymania, opóźnienia ani zmiany zachowania Motion Controllera.**

## 3. Podział na niezależne moduły

Wymagany podział logiczny:

1. `DiagnosticEventPublisher`
2. `DiagnosticEventQueue`
3. `DiagnosticStateSnapshot`
4. `LCDRenderer`
5. `LCD2004Driver`
6. `I2CAsyncTransport`

### 3.1 DiagnosticEventPublisher

Moduły aplikacyjne publikują zdarzenia diagnostyczne przez funkcje typu:

`Diagnostic_PublishEvent(...)`

Publikacja musi być nieblokująca.

Funkcja nie może:
- wykonywać operacji I2C;
- formatować tekstu LCD;
- oczekiwać na wolne miejsce w kolejce;
- wykonywać `HAL_Delay`;
- alokować pamięci dynamicznie;
- wykonywać długich operacji kopiowania.

Publikacja powinna ograniczać się do skopiowania małej, stałej struktury do kolejki lub aktualizacji snapshotu.

### 3.2 DiagnosticEventQueue

Kolejka diagnostyczna jest ograniczona pojemnościowo.

Proponowana pojemność początkowa: 16 zdarzeń.

Przepełnienie kolejki nie może blokować producenta.

Polityka przepełnienia:
- zdarzenia informacyjne mogą być nadpisywane lub odrzucane;
- powtarzalne zdarzenia tego samego typu mogą być koaleskowane;
- zdarzenia krytyczne muszą mieć osobny mechanizm trwałego stanu/latch w snapshotcie;
- utrata zdarzenia diagnostycznego musi być możliwa do wykrycia przez licznik dropów.

Nie wolno uzależniać bezpieczeństwa robota od tego, czy zdarzenie udało się umieścić w kolejce LCD.

Kolejka LCD nie jest kolejką zdarzeń sterujących.

### 3.3 DiagnosticStateSnapshot

Oprócz kolejki zdarzeń należy utrzymywać aktualny snapshot stanu systemu.

Snapshot przechowuje najnowsze wartości, np.:

- `motion_state`;
- `detector_state`;
- `link_state`;
- `active_fault_flags`;
- `active_command_id`;
- `last_event_type`;
- `last_event_timestamp`;
- `encoder_speed_left`;
- `encoder_speed_right`;
- `motor_current_left`;
- `motor_current_right`;
- `pwm_duty_left`;
- `pwm_duty_right`.

Pola związane z jeszcze niezaimplementowanymi modułami pozostają nieaktywne lub oznaczone jako nieważne.

LCDRenderer odczytuje snapshot jako spójną kopię. Nie może przetrzymywać blokady podczas renderowania ani transmisji I2C.

Dopuszczalne rozwiązania synchronizacji:
- krótka sekcja krytyczna kopiująca strukturę;
- podwójny bufor snapshotu;
- atomowa publikacja wskaźnika do gotowego bufora.

Nie dopuszcza się długiego mutexu obejmującego renderowanie lub transmisję.

## 4. Izolacja przyszłych modułów czasu rzeczywistego

To jest najważniejszy punkt kontraktu.

Przyszłe moduły PWM, enkoderów i ADC muszą mieć własne ścieżki danych. Nie mogą korzystać z kolejki LCD jako kanału komunikacyjnego.

### 4.1 PWM

PWM i jego detekcja/monitorowanie muszą działać niezależnie od LCD.

Jeżeli PWM będzie wykorzystywane do sterowania silnikami:
- generowanie PWM odbywa się przez odpowiednie timery sprzętowe;
- aktualizacja wartości sterujących odbywa się zgodnie z kontraktem Motion Controllera/regulatora;
- LCD nie może uczestniczyć w aktualizacji rejestrów timerów;
- LCD nie może opóźniać aktualizacji duty cycle;
- diagnostyczny odczyt duty cycle jest kopią wartości, nie źródłem sterowania.

Jeżeli PWM będzie również mierzone przez wejścia capture:
- pomiar realizuje timer Input Capture lub dedykowany mechanizm sprzętowy;
- ISR zapisuje minimalne dane pomiarowe do własnego bufora;
- obliczenia i filtracja odbywają się poza ISR;
- publikacja wyniku do snapshotu LCD jest wyłącznie dodatkową operacją diagnostyczną.

### 4.2 Enkodery

Enkodery muszą posiadać niezależną ścieżkę akwizycji.

Preferowane wykorzystanie sprzętowego trybu Encoder Interface timerów STM32.

Zasady:
- odczyt liczników timerów nie może zależeć od LCD;
- dekodowanie i obliczanie prędkości nie może być wykonywane przez LCDRenderer;
- dane surowe i przetworzone muszą mieć własny mechanizm przekazywania do regulatora;
- LCD otrzymuje tylko kopię wyniku diagnostycznego;
- przepełnienie kolejki LCD nie może powodować utraty impulsów enkodera.

Nie wolno przekazywać impulsów enkodera przez kolejkę zdarzeń LCD.

### 4.3 ADC

ADC musi posiadać niezależny tor pomiarowy.

Preferowany model:
- timer hardware trigger;
- ADC w trybie DMA;
- bufor cykliczny lub ping-pong;
- przetwarzanie próbek poza ISR;
- osobna kolejka lub bufor dla wyników przeznaczonych do regulatora i zabezpieczeń.

LCD może wyświetlać:
- ostatnią wartość prądu;
- napięcie zasilania;
- temperaturę;
- wartości diagnostyczne.

LCD nie może:
- uruchamiać konwersji ADC;
- czekać na DMA;
- odczytywać bufora DMA w sposób powodujący konflikt z producentem;
- wykonywać filtracji wymaganej przez regulator;
- blokować przetwarzania próbek.

Dane do LCD są kopią wartości już przetworzonych przez moduł ADC.

### 4.4 Wspólna reguła dla PWM, enkoderów i ADC

Każdy moduł czasu rzeczywistego posiada:

- własnego producenta danych;
- własny mechanizm akwizycji;
- własny bufor lub kolejkę roboczą;
- własnego konsumenta czasu rzeczywistego, jeżeli jest wymagany;
- osobną publikację diagnostyczną.

**Nie wolno łączyć kolejki sterującej, kolejki pomiarowej i kolejki LCD.**

LCD jest końcowym odbiorcą kopii danych, nigdy pośrednikiem.

## 5. LCDRenderer

LCDRenderer jest jedynym modułem decydującym o zawartości ekranu.

Nie może być wywoływany z ISR.

Nie może wykonywać operacji I2C bezpośrednio.

Jego zadania:
1. odebrać dostępne zdarzenia diagnostyczne;
2. odczytać aktualny snapshot;
3. wybrać priorytet wyświetlanej informacji;
4. przygotować bufor 4×20 znaków;
5. porównać nową zawartość z poprzednią;
6. przekazać tylko zmienione fragmenty do LCD2004Driver.

Renderer powinien pracować okresowo, z niską częstotliwością.

Proponowane parametry początkowe:
- częstotliwość odświeżania: 5–10 Hz;
- okres: 100–200 ms;
- zdarzenia krytyczne: aktualizacja przy najbliższym cyklu renderera;
- zwykła telemetria: odświeżanie okresowe.

Renderer nie może wykonywać pętli oczekującej na I2C.

## 6. LCD2004Driver i I2C

Sterownik LCD musi działać asynchronicznie.

Zabronione:
- `HAL_Delay()` w ścieżce renderowania;
- `HAL_I2C_Master_Transmit()` w trybie blokującym;
- pętle oczekujące na flagę BUSY;
- oczekiwanie na zakończenie DMA/IT;
- wykonywanie transmisji I2C z ISR;
- długie sekcje krytyczne;
- wielokrotne próby odzyskania magistrali w jednej iteracji pętli głównej.

Wymagany model:
- renderer przygotowuje porcję danych;
- driver rozpoczyna pojedynczą transakcję I2C przez DMA lub IT;
- driver wraca natychmiast;
- callback zakończenia jedynie aktualizuje stan operacji;
- kolejna porcja jest uruchamiana przez nieblokującą funkcję obsługi drivera.

Dopuszczalny jest wewnętrzny automat stanów, np.:

`IDLE → START_TRANSFER → WAIT_COMPLETION → UPDATE_CURSOR → NEXT_CHUNK → IDLE`

Wszystkie stany muszą być obsługiwane bez aktywnego oczekiwania.

Jeżeli I2C jest zajęte, LCDDriver pozostaje w stanie oczekiwania i nie blokuje innych modułów.

Jeżeli transmisja zakończy się błędem:
- zwiększyć licznik błędów;
- oznaczyć LCD jako niesprawny lub wymagający ponownej inicjalizacji;
- wykonać ograniczoną próbę odzyskania;
- nie blokować pracy systemu;
- nie zatrzymywać innych modułów korzystających z MCU.

### 6.1 Współdzielenie magistrali I2C

Jeśli na magistrali I2C znajdą się inne urządzenia, sterownik LCD nie może przejmować jej na wyłączność na czas całego renderowania.

Wymagany jest arbiter lub jawny mechanizm przydziału transakcji.

Transakcje LCD powinny być krótkie i porcjowane.

Nie wolno zakładać, że magistrala będzie zawsze dostępna wyłącznie dla LCD.

Adres PCF8574, mapowanie bitów ekspandera, polaryzacja podświetlenia i konfiguracja pinów muszą być parametrami sprzętowymi. Nie wolno ich zaszywać jako uniwersalnych założeń.

## 7. Priorytety zdarzeń diagnostycznych

Proponowana hierarchia prezentacji:

| Priorytet | Klasa | Przykłady |
|---|---|---|
| D0 | Krytyczne | FAULT, EMERGENCY STOP, OVERCURRENT |
| D1 | Zdarzenia detekcji | LATCH, TRIGGER, REARM |
| D2 | Stan sterowania | SAFE_STANDBY, MOVING, STOPPING |
| D3 | Łącze i komunikacja | HEARTBEAT, USB CONNECTED/DISCONNECTED |
| D4 | Telemetria | PWM, RPM, ADC, napięcie, temperatura |

Priorytet dotyczy prezentacji na LCD, nie wykonania operacji sprzętowych.

Zdarzenie D0 może wymusić zmianę ekranu przy najbliższym cyklu renderera.

Dane D4 mogą być nadpisywane najnowszymi wartościami.

Zdarzenia D1 powinny być widoczne przez ustalony czas lub do nadejścia zdarzenia o wyższym priorytecie.

LCD nie może być jedynym miejscem przechowywania informacji o błędzie. Aktywny fault musi pozostać w stanie źródłowego modułu.

## 8. Proponowany układ ekranu

LCD2004 ma cztery wiersze po 20 znaków.

Proponowany ekran podstawowy:

```text
MOTION: SAFE_STANDBY
LINK: USB OK  HB: OK
DET: ARMED  EVT: NONE
L/R: ---- RPM  ADC: --
```

Przykład ekranu po zdarzeniu:

```text
*** DETECTOR EVENT ***
EVENT: LATCH
AXIS: 1  SENSOR: 16
STATE: LATCHED
```

Przykład błędu:

```text
!!! SYSTEM FAULT !!!
FAULT: OVERCURRENT
MOTION: STOPPING
LINK: USB CONNECTED
```

To są przykładowe widoki. Ostateczny układ nie może wymuszać zmian w strukturach danych źródłowych modułów.

## 9. Zarządzanie pamięcią

Wszystkie bufory LCD i kolejki diagnostyczne mają być statyczne lub statycznie alokowane.

Zabronione:
- `malloc`;
- `calloc`;
- `realloc`;
- `new`;
- dynamiczne tworzenie obiektów w trakcie pracy.

Bufor ekranu:
- 80 znaków danych;
- opcjonalnie 4 bajty końca linii nie są wymagane;
- stała długość wiersza;
- deterministyczne formatowanie.

Kolejka zdarzeń musi przechowywać małe struktury z identyfikatorem zdarzenia, timestampem i ograniczonym zestawem parametrów.

Nie wolno przechowywać dynamicznych wskaźników do tekstów ani buforów należących do innych modułów.

## 10. Czas wykonania i ograniczenia blokowania

Kontrakt wymaga:

| Operacja | Dopuszczalne zachowanie |
|---|---|
| Publikacja zdarzenia | Nieblokująca, stały i krótki czas |
| Aktualizacja snapshotu | Krótka, ograniczona operacja |
| Odczyt snapshotu | Kopiowanie bez długiej blokady |
| Renderowanie | Poza ISR, bez I2C |
| Rozpoczęcie I2C | Asynchroniczne |
| Oczekiwanie na I2C | Wyłącznie przez stan automatu |
| Obsługa callbacku I2C | Minimalna, bez renderowania |
| Błąd I2C | Ograniczona próba odzyskania |
| Brak LCD | System działa dalej |

Nie wolno używać `HAL_Delay()` ani blokujących funkcji HAL w ścieżce LCD.

Jeżeli implementacja wykorzystuje RTOS, zadanie LCD otrzymuje niski priorytet.

Jeżeli implementacja wykorzystuje superloop, LCD obsługiwany jest jako nieblokująca funkcja okresowa.

Nie wolno zakładać, że system musi posiadać RTOS.

## 11. Instrumentacja i diagnostyka

Moduł powinien udostępniać liczniki:

- `lcd_render_count`;
- `lcd_i2c_tx_count`;
- `lcd_i2c_error_count`;
- `lcd_i2c_timeout_count`;
- `lcd_event_queue_drops`;
- `lcd_event_coalesced_count`;
- `lcd_reinit_count`;
- `lcd_last_success_timestamp`;
- `lcd_current_state`.

Warto dodać pomiar:
- czasu wykonania renderera;
- czasu zajęcia magistrali I2C;
- maksymalnego czasu obsługi callbacku;
- liczby pominiętych aktualizacji z powodu zajętości I2C.

Instrumentacja LCD nie może generować nieograniczonego ruchu USB ani blokować UART/USB CDC.

## 12. Kryteria akceptacji

Implementacja może zostać uznana za zgodną z kontraktem, gdy spełnia wszystkie poniższe warunki:

1. Odłączenie LCD nie zatrzymuje programu.
2. Brak odpowiedzi PCF8574 nie zatrzymuje programu.
3. Zablokowana magistrala I2C nie powoduje blokowania Motion Controllera.
4. LCD nie wywołuje funkcji sterujących PWM.
5. LCD nie odczytuje bezpośrednio buforów DMA ADC.
6. LCD nie uczestniczy w obsłudze enkoderów.
7. Publikacja zdarzeń diagnostycznych jest nieblokująca.
8. Przepełnienie kolejki LCD nie powoduje utraty danych sterujących ani pomiarowych.
9. Nie ma `HAL_Delay()` w module LCD.
10. Nie ma blokujących wywołań I2C w ścieżce renderowania.
11. Żaden kod LCD nie jest wykonywany z ISR.
12. Renderowanie nie blokuje parsera CZAR ani Application Dispatcher.
13. Awaria LCD nie zmienia stanu bezpieczeństwa robota.
14. Dane diagnostyczne są kopiami danych źródłowych, a nie ich właścicielem.

## 13. Testy izolacji wymagane przed integracją

Należy wykonać testy:

**Test A: odłączenie LCD**
- odłączyć fizycznie LCD;
- uruchomić system;
- potwierdzić ciągłość komunikacji USB i pracy detektora.

**Test B: awaria I2C**
- zasymulować brak ACK;
- potwierdzić ograniczoną liczbę prób;
- potwierdzić brak blokowania głównej pętli.

**Test C: przepełnienie kolejki diagnostycznej**
- wygenerować zdarzenia szybciej niż LCD je wyświetla;
- potwierdzić drop/coalescing;
- potwierdzić brak wpływu na kolejki sterujące i pomiarowe.

**Test D: obciążenie ADC i enkoderów**
- uruchomić przyszłe źródła danych;
- wymusić częste aktualizacje snapshotu;
- potwierdzić, że akwizycja i przetwarzanie nie zależą od LCD.

**Test E: aktywne zdarzenia detekcji**
- generować LATCH/REARM;
- potwierdzić prezentację zdarzeń;
- potwierdzić brak wpływu na timing detektora.

**Test F: konflikt na magistrali I2C**
- uruchomić inne urządzenie na wspólnej magistrali;
- potwierdzić, że LCD korzysta z arbitrażu i nie blokuje pozostałych klientów.

---

## 14. Zakaz rozszerzania odpowiedzialności LCD

W trakcie implementacji nie wolno:
- przenosić logiki detekcji do LCDRenderer;
- przenosić logiki sterowania do LCDRenderer;
- dodawać bezpośrednich zależności LCD od Motion Controllera;
- wykorzystywać kolejki LCD jako kolejki globalnej systemu;
- dodawać blokujących opóźnień w celu stabilizacji obrazu;
- uzależniać potwierdzenia zdarzeń od ich wyświetlenia.

Każde rozszerzenie wymaga zachowania jednokierunkowej izolacji.

**Ostateczna reguła: LCD może nie nadążyć za systemem. System nie może czekać na LCD.**