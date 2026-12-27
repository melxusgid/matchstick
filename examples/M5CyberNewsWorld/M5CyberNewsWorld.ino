/*
 * =====================================================
 *  M5CYBER NEWS WORLD v1.0
 *  Multi-feed International RSS Reader + NTP Clock
 *  Target: Waveshare ESP32-C6-LCD-1.47, through Matchstick
 *
 *  Boot directly to clock. Tap to open menu.
 *  Menu: feed sources, CLOCK mode, SET TZ, WIFI SETUP, POWER OFF.
 *
 *  World edition: BBC, The Guardian, NPR, Sky News.
 *
 *  Original for M5StickC Plus2 by LeandroSummo:
 *  https://github.com/LeandroSummo/M5CyberNews-World
 * =====================================================
 */

#include <M5StickCPlus2.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>
#include <WiFiManager.h>
#include <Preferences.h>
#include <time.h>
#include <vector>
#include "FeedTitles.h"

// Secure connections need more than the usual 8 KB.
SET_LOOP_TASK_STACK_SIZE(12 * 1024);

// =====================================================
//  DISPLAY & CANVAS
// =====================================================

M5Canvas canvas(&StickCP2.Display);

// =====================================================
//  CONFIG - Display & Timing
// =====================================================

#define MAX_NEWS          15
#define CHARS_PER_LINE    22
#define VISIBLE_LINES     4

#define REFRESH_INTERVAL  300000UL
#define FETCH_TIMEOUT     20000UL
#define DIM_TIMEOUT       12000UL
#define CLOCK_RETURN_MS   30000UL
#define BRIGHTNESS_FULL   200
#define BRIGHTNESS_DIM    40
#define MENU_HOLD_MS      2000UL

// =====================================================
//  CONFIG - Timezone
// =====================================================

#define NTP_SERVER1       "pool.ntp.org"
#define NTP_SERVER2       "time.nist.gov"

// =====================================================
//  FEED SOURCES
// =====================================================

struct FeedSource {
    const char* name;
    const char* url;
    uint16_t    color;
};

const FeedSource FEEDS[] = {
    { "BBC NEWS",   "https://feeds.bbci.co.uk/news/world/rss.xml",              0xF800 },
    { "GUARDIAN",   "https://www.theguardian.com/world/rss",                    0x001F },
    { "NPR",        "https://feeds.npr.org/1001/rss.xml",                       0x07FF },
    { "SKY NEWS",   "https://feeds.skynews.com/feeds/rss/world.xml",            0x07E0 },
};

const int FEED_COUNT      = sizeof(FEEDS) / sizeof(FEEDS[0]);
const int CLOCK_IDX       = FEED_COUNT;
const int SET_TZ_IDX      = FEED_COUNT + 1;
const int WIFI_IDX        = FEED_COUNT + 2;
const int FLIP_IDX        = FEED_COUNT + 3;
const int POWER_OFF_IDX   = FEED_COUNT + 4;
const int MENU_ITEMS      = FEED_COUNT + 5;

// =====================================================
//  APP STATE
// =====================================================

enum AppMode { MODE_CLOCK, MODE_NEWS, MODE_MENU, MODE_LOADING };

AppMode appMode        = MODE_CLOCK;
int     currentFeed    = 0;
int     menuCursor     = 0;
bool    ignoreBtnA     = false;

String  newsTitles[MAX_NEWS];
int     loadedFeed     = -1;        // the feed newsTitles came from
String  newsError;                  // shown when the current feed has no titles
std::vector<String> wrappedLines;

int     totalNews      = 0;
int     currentNews    = 0;
int     currentLineOffset = 0;

bool    displayDimmed   = false;
bool    wifiError       = false;
bool    ntpSynced       = false;

String  geoLocation     = "World";  // city, country detected by ipapi.co

// =====================================================
//  PERSISTENT STORAGE
// =====================================================

Preferences prefs;
bool    tzManual        = false;    // true if timezone was set by hand

unsigned long lastRefresh        = 0;
unsigned long lastInteraction    = 0;
unsigned long enteredNewsMode    = 0;

// Reported by the "status" serial command
int           lastHttp = 0;
unsigned long fetchMs  = 0;

void pollSerial();

// What the button does now, kept so that serial commands can do the same
StickAction onTap, onDouble, onHold;

void setButton(StickAction tap, StickAction doubleTap, StickAction hold, const char* hint) {
    onTap    = tap;
    onDouble = doubleTap;
    onHold   = hold;
    StickCP2.oneButton(tap, doubleTap, hold, hint);
}

// Titles that belong to the feed on screen
int shownNews() {
    return loadedFeed == currentFeed ? totalNews : 0;
}

// =====================================================
//  UTILITY - Text Processing
// =====================================================

String cleanText(const String& text) {
    char clean[128];
    cleanTitle(text.c_str(), clean, sizeof(clean));
    return clean;
}

// =====================================================
//  UTILITY - Word Wrap
// =====================================================

void wrapText() {
    wrappedLines.clear();
    if (shownNews() == 0) {
        wrappedLines.push_back(newsError);
        currentLineOffset = 0;
        return;
    }
    String text = newsTitles[currentNews];
    String word = "";
    String line = "";
    text += ' ';
    for (int i = 0; i < (int)text.length(); i++) {
        char c = text[i];
        if (c == ' ') {
            if (word.length() == 0) continue;
            if (line.length() == 0) {
                line = word;
            } else if (line.length() + 1 + word.length() <= CHARS_PER_LINE) {
                line += ' ';
                line += word;
            } else {
                wrappedLines.push_back(line);
                line = word;
            }
            word = "";
        } else {
            if (word.length() >= CHARS_PER_LINE) {
                if (line.length() > 0) wrappedLines.push_back(line);
                wrappedLines.push_back(word);
                word = "";
                line = "";
            }
            word += c;
        }
    }
    if (line.length() > 0) wrappedLines.push_back(line);
    currentLineOffset = 0;
}

// =====================================================
//  APP STATE - Timezone display
// =====================================================

String  tzDisplay       = "UTC";        // Display string like "UTC+2"
int     tzOffsetMin     = 0;            // Numeric offset in minutes

void setTzOffset(int minutes) {
    tzOffsetMin = minutes;
    char text[16];
    int n = sprintf(text, "UTC%c%d", minutes < 0 ? '-' : '+', abs(minutes) / 60);
    if (minutes % 60) sprintf(text + n, ":%02d", abs(minutes) % 60);
    tzDisplay = text;
}

void applyTimezone() {
    configTime(tzOffsetMin * 60, 0, NTP_SERVER1, NTP_SERVER2);
}

// =====================================================
//  PERSISTENT STORAGE - Load & Save Settings
// =====================================================

void loadSettings() {
    prefs.begin("m5cyber", true);  // read-only mode
    tzManual      = prefs.getBool("tzmanual", false);
    setTzOffset(prefs.getInt("tzminutes", 0));
    geoLocation   = prefs.getString("geoloc", "World");
    currentFeed   = prefs.getInt("feed", 0);
    StickCP2.setFlipped(prefs.getBool("flipped", false));
    prefs.end();
    
    // Clamp feed index in case of corruption
    if (currentFeed < 0 || currentFeed >= FEED_COUNT) currentFeed = 0;
}

void saveSettings() {
    prefs.begin("m5cyber", false);  // read-write mode
    prefs.putBool("tzmanual", tzManual);
    prefs.putInt("tzminutes", tzOffsetMin);
    prefs.putString("geoloc", geoLocation);
    prefs.putInt("feed", currentFeed);
    prefs.putBool("flipped", StickCP2.flipped());
    prefs.end();
}

// =====================================================
//  NETWORK - Geo Locate (get country, city, UTC offset)
// =====================================================

bool openUrl(HTTPClient& http, WiFiClientSecure& client, const char* url) {
    client.useBuiltinCACertBundle();
    client.setHandshakeTimeout(10);
    http.setConnectTimeout(10000);
    http.setTimeout(10000);
    http.setReuse(false);
    return http.begin(client, url);
}

// Reads "key": "text" out of a flat JSON reply
String jsonText(const String& json, const char* key) {
    String name = String("\"") + key + "\":";
    int start = json.indexOf(name);
    if (start < 0) return "";
    start += name.length();
    while (json[start] == ' ') start++;
    if (json[start] != '"') return "";
    int end = json.indexOf('"', start + 1);
    return end < 0 ? String() : json.substring(start + 1, end);
}

// Asks ipapi.co, which goes by the internet address the request comes from.
void geoLocate() {
    WiFiClientSecure client;
    HTTPClient http;
    if (openUrl(http, client, "https://ipapi.co/json/") && http.GET() == HTTP_CODE_OK) {
        String payload = http.getString();
        String offset  = jsonText(payload, "utc_offset");  // such as "+0530"
        offset.replace(":", "");
        if (offset.length() == 5 && (offset[0] == '+' || offset[0] == '-')) {
            int hhmm    = offset.substring(1).toInt();
            int minutes = hhmm / 100 * 60 + hhmm % 100;
            setTzOffset(offset[0] == '-' ? -minutes : minutes);

            String city    = cleanText(jsonText(payload, "city"));
            String country = cleanText(jsonText(payload, "country_name"));
            geoLocation = city.length() && country.length() ? city + ", " + country : city + country;

            applyTimezone();
            saveSettings();
            return;
        }
    }

    // Keep what an earlier start found, or invite user to set timezone manually
    if (geoLocation == "World") geoLocation = "SET TZ";
}

// =====================================================
//  RENDER - Splash screen (pixel-art "NEWS!")
// =====================================================

// 5x7 pixel bitmaps for each letter
// Each uint8 is a row, bits 4..0 are columns left to right
const uint8_t G_N[7] = { 0x11, 0x19, 0x15, 0x13, 0x11, 0x11, 0x11 };
const uint8_t G_E[7] = { 0x1F, 0x10, 0x10, 0x1E, 0x10, 0x10, 0x1F };
const uint8_t G_W[7] = { 0x11, 0x11, 0x11, 0x15, 0x15, 0x0A, 0x0A };
const uint8_t G_S[7] = { 0x0F, 0x10, 0x10, 0x0E, 0x01, 0x01, 0x1E };
const uint8_t G_EXCL[7] = { 0x1, 0x1, 0x1, 0x1, 0x1, 0x0, 0x1 }; // 2 cols wide

void drawGlyph(int x, int y, const uint8_t* glyph, int cols,
               uint16_t color, int px) {
    for (int row = 0; row < 7; row++) {
        for (int col = 0; col < cols; col++) {
            if (glyph[row] & (1 << (cols - 1 - col))) {
                canvas.fillRect(x + col * px, y + row * px, px - 1, px - 1, color);
            }
        }
    }
}

void renderSplash() {
    canvas.fillSprite(BLACK);

    // Double border
    canvas.drawRect(0, 0, 240, 135, 0x07E0);
    canvas.drawRect(2, 2, 236, 131, 0x03E0);

    // Scanlines effect
    for (int y = 0; y < 135; y += 4) {
        canvas.drawFastHLine(3, y, 234, 0x0180);
    }

    // Pixel-art "NEWS!" centered
    const int PX  = 5;    // pixel block size
    const int GAP = 4;    // gap between letters
    // N=5, E=5, W=5, S=5, !=2 cols  →  widths*PX + gaps
    const int totalW = (5 + 5 + 5 + 5 + 2) * PX + 4 * GAP;
    int x = (240 - totalW) / 2;
    const int y = 16;
    const uint16_t COL = 0x07E0;  // green

    drawGlyph(x,                       y, G_N,    5, COL, PX); x += 5 * PX + GAP;
    drawGlyph(x,                       y, G_E,    5, COL, PX); x += 5 * PX + GAP;
    drawGlyph(x,                       y, G_W,    5, COL, PX); x += 5 * PX + GAP;
    drawGlyph(x,                       y, G_S,    5, COL, PX); x += 5 * PX + GAP;
    drawGlyph(x,                       y, G_EXCL, 2, COL, PX);

    // Subtitle
    canvas.setTextFont(2);
    canvas.setTextColor(0xC618);
    canvas.setCursor(44, 95);
    canvas.print("World News Edition");

    // WiFi hint
    canvas.setTextFont(1);
    canvas.setTextColor(0x4208);
    canvas.setCursor(38, 116);
    canvas.print("connecting to WiFi...");

    canvas.pushSprite(0, 0);
}

// =====================================================
//  RENDER - Clock (idle screen)
// =====================================================

void renderClock() {
    canvas.fillSprite(BLACK);

    // Header: location + UTC offset
    canvas.fillRect(0, 0, 240, 18, 0x07E0);
    canvas.setTextFont(1);
    canvas.setTextColor(BLACK);
    canvas.setCursor(6, 4);
    
    String locDisplay = geoLocation;
    if (locDisplay.length() > 12) {
        locDisplay = locDisplay.substring(0, 12);
    }
    canvas.print(locDisplay.c_str());
    
    // Timezone in center of header
    int tzW = canvas.textWidth(tzDisplay.c_str());
    canvas.setCursor((240 - tzW) / 2, 4);
    canvas.print(tzDisplay.c_str());

    // Get time
    time_t now = time(nullptr);
    struct tm* timeinfo = localtime(&now);
    char timeStr[16];
    char dateStr[32];
    strftime(timeStr, sizeof(timeStr), "%H:%M:%S", timeinfo);
    strftime(dateStr, sizeof(dateStr), "%a, %d %b %Y", timeinfo);

    // Big time at y=35
    canvas.setTextFont(7);
    canvas.setTextColor(0x07E0);
    int timeW = canvas.textWidth(timeStr);
    canvas.setCursor((240 - timeW) / 2, 35);
    canvas.print(timeStr);

    // Date at y=88
    canvas.setTextFont(2);
    canvas.setTextColor(0xC618);
    int dateW = canvas.textWidth(dateStr);
    canvas.setCursor((240 - dateW) / 2, 88);
    canvas.print(dateStr);

    canvas.pushSprite(0, 0);
}

// =====================================================
//  RENDER - Loading
// =====================================================

void renderLoading() {
    canvas.fillSprite(BLACK);
    uint16_t fc = FEEDS[currentFeed].color;
    canvas.fillRect(0, 0, 240, 18, fc);
    canvas.setTextColor(BLACK);
    canvas.setTextFont(1);
    canvas.setCursor(6, 5);
    canvas.print(FEEDS[currentFeed].name);
    canvas.setTextColor(WHITE);
    canvas.setTextFont(2);
    canvas.setCursor(54, 50);
    canvas.print("LOADING...");
    canvas.fillCircle(102, 88, 5, fc);
    canvas.drawCircle(120, 88, 5, fc);
    canvas.drawCircle(138, 88, 5, fc);
    canvas.pushSprite(0, 0);
}

// =====================================================
//  SET TIMEZONE - Structured, clear menu
// =====================================================

void setTimezoneMenu() {
    setButton(StickAction::A, StickAction::B, StickAction::HoldB,
              "Tap: +1   Double: -1   Hold: save");

    while (true) {
        StickCP2.update();
        pollSerial();
        
        canvas.fillSprite(BLACK);
        
        // ── Header ──────────────────────────────────
        canvas.fillRect(0, 0, 240, 18, 0xFD20);
        canvas.setTextColor(BLACK);
        canvas.setTextFont(1);
        canvas.setCursor(70, 5);
        canvas.print("SET TIMEZONE");
        
        // ── UTC value box (centered, boxed) ─────────
        // Box with border
        canvas.drawRoundRect(40, 24, 160, 42, 6, 0xFD20);
        canvas.drawRoundRect(41, 25, 158, 40, 6, 0xFD20);
        
        canvas.setTextFont(4);
        canvas.setTextColor(WHITE);
        int tzW = canvas.textWidth(tzDisplay.c_str());
        canvas.setCursor((240 - tzW) / 2, 34);
        canvas.print(tzDisplay.c_str());
        
        // ── Note ────────────────────────────────────
        canvas.setTextFont(2);
        canvas.setTextColor(0xC618);
        canvas.setCursor(24, 84);
        canvas.print("Set by hand, it does not");
        canvas.setCursor(24, 102);
        canvas.print("follow daylight saving.");

        canvas.pushSprite(0, 0);
        
        // ── Controls ────────────────────────────────
        if (StickCP2.BtnA.wasReleased()) {
            setTzOffset(tzOffsetMin + 60 > 14 * 60 ? tzOffsetMin + 60 - 27 * 60 : tzOffsetMin + 60);
        }

        if (StickCP2.BtnB.wasReleased()) {
            setTzOffset(tzOffsetMin - 60 < -12 * 60 ? tzOffsetMin - 60 + 27 * 60 : tzOffsetMin - 60);
        }

        if (StickCP2.BtnB.pressedFor(1500)) {
            geoLocation = tzDisplay;  // header no longer shows "SET TZ"
            applyTimezone();

            // Save to persistent storage
            tzManual = true;
            saveSettings();

            delay(500);
            StickCP2.update();  // use up the release, or the menu would see it
            return;
        }
        
        delay(20);
    }
}

// =====================================================
//  RENDER - Menu
// =====================================================

void renderMenu() {
    canvas.fillSprite(BLACK);
    canvas.fillRect(0, 0, 240, 18, 0x630C);
    canvas.setTextColor(WHITE);
    canvas.setTextFont(1);
    canvas.setCursor(6, 5);
    canvas.print("SELECT SOURCE");

    const int ROW_H    = 16;
    const int START_Y  = 20;
    const int VIS_ROWS = 7;

    int scrollOff = 0;
    if (menuCursor >= VIS_ROWS) scrollOff = menuCursor - VIS_ROWS + 1;

    for (int i = 0; i < VIS_ROWS && (i + scrollOff) < MENU_ITEMS; i++) {
        int idx = i + scrollOff;
        int y   = START_Y + i * ROW_H;
        bool sel = (idx == menuCursor);

        if (idx == CLOCK_IDX) {
            if (sel) {
                canvas.fillRect(0, y, 230, ROW_H - 1, 0x07E0);
                canvas.setTextColor(BLACK);
            } else {
                canvas.setTextColor(0x07E0);
            }
            canvas.setTextFont(2);
            canvas.setCursor(8, y + 1);
            canvas.print("CLOCK");

        } else if (idx == SET_TZ_IDX) {
            if (sel) {
                canvas.fillRect(0, y, 230, ROW_H - 1, 0xFD20);
                canvas.setTextColor(BLACK);
            } else {
                canvas.setTextColor(0xFD20);
            }
            canvas.setTextFont(2);
            canvas.setCursor(8, y + 1);
            canvas.print("SET TZ");

        } else if (idx == WIFI_IDX) {
            if (sel) {
                canvas.fillRect(0, y, 230, ROW_H - 1, 0x07FF);
                canvas.setTextColor(BLACK);
            } else {
                canvas.setTextColor(0x07FF);
            }
            canvas.setTextFont(2);
            canvas.setCursor(8, y + 1);
            canvas.print("WIFI SETUP");

        } else if (idx == FLIP_IDX) {
            if (sel) {
                canvas.fillRect(0, y, 230, ROW_H - 1, 0xF81F);
                canvas.setTextColor(BLACK);
            } else {
                canvas.setTextColor(0xF81F);
            }
            canvas.setTextFont(2);
            canvas.setCursor(8, y + 1);
            canvas.print("FLIP SCREEN");

        } else if (idx == POWER_OFF_IDX) {
            if (sel) {
                canvas.fillRect(0, y, 230, ROW_H - 1, RED);
                canvas.setTextColor(BLACK);
            } else {
                canvas.setTextColor(RED);
            }
            canvas.setTextFont(2);
            canvas.setCursor(8, y + 1);
            canvas.print("POWER OFF");

        } else {
            if (sel) {
                canvas.fillRect(0, y, 230, ROW_H - 1, FEEDS[idx].color);
                canvas.setTextColor(BLACK);
            } else {
                canvas.setTextColor(0xC618);
            }
            canvas.setTextFont(2);
            canvas.setCursor(8, y + 1);
            canvas.print(FEEDS[idx].name);

            if (idx == currentFeed) {
                canvas.setTextFont(1);
                canvas.setTextColor(sel ? (uint16_t)BLACK : FEEDS[idx].color);
                canvas.setCursor(183, y + 4);
                canvas.print("[ON]");
            }
        }
    }

    if (MENU_ITEMS > VIS_ROWS) {
        int trackH = VIS_ROWS * ROW_H;
        int thumbH = max(4, trackH * VIS_ROWS / MENU_ITEMS);
        int thumbY = START_Y + (menuCursor * (trackH - thumbH)) / max(1, MENU_ITEMS - 1);
        canvas.fillRect(234, START_Y, 4, trackH, 0x2104);
        canvas.fillRect(234, thumbY, 4, thumbH, 0xC618);
    }

    canvas.pushSprite(0, 0);
}

// =====================================================
//  RENDER - News
// =====================================================

void renderNews() {
    canvas.fillSprite(BLACK);

    uint16_t hdrColor = wifiError ? (uint16_t)RED : FEEDS[currentFeed].color;
    canvas.fillRect(0, 0, 240, 18, hdrColor);
    canvas.setTextColor(BLACK);
    canvas.setTextFont(1);
    char hdr[36];
    if (shownNews()) sprintf(hdr, "%s  %d/%d", FEEDS[currentFeed].name, currentNews + 1, totalNews);
    else             sprintf(hdr, "%s", FEEDS[currentFeed].name);
    canvas.setCursor(6, 5);
    canvas.print(hdr);

    canvas.drawRect(0, 20, 240, 96, 0x4208);

    canvas.setTextColor(WHITE);
    canvas.setTextFont(2);
    int y = 28;
    for (int i = currentLineOffset;
         i < min(currentLineOffset + VISIBLE_LINES, (int)wrappedLines.size());
         i++) {
        canvas.setCursor(8, y);
        canvas.print(wrappedLines[i]);
        y += 18;
    }

    if ((int)wrappedLines.size() > VISIBLE_LINES) {
        int total  = (int)wrappedLines.size();
        int trackH = 80;
        int thumbH = max(6, trackH * VISIBLE_LINES / total);
        int maxOff = total - VISIBLE_LINES;
        int thumbY = 22 + (currentLineOffset * (trackH - thumbH)) / max(1, maxOff);
        canvas.fillRect(234, 22, 4, trackH, 0x2104);
        canvas.fillRect(234, thumbY, 4, thumbH, FEEDS[currentFeed].color);
    }

    canvas.pushSprite(0, 0);
}

// =====================================================
//  RENDER - Bye Bye
// =====================================================

void renderByeBye() {
    canvas.fillSprite(BLACK);
    canvas.drawRect(0, 0, 240, 135, RED);
    canvas.drawRect(2, 2, 236, 131, 0x8000);
    canvas.setTextFont(4);
    canvas.setTextColor(RED);
    canvas.setCursor(44, 26);
    canvas.print("BYE BYE!");
    canvas.drawFastHLine(20, 70, 200, 0x8000);
    canvas.setTextFont(2);
    canvas.setTextColor(DARKGREY);
    canvas.setCursor(44, 80);
    canvas.print("powering off...");
    canvas.setTextFont(1);
    canvas.setTextColor(0x4208);
    canvas.setCursor(54, 112);
    canvas.print("press RESET to turn on");
    canvas.pushSprite(0, 0);
}

// =====================================================
//  RENDER - Master Dispatch
// =====================================================

void renderUI() {
    switch (appMode) {
        case MODE_CLOCK:
            setButton(StickAction::A, StickAction::None, StickAction::None, "Tap: menu");
            renderClock();
            break;
        case MODE_LOADING:
            renderLoading();
            break;
        case MODE_MENU:
            setButton(StickAction::B, StickAction::None, StickAction::A,
                      "Tap: next   Hold: select");
            renderMenu();
            break;
        case MODE_NEWS:
            setButton(StickAction::A, StickAction::B, StickAction::HoldA,
                      "Tap: next   Double: scroll   Hold: menu");
            renderNews();
            break;
    }
}

// =====================================================
//  POWER - Off
// =====================================================

void doPowerOff() {
    renderByeBye();
    delay(2000);
    StickCP2.Power.powerOff();
}

// =====================================================
//  DISPLAY - Undo Dim
// =====================================================

void wakeDisplay() {
    if (displayDimmed) {
        StickCP2.Display.setBrightness(BRIGHTNESS_FULL);
        displayDimmed = false;
    }
    lastInteraction = millis();
}

// =====================================================
//  NETWORK - Fetch RSS
// =====================================================

// HTTPClient writes the feed into this piece by piece.
class FeedStream : public Stream {
public:
    FeedStream(TitleReader& r) : reader(r) {}
    size_t write(const uint8_t* data, size_t n) override {
        // Taking nothing makes HTTPClient stop
        if (millis() - started > FETCH_TIMEOUT || !reader.feed(data, n)) return 0;
        return n;
    }
    size_t write(uint8_t c) override { return write(&c, 1); }
    int available() override { return 0; }
    int read() override { return -1; }
    int peek() override { return -1; }

private:
    TitleReader& reader;
    unsigned long started = millis();
};

struct FreshNews {
    String titles[MAX_NEWS];
    int    count = 0;
};

void addTitle(const char* title, void* fresh) {
    FreshNews* f = (FreshNews*)fresh;
    f->titles[f->count++] = title;
}

void fetchRSS() {
    if (appMode != MODE_NEWS) {     // while reading, the headline stays up
        appMode = MODE_LOADING;
        renderUI();
    }

    unsigned long started = millis();
    FreshNews fresh;
    int httpCode = 0;

    if (WiFi.status() != WL_CONNECTED) {
        WiFi.reconnect();
        while (WiFi.status() != WL_CONNECTED && millis() - started < 8000) delay(100);
    }
    if (WiFi.status() == WL_CONNECTED) {
        WiFiClientSecure client;
        HTTPClient http;
        if (openUrl(http, client, FEEDS[currentFeed].url)) {
            httpCode = http.GET();
            if (httpCode == HTTP_CODE_OK) {
                TitleReader reader(MAX_NEWS, addTitle, &fresh);
                FeedStream stream(reader);
                // Stopping early is reported as an error, so go by the titles instead
                http.writeToStream(&stream);
            }
            http.end();
        }
        newsError = httpCode == HTTP_CODE_OK ? String("No news in this feed")
                                             : "HTTP error " + String(httpCode);
    } else {
        newsError = "No WiFi connection";
    }

    wifiError   = fresh.count == 0;
    lastHttp    = httpCode;
    fetchMs     = millis() - started;
    lastRefresh = millis();

    if (fresh.count > 0) {
        String reading = shownNews() ? newsTitles[currentNews] : String();
        totalNews   = fresh.count;
        loadedFeed  = currentFeed;
        currentNews = 0;
        for (int i = 0; i < totalNews; i++) {
            newsTitles[i] = fresh.titles[i];
            if (newsTitles[i] == reading) currentNews = i;
        }
        if (newsTitles[currentNews] != reading) wrapText();
    } else if (shownNews() == 0) {
        wrapText();
    }
}

// Shows the current feed, fetching it if what we have is missing or old
void openFeed() {
    if (loadedFeed != currentFeed || wifiError || millis() - lastRefresh > REFRESH_INTERVAL) fetchRSS();
    wrapText();
    appMode = MODE_NEWS;
    enteredNewsMode = millis();
}

// =====================================================
//  NETWORK - WiFi Setup
// =====================================================

// Tries the WiFi details saved on the board
bool connectWifi() {
    WiFiManager wm;
    wm.setDebugOutput(false);  // it would print the network name
    wm.setConnectTimeout(10);
    wm.setConnectRetries(2);   // a router may refuse the first try after a restart
    wm.setEnableConfigPortal(false);
    return wm.autoConnect("M5-CYBER");
}

bool startWifiPortal() {
    canvas.fillSprite(BLACK);
    canvas.fillRect(0, 0, 240, 18, 0x4208);
    canvas.setTextColor(WHITE);
    canvas.setTextFont(1);
    canvas.setCursor(6, 5);
    canvas.print("WiFi SETUP");

    canvas.setTextFont(2);
    canvas.setTextColor(WHITE);
    canvas.setCursor(28, 38);
    canvas.print("Connect to:");
    canvas.setTextColor(0x07E0);
    canvas.setCursor(52, 60);
    canvas.print("M5-CYBER");

    canvas.setTextFont(1);
    canvas.setTextColor(DARKGREY);
    canvas.setCursor(14, 94);
    canvas.print("Portal closes in 3 minutes.");
    canvas.pushSprite(0, 0);
    setButton(StickAction::None, StickAction::None, StickAction::HoldA, "Hold: cancel");

    WiFiManager wm;
    wm.setDebugOutput(false);
    wm.setConfigPortalTimeout(180);
    wm.setConnectTimeout(15);
    wm.setConfigPortalBlocking(false);
    WiFi.setAutoReconnect(false);  // retrying a wrong password would disturb the portal
    wm.startConfigPortal("M5-CYBER");
    while (wm.getConfigPortalActive()) {
        wm.process();
        StickCP2.update();
        pollSerial();
        if (StickCP2.BtnA.pressedFor(MENU_HOLD_MS)) {
            StickCP2.update();  // use up the release
            wm.stopConfigPortal();
        }
        delay(5);
    }
    WiFi.setAutoReconnect(true);
    return WiFi.status() == WL_CONNECTED;
}

void startClock() {
    // Show the time with the saved offset, then check the offset once per start
    applyTimezone();
    if (!tzManual) geoLocate();

    // Wait for NTP sync (max 5 seconds)
    for (int i = 0; i < 50; i++) {
        delay(100);
        time_t now = time(nullptr);
        struct tm* timeinfo = localtime(&now);
        if (timeinfo->tm_year > 120) {
            ntpSynced = true;
            break;
        }
    }
}

// =====================================================
//  USB SERIAL - Commands for testing
// =====================================================

// Leaves out the network name, password and location on purpose.
void sendStatus() {
    const char* modes[] = { "clock", "news", "menu", "loading" };
    Serial.printf("{\"mode\":\"%s\",\"wifi\":%d,\"feed\":\"%s\",\"titles\":%d,\"current\":%d,\"flipped\":%d,\"http\":%d,"
                  "\"fetch_ms\":%lu,\"free_heap\":%lu,\"min_heap\":%lu,\"uptime_s\":%lu}\n",
                  modes[appMode], WiFi.status() == WL_CONNECTED, FEEDS[currentFeed].name,
                  shownNews(), currentNews, StickCP2.flipped(), lastHttp, fetchMs, (unsigned long)ESP.getFreeHeap(),
                  (unsigned long)ESP.getMinFreeHeap(), millis() / 1000);
}

// Presses A or B until the next StickCP2.update(), which releases it
void press(StickAction action) {
    using Press = StickButton::Press;
    switch (action) {
        case StickAction::A:     StickCP2.BtnA.update(millis(), Press::Click); break;
        case StickAction::B:     StickCP2.BtnB.update(millis(), Press::Click); break;
        case StickAction::HoldA: StickCP2.BtnA.update(millis(), Press::Hold);  break;
        case StickAction::HoldB: StickCP2.BtnB.update(millis(), Press::Hold);  break;
        default: break;
    }
}

// Call right after StickCP2.update()
void pollSerial() {
    static char line[16];
    static size_t len = 0;
    while (Serial.available()) {
        char c = Serial.read();
        if (c == '\n') {
            line[len] = 0;
            len = 0;
            if (!strcmp(line, "status"))      sendStatus();
            else if (!strcmp(line, "shot"))   StickCP2.sendScreenshot(Serial, &canvas);
            else if (!strcmp(line, "tap"))    press(onTap);
            else if (!strcmp(line, "double")) press(onDouble);
            else if (!strcmp(line, "hold"))   press(onHold);
            return;  // one command at a time
        } else if (c != '\r' && len < sizeof(line) - 1) {
            line[len++] = c;
        }
    }
}

// =====================================================
//  SETUP
// =====================================================

void setup() {
    auto cfg = M5.config();
    StickCP2.begin(cfg);
    Serial.setTxTimeoutMs(0);  // never wait for a computer that isn't reading
    StickCP2.Display.setRotation(1);
    StickCP2.Display.setBrightness(BRIGHTNESS_FULL);
    canvas.createSprite(240, 135);

    // Load saved settings (timezone, location, last feed)
    loadSettings();

    renderSplash();

    if (!connectWifi() && !startWifiPortal()) ESP.restart();
    startClock();

    lastInteraction = millis();
    enteredNewsMode = 0;

    appMode = MODE_CLOCK;
    renderUI();
}

// =====================================================
//  LOOP
// =====================================================

void loop() {
    StickCP2.update();
    pollSerial();
    if (StickCP2.BtnA.wasPressed()) ignoreBtnA = false;

    unsigned long idleMs = millis() - lastInteraction;

    // Auto-dim
    if (!displayDimmed && idleMs > DIM_TIMEOUT) {
        StickCP2.Display.setBrightness(BRIGHTNESS_DIM);
        displayDimmed = true;
    }

    // The press that undoes the dimming does nothing else
    if (displayDimmed && (StickCP2.BtnA.wasPressed() || StickCP2.BtnB.wasPressed())) {
        wakeDisplay();
        enteredNewsMode = millis();
        StickCP2.update();  // use up the release
        delay(20);
        return;
    }

    // ─────────────────────────────────────────────
    //  MODE_CLOCK
    // ─────────────────────────────────────────────
    if (appMode == MODE_CLOCK) {
        static unsigned long lastClockRefresh = 0;
        if (millis() - lastClockRefresh > 1000) {
            lastClockRefresh = millis();
            renderUI();
        }

        if (StickCP2.BtnA.wasReleased()) {
            menuCursor = currentFeed;
            appMode    = MODE_MENU;
            renderUI();
            lastInteraction = millis();
        }

        lastInteraction = millis();
        delay(20);
        return;
    }

    // ─────────────────────────────────────────────
    //  MODE_NEWS
    // ─────────────────────────────────────────────
    if (appMode == MODE_NEWS) {
        if (enteredNewsMode > 0 && millis() - enteredNewsMode > CLOCK_RETURN_MS) {
            appMode = MODE_CLOCK;
            wakeDisplay();
            renderUI();
            enteredNewsMode = 0;
            return;
        }

        if (StickCP2.BtnA.pressedFor(MENU_HOLD_MS) && !ignoreBtnA) {
            ignoreBtnA = true;
            menuCursor = currentFeed;
            appMode    = MODE_MENU;
            renderUI();
            lastInteraction = millis();
        }

        if (StickCP2.BtnA.wasReleased()) {
            if (ignoreBtnA) {
                ignoreBtnA = false;
            } else {
                currentNews = (currentNews + 1) % max(1, shownNews());
                wrapText();
                renderUI();
                lastInteraction = millis();
                enteredNewsMode = millis();
            }
        }

        if (StickCP2.BtnB.wasReleased()) {
            if ((int)wrappedLines.size() > VISIBLE_LINES) {
                currentLineOffset++;
                if (currentLineOffset > (int)wrappedLines.size() - VISIBLE_LINES) {
                    currentLineOffset = 0;
                }
            }
            renderUI();
            lastInteraction = millis();
            enteredNewsMode = millis();
        }

        if (appMode == MODE_NEWS && millis() - lastRefresh > REFRESH_INTERVAL) {
            fetchRSS();
            renderUI();
        }

        delay(20);
        return;
    }

    // ─────────────────────────────────────────────
    //  MODE_MENU
    // ─────────────────────────────────────────────
    if (appMode == MODE_MENU) {
        if (StickCP2.BtnB.wasReleased()) {
            menuCursor = (menuCursor + 1) % MENU_ITEMS;
            renderUI();
        }

        if (StickCP2.BtnA.wasReleased()) {
            if (ignoreBtnA) {
                ignoreBtnA = false;
            } else if (menuCursor == CLOCK_IDX) {
                appMode = MODE_CLOCK;
                renderUI();
                lastInteraction = millis();
            } else if (menuCursor == SET_TZ_IDX) {
                setTimezoneMenu();
                renderUI();
                lastInteraction = millis();
            } else if (menuCursor == WIFI_IDX) {
                if (!startWifiPortal()) connectWifi();
                appMode = MODE_CLOCK;
                renderUI();
            } else if (menuCursor == FLIP_IDX) {
                StickCP2.setFlipped(!StickCP2.flipped());
                saveSettings();
                renderUI();
            } else if (menuCursor == POWER_OFF_IDX) {
                doPowerOff();
            } else {
                currentFeed = menuCursor;
                saveSettings();
                openFeed();
                renderUI();
            }
        }

        if (StickCP2.BtnA.pressedFor(MENU_HOLD_MS) && !ignoreBtnA) {
            ignoreBtnA = true;
            appMode    = shownNews() ? MODE_NEWS : MODE_CLOCK;
            renderUI();
            enteredNewsMode = millis();
        }

        lastInteraction = millis();
        delay(20);
        return;
    }

    delay(20);
}
