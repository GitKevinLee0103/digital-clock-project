/*
 * 프로젝트명: NodeMCU ESP8266 기반 IoT 스마트 디지털 시계 (I2C LCD 최종판)
 * 과목명: C언어활용 (08D10130_B2) 기말 프로젝트
 * 작성자: 이승민 (KevinLee)
 * 필수 네트워크 설정: SSID = 403CLASS, Password = 403CLASS
 */

#include <ESP8266WiFi.h>
#include <ESP8266WebServer.h>
#include <NTPClient.h>
#include <WiFiUdp.h>
#include <Wire.h>
#include <LiquidCrystal_I2C.h>
#include <DHT.h>

// ==========================================
// 1. Wi-Fi 접속 정보 (과제 지정 필수 설정)
// ==========================================
const char* WIFI_SSID = "403CLASS";
const char* WIFI_PASS = "403CLASS";

// ==========================================
// 2. 하드웨어 핀 매핑 정의 (NodeMCU 기준)
// ==========================================
// I2C LCD 핀: SDA = D2 (GPIO4), SCL = D1 (GPIO5)
#define PIN_DHT     D5     // GPIO14: DHT11 온습도 센서
#define PIN_BUZZER  D6     // GPIO12: 능동 피에조 부저
#define PIN_BUTTON  D7     // GPIO13: 알람 해제 및 모드 전환 버튼

#define DHTTYPE DHT11

// ==========================================
// 3. 전역 객체 및 상태 변수
// ==========================================
LiquidCrystal_I2C* lcd = nullptr;
DHT dht(PIN_DHT, DHTTYPE);
WiFiUDP ntpUDP;
// 한국 표준시(KST = UTC+9 = 32400초), 60초마다 동기화
NTPClient timeClient(ntpUDP, "pool.ntp.org", 32400, 60000);
ESP8266WebServer server(80);

struct ClockState {
  int alarmHour;
  int alarmMinute;
  bool alarmEnabled;
  bool alarmRinging;
  bool is24Hour;
  int displayMode;     // 0: 시계 전용, 1: 시계 + 온습도 표시
  float temperature;
  float humidity;
  int lastTriggeredMinute;
};

ClockState state = {
  7,      // 기본 알람 07:00
  0,
  false,  // 알람 비활성화 시작
  false,
  true,   // 24시간 표기 기본
  1,      // 시계 + 온습도 표시 기본
  24.0,
  45.0,
  -1
};

unsigned long prevLcdMillis = 0;
unsigned long prevSensorMillis = 0;
unsigned long prevBuzzerMillis = 0;
unsigned long prevButtonMillis = 0;
bool buzzerBeepState = false;

// 비동기 부저 테스트 상태 변수
int testBeepRemaining = 0;
unsigned long prevTestBeepMillis = 0;

// I2C LCD 주소 자동 감지 (0x27 또는 0x3F)
uint8_t detectLcdAddress() {
  uint8_t candidates[] = { 0x27, 0x3F };
  for (uint8_t addr : candidates) {
    Wire.beginTransmission(addr);
    if (Wire.endTransmission() == 0) {
      return addr;
    }
  }
  return 0x27;
}

// LCD 화면 즉시 갱신 함수
void renderLcdNow() {
  if (!lcd) return;

  int currentHour = timeClient.getHours();
  int currentMin = timeClient.getMinutes();
  int currentSec = timeClient.getSeconds();

  char line1[17];
  if (state.is24Hour) {
    snprintf(line1, sizeof(line1), "TIME %02d:%02d:%02d %s",
             currentHour, currentMin, currentSec,
             state.alarmEnabled ? "AL" : "  ");
  } else {
    const char* ampm = (currentHour >= 12) ? "PM" : "AM";
    int h12 = currentHour % 12;
    if (h12 == 0) h12 = 12;
    snprintf(line1, sizeof(line1), "%s %02d:%02d:%02d %s",
             ampm, h12, currentMin, currentSec,
             state.alarmEnabled ? "AL" : "  ");
  }
  lcd->setCursor(0, 0);
  lcd->print(line1);

  char line2[17];
  if (state.alarmRinging) {
    snprintf(line2, sizeof(line2), "!! ALARM RING !!");
  } else if (state.displayMode == 1) {
    snprintf(line2, sizeof(line2), "T:%4.1fC  H:%4.1f%%",
             state.temperature, state.humidity);
  } else {
    snprintf(line2, sizeof(line2), "AL %02d:%02d [%s]  ",
             state.alarmHour, state.alarmMinute,
             state.alarmEnabled ? "ON" : "OFF");
  }
  lcd->setCursor(0, 1);
  lcd->print(line2);
}

// ==========================================
// 4. CORS 허용 헬퍼 및 REST API 핸들러
// ==========================================
void sendCorsHeaders() {
  server.sendHeader("Access-Control-Allow-Origin", "*");
  server.sendHeader("Access-Control-Allow-Methods", "GET, POST, OPTIONS");
  server.sendHeader("Access-Control-Allow-Headers", "Content-Type");
}

void handleOptions() {
  sendCorsHeaders();
  server.send(204);
}

// 현재 상태 JSON 반환 (GET /api/status)
void handleGetStatus() {
  sendCorsHeaders();
  String currentTimeStr = timeClient.getFormattedTime();
  int currentHour = timeClient.getHours();
  int currentMin = timeClient.getMinutes();
  int currentSec = timeClient.getSeconds();

  String json = "{";
  json += "\"ip\":\"" + WiFi.localIP().toString() + "\",";
  json += "\"ssid\":\"" + String(WIFI_SSID) + "\",";
  json += "\"time\":\"" + currentTimeStr + "\",";
  json += "\"hour\":" + String(currentHour) + ",";
  json += "\"minute\":" + String(currentMin) + ",";
  json += "\"second\":" + String(currentSec) + ",";
  json += "\"temperature\":" + String(state.temperature, 1) + ",";
  json += "\"humidity\":" + String(state.humidity, 1) + ",";
  json += "\"alarmHour\":" + String(state.alarmHour) + ",";
  json += "\"alarmMinute\":" + String(state.alarmMinute) + ",";
  json += "\"alarmEnabled\":" + String(state.alarmEnabled ? "true" : "false") + ",";
  json += "\"alarmRinging\":" + String(state.alarmRinging ? "true" : "false") + ",";
  json += "\"is24Hour\":" + String(state.is24Hour ? "true" : "false") + ",";
  json += "\"displayMode\":" + String(state.displayMode);
  json += "}";

  server.send(200, "application/json", json);
}

// 알람 설정 변경 (/api/alarm?hour=7&minute=30&enabled=1)
void handleSetAlarm() {
  if (server.method() == HTTP_OPTIONS) { handleOptions(); return; }
  if (server.hasArg("hour")) {
    int h = server.arg("hour").toInt();
    if (h >= 0 && h <= 23) state.alarmHour = h;
  }
  if (server.hasArg("minute")) {
    int m = server.arg("minute").toInt();
    if (m >= 0 && m <= 59) state.alarmMinute = m;
  }
  if (server.hasArg("enabled")) {
    String en = server.arg("enabled");
    state.alarmEnabled = (en == "1" || en == "true");
    if (!state.alarmEnabled) {
      state.alarmRinging = false;
      digitalWrite(PIN_BUZZER, LOW);
    }
  }
  state.lastTriggeredMinute = -1;
  renderLcdNow();
  handleGetStatus();
}

// 표시 모드 변경 (/api/mode?is24Hour=1&displayMode=1)
void handleSetMode() {
  if (server.method() == HTTP_OPTIONS) { handleOptions(); return; }
  if (server.hasArg("is24Hour")) {
    String h24 = server.arg("is24Hour");
    state.is24Hour = (h24 == "1" || h24 == "true");
  }
  if (server.hasArg("displayMode")) {
    state.displayMode = server.arg("displayMode").toInt();
  }
  renderLcdNow();
  handleGetStatus();
}

// 부저 테스트 및 알람 중지 (/api/buzzer?action=test|stop)
void handleBuzzerControl() {
  if (server.method() == HTTP_OPTIONS) { handleOptions(); return; }
  String action = server.arg("action");
  if (action == "test") {
    testBeepRemaining = 4; // 삐-삐- 2회 비동기 출력
    prevTestBeepMillis = 0;
  } else if (action == "stop") {
    state.alarmRinging = false;
    testBeepRemaining = 0;
    digitalWrite(PIN_BUZZER, LOW);
    renderLcdNow();
  }
  handleGetStatus();
}

// ==========================================
// 5. 초기 설정 (setup)
// ==========================================
void setup() {
  Serial.begin(115200);
  delay(400); // 전원 재인가 시 LCD 모듈 전압 안정화 대기
  Serial.println("\n[KevinLee IoT Hub] 디지털 시계 부팅 시작...");

  pinMode(PIN_BUZZER, OUTPUT);
  digitalWrite(PIN_BUZZER, LOW);
  pinMode(PIN_BUTTON, INPUT_PULLUP);

  // I2C 버스 및 LCD 이중 초기화
  Wire.begin(D2, D1); // SDA=D2, SCL=D1
  Wire.setClock(100000);
  uint8_t lcdAddr = detectLcdAddress();
  Serial.print("감지된 LCD I2C 주소: 0x");
  Serial.println(lcdAddr, HEX);

  lcd = new LiquidCrystal_I2C(lcdAddr, 16, 2);
  lcd->init();
  delay(100);
  lcd->init();
  lcd->backlight();
  lcd->clear();
  lcd->setCursor(0, 0);
  lcd->print("WiFi Connecting");
  lcd->setCursor(0, 1);
  lcd->print(WIFI_SSID);

  dht.begin();

  // Wi-Fi 연결
  WiFi.disconnect(true);
  delay(200);
  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASS);

  Serial.print("Wi-Fi 연결 중 (SSID: ");
  Serial.print(WIFI_SSID);
  Serial.print(")");

  int dotCount = 0;
  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    Serial.print(".");
    lcd->setCursor(12 + (dotCount % 4), 1);
    lcd->print(".");
    dotCount++;
    if (dotCount % 4 == 0) {
      lcd->setCursor(12, 1);
      lcd->print("    ");
    }
  }

  String ipStr = WiFi.localIP().toString();
  Serial.println("\nWi-Fi 연결 성공!");
  Serial.print("할당된 로컬 IP 주소: ");
  Serial.println(ipStr);

  lcd->clear();
  lcd->setCursor(0, 0);
  lcd->print("WiFi Connected!");
  lcd->setCursor(0, 1);
  lcd->print(ipStr);
  delay(2500);
  lcd->clear();

  // NTP 시작
  timeClient.begin();
  timeClient.update();

  // 웹 서버 라우팅 등록 (GET/POST 모두 허용)
  server.on("/api/status", HTTP_GET, handleGetStatus);
  server.on("/api/status", HTTP_OPTIONS, handleOptions);
  server.on("/api/alarm", HTTP_ANY, handleSetAlarm);
  server.on("/api/mode", HTTP_ANY, handleSetMode);
  server.on("/api/buzzer", HTTP_ANY, handleBuzzerControl);

  server.begin();
  Serial.println("HTTP REST API 서버가 포트 80에서 시작되었습니다.");
  renderLcdNow();
}

// ==========================================
// 6. 메인 루프 (loop)
// ==========================================
void loop() {
  server.handleClient();
  timeClient.update();

  unsigned long currentMillis = millis();
  int currentHour = timeClient.getHours();
  int currentMin = timeClient.getMinutes();

  // 1) 2초 주기로 DHT11 온·습도 측정
  if (currentMillis - prevSensorMillis >= 2000) {
    prevSensorMillis = currentMillis;
    float t = dht.readTemperature();
    float h = dht.readHumidity();
    if (!isnan(t) && !isnan(h)) {
      state.temperature = t;
      state.humidity = h;
    }
  }

  // 2) 알람 도달 여부 확인
  if (state.alarmEnabled && !state.alarmRinging) {
    if (currentHour == state.alarmHour && currentMin == state.alarmMinute && state.lastTriggeredMinute != currentMin) {
      state.alarmRinging = true;
      state.lastTriggeredMinute = currentMin;
      Serial.println("[ALARM] 설정된 알람 시각에 도달했습니다!");
    }
  }

  // 3) 알람 울림 또는 비동기 부저 테스트 처리
  if (state.alarmRinging) {
    if (currentMillis - prevBuzzerMillis >= 300) {
      prevBuzzerMillis = currentMillis;
      buzzerBeepState = !buzzerBeepState;
      digitalWrite(PIN_BUZZER, buzzerBeepState ? HIGH : LOW);
    }
  } else if (testBeepRemaining > 0) {
    if (currentMillis - prevTestBeepMillis >= 120) {
      prevTestBeepMillis = currentMillis;
      digitalWrite(PIN_BUZZER, (testBeepRemaining % 2 == 0) ? HIGH : LOW);
      testBeepRemaining--;
      if (testBeepRemaining == 0) {
        digitalWrite(PIN_BUZZER, LOW);
      }
    }
  }

  // 4) 물리 버튼 입력 처리 (디바운싱 250ms)
  if (digitalRead(PIN_BUTTON) == LOW && (currentMillis - prevButtonMillis >= 250)) {
    prevButtonMillis = currentMillis;
    if (state.alarmRinging) {
      state.alarmRinging = false;
      digitalWrite(PIN_BUZZER, LOW);
      Serial.println("[BUTTON] 물리 버튼으로 알람 중지됨");
    } else {
      state.displayMode = (state.displayMode == 0) ? 1 : 0;
      Serial.print("[BUTTON] 표시 모드 변경: ");
      Serial.println(state.displayMode);
    }
    renderLcdNow();
  }

  // 5) 0.5초 주기로 I2C LCD 화면 갱신
  if (currentMillis - prevLcdMillis >= 500) {
    prevLcdMillis = currentMillis;
    renderLcdNow();
  }
}
