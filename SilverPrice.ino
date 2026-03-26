/*
 * Kurs Srebra - ESP32 + ILI9341
 * API: gold-api.com (cena w USD) + NBP (kurs USD/PLN)
 * Wyswietla cene srebra w USD i PLN za uncje
 */

#include <WiFi.h>
#include <HTTPClient.h>
#include <ArduinoJson.h>
#include <TFT_eSPI.h>
#include <SPI.h>
#include <time.h>

// ============ KONFIGURACJA ============
const char* WIFI_SSID     = "TwojaSiec";       // <-- zmien na swoja siec WiFi
const char* WIFI_PASSWORD = "TwojeHaslo";      // <-- zmien na swoje haslo WiFi
// ======================================

const char* SILVER_URL = "https://api.gold-api.com/price/XAG";
const char* NBP_URL    = "https://api.nbp.pl/api/exchangerates/rates/a/usd/?format=json";
const char* TAVEX_URL  = "https://tavex.pl/srebro/srebrny-wiedenski-filharmonik-1-oz/";

const unsigned long UPDATE_INTERVAL = 300000; // 5 minut
const unsigned long CLOCK_INTERVAL  = 1000;
unsigned long lastUpdate = 0;
unsigned long lastClockUpdate = 0;
int lastDisplayedMinute = -1;

TFT_eSPI tft = TFT_eSPI();

// --- Dane ---
struct MetalPrice {
  float price;
  float prevPrice;
  bool valid;
};

MetalPrice silver = {0, 0, false};
float silverPLN = 0;
float usdPln = 0;
float tavexPrice = 0;
char lastUpdateTime[20] = "---";

// --- Kolory ---
#define BG_COLOR      0x0000
#define TEXT_COLOR    0xFFFF
#define HEADER_COLOR  0x001F
#define LABEL_COLOR   0xAD55
#define LINE_COLOR    0x4208
#define SILVER_COLOR  0xC618  // srebrny
#define PLN_COLOR     0xFEA0  // zloty (kolor dla PLN)
#define TAVEX_COLOR   0xFD20  // pomaranczowy (tavex)
#define UP_COLOR      0x07E0  // zielony
#define DOWN_COLOR    0xF800  // czerwony

// ===================== SETUP =====================
void setup() {
  Serial.begin(115200);

  tft.init();
  tft.setRotation(0);
  tft.fillScreen(BG_COLOR);

  showStartScreen();
  connectWiFi();

  configTzTime("CET-1CEST,M3.5.0,M10.5.0/3", "pool.ntp.org", "time.nist.gov");
  struct tm timeinfo;
  int retry = 0;
  while (!getLocalTime(&timeinfo, 100) && retry < 20) { delay(500); retry++; }

  fetchPrices();
  drawScreen();
}

// ===================== LOOP =====================
void loop() {
  unsigned long now = millis();

  if (now - lastClockUpdate >= CLOCK_INTERVAL) {
    lastClockUpdate = now;
    updateClock();
  }

  if (now - lastUpdate >= UPDATE_INTERVAL || lastUpdate == 0) {
    lastUpdate = now;

    if (WiFi.status() != WL_CONNECTED) {
      connectWiFi();
    }

    if (fetchPrices()) {
      drawScreen();
    } else {
      showError("Blad pobierania danych!");
    }
  }

  delay(100);
}

// ============ RYSUJ EKRAN ============
void drawScreen() {
  tft.fillScreen(BG_COLOR);
  drawHeader("KURS SREBRA");

  // --- SREBRO USD ---
  tft.setTextColor(LABEL_COLOR);
  tft.setTextSize(2);
  tft.setCursor(10, 46);
  tft.print("SREBRO (USD/oz)");

  tft.setTextColor(SILVER_COLOR);
  tft.setTextSize(4);
  tft.setCursor(10, 72);
  char usdStr[12];
  dtostrf(silver.price, 6, 2, usdStr);
  tft.print("$");
  tft.print(usdStr);

  // zmiana procentowa
  if (silver.prevPrice > 0 && silver.price != silver.prevPrice) {
    float diff = silver.price - silver.prevPrice;
    float pct = (diff / silver.prevPrice) * 100.0;
    uint16_t changeColor = (diff > 0) ? UP_COLOR : DOWN_COLOR;
    tft.setTextColor(changeColor);
    tft.setTextSize(2);
    tft.setCursor(10, 108);
    char changeStr[10];
    dtostrf(pct, 4, 1, changeStr);
    tft.print((diff > 0) ? "+" : "");
    tft.print(changeStr);
    tft.print("%");
  }

  tft.drawLine(5, 130, 235, 130, LINE_COLOR);

  // --- SREBRO PLN ---
  tft.setTextColor(LABEL_COLOR);
  tft.setTextSize(2);
  tft.setCursor(10, 138);
  tft.print("SREBRO (PLN/oz)");

  tft.setTextColor(PLN_COLOR);
  tft.setTextSize(4);
  tft.setCursor(10, 164);
  char plnStr[12];
  dtostrf(silverPLN, 6, 2, plnStr);
  tft.print(plnStr);

  tft.setTextSize(2);
  tft.setCursor(160, 168);
  tft.print("zl");

  tft.drawLine(5, 200, 235, 200, LINE_COLOR);

  // --- FILHARMONIK TAVEX ---
  tft.setTextColor(LABEL_COLOR);
  tft.setTextSize(2);
  tft.setCursor(10, 208);
  tft.print("FILHARMONIK 1oz");

  tft.setTextColor(TAVEX_COLOR);
  tft.setTextSize(4);
  tft.setCursor(10, 234);
  if (tavexPrice > 0) {
    char tavStr[12];
    dtostrf(tavexPrice, 6, 2, tavStr);
    tft.print(tavStr);
    tft.setTextSize(2);
    tft.setCursor(160, 238);
    tft.print("zl");
  } else {
    tft.setTextSize(2);
    tft.print("brak danych");
  }

  tft.setTextColor(LABEL_COLOR);
  tft.setTextSize(1);
  tft.setCursor(170, 212);
  tft.print("tavex.pl");

  tft.drawLine(5, 268, 235, 268, LINE_COLOR);

  // --- Info ---
  tft.setTextColor(LABEL_COLOR);
  tft.setTextSize(1);
  tft.setCursor(10, 278);
  tft.print("USD/PLN: ");
  char rateStr[8];
  dtostrf(usdPln, 5, 4, rateStr);
  tft.print(rateStr);

  tft.setCursor(10, 293);
  tft.print("Akt: ");
  tft.print(lastUpdateTime);

  tft.setCursor(10, 308);
  tft.print("Cena za uncje (31.1g)");
}

// ============ NAGLOWEK Z GODZINA ============
void drawHeader(const char* title) {
  tft.fillRect(0, 0, 240, 36, HEADER_COLOR);
  tft.setTextColor(TEXT_COLOR);
  tft.setTextSize(2);
  tft.setCursor(10, 10);
  tft.print(title);

  struct tm timeinfo;
  if (getLocalTime(&timeinfo, 10)) {
    char timeStr[6];
    sprintf(timeStr, "%02d:%02d", timeinfo.tm_hour, timeinfo.tm_min);
    tft.setCursor(178, 10);
    tft.print(timeStr);
  }
}

// ============ AKTUALIZACJA ZEGARA ============
void updateClock() {
  struct tm timeinfo;
  if (!getLocalTime(&timeinfo, 10)) return;

  int currentMinute = timeinfo.tm_hour * 60 + timeinfo.tm_min;
  if (currentMinute == lastDisplayedMinute) return;
  lastDisplayedMinute = currentMinute;

  char timeStr[6];
  sprintf(timeStr, "%02d:%02d", timeinfo.tm_hour, timeinfo.tm_min);

  tft.fillRect(178, 6, 62, 24, HEADER_COLOR);
  tft.setTextColor(TEXT_COLOR);
  tft.setTextSize(2);
  tft.setCursor(178, 10);
  tft.print(timeStr);
}

// ============ POBIERANIE CEN ============
bool fetchPrices() {
  bool ok = false;

  float newSilver = fetchSinglePrice(SILVER_URL);
  if (newSilver > 0) {
    silver.prevPrice = silver.price;
    silver.price = newSilver;
    silver.valid = true;
    ok = true;
  }

  float newRate = fetchUsdPln();
  if (newRate > 0) {
    usdPln = newRate;
  }

  if (ok && usdPln > 0) {
    silverPLN = silver.price * usdPln;
  }

  float newTavex = fetchTavexPrice();
  if (newTavex > 0) {
    tavexPrice = newTavex;
  }

  if (ok) {
    struct tm timeinfo;
    if (getLocalTime(&timeinfo, 10)) {
      sprintf(lastUpdateTime, "%02d:%02d:%02d",
        timeinfo.tm_hour, timeinfo.tm_min, timeinfo.tm_sec);
    }
    Serial.printf("Srebro: $%.2f  PLN: %.2f  Tavex: %.2f  USD/PLN: %.4f\n",
      silver.price, silverPLN, tavexPrice, usdPln);
  }

  return ok;
}

// ============ CENA Z TAVEX (scraping) ============
float fetchTavexPrice() {
  if (WiFi.status() != WL_CONNECTED) return -1;

  HTTPClient http;
  http.begin(TAVEX_URL);
  http.addHeader("User-Agent", "ESP32");
  int httpCode = http.GET();

  if (httpCode != 200) {
    Serial.printf("Tavex HTTP error: %d\n", httpCode);
    http.end();
    return -1;
  }

  // szukamy "price": po ktorym jest liczba
  // uzywa stalego bufora zamiast String zeby nie fragmentowac pamieci
  WiFiClient* stream = http.getStreamPtr();
  const char* needle = "\"price\":";
  const int needleLen = 8;
  int matchPos = 0;
  float price = -1;

  while (stream->available()) {
    char c = stream->read();

    if (c == needle[matchPos]) {
      matchPos++;
      if (matchPos == needleLen) {
        // znaleziono "price": - czytamy wartosc
        char numBuf[16];
        int numLen = 0;
        while (stream->available() && numLen < 15) {
          char p = stream->read();
          if ((p >= '0' && p <= '9') || p == '.') {
            numBuf[numLen++] = p;
          } else if (numLen > 0) {
            break;
          } else {
            break; // nie liczba
          }
        }
        numBuf[numLen] = '\0';

        if (numLen > 0) {
          float val = atof(numBuf);
          if (val > 100 && val < 2000) {
            price = val;
            Serial.printf("Tavex Filharmonik: %.2f PLN\n", price);
            break;
          }
        }
        matchPos = 0;
      }
    } else {
      matchPos = 0;
    }
  }

  http.end();
  return price;
}

float fetchUsdPln() {
  if (WiFi.status() != WL_CONNECTED) return -1;

  HTTPClient http;
  http.begin(NBP_URL);
  int httpCode = http.GET();

  if (httpCode != 200) {
    Serial.printf("NBP HTTP error: %d\n", httpCode);
    http.end();
    return -1;
  }

  String payload = http.getString();
  http.end();

  JsonDocument doc;
  DeserializationError error = deserializeJson(doc, payload);
  if (error) {
    Serial.print("NBP JSON error: ");
    Serial.println(error.c_str());
    return -1;
  }

  return doc["rates"][0]["mid"].as<float>();
}

float fetchSinglePrice(const char* url) {
  if (WiFi.status() != WL_CONNECTED) return -1;

  HTTPClient http;
  http.begin(url);
  int httpCode = http.GET();

  if (httpCode != 200) {
    Serial.printf("HTTP error %d: %s\n", httpCode, url);
    http.end();
    return -1;
  }

  String payload = http.getString();
  http.end();

  JsonDocument doc;
  DeserializationError error = deserializeJson(doc, payload);
  if (error) {
    Serial.print("JSON error: ");
    Serial.println(error.c_str());
    return -1;
  }

  return doc["price"].as<float>();
}

// ============ WIFI ============
void connectWiFi() {
  tft.fillScreen(BG_COLOR);
  tft.setTextColor(TEXT_COLOR, BG_COLOR);
  tft.setTextSize(2);
  tft.setCursor(20, 100);
  tft.print("Laczenie z WiFi");

  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);

  int dots = 0;
  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    tft.print(".");
    dots++;
    if (dots > 20) {
      tft.fillScreen(BG_COLOR);
      tft.setCursor(20, 100);
      tft.print("Laczenie z WiFi");
      dots = 0;
    }
    Serial.print(".");
  }
  Serial.println("\nWiFi polaczone!");
}

// ============ EKRAN STARTOWY ============
void showStartScreen() {
  tft.setTextColor(SILVER_COLOR);
  tft.setTextSize(3);
  tft.setCursor(15, 80);
  tft.print("KURS");
  tft.setCursor(15, 115);
  tft.print("SREBRA");

  tft.setTextColor(TEXT_COLOR);
  tft.setTextSize(1);
  tft.setCursor(15, 160);
  tft.print("gold-api + NBP + tavex.pl");

  tft.setTextColor(LABEL_COLOR);
  tft.setCursor(15, 180);
  tft.print("Aktualizacja co 5 minut");

  delay(2000);
}

// ============ BLAD ============
void showError(const char* msg) {
  tft.fillRect(0, 300, 240, 20, TFT_RED);
  tft.setTextColor(TEXT_COLOR);
  tft.setTextSize(1);
  tft.setCursor(10, 304);
  tft.print(msg);
}
