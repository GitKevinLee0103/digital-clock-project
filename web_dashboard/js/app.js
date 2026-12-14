/**
 * KevinLee의 IoT 허브 - ESP8266 스마트 디지털 시계 웹 제어 로직 (v4)
 * 로컬 index.html(file://) 환경에서도 브라우저 CORS 차단이 발생하지 않도록
 * 모든 제어 명령을 단순 GET 요청(Simple Request)으로 즉시 전송합니다.
 */

const state = {
  isSimulation: true,
  deviceIp: "172.20.10.3",
  is24Hour: true,
  displayMode: 1,
  alarmHour: 7,
  alarmMinute: 0,
  alarmEnabled: false,
  alarmRinging: false,
  temperature: 24.2,
  humidity: 46.0,
  lastTriggeredKey: "",
  syncLockUntil: 0,
  pollAbortCtrl: null
};

const el = {
  connDot: document.getElementById("connDot"),
  espIpInput: document.getElementById("espIpInput"),
  connectBtn: document.getElementById("connectBtn"),
  demoModeBtn: document.getElementById("demoModeBtn"),
  statusBanner: document.getElementById("statusBanner"),
  statusText: document.getElementById("statusText"),
  alarmAlertBanner: document.getElementById("alarmAlertBanner"),
  stopAlarmBtn: document.getElementById("stopAlarmBtn"),
  forceStopBtn: document.getElementById("forceStopBtn"),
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

function playBrowserBeep(duration = 0.14) {
  try {
    const AudioCtx = window.AudioContext || window.webkitAudioContext;
    const ctx = new AudioCtx();
    const osc = ctx.createOscillator();
    const gain = ctx.createGain();
    osc.type = "square";
    osc.frequency.setValueAtTime(920, ctx.currentTime);
    gain.gain.setValueAtTime(0.08, ctx.currentTime);
    osc.connect(gain);
    gain.connect(ctx.destination);
    osc.start();
    osc.stop(ctx.currentTime + duration);
  } catch (e) {}
}

function pad2(num) {
  return String(num).padStart(2, "0");
}

function applyServerState(data) {
  state.temperature = data.temperature;
  state.humidity = data.humidity;
  state.alarmHour = data.alarmHour;
  state.alarmMinute = data.alarmMinute;
  state.alarmEnabled = Boolean(data.alarmEnabled);
  state.alarmRinging = Boolean(data.alarmRinging);
  state.is24Hour = Boolean(data.is24Hour);
  state.displayMode = Number(data.displayMode);
}

function updateUI() {
  el.formatBadge.textContent = state.is24Hour ? "24시간제" : "12시간제";
  el.toggleDisplayModeBtn.textContent =
    state.displayMode === 1
      ? "표시 모드: 시계 + 온·습도 순환"
      : "표시 모드: 시계 전용 고정";

  el.tempValue.textContent = Number(state.temperature).toFixed(1);
  el.humValue.textContent = Number(state.humidity).toFixed(1);

  el.tempComment.textContent =
    state.temperature > 27 ? "실내 온도가 다소 높음" :
    state.temperature < 18 ? "실내 온도가 다소 낮음" : "쾌적한 실내 온도";

  el.humComment.textContent =
    state.humidity > 65 ? "습도가 높음 (환기 권장)" :
    state.humidity < 35 ? "실내가 건조함" : "적정 습도 유지 중";

  el.alarmDisplay.textContent = `${pad2(state.alarmHour)}:${pad2(state.alarmMinute)}`;
  el.alarmToggle.checked = state.alarmEnabled;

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

// 단순 GET 요청으로 명령 즉시 전송 (CORS 프리플라이트 차단 완전 우회)
async function sendPriorityCommand(endpoint) {
  if (state.pollAbortCtrl) {
    state.pollAbortCtrl.abort();
    state.pollAbortCtrl = null;
  }
  state.syncLockUntil = Date.now() + 2500;

  const url = `http://${state.deviceIp}${endpoint}&_t=${Date.now()}`;

  // 1차: fetch GET 요청으로 즉시 전송 및 응답 수신
  try {
    const controller = new AbortController();
    const timer = setTimeout(() => controller.abort(), 3000);
    const res = await fetch(url, {
      method: "GET",
      cache: "no-store",
      signal: controller.signal
    });
    clearTimeout(timer);
    if (res.ok) {
      const data = await res.json();
      applyServerState(data);
      updateUI();
      return;
    }
  } catch (err) {
    // 2차 폴백: 브라우저 보안 정책으로 fetch 응답 읽기가 막힌 경우에도 핑(Image)으로 신호 강제 전달
    const ping = new Image();
    ping.src = url;
  }
}

async function pollHardwareStatus(force = false) {
  if (state.isSimulation) return;
  if (!force && Date.now() < state.syncLockUntil) return;

  if (state.pollAbortCtrl) {
    state.pollAbortCtrl.abort();
  }
  state.pollAbortCtrl = new AbortController();
  const timer = setTimeout(() => {
    if (state.pollAbortCtrl) state.pollAbortCtrl.abort();
  }, 2500);

  try {
    const url = `http://${state.deviceIp}/api/status?_t=${Date.now()}`;
    const res = await fetch(url, {
      method: "GET",
      cache: "no-store",
      signal: state.pollAbortCtrl.signal
    });
    clearTimeout(timer);
    if (!res.ok) throw new Error("기기 응답 오류");
    const data = await res.json();

    renderClockDigits(data.hour, data.minute, data.second);
    el.clockDate.textContent = `ESP8266 (${data.ip}) · NTP 실시간 동기화 중`;

    if (force || Date.now() >= state.syncLockUntil) {
      applyServerState(data);
      updateUI();
    }
  } catch (err) {
    clearTimeout(timer);
    if (err.name === "AbortError") return;
    el.connDot.classList.remove("connected");
    el.statusBanner.classList.remove("connected");
    el.statusText.textContent = `연결 지연 (${state.deviceIp}) — 같은 Wi-Fi인지 확인하세요.`;
  }
}

function runSimulationTick() {
  if (!state.isSimulation) return;
  const now = new Date();
  const h = now.getHours();
  const m = now.getMinutes();
  const s = now.getSeconds();

  const days = ["일", "월", "화", "수", "목", "금", "토"];
  el.clockDate.textContent = `${now.getFullYear()}년 ${now.getMonth() + 1}월 ${now.getDate()}일 ${days[now.getDay()]}요일 · 로컬 브라우저 시뮬레이션`;

  renderClockDigits(h, m, s);

  const triggerKey = `${pad2(state.alarmHour)}:${pad2(state.alarmMinute)}`;
  if (state.alarmEnabled && !state.alarmRinging) {
    if (h === state.alarmHour && m === state.alarmMinute && state.lastTriggeredKey !== triggerKey) {
      state.alarmRinging = true;
      state.lastTriggeredKey = triggerKey;
    }
  }

  if (state.alarmRinging) {
    playBrowserBeep();
  }

  updateUI();
}

async function stopAlarmAction() {
  state.alarmRinging = false;
  state.lastTriggeredKey = `${pad2(state.alarmHour)}:${pad2(state.alarmMinute)}`;
  updateUI();

  if (!state.isSimulation) {
    await sendPriorityCommand("/api/buzzer?action=stop");
  }
}

el.connectBtn.addEventListener("click", async () => {
  const ip = el.espIpInput.value.trim();
  if (!ip) return alert("ESP8266의 IP 주소를 입력하세요.");
  state.deviceIp = ip;
  state.isSimulation = false;
  state.syncLockUntil = 0;
  el.statusText.textContent = `${ip} 기기에 연결 시도 중...`;

  await pollHardwareStatus(true);
  el.connDot.classList.add("connected");
  el.statusBanner.classList.add("connected");
  el.statusText.textContent = `실물 ESP8266 연결됨 (${ip}) — 모든 제어가 하드웨어에 실시간 반영됩니다.`;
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
  updateUI();
  if (!state.isSimulation) {
    await sendPriorityCommand(`/api/mode?is24Hour=${state.is24Hour ? 1 : 0}`);
  }
});

el.toggleDisplayModeBtn.addEventListener("click", async () => {
  state.displayMode = state.displayMode === 1 ? 0 : 1;
  updateUI();
  if (!state.isSimulation) {
    await sendPriorityCommand(`/api/mode?displayMode=${state.displayMode}`);
  }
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
  state.alarmRinging = false;
  state.lastTriggeredKey = "";
  updateUI();

  if (!state.isSimulation) {
    await sendPriorityCommand(`/api/alarm?hour=${h}&minute=${m}&enabled=1`);
  }
});

el.alarmToggle.addEventListener("change", async (e) => {
  state.alarmEnabled = e.target.checked;
  if (!state.alarmEnabled) {
    state.alarmRinging = false;
  } else {
    state.lastTriggeredKey = "";
  }
  updateUI();

  if (!state.isSimulation) {
    await sendPriorityCommand(`/api/alarm?enabled=${state.alarmEnabled ? 1 : 0}`);
  }
});

el.testBuzzerBtn.addEventListener("click", async () => {
  if (state.isSimulation) {
    playBrowserBeep(0.18);
  } else {
    await sendPriorityCommand("/api/buzzer?action=test");
  }
});

el.stopAlarmBtn.addEventListener("click", stopAlarmAction);
el.forceStopBtn.addEventListener("click", stopAlarmAction);

updateUI();
runSimulationTick();
setInterval(runSimulationTick, 1000);
setInterval(() => pollHardwareStatus(false), 1200);
