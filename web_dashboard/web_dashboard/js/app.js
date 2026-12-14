/**
 * KevinLee의 IoT 허브 - ESP8266 스마트 디지털 시계 웹 제어 로직
 * 실물 ESP8266 REST API 통신 및 시뮬레이션 모드 지원
 */

const state = {
  isSimulation: true,
  deviceIp: "192.168.0.105",
  is24Hour: true,
  displayMode: 1, // 0: 시계 전용, 1: 시계 + 온습도 순환
  alarmHour: 7,
  alarmMinute: 0,
  alarmEnabled: false,
  alarmRinging: false,
  temperature: 24.2,
  humidity: 46.0,
  lastTriggeredMin: -1
};

// DOM 요소 캐싱
const el = {
  connDot: document.getElementById("connDot"),
  espIpInput: document.getElementById("espIpInput"),
  connectBtn: document.getElementById("connectBtn"),
  demoModeBtn: document.getElementById("demoModeBtn"),
  statusBanner: document.getElementById("statusBanner"),
  statusText: document.getElementById("statusText"),
  alarmAlertBanner: document.getElementById("alarmAlertBanner"),
  stopAlarmBtn: document.getElementById("stopAlarmBtn"),
  formatBadge: document.getElementById("formatBadge"),
  ampmLabel: document.getElementById("ampmLabel"),
  clockTime: document.getElementById("clockTime"),
  clockDate: document.getElementById("clockDate"),
  toggle24Btn: document.getElementById("toggle24Btn"),
  toggleDisplayModeBtn: document.getElementById("toggleDisplayModeBtn"),
  tempValue: document.getElementById("tempValue"),
  humValue: document.getElementById("humValue"),
  tempComment: document.getElementById("tempComment"),
  humComment: document.getElementById("humComment"),
  alarmToggle: document.getElementById("alarmToggle"),
  alarmDisplay: document.getElementById("alarmDisplay"),
  alarmHour: document.getElementById("alarmHour"),
  alarmMinute: document.getElementById("alarmMinute"),
  saveAlarmBtn: document.getElementById("saveAlarmBtn"),
  testBuzzerBtn: document.getElementById("testBuzzerBtn")
};

// Web Audio API를 이용한 브라우저 테스트 비프음 (시뮬레이션용)
function playBrowserBeep() {
  try {
    const AudioCtx = window.AudioContext || window.webkitAudioContext;
    const ctx = new AudioCtx();
    const osc = ctx.createOscillator();
    const gain = ctx.createGain();
    osc.type = "square";
    osc.frequency.setValueAtTime(880, ctx.currentTime);
    gain.gain.setValueAtTime(0.08, ctx.currentTime);
    osc.connect(gain);
    gain.connect(ctx.destination);
    osc.start();
    osc.stop(ctx.currentTime + 0.15);
  } catch (e) {
    // 오디오 권한 제한 시 무시
  }
}

function pad2(num) {
  return String(num).padStart(2, "0");
}

function updateUI() {
  // 포맷 뱃지 및 모드 버튼 갱신
  el.formatBadge.textContent = state.is24Hour ? "24시간제" : "12시간제";
  el.toggleDisplayModeBtn.textContent =
    state.displayMode === 1
      ? "표시 모드: 시계 + 온·습도 순환"
      : "표시 모드: 시계 전용 고정";

  // 센서 값 갱신
  el.tempValue.textContent = Number(state.temperature).toFixed(1);
  el.humValue.textContent = Number(state.humidity).toFixed(1);

  el.tempComment.textContent =
    state.temperature > 27 ? "실내 온도가 다소 높음" :
    state.temperature < 18 ? "실내 온도가 다소 낮음" : "쾌적한 실내 온도";

  el.humComment.textContent =
    state.humidity > 65 ? "습도가 높음 (환기 권장)" :
    state.humidity < 35 ? "실내가 건조함" : "적정 습도 유지 중";

  // 알람 정보 갱신
  el.alarmDisplay.textContent = `${pad2(state.alarmHour)}:${pad2(state.alarmMinute)}`;
  el.alarmToggle.checked = state.alarmEnabled;

  // 알람 울림 배너 처리
  if (state.alarmRinging) {
    el.alarmAlertBanner.classList.remove("hidden");
  } else {
    el.alarmAlertBanner.classList.add("hidden");
  }
}

function renderClockDigits(hours24, minutes, seconds) {
  let displayHour = hours24;
  if (!state.is24Hour) {
    el.ampmLabel.textContent = hours24 >= 12 ? "PM" : "AM";
    displayHour = hours24 % 12;
    if (displayHour === 0) displayHour = 12;
  } else {
    el.ampmLabel.textContent = "24H";
  }
  el.clockTime.textContent = `${pad2(displayHour)}:${pad2(minutes)}:${pad2(seconds)}`;
}

// 실물 ESP8266 API 호출 헬퍼
async function sendHardwareRequest(endpoint, method = "GET") {
  const url = `http://${state.deviceIp}${endpoint}`;
  const res = await fetch(url, { method });
  if (!res.ok) throw new Error("기기 응답 오류");
  return await res.json();
}

// 실물 기기 상태 폴링
async function pollHardwareStatus() {
  if (state.isSimulation) return;
  try {
    const data = await sendHardwareRequest("/api/status", "GET");
    state.temperature = data.temperature;
    state.humidity = data.humidity;
    state.alarmHour = data.alarmHour;
    state.alarmMinute = data.alarmMinute;
    state.alarmEnabled = data.alarmEnabled;
    state.alarmRinging = data.alarmRinging;
    state.is24Hour = data.is24Hour;
    state.displayMode = data.displayMode;

    renderClockDigits(data.hour, data.minute, data.second);
    el.clockDate.textContent = `ESP8266 (${data.ip}) · NTP 실시간 동기화 중`;
    updateUI();
  } catch (err) {
    el.connDot.classList.remove("connected");
    el.statusBanner.classList.remove("connected");
    el.statusText.textContent = `연결 지연 (${state.deviceIp}) — 같은 403CLASS Wi-Fi인지 확인하세요.`;
  }
}

// 시뮬레이션 모드 1초 틱
function runSimulationTick() {
  if (!state.isSimulation) return;
  const now = new Date();
  const h = now.getHours();
  const m = now.getMinutes();
  const s = now.getSeconds();

  const days = ["일", "월", "화", "수", "목", "금", "토"];
  el.clockDate.textContent = `${now.getFullYear()}년 ${now.getMonth() + 1}월 ${now.getDate()}일 ${days[now.getDay()]}요일 · 로컬 브라우저 시뮬레이션`;

  renderClockDigits(h, m, s);

  // 알람 트리거 체크
  if (state.alarmEnabled && !state.alarmRinging) {
    if (h === state.alarmHour && m === state.alarmMinute && state.lastTriggeredMin !== m) {
      state.alarmRinging = true;
      state.lastTriggeredMin = m;
    }
  }

  if (state.alarmRinging) {
    playBrowserBeep();
  }

  updateUI();
}

// 이벤트 바인딩
el.connectBtn.addEventListener("click", async () => {
  const ip = el.espIpInput.value.trim();
  if (!ip) return alert("ESP8266의 IP 주소를 입력하세요.");
  state.deviceIp = ip;
  state.isSimulation = false;
  el.statusText.textContent = `${ip} 기기에 연결 시도 중...`;

  try {
    await pollHardwareStatus();
    el.connDot.classList.add("connected");
    el.statusBanner.classList.add("connected");
    el.statusText.textContent = `실물 ESP8266 연결됨 (${ip}) — 모든 제어가 하드웨어에 실시간 반영됩니다.`;
  } catch (e) {
    alert("기기에 연결할 수 없습니다. 동일 Wi-Fi(403CLASS) 연결 여부와 IP를 확인하세요.");
  }
});

el.demoModeBtn.addEventListener("click", () => {
  state.isSimulation = true;
  el.connDot.classList.remove("connected");
  el.statusBanner.classList.remove("connected");
  el.statusText.textContent = "시뮬레이션 모드 실행 중 — 실물 기기 없이 대시보드 기능을 테스트할 수 있습니다.";
  runSimulationTick();
});

el.toggle24Btn.addEventListener("click", async () => {
  state.is24Hour = !state.is24Hour;
  if (!state.isSimulation) {
    await sendHardwareRequest(`/api/mode?is24Hour=${state.is24Hour ? 1 : 0}`, "POST");
  }
  updateUI();
});

el.toggleDisplayModeBtn.addEventListener("click", async () => {
  state.displayMode = state.displayMode === 1 ? 0 : 1;
  if (!state.isSimulation) {
    await sendHardwareRequest(`/api/mode?displayMode=${state.displayMode}`, "POST");
  }
  updateUI();
});

el.saveAlarmBtn.addEventListener("click", async () => {
  const h = parseInt(el.alarmHour.value, 10);
  const m = parseInt(el.alarmMinute.value, 10);
  if (isNaN(h) || h < 0 || h > 23 || isNaN(m) || m < 0 || m > 59) {
    return alert("올바른 시각(시: 0~23, 분: 0~59)을 입력하세요.");
  }
  state.alarmHour = h;
  state.alarmMinute = m;
  state.alarmEnabled = true;
  state.lastTriggeredMin = -1;

  if (!state.isSimulation) {
    await sendHardwareRequest(`/api/alarm?hour=${h}&minute=${m}&enabled=1`, "POST");
  }
  updateUI();
});

el.alarmToggle.addEventListener("change", async (e) => {
  state.alarmEnabled = e.target.checked;
  if (!state.alarmEnabled) state.alarmRinging = false;

  if (!state.isSimulation) {
    await sendHardwareRequest(`/api/alarm?enabled=${state.alarmEnabled ? 1 : 0}`, "POST");
  }
  updateUI();
});

el.testBuzzerBtn.addEventListener("click", async () => {
  if (state.isSimulation) {
    playBrowserBeep();
    setTimeout(playBrowserBeep, 200);
  } else {
    await sendHardwareRequest("/api/buzzer?action=test", "POST");
  }
});

el.stopAlarmBtn.addEventListener("click", async () => {
  state.alarmRinging = false;
  if (!state.isSimulation) {
    await sendHardwareRequest("/api/buzzer?action=stop", "POST");
  }
  updateUI();
});

// 초기 구동
updateUI();
runSimulationTick();
setInterval(runSimulationTick, 1000);
setInterval(pollHardwareStatus, 1000);
