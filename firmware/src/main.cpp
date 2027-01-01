// Status screen for M5Stack Gray. The Mac draws; this only shows PNG frames.
// Protocol at 230400 baud: "IMG <bytes> <crc32 hex> <y>\n" + PNG, or "PING\n".
// "MOOD work" shows the mascot between the header and the speech box; "MOOD off" hides it.
// "SKY <1 at night> <0 to 100>" sets the colors, how far the sun or the moon is on its way, and the theme (setSky in scene.h).
// "LOAD <n> <m>" is how many sessions and subagents work now. It changes the way the robot works.
// "GROW <n>" is the agent hours of today, times ten. The garden grows with them.
// "DIM 1" turns the light down and "DIM 0" turns it up. With no data for 15 minutes the board does it alone.
// "SHOT" sends the mascot picture back: "SHOT <bytes> <ms to draw a frame> <brightness>\n" + 4-bit pixels.
// "SND ask 180" and "SND done 180" play a tune at that volume (0 to 255).
// Sends "BTN A", "BTN B" or "BTN C" on a press, "BTN M" when B is held, "BTN H" when A is held on the robot screen.
// A timer runs on the board alone (timer.h). C opens it on the robot screen, or when there is no Mac.
// "TIME <local seconds since 1970>" sets the clock. "WIFI <name>\t<password>" saves the network for the clock (tools/wifi.py). No name: forget it.
// Replies "OK" or "ERR <why>". With no message for 30 s the clock mode comes up (farm.h), so an old
// green screen can never pass for a live one.
#include <M5Unified.h>
#include <esp_rom_crc.h>
#include <Preferences.h>
#include <WiFi.h>
#include <esp_sntp.h>
#include <sys/time.h>
#include "scene.h"
#include "farm.h"

static const size_t MAX_PNG = 60000, RX_BUFFER = 16384;
static const uint32_t STALE_MS = 30000, DIM_MS = 15 * 60000;
static const int BRIGHT = 90, DIM = 12, CLOCK_NIGHT = 25;  // of 255. The clock stays readable in a dark room.
static int light = BRIGHT;
static bool dim;
static uint32_t lastMsg;
static bool stale;
static Mood mood = OFF, local = OFF;  // local: a short reaction to a touch or a shake
static uint32_t moodAt, localUntil, frameAt, drawMs;
static size_t pngLen;          // a picture that is still on its way
static uint32_t pngCrc, pngAt;
static int pngY;

extern const uint8_t FARM_PIX[] asm("_binary_art_farm_pix_start");
static Preferences saved;  // the network, and the day the robot moved in

// The board has no clock that lives without power, so the time comes from the internet after each start.
// Wi-Fi is on only for that: a few seconds at the start, and then every six hours. Between, the clock drifts by about a second a day at most.
static const int ZONE = 7 * 3600;  // Bangkok, no summer time
static const uint32_t SYNC_MS = 6 * 3600000, TRY_MS = 30000, AGAIN_MS = 5 * 60000;
static bool knownTime() { return time(nullptr) > 1700000000; }
static uint32_t localTime() { return knownTime() ? time(nullptr) + ZONE : 10 * 3600 + millis() / 1000; }  // not known: the farm starts at 10 in the morning
static void syncClock(uint32_t now) {
  static uint32_t nextAt = 0, triedAt; static bool trying, listens;
  static volatile uint8_t why;  // the reason of the last failed try, from the Wi-Fi driver
  if (!trying) {
    if ((int32_t)(now - nextAt) < 0) return;
    const String name = saved.getString("ssid", "");
    if (!name.length()) { nextAt = now + AGAIN_MS; return; }
    if (!listens) { listens = true; WiFi.onEvent([](arduino_event_id_t, arduino_event_info_t e) { why = e.wifi_sta_disconnected.reason; }, ARDUINO_EVENT_WIFI_STA_DISCONNECTED); }
    why = 0;
    WiFi.persistent(false); WiFi.mode(WIFI_STA); WiFi.begin(name.c_str(), saved.getString("pass", "").c_str());
    sntp_set_sync_status(SNTP_SYNC_STATUS_RESET);
    configTime(0, 0, "pool.ntp.org", "time.google.com");
    trying = true; triedAt = now;
    return;
  }
  const bool done = sntp_get_sync_status() == SNTP_SYNC_STATUS_COMPLETED;
  if (!done && now - triedAt < TRY_MS) return;
  // NO_AP_FOUND: no such name on 2.4 GHz. AUTH_FAIL or a HANDSHAKE_TIMEOUT: most often a wrong password.
  Serial.printf("WIFI %s %s, free memory %u\n", done ? "time is set" : WiFi.status() == WL_CONNECTED ? "no time" : "no network:", done || !why ? "" : WiFi.disconnectReasonName((wifi_err_reason_t)why), (unsigned)ESP.getFreeHeap());
  esp_sntp_stop(); WiFi.disconnect(true); WiFi.mode(WIFI_OFF);
  trying = false; nextAt = now + (done ? SYNC_MS : AGAIN_MS);
}

static uint32_t clockMs;  // how long the last picture took
static void drawClock(uint32_t now) {
  int weeks = 0;
  const uint32_t s = localTime();
  if (knownTime()) {
    static uint32_t since = saved.getUInt("since", 0);
    if (!since) saved.putUInt("since", since = s / 86400);
    weeks = ((int)(s / 86400) - (int)since) / 7;
  }
  farm::robotFarm.draw(s, knownTime(), now, weeks);
  // Sends only the rows that changed. A new light or a moving camera changes them all.
  // It keeps a checksum of each row, not the last picture: those 19 KB are needed so that a tune and the PNG decoder fit in memory together.
  static uint32_t shown[farm::H]; static uint16_t out[2][320];
  bool send = false;
  M5.Display.startWrite();
  for (int r = 0; r < 240; r++) {
    if (r % 2 == 0) {  // one row of dots is two rows of the screen
      const uint32_t sum = esp_rom_crc32_le(0, farm::at[r / 2], farm::W);
      send = farm::redraw || sum != shown[r / 2]; shown[r / 2] = sum;
    }
    if (!send) continue;
    farm::line(r, out[r & 1]);
    M5.Display.pushImage(0, r, 320, 1, (const lgfx::rgb565_t*)out[r & 1]);
  }
  M5.Display.endWrite();
  farm::redraw = false;
  clockMs = millis() - now;
}

// The robot without the Mac: sky above and ground below, with nothing that can be old.
static void alone() {
  M5.Display.fillRect(0, 0, 320, STAGE_Y, M5.Display.color888(want[C_SKY] >> 16, want[C_SKY] >> 8 & 255, want[C_SKY] & 255));
  M5.Display.fillRect(0, STAGE_Y + STAGE_H, 320, 240 - STAGE_Y - STAGE_H, M5.Display.color888(want[C_GROUND] >> 16, want[C_GROUND] >> 8 & 255, want[C_GROUND] & 255));
  load = 1; subs = 0; jobCount = 0;
  mood = IDLE; moodAt = millis();
}

// The two tunes and the glass sound come from tiny-pal (web/sounds.js),
// Copyright (c) 2026 pengpal, MIT License: https://github.com/pengpal/tiny-pal
struct Note { float hz, at, len; };
static const Note TUNE_ASK[] = {{783.99f, 0, .5f}, {1174.66f, .15f, .7f}, {783.99f, .56f, .5f}, {1174.66f, .71f, 1.2f}};
static const Note TUNE_DONE[] = {{659.26f, 0, .5f}, {783.99f, .11f, .6f}, {1046.50f, .24f, 1.4f}};
static const Note TUNE_TIME[] = {{880, 0, .3f}, {880, .3f, .3f}, {1318.51f, .6f, 1.1f}};
// A tune needs one free piece of memory, 2 bytes for each sample: 31 KB for the 1.9 s of TUNE_ASK. The PNG decoder keeps 45 KB after the
// first picture, and the largest piece is then 39 KB (measured, the line "FARM" shows it). Without room for both, the answer is "ERR sound" or "ERR png". After you add a large array, test a picture, then "SND ask 180".
// Not lower: the highest tone in the tunes is 3970 Hz, and a tone needs two samples.
static const int RATE = 8000;
static int16_t* tune;

static void stopTune() {
  if (!tune) return;
  M5.Speaker.stop();
  M5.Speaker.end();  // also stops the idle hiss
  free(tune);
  tune = nullptr;
}

static bool play(const Note* notes, int count, uint8_t volume) {
  stopTune();
  const size_t n = (notes[count - 1].at + notes[count - 1].len) * RATE;
  tune = (int16_t*)calloc(n, sizeof(int16_t));
  if (!tune) return false;
  static const float PART[3][3] = {{1, .68f, 1}, {2.003f, .1f, .6f}, {3.01f, .025f, .35f}};
  for (int k = 0; k < count; k++) {
    for (auto& p : PART) {
      const float len = notes[k].len * p[2], vol = .5f * p[1];
      const float w = 2 * PI * notes[k].hz * p[0] / RATE, fall = expf(logf(.0004f / vol) / (len * RATE));
      const size_t from = notes[k].at * RATE, attack = .009f * RATE;
      float env = vol;
      const float turn = 2 * cosf(w);  // sine by recurrence: sinf() here froze the mascot
      float s1 = 0, s2 = -sinf(w);
      for (size_t i = 0; i < len * RATE && from + i < n; i++, env *= fall) {
        const float v = env * (i < attack ? (float)i / attack : 1) * s1;
        const float next = turn * s1 - s2;
        s2 = s1; s1 = next;
        tune[from + i] = constrain(tune[from + i] + (int)(v * 32000), -32767, 32767);
      }
    }
  }
  M5.Speaker.begin();
  M5.Speaker.setVolume(volume);
  return M5.Speaker.playRaw(tune, n, RATE);
}

void setup() {
  auto cfg = M5.config();
  cfg.serial_baudrate = 0;
  M5.begin(cfg);
  Serial.setRxBufferSize(RX_BUFFER);
  Serial.begin(230400);
  Serial.setTimeout(2000);
  stage.setColorDepth(4);
  if (!stage.createSprite(320, STAGE_H)) Serial.println("ERR stage");
  for (int i = 0; i < 16; i++) want[i] = PALETTE[0][i];
  M5.Display.setTextSize(2);
  M5.Display.setBrightness(light);
  farm::pix = FARM_PIX;
  saved.begin("onbit");
  stale = true;
  Serial.println("READY");
}

static void react(Mood m, uint32_t ms) { local = m; moodAt = millis(); localUntil = moodAt + ms; }

static void image(size_t len, uint32_t crc, int y) {
  uint8_t* buf = (uint8_t*)malloc(len);
  if (!buf) { Serial.println("ERR memory"); return; }
  if (Serial.readBytes(buf, len) != len) Serial.println("ERR short");
  else if (esp_rom_crc32_le(0, buf, len) != crc) Serial.println("ERR crc");
  else if (!M5.Display.drawPng(buf, len, 0, y)) Serial.println("ERR png");
  else { stale = false; lastMsg = millis(); Serial.println("OK"); }
  free(buf);
}

void loop() {
  M5.update();
  // On the robot screen A can be held, so a press counts when it ends. In a list, a thread, and the room it counts at once.
  static bool slowA;
  const uint32_t now = millis();
  const bool home = mood != OFF && mood != DRESS;
  // The timer hears a button on the robot screen, and on every screen while it rings.
  auto timerTakes = [&](char b) { return (home || timer.state == T_RING) && timer.press(b, now); };
  const bool clockOn = stale && timer.state == T_OFF;
  if (M5.BtnA.wasPressed() && !(slowA = home) && !timerTakes('A')) { if (clockOn) farm::robotFarm.next(now); else Serial.println("BTN A"); }
  if (slowA && M5.BtnA.wasClicked() && !timerTakes('A') && !stale) Serial.println("BTN A");
  if (slowA && M5.BtnA.wasHold()) Serial.println("BTN H");
  if (M5.BtnB.wasClicked() && !timerTakes('B')) {
    if (clockOn) farm::robotFarm.pet(now);
    else { Serial.println("BTN B"); if (mood != DRESS) react(LOVE, 2500); }
  }
  if (M5.BtnB.wasHold()) Serial.println("BTN M");
  if (tune && !M5.Speaker.isPlaying()) stopTune();
  if (M5.BtnC.wasPressed() && !timerTakes('C')) {
    if (home || stale) timer.open(now); else Serial.println("BTN C");
  }
  if (timer.tick(now)) { play(TUNE_TIME, 3, 180); react(DONE_, 5000); }
  if (stale && timer.state != T_OFF && mood == OFF) alone();
  if (stale && timer.state == T_OFF && mood != OFF) { mood = OFF; farm::redraw = true; }  // back to the clock
  // The mascot keeps moving until the whole picture is in the buffer.
  if (pngLen) {
    if (Serial.available() >= (int)min(pngLen, RX_BUFFER - 256) || millis() - pngAt > 2000) { image(pngLen, pngCrc, pngY); pngLen = 0; }
  } else if (Serial.available()) {
    String line = Serial.readStringUntil('\n');
    unsigned len = 0, crc = 0, vol = 0, y = 0;
    if (sscanf(line.c_str(), "IMG %u %x %u", &len, &crc, &y) == 3) {
      if (len == 0 || len > MAX_PNG) Serial.println("ERR size");
      else { pngLen = len; pngCrc = crc; pngY = y; pngAt = millis(); }
    }
    else if (line.startsWith("SKY ")) Serial.println(setSky(line.c_str()) ? "OK" : "ERR sky");
    else if (line.startsWith("JOB ")) Serial.println(setJobs(line.c_str()) ? "OK" : "ERR job");
    else if (line.startsWith("SKIN ")) Serial.println(setSkin(line.c_str()) ? "OK" : "ERR skin");
    else if (line.startsWith("MOOD ")) {
      Mood m = OFF;
      for (int i = 0; i < 9; i++) if (line.substring(5) == MOODS[i]) m = (Mood)i;
      if (m != mood) moodAt = millis();
      mood = stale ? OFF : m;
      if (mood == DRESS) local = OFF;  // an old pet does not play in the room
      Serial.println(stale && m != OFF ? "ERR stale" : "OK");  // "off" comes before the list, so it is always fine
    }
    else if (sscanf(line.c_str(), "LOAD %u %u", &len, &y) == 2) { load = min(len, 99u); subs = min(y, 99u); Serial.println("OK"); }
    else if (sscanf(line.c_str(), "GROW %u", &len) == 1) { grown = min(len, 9999u) / 10.0f; Serial.println("OK"); }
    else if (line == "DIM 0" || line == "DIM 1") { dim = line == "DIM 1"; Serial.println("OK"); }
    else if (line.startsWith("KEY ") && line.length() == 5) {  // a button for the timer or the clock, for tools/shots.py
      if (clockOn && line[4] == 'A') farm::robotFarm.next(millis());
      else if (!timer.press(line[4], millis()) && line[4] == 'C') timer.open(millis());
      Serial.println("OK");
    }
    else if (line.startsWith("TIME ")) { const timeval at = {(time_t)strtoul(line.c_str() + 5, nullptr, 10) - ZONE, 0}; settimeofday(&at, nullptr); Serial.println("OK"); }
    else if (line.startsWith("WIFI ") && line.indexOf('\t') >= 5) {
      const int cut = line.indexOf('\t');
      saved.putString("ssid", line.substring(5, cut)); saved.putString("pass", line.substring(cut + 1)); Serial.println("OK");
    }
    else if (line == "FARM") Serial.printf("FARM %u ms, free memory %u, least %u, largest piece %u\n", (unsigned)clockMs, (unsigned)ESP.getFreeHeap(), (unsigned)ESP.getMinFreeHeap(), (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_8BIT));
    else if (line == "SHOT") {
      Serial.printf("SHOT %u %u %u\n", (unsigned)stage.bufferLength(), (unsigned)drawMs, (unsigned)M5.Display.getBrightness());
      Serial.write((uint8_t*)stage.getBuffer(), stage.bufferLength());
    }
    else if (sscanf(line.c_str(), "SND ask %u", &vol) == 1) Serial.println(play(TUNE_ASK, 4, min(vol, 255u)) ? "OK" : "ERR sound");
    else if (sscanf(line.c_str(), "SND done %u", &vol) == 1) Serial.println(play(TUNE_DONE, 3, min(vol, 255u)) ? "OK" : "ERR sound");
    // After a stale notice a ping is not enough: ask for the picture again.
    else if (line == "PING") {
      if (stale) Serial.println("ERR stale");
      else { lastMsg = millis(); Serial.println("OK"); }
    }
  }
  if (!stale && millis() - lastMsg > STALE_MS) {
    stale = true;
    if (timer.state != T_OFF) alone(); else { mood = OFF; farm::redraw = true; }
  }
  static uint32_t lightAt;
  const bool dark = timer.state != T_OFF ? false : stale ? millis() - lastMsg > DIM_MS : dim && local == OFF;  // a touch or a shake wakes it
  const bool clock = stale && timer.state == T_OFF;
  const int goal = clock ? (farm::asleep(localTime()) ? CLOCK_NIGHT : BRIGHT) : dark ? DIM : BRIGHT;
  if (light != goal && millis() - lightAt > 20) {  // goes down slowly and comes up fast
    lightAt = millis();
    light = light > goal ? light - 1 : min(goal, light + 8);
    M5.Display.setBrightness(light);
  }
  syncClock(millis());
  if (clock && millis() - frameAt > 32) { frameAt = millis(); drawClock(frameAt); }
  if (mood != OFF && millis() - frameAt > 32) {
    frameAt = millis();
    float ax, ay, az;
    if (M5.Imu.getAccel(&ax, &ay, &az) && ax * ax + ay * ay + az * az > 4.0f) react(DIZZY, 3000);  // shaken
    if (local != OFF && millis() > localUntil) local = OFF;
    drawMascot(local != OFF ? local : mood, moodAt);
    drawMs = millis() - frameAt;
  }
  delay(2);
}
