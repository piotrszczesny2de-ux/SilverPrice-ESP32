/*
 * Kurs Srebra - ESP32 + ILI9341 (pionowy)
 * API: gold-api.com + NBP + tavex.pl (scraping)
 * 3 ekrany przelaczane co 10s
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
const unsigned long SCREEN_INTERVAL = 10000;  // 10 sekund
const unsigned long CLOCK_INTERVAL  = 1000;
unsigned long lastUpdate = 0;
unsigned long lastScreenChange = 0;
unsigned long lastClockUpdate = 0;
int lastDisplayedMinute = -1;

TFT_eSPI tft = TFT_eSPI();

// --- Ekrany ---
int currentScreen = 0;
const int NUM_SCREENS = 3;

// --- Dane ---
struct MetalPrice {
  float price;
  float prevPrice;
  bool valid;
};

MetalPrice silver = {0, 0, false};
float silverPLN = 0;
float usdPln = 0;
float tavexSellPrice = 0;  // cena sprzedazy (kupujesz)
float tavexBuyPrice = 0;   // cena skupu (sprzedajesz)
char lastUpdateTime[20] = "---";

// --- Kolory ---
#define BG_COLOR      0x0000
#define TEXT_COLOR    0xFFFF
#define HEADER_COLOR  0x001F
#define LABEL_COLOR   0xAD55
#define LINE_COLOR    0x4208
#define SILVER_COLOR  0xC618
#define PLN_COLOR     0xFEA0
#define TAVEX_COLOR   0xFD20
#define UP_COLOR      0x07E0
#define DOWN_COLOR    0xF800
#define DOT_ACTIVE    0xFD20
#define DOT_INACTIVE  0x4208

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
  lastScreenChange = millis();
}

// ===================== LOOP =====================
void loop() {
  unsigned long now = millis();

  if (now - lastClockUpdate >= CLOCK_INTERVAL) {
    lastClockUpdate = now;
    updateClock();
  }

  if (now - lastScreenChange >= SCREEN_INTERVAL) {
    lastScreenChange = now;
    currentScreen = (currentScreen + 1) % NUM_SCREENS;
    lastDisplayedMinute = -1;
    drawScreen();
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

// ============ RYSUJ AKTUALNY EKRAN ============
void drawScreen() {
  tft.fillScreen(BG_COLOR);

  switch (currentScreen) {
    case 0: displaySpot();    break;
    case 1: displayTavex();   break;
    case 2: displaySummary(); break;
  }

  drawPageDots();
}

// ============ KROPKI STRON ============
void drawPageDots() {
  int dotY = 310;
  int startX = 120 - (NUM_SCREENS * 10);

  for (int i = 0; i < NUM_SCREENS; i++) {
    uint16_t color = (i == currentScreen) ? DOT_ACTIVE : DOT_INACTIVE;
    tft.fillCircle(startX + i * 20, dotY, 4, color);
  }
}

// =========================================================
//  EKRAN 1: KURS SPOT
// =========================================================
void displaySpot() {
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

  if (silver.prevPrice > 0 && silver.price != silver.prevPrice) {
    float diff = silver.price - silver.prevPrice;
    float pct = (diff / silver.prevPrice) * 100.0;
    tft.setTextColor((diff > 0) ? UP_COLOR : DOWN_COLOR);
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

  // --- FILHARMONIK cena sprzedazy ---
  tft.setTextColor(LABEL_COLOR);
  tft.setTextSize(2);
  tft.setCursor(10, 208);
  tft.print("FILHARMONIK 1oz");

  tft.setTextColor(TAVEX_COLOR);
  tft.setTextSize(4);
  tft.setCursor(10, 234);
  if (tavexSellPrice > 0) {
    char tavStr[12];
    dtostrf(tavexSellPrice, 6, 2, tavStr);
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

  tft.drawLine(5, 270, 235, 270, LINE_COLOR);

  tft.setTextColor(LABEL_COLOR);
  tft.setTextSize(1);
  tft.setCursor(10, 280);
  tft.print("Akt: ");
  tft.print(lastUpdateTime);
}

// =========================================================
//  EKRAN 2: FILHARMONIK - SKUP / SPRZEDAZ / SPREAD
// =========================================================
void displayTavex() {
  drawHeader("FILHARMONIK");

  tft.setTextColor(LABEL_COLOR);
  tft.setTextSize(1);
  tft.setCursor(10, 42);
  tft.print("Wiedenski Filharmonik 1oz - tavex.pl");

  // --- SPRZEDAZ (kupujesz) ---
  tft.setTextColor(LABEL_COLOR);
  tft.setTextSize(2);
  tft.setCursor(10, 60);
  tft.print("SPRZEDAZ");
  tft.setTextSize(1);
  tft.setCursor(115, 64);
  tft.print("(kupujesz)");

  tft.setTextColor(DOWN_COLOR);
  tft.setTextSize(4);
  tft.setCursor(10, 84);
  if (tavexSellPrice > 0) {
    char sellStr[12];
    dtostrf(tavexSellPrice, 6, 2, sellStr);
    tft.print(sellStr);
    tft.setTextSize(2);
    tft.setCursor(160, 88);
    tft.print("zl");
  } else {
    tft.setTextSize(2);
    tft.print("---");
  }

  tft.drawLine(5, 120, 235, 120, LINE_COLOR);

  // --- SKUP (sprzedajesz) ---
  tft.setTextColor(LABEL_COLOR);
  tft.setTextSize(2);
  tft.setCursor(10, 128);
  tft.print("SKUP");
  tft.setTextSize(1);
  tft.setCursor(65, 132);
  tft.print("(sprzedajesz)");

  tft.setTextColor(UP_COLOR);
  tft.setTextSize(4);
  tft.setCursor(10, 152);
  if (tavexBuyPrice > 0) {
    char buyStr[12];
    dtostrf(tavexBuyPrice, 6, 2, buyStr);
    tft.print(buyStr);
    tft.setTextSize(2);
    tft.setCursor(160, 156);
    tft.print("zl");
  } else {
    tft.setTextSize(2);
    tft.print("---");
  }

  tft.drawLine(5, 188, 235, 188, LINE_COLOR);

  // --- SPREAD ---
  tft.setTextColor(LABEL_COLOR);
  tft.setTextSize(2);
  tft.setCursor(10, 196);
  tft.print("SPREAD");

  if (tavexSellPrice > 0 && tavexBuyPrice > 0) {
    float spread = tavexSellPrice - tavexBuyPrice;
    float spreadPct = (spread / tavexSellPrice) * 100.0;

    tft.setTextColor(TEXT_COLOR);
    tft.setTextSize(3);
    tft.setCursor(10, 220);
    char spreadStr[12];
    dtostrf(spread, 5, 2, spreadStr);
    tft.print(spreadStr);
    tft.setTextSize(2);
    tft.print(" zl");

    tft.setTextColor(TAVEX_COLOR);
    tft.setTextSize(2);
    tft.setCursor(10, 248);
    char pctStr[10];
    dtostrf(spreadPct, 4, 1, pctStr);
    tft.print(pctStr);
    tft.print("% marzy");
  }

  tft.drawLine(5, 270, 235, 270, LINE_COLOR);

  // --- PREMIA NAD SPOT ---
  if (tavexSellPrice > 0 && silverPLN > 0) {
    float premium = ((tavexSellPrice / silverPLN) - 1.0) * 100.0;
    tft.setTextColor(LABEL_COLOR);
    tft.setTextSize(1);
    tft.setCursor(10, 278);
    tft.print("Premia nad spot: ");
    char premStr[10];
    dtostrf(premium, 4, 1, premStr);
    tft.setTextColor(TAVEX_COLOR);
    tft.print(premStr);
    tft.print("%");
  }

  tft.setTextColor(LABEL_COLOR);
  tft.setTextSize(1);
  tft.setCursor(10, 293);
  tft.print("Akt: ");
  tft.print(lastUpdateTime);
}

// =========================================================
//  EKRAN 3: PODSUMOWANIE
// =========================================================
void displaySummary() {
  drawHeader("PODSUMOWANIE");

  int y = 50;
  int spacing = 36;

  // Spot USD
  drawInfoRow(10, y, "Spot USD", LABEL_COLOR);
  y += 18;
  tft.setTextColor(SILVER_COLOR);
  tft.setTextSize(3);
  tft.setCursor(10, y);
  char usdStr[12];
  dtostrf(silver.price, 6, 2, usdStr);
  tft.print("$");
  tft.print(usdStr);
  y += 32;

  tft.drawLine(5, y, 235, y, LINE_COLOR);
  y += 8;

  // Spot PLN
  drawInfoRow(10, y, "Spot PLN", LABEL_COLOR);
  y += 18;
  tft.setTextColor(PLN_COLOR);
  tft.setTextSize(3);
  tft.setCursor(10, y);
  char plnStr[12];
  dtostrf(silverPLN, 6, 2, plnStr);
  tft.print(plnStr);
  tft.print(" zl");
  y += 32;

  tft.drawLine(5, y, 235, y, LINE_COLOR);
  y += 8;

  // Kurs USD/PLN
  drawInfoRow(10, y, "Kurs USD/PLN (NBP)", LABEL_COLOR);
  y += 18;
  tft.setTextColor(TEXT_COLOR);
  tft.setTextSize(3);
  tft.setCursor(10, y);
  char rateStr[10];
  dtostrf(usdPln, 6, 4, rateStr);
  tft.print(rateStr);
  y += 32;

  tft.drawLine(5, y, 235, y, LINE_COLOR);
  y += 8;

  // Filharmonik
  drawInfoRow(10, y, "Filharmonik (tavex)", LABEL_COLOR);
  y += 18;
  tft.setTextColor(TAVEX_COLOR);
  tft.setTextSize(2);
  tft.setCursor(10, y);
  if (tavexSellPrice > 0) {
    tft.print("Kup: ");
    char sellStr[10];
    dtostrf(tavexSellPrice, 5, 2, sellStr);
    tft.print(sellStr);
    tft.print(" zl");
  }
  y += 20;
  tft.setCursor(10, y);
  tft.setTextColor(UP_COLOR);
  if (tavexBuyPrice > 0) {
    tft.print("Sprzedaj: ");
    char buyStr[10];
    dtostrf(tavexBuyPrice, 5, 2, buyStr);
    tft.print(buyStr);
    tft.print(" zl");
  }

  // Akt
  tft.setTextColor(LABEL_COLOR);
  tft.setTextSize(1);
  tft.setCursor(10, 293);
  tft.print("Akt: ");
  tft.print(lastUpdateTime);
}

void drawInfoRow(int x, int y, const char* label, uint16_t color) {
  tft.setTextColor(color);
  tft.setTextSize(2);
  tft.setCursor(x, y);
  tft.print(label);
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

  fetchTavexPrices();

  if (ok) {
    struct tm timeinfo;
    if (getLocalTime(&timeinfo, 10)) {
      sprintf(lastUpdateTime, "%02d:%02d:%02d",
        timeinfo.tm_hour, timeinfo.tm_min, timeinfo.tm_sec);
    }
    Serial.printf("Spot: $%.2f  PLN: %.2f  Tavex sell: %.2f  buy: %.2f  USD/PLN: %.4f\n",
      silver.price, silverPLN, tavexSellPrice, tavexBuyPrice, usdPln);
  }

  return ok;
}

// ============ CENY Z TAVEX (scraping - sprzedaz + skup) ============
void fetchTavexPrices() {
  if (WiFi.status() != WL_CONNECTED) return;

  HTTPClient http;
  http.begin(TAVEX_URL);
  http.addHeader("User-Agent", "ESP32");
  int httpCode = http.GET();

  if (httpCode != 200) {
    Serial.printf("Tavex HTTP error: %d\n", httpCode);
    http.end();
    return;
  }

  WiFiClient* stream = http.getStreamPtr();
  const char* needle = "\"price\":";
  const int needleLen = 8;
  int matchPos = 0;
  int priceCount = 0;

  while (stream->available() && priceCount < 2) {
    char c = stream->read();

    if (c == needle[matchPos]) {
      matchPos++;
      if (matchPos == needleLen) {
        char numBuf[16];
        int numLen = 0;
        while (stream->available() && numLen < 15) {
          char p = stream->read();
          if ((p >= '0' && p <= '9') || p == '.') {
            numBuf[numLen++] = p;
          } else if (numLen > 0) {
            break;
          } else {
            break;
          }
        }
        numBuf[numLen] = '\0';

        if (numLen > 0) {
          float val = atof(numBuf);
          if (val > 100 && val < 2000) {
            if (priceCount == 0) {
              tavexSellPrice = val;
              Serial.printf("Tavex sprzedaz: %.2f PLN\n", val);
            } else {
              tavexBuyPrice = val;
              Serial.printf("Tavex skup: %.2f PLN\n", val);
            }
            priceCount++;
          }
        }
        matchPos = 0;
      }
    } else {
      matchPos = 0;
    }
  }

  http.end();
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
  if (error) return -1;

  return doc["rates"][0]["mid"].as<float>();
}

float fetchSinglePrice(const char* url) {
  if (WiFi.status() != WL_CONNECTED) return -1;

  HTTPClient http;
  http.begin(url);
  int httpCode = http.GET();

  if (httpCode != 200) {
    http.end();
    return -1;
  }

  String payload = http.getString();
  http.end();

  JsonDocument doc;
  DeserializationError error = deserializeJson(doc, payload);
  if (error) return -1;

  return doc["price"].as<float>();
}

// ============ WIFI ============
void connectWiFi() {
  tft.fillScreen(BG_COLOR);
  tft.setTextColor(TEXT_COLOR, BG_COLOR);
  tft.setTextSize(2);
  tft.setCursor(20, 140);
  tft.print("Laczenie z WiFi");

  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);

  int dots = 0;
  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    tft.print(".");
    dots++;
    if (dots > 12) {
      tft.fillScreen(BG_COLOR);
      tft.setCursor(20, 140);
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
  tft.print("3 ekrany co 10 sekund");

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
