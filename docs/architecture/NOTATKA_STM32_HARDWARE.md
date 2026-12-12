1. Mapa robocza do zatwierdzenia w CubeMX.

GPIO

Funkcja

PC0

Szczotka boczna 1

PC1

Szczotka boczna 2

PC2

Szczotka główna

PC6

Vacuum PWM – TIM8_CH1

PA8

L298N ENA – TIM1_CH1

PA9

L298N ENB – TIM1_CH2

PB12

L298N IN1

PB13

L298N IN2

PB14

L298N IN3

PB15

L298N IN4

PA6

Enkoder lewego koła – TIM3_CH1

PB6

Enkoder prawego koła – TIM4_CH1

PB10

I²C2 SCL

PB11

I²C2 SDA

PA11

USB FS DM

PA12

USB FS DP

DODATKOWE WYJŚCIE ZAŁĄCZAJĄCE GŁÓWNE ZASILANIE 4S 16.8V PAKIETU DO STEROWANIA

Mapa wymaga kontroli konfliktów pinów i alternatywnych funkcji w aktualnym pliku IOC przed zatwierdzeniem.
DODATKOWO, WYKORZYSTAŁBYM CZWARTY TRANZYSTOR Z Czterokanałowego modułu MOSFET z optoizolacją, na tranzystorach FM3050K, 
na wejściu sygnału sterującego pwm jest transoptor LTV-217, naturalnie rezystor ograniczający prąd
ale i nieszczęsna dioda sygnalizacyjna LED, ograniczeniem archcitektury jest wolne przełączanie, zakładam max 1kHz
oraz napięcie logiki 3.3v z STM32. 

2. Struktura firmware

Proponowany podział modułów:

Core/
├── robot/
│   ├── robot_outputs.c
│   ├── robot_drive.c
│   ├── robot_encoders.c
│   ├── robot_current.c
│   └── robot_safety.c
│
├── drivers/
│   ├── ina226.c
│   ├── l298n.c
│   └── mosfet_outputs.c
│
└── main.c

Odpowiedzialności:

robot_outputs: sterowanie szczotkami i vacuum.

robot_drive: niezależne sterowanie silnikami kół.

robot_encoders: sprzętowe zliczanie impulsów i obliczanie prędkości.

robot_current: pomiary INA226.

robot_safety: nadzór nad przeciążeniami, błędami i zatrzymaniem.

drivers: obsługa konkretnych układów i modułów.

Nie umieszczać całej logiki sterowania w main.c.