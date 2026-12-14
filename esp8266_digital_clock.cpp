/*
 * 프로젝트명: NodeMCU ESP8266 기반 IoT 스마트 디지털 시계
 * 과목명: C언어활용 (08D10130_B2) 기말 프로젝트
 * 작성자: 이승민 (KevinLee)
 * 필수 네트워크 설정: SSID = 403CLASS, Password = 403CLASS
 */

#include <ESP8266WiFi.h>
#include <ESP8266WebServer.h>
#include <NTPClient.h>
#include <WiFiUdp.h>
#include <TM1637Display.h>
#include <DHT.h>

// ==========================================
// 1. Wi-Fi 접속 정보 (과제 지정 필수 설정)
// ==========================================
const char* WIFI_SSID = "403CLASS";
const char* WIFI_PASS = "403CLASS";

// ==========================================
// 2. 하드웨어 핀 매핑 정의
// ==========================================
#define PIN_CLK     D1  // GPIO5: TM1637 7-Segment CLK
#define PIN_DIO     D2  // GPIO4: TM1637 7-Segment DIO
#define PIN_DHT     D5  // GPIO14: DHT11 온습도 센서
#define PIN_BUZZER  D6  // GPIO12: 능동 피에조 부저
#define PIN_BUTTON  D7  // GPIO13: 알람 해제 및 모드 전환 버튼

#define DHTTYPE DHT11

// ==========================================
// 3. 전역 객체 및 상태 변수
// ==========================================
TM1637Display display(PIN_CLK, PIN_DIO);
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
  int displayMode;     // 0: 시계 전용, 1: 시계/온습도 자동 순환
  float temperature;
  float humidity;
  int lastTriggeredMinute;
};

ClockState state = {
  7,      // 기본 알람 07:00
  0,
  false,  // 알람 비활성화 상태 시작
  false,
  true,   // 24시간 표기 기본
  1,      // 시계/온습도 순환 모드 기본
  24.0,
  45.0,
  -1
};

// 비동기 타이머 변수
unsigned long prevColonMillis = 0;
unsigned long prevSensorMillis = 0;
unsigned long prevBuzzerMillis = 0;
unsigned long prevButtonMillis = 0;
bool colonVisible = true;
bool buzzerBeepState = false;
int cycleStep = 0; // 0~1: 시계, 2: 온도, 3: 습도

// ==========================================
// 4. CORS 허용 헬퍼 및 API 핸들러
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

// 알람 설정 변경 (POST /api/alarm?hour=7&minute=30&enabled=1)
void handleSetAlarm() {
  sendCorsHeaders();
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
  state.lastTriggeredMinute = -1; // 재설정 시 같은 분에도 울릴 수 있도록 초기화
  handleGetStatus();
}

// 표시 모드 변경 (POST /api/mode?is24Hour=1&displayMode=1)
void handleSetMode() {
  sendCorsHeaders();
  if (server.hasArg("is24Hour")) {
    String h24 = server.arg("is24Hour");
    state.is24Hour = (h24 == "1" || h24 == "true");
  }
  if (server.hasArg("displayMode")) {
    state.displayMode = server.arg("displayMode").toInt();
  }
  handleGetStatus();
}

// 부저 테스트 및 알람 중지 (POST /api/buzzer?action=test|stop)
void handleBuzzerControl() {
  sendCorsHeaders();
  String action = server.arg("action");
  if (action == "test") {
    digitalWrite(PIN_BUZZER, HIGH);
    delay(150);
    digitalWrite(PIN_BUZZER, LOW);
    delay(80);
    digitalWrite(PIN_BUZZER, HIGH);
    delay(150);
    digitalWrite(PIN_BUZZER, LOW);
  } else if (action == "stop") {
    state.alarmRinging = false;
    digitalWrite(PIN_BUZZER, LOW);
  }
  handleGetStatus();
}

// ==========================================
// 5. 초기 설정 (setup)
// ==========================================
void setup() {
  Serial.begin(115200);
  Serial.println("\n[KevinLee IoT Hub] 디지털 시계 부팅 시작...");

  pinMode(PIN_BUZZER, OUTPUT);
  digitalWrite(PIN_BUZZER, LOW);
  pinMode(PIN_BUTTON, INPUT_PULLUP);

  display.setBrightness(0x0f);
  uint8_t initSegments[] = { 0x40, 0x40, 0x40, 0x40 }; // ---- 표시
  display.setSegments(initSegments);

  dht.begin();

  // Wi-Fi 연결 (SSID: 403CLASS, Password: 403CLASS)
  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASS);
  Serial.print("Wi-Fi 연결 중 (SSID: ");
  Serial.print(WIFI_SSID);
  Serial.print(")");

  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    Serial.print(".");
  }

  Serial.println("\nWi-Fi 연결 성공!");
  Serial.print("할당된 로컬 IP 주소: ");
  Serial.println(WiFi.localIP());

  // IP 마지막 옥텟을 디스플레이에 2초간 표시
  display.showNumberDec(WiFi.localIP()[3], false);
  delay(2000);

  // NTP 시작
  timeClient.begin();
  timeClient.update();

  // 웹 서버 라우팅 등록
  server.on("/api/status", HTTP_GET, handleGetStatus);
  server.on("/api/status", HTTP_OPTIONS, handleOptions);
  server.on("/api/alarm", HTTP_POST, handleSetAlarm);
  server.on("/api/alarm", HTTP_OPTIONS, handleOptions);
  server.on("/api/mode", HTTP_POST, handleSetMode);
  server.on("/api/mode", HTTP_OPTIONS, handleOptions);
  server.on("/api/buzzer", HTTP_POST, handleBuzzerControl);
  server.on("/api/buzzer", HTTP_OPTIONS, handleOptions);

  server.begin();
  Serial.println("HTTP REST API 서버가 포트 80에서 시작되었습니다.");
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
    cycleStep = (cycleStep + 1) % 4;
  }

  // 2) 알람 도달 여부 확인
  if (state.alarmEnabled && !state.alarmRinging) {
    if (currentHour == state.alarmHour && currentMin == state.alarmMinute && state.lastTriggeredMinute != currentMin) {
      state.alarmRinging = true;
      state.lastTriggeredMinute = currentMin;
      Serial.println("[ALARM] 설정된 알람 시각에 도달했습니다!");
    }
  }

  // 3) 알람 울림 처리 (비동기 단속음)
  if (state.alarmRinging) {
    if (currentMillis - prevBuzzerMillis >= 300) {
      prevBuzzerMillis = currentMillis;
      buzzerBeepState = !buzzerBeepState;
      digitalWrite(PIN_BUZZER, buzzerBeepState ? HIGH : LOW);
    }
  }

  // 4) 물리 버튼 입력 처리 (디바운싱 250ms)
  if (digitalRead(PIN_BUTTON) == LOW && (currentMillis - prevButtonMillis >= 250)) {
    prevButtonMillis = currentMillis;
    if (state.alarmRinging) {
      // 알람 울리는 중이면 즉시 중지
      state.alarmRinging = false;
      digitalWrite(PIN_BUZZER, LOW);
      Serial.println("[BUTTON] 물리 버튼으로 알람 중지됨");
    } else {
      // 평소에는 시계 전용 <-> 시계/온습도 순환 모드 전환
      state.displayMode = (state.displayMode == 0) ? 1 : 0;
      cycleStep = 0;
      Serial.print("[BUTTON] 표시 모드 변경: ");
      Serial.println(state.displayMode);
    }
  }

  // 5) 0.5초 주기로 7-Segment 디스플레이 갱신
  if (currentMillis - prevColonMillis >= 500) {
    prevColonMillis = currentMillis;
    colonVisible = !colonVisible;

    if (state.displayMode == 1 && cycleStep == 2) {
      // 온도 표시 (예: 24°C)
      int tempInt = (int)round(state.temperature);
      uint8_t tempSegs[] = {
        display.encodeDigit((tempInt / 10) % 10),
        display.encodeDigit(tempInt % 10),
        0x63, // ° 기호
        0x39  // C 문자
      };
      display.setSegments(tempSegs);
    } else if (state.displayMode == 1 && cycleStep == 3) {
      // 습도 표시 (예: 45 H)
      int humInt = (int)round(state.humidity);
      uint8_t humSegs[] = {
        display.encodeDigit((humInt / 10) % 10),
        display.encodeDigit(humInt % 10),
        0x00,
        0x76  // H 문자
      };
      display.setSegments(humSegs);
    } else {
      // 현재 시각 표시
      int dispHour = currentHour;
      if (!state.is24Hour) {
        dispHour = currentHour % 12;
        if (dispHour == 0) dispHour = 12;
      }
      int timeVal = dispHour * 100 + currentMin;
      uint8_t colonMask = colonVisible ? 0b01000000 : 0x00;
      display.showNumberDecEx(timeVal, colonMask, true);
    }
  }
}
