# SilverPrice ESP32 + ILI9341

Monitor kursu srebra na ESP32 z ekranem TFT 2.4" ILI9341 (parallel 8-bit, tryb pionowy).

## Funkcje

- Cena spot srebra w USD (gold-api.com)
- Cena spot srebra w PLN (przeliczona kursem NBP)
- Cena monety Wiedenski Filharmonik 1oz z tavex.pl
- Zmiana procentowa ceny spot
- Zegar NTP (czas lokalny)
- Odswiezanie co 5 minut

## Zrodla danych

| Dane | API | Klucz API |
|------|-----|-----------|
| Cena srebra (USD) | [gold-api.com](https://gold-api.com) | nie wymagany |
| Kurs USD/PLN | [api.nbp.pl](https://api.nbp.pl) | nie wymagany |
| Filharmonik 1oz | [tavex.pl](https://tavex.pl) (scraping) | nie wymagany |

## Konfiguracja WiFi

W pliku `SilverPrice.ino` zmien:

```cpp
const char* WIFI_SSID     = "TwojaSiec";       // nazwa sieci WiFi
const char* WIFI_PASSWORD = "TwojeHaslo";      // haslo WiFi
```

## Wymagane biblioteki

- **TFT_eSPI** - sterownik ekranu (wymaga konfiguracji `User_Setup.h`)
- **ArduinoJson** (v7)

## Podlaczenie ekranu (parallel 8-bit)

| Ekran | ESP32 |
|-------|-------|
| VCC | 3.3V |
| GND | GND |
| LCD_RST | GPIO 32 |
| LCD_CS | GPIO 33 |
| LCD_RS | GPIO 15 |
| LCD_WR | GPIO 4 |
| LCD_RD | GPIO 2 |
| LCD_D0 | GPIO 22 lub GPIO 12 (*) |
| LCD_D1 | GPIO 13 |
| LCD_D2 | GPIO 26 |
| LCD_D3 | GPIO 25 |
| LCD_D4 | GPIO 17 |
| LCD_D5 | GPIO 16 |
| LCD_D6 | GPIO 27 |
| LCD_D7 | GPIO 14 |

(*) **GPIO 12 vs 22** - zalezy od wersji ESP32:
- ESP32-D0WD-V3 (rev3.1) - uzyj **GPIO 12**
- ESP32-D0WDQ6 (rev1.0) - uzyj **GPIO 22** (GPIO 12 blokuje boot)

## Kompilacja (Arduino CLI)

```bash
arduino-cli compile --fqbn esp32:esp32:esp32 SilverPrice
arduino-cli upload --fqbn esp32:esp32:esp32 --port COM3 SilverPrice
```
