// Page of the OS at http://<device IP>/ (in the language of the device): apps, installing, time zone.
#pragma once

const char OS_HTML[] PROGMEM = R"rawliteral(<!DOCTYPE html>
<html lang="en">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>Lernilo OS</title>
<style>
  :root { --fg:#111; --mut:#666; --line:#ddd; --bg:#fafafa; --warn:#b00020; }
  * { box-sizing:border-box; }
  body { margin:0; font:16px/1.4 system-ui, -apple-system, "Segoe UI", sans-serif; color:var(--fg); background:var(--bg); }
  header { background:#111; color:#fff; padding:12px 16px; }
  header h1 { font-size:18px; margin:0; }
  main { max-width:760px; margin:0 auto; padding:16px; }
  section { background:#fff; border:1px solid var(--line); border-radius:10px; padding:14px; margin-bottom:16px; }
  h2 { font-size:15px; margin:0 0 10px; }
  button, select, input { font:inherit; }
  button { border:1px solid #111; background:#fff; border-radius:6px; padding:6px 14px; cursor:pointer; }
  select, input[type=text] { border:1px solid #bbb; border-radius:6px; padding:7px 9px; background:#fff; max-width:100%; }
  .row { display:flex; flex-wrap:wrap; gap:8px; align-items:center; margin-top:10px; }
  .app { display:grid; grid-template-columns:1fr auto auto; gap:8px 12px; align-items:center; border-top:1px solid #eee; padding:10px 0; }
  .app b { overflow-wrap:anywhere; }
  .hint { color:var(--mut); font-size:14px; }
  .err { color:var(--warn); }
</style>
</head>
<body>
<header><h1>Lernilo OS</h1></header>
<main>
  <section>
    <h2 data-t="apps"></h2>
    <div id="list" class="hint">…</div>
  </section>
  <section>
    <h2 data-t="install"></h2>
    <p class="hint" data-t="howto"></p>
    <div class="row">
      <label><span data-t="key"></span> <input type="text" id="key" size="8" maxlength="6" inputmode="numeric" autocomplete="off"></label>
      <span class="hint" data-t="seekey"></span>
    </div>
    <div class="row"><input type="file" id="folder" webkitdirectory data-label="folder"></div>
    <p id="msg" aria-live="polite"></p>
  </section>
  <section>
    <h2 data-t="clock"></h2>
    <div class="row" style="margin-top:0">
      <select id="tz" data-label="zone"></select>
      <button id="tzsave" data-t="setzone"></button>
      <span class="hint" id="devtime"></span>
    </div>
  </section>
</main>
<script>
const $ = id => document.getElementById(id);
// Texts: Esperanto, English, Vietnamese, Simplified Chinese, Traditional Chinese, Korean
const LANGS = ['eo', 'en', 'vi', 'zh-Hans', 'zh-Hant', 'ko'];
const TEXTS = {
  apps: ["Apoj", "Apps", "Ứng dụng", "应用", "應用程式", "앱"],
  loading: ["Ŝargante…", "Loading…", "Đang tải…", "正在加载…", "正在載入…", "불러오는 중…"],
  install: ["Instali aŭ ĝisdatigi apon", "Install or update an app", "Cài đặt hoặc cập nhật ứng dụng", "安装或更新应用", "安裝或更新應用程式", "앱 설치 또는 업데이트"],
  howto: ["Elektu la dosierujon de la apo (kun main.lua kaj app.txt). La nomo de la dosierujo estas la nomo de la apo.", "Choose the folder of the app (with main.lua and app.txt). The folder name is the name of the app.", "Chọn thư mục của ứng dụng (có main.lua và app.txt). Tên thư mục là tên của ứng dụng.", "选择应用所在的文件夹（包含 main.lua 和 app.txt）。文件夹名就是应用名。", "選擇應用程式的資料夾（包含 main.lua 和 app.txt）。資料夾名稱就是應用程式名稱。", "앱 폴더를 선택하세요 (main.lua와 app.txt 포함). 폴더 이름이 앱 이름이 됩니다."],
  key: ["Ŝlosilo", "Key", "Mã", "密钥", "金鑰", "키"],
  seekey: ["(vidu Agordoj en la aparato)", "(see Settings on the device)", "(xem Cài đặt trên máy)", "（见设备上的“设置”）", "（見裝置上的「設定」）", "(기기의 설정에서 확인)"],
  folder: ["Dosierujo de la apo", "Folder of the app", "Thư mục của ứng dụng", "应用文件夹", "應用程式資料夾", "앱 폴더"],
  clock: ["Horloĝo", "Clock", "Đồng hồ", "时钟", "時鐘", "시계"],
  zone: ["Horzono", "Time zone", "Múi giờ", "时区", "時區", "시간대"],
  setzone: ["Agordi horzonon", "Set time zone", "Đặt múi giờ", "设置时区", "設定時區", "시간대 설정"],
  noapps: ["Ankoraŭ neniu apo.", "No apps yet.", "Chưa có ứng dụng.", "还没有应用。", "還沒有應用程式。", "아직 앱이 없습니다."],
  open: ["Malfermi paĝon", "Open page", "Mở trang", "打开页面", "開啟頁面", "페이지 열기"],
  remove: ["Forigi", "Remove", "Xóa", "删除", "刪除", "삭제"],
  keyfirst: ["Unue tajpu la ŝlosilon.", "Type the key first.", "Hãy nhập mã trước.", "请先输入密钥。", "請先輸入金鑰。", "먼저 키를 입력하세요."],
  sure: ["Ĉu forigi \"%s\" kaj ĝiajn konservitajn datumojn de la aparato?", "Remove \"%s\" and its saved data from the device?", "Xóa \"%s\" và dữ liệu đã lưu của nó khỏi máy?", "要从设备中删除“%s”及其保存的数据吗？", "要從裝置中刪除「%s」及其儲存的資料嗎？", "기기에서 \"%s\" 앱과 저장된 데이터를 삭제할까요?"],
  removed: ["%s forigita.", "%s removed.", "Đã xóa %s.", "已删除 %s。", "已刪除 %s。", "%s 삭제됨."],
  error: ["Eraro: %s", "Error: %s", "Lỗi: %s", "错误：%s", "錯誤：%s", "오류: %s"],
  offline: ["Ne eblis konektiĝi al la aparato.", "Could not reach the device.", "Không kết nối được với máy.", "无法连接到设备。", "無法連線到裝置。", "기기에 연결할 수 없습니다."],
  nomain: ["main.lua mankas en la dosierujo", "there is no main.lua in the folder", "thư mục không có main.lua", "文件夹中没有 main.lua", "資料夾中沒有 main.lua", "폴더에 main.lua가 없습니다"],
  badname: ["la nomo de la dosierujo povas enhavi nur a-z, 0-9 kaj -", "the folder name may only contain a-z, 0-9 and -", "tên thư mục chỉ được có a-z, 0-9 và -", "文件夹名只能包含 a-z、0-9 和 -", "資料夾名稱只能包含 a-z、0-9 和 -", "폴더 이름에는 a-z, 0-9, - 만 쓸 수 있습니다"],
  sending: ["Sendante %s…", "Sending %s…", "Đang gửi %s…", "正在发送 %s…", "正在傳送 %s…", "보내는 중 %s…"],
  installed: ["Instalita ✓", "Installed ✓", "Đã cài đặt ✓", "已安装 ✓", "已安裝 ✓", "설치됨 ✓"],
  here: ["Ĉi tiu aparato: %s", "This computer or phone: %s", "Thiết bị này: %s", "当前设备：%s", "目前的裝置：%s", "지금 쓰는 기기: %s"],
  present: ["Nuna: %s", "Current: %s", "Hiện tại: %s", "当前：%s", "目前：%s", "현재: %s"],
  time: ["Horo en la aparato: %s", "Time on the Lernilo: %s", "Giờ trên Lernilo: %s", "Lernilo 上的时间：%s", "Lernilo 上的時間：%s", "Lernilo 시각: %s"],
  notime: ["La aparato ankoraŭ ne scias la horon.", "The device doesn't know the time yet.", "Máy chưa biết giờ.", "设备还不知道时间。", "裝置還不知道時間。", "기기가 아직 시각을 모릅니다."],
  zoneset: ["Horzono agordita ✓", "Time zone set ✓", "Đã đặt múi giờ ✓", "时区已设置 ✓", "時區已設定 ✓", "시간대 설정됨 ✓"],
};
const DEFAULT = LANGS.indexOf('en');
let lang = DEFAULT;
const tr = (k, v) => TEXTS[k][lang].replace('%s', () => v);
function translate() {
  document.documentElement.lang = LANGS[lang];
  for (const e of document.querySelectorAll('[data-t]')) e.textContent = tr(e.dataset.t);
  for (const e of document.querySelectorAll('[data-label]')) e.setAttribute('aria-label', tr(e.dataset.label));
}

function setMsg(text, err) { const m = $('msg'); m.textContent = text; m.className = err ? 'err' : ''; }
const url = (path, args) => path + '?' + new URLSearchParams({ key: $('key').value.trim(), ...args });

async function post(u, opts) {
  const r = await fetch(u, { method: 'POST', ...opts });
  const t = await r.text();
  if (!r.ok) throw new Error(t || r.status);
}

async function load() {
  try {
    const apps = await (await fetch('/api/apps', { cache: 'no-store' })).json();
    $('list').className = apps.length ? '' : 'hint';
    if (!apps.length) { $('list').textContent = tr('noapps'); return; }
    $('list').replaceChildren(...apps.map(a => {
      const row = document.createElement('div'), n = document.createElement('div'), b = document.createElement('b'), v = document.createElement('span');
      row.className = 'app';
      b.textContent = a.name;
      v.className = 'hint';
      v.textContent = ' ' + a.version;
      n.append(b, v);
      const page = document.createElement(a.page ? 'a' : 'span');
      if (a.page) { page.href = a.page; page.textContent = tr('open'); }
      const x = document.createElement('button');
      x.textContent = tr('remove');
      x.addEventListener('click', async () => {
        if (!$('key').value.trim()) { setMsg(tr('keyfirst'), true); $('key').focus(); return; }
        if (!confirm(tr('sure', a.name))) return;
        try { await post(url('/api/apps/remove', { app: a.id })); setMsg(tr('removed', a.name)); } catch (e) { setMsg(tr('error', e.message), true); }
        load();
      });
      row.append(n, page, x);
      return row;
    }));
  } catch (e) { $('list').className = 'err'; $('list').textContent = tr('offline'); }
}

$('folder').addEventListener('change', async e => {
  const all = [...e.target.files].map(f => ({ f, path: f.webkitRelativePath.split('/').slice(1).join('/') }))
    .filter(x => !x.path.startsWith('data/') && !x.path.split('/').some(p => p.startsWith('.')));
  const id = all.length ? all[0].f.webkitRelativePath.split('/')[0] : '';
  try {
    if (!all.some(x => x.path === 'main.lua')) throw new Error(tr('nomain'));
    if (!/^[a-z0-9-]{1,32}$/.test(id)) throw new Error(tr('badname'));
    for (const [i, x] of all.entries()) {
      setMsg(tr('sending', (i + 1) + ' / ' + all.length));
      const fd = new FormData();
      fd.append('file', x.f, 'dosiero');
      await post(url('/api/apps/file', { app: id, path: x.path }), { body: fd });
    }
    await post(url('/api/apps/finish', { app: id }), { headers: { 'Content-Type': 'text/plain' }, body: all.map(x => x.path).join('\n') });
    setMsg(tr('installed'));
    load();
  } catch (err) { setMsg(tr('error', err.message), true); }
  e.target.value = '';
});

// ----- time zone -----
// IANA zone -> POSIX TZ string (what the device understands).
const ZONES = {
  'UTC': 'UTC0',
  'Europe/London': 'GMT0BST,M3.5.0/1,M10.5.0', 'Europe/Dublin': 'IST-1GMT0,M10.5.0,M3.5.0/1',
  'Europe/Lisbon': 'WET0WEST,M3.5.0/1,M10.5.0',
  'Europe/Paris': 'CET-1CEST,M3.5.0,M10.5.0/3', 'Europe/Berlin': 'CET-1CEST,M3.5.0,M10.5.0/3',
  'Europe/Amsterdam': 'CET-1CEST,M3.5.0,M10.5.0/3', 'Europe/Madrid': 'CET-1CEST,M3.5.0,M10.5.0/3',
  'Europe/Rome': 'CET-1CEST,M3.5.0,M10.5.0/3', 'Europe/Warsaw': 'CET-1CEST,M3.5.0,M10.5.0/3',
  'Europe/Stockholm': 'CET-1CEST,M3.5.0,M10.5.0/3', 'Europe/Zurich': 'CET-1CEST,M3.5.0,M10.5.0/3',
  'Europe/Prague': 'CET-1CEST,M3.5.0,M10.5.0/3', 'Europe/Budapest': 'CET-1CEST,M3.5.0,M10.5.0/3',
  'Europe/Helsinki': 'EET-2EEST,M3.5.0/3,M10.5.0/4', 'Europe/Kyiv': 'EET-2EEST,M3.5.0/3,M10.5.0/4',
  'Europe/Athens': 'EET-2EEST,M3.5.0/3,M10.5.0/4', 'Europe/Istanbul': '<+03>-3', 'Europe/Moscow': 'MSK-3',
  'Asia/Dubai': '<+04>-4', 'Asia/Kolkata': 'IST-5:30', 'Asia/Bangkok': '<+07>-7', 'Asia/Jakarta': 'WIB-7',
  'Asia/Shanghai': 'CST-8', 'Asia/Hong_Kong': 'HKT-8', 'Asia/Taipei': 'CST-8', 'Asia/Singapore': '<+08>-8',
  'Asia/Seoul': 'KST-9', 'Asia/Tokyo': 'JST-9',
  'Australia/Perth': 'AWST-8', 'Australia/Brisbane': 'AEST-10',
  'Australia/Sydney': 'AEST-10AEDT,M10.1.0,M4.1.0/3', 'Australia/Melbourne': 'AEST-10AEDT,M10.1.0,M4.1.0/3',
  'Pacific/Auckland': 'NZST-12NZDT,M9.5.0,M4.1.0/3',
  'America/Sao_Paulo': '<-03>3', 'America/Argentina/Buenos_Aires': '<-03>3', 'America/Mexico_City': 'CST6',
  'America/New_York': 'EST5EDT,M3.2.0,M11.1.0', 'America/Toronto': 'EST5EDT,M3.2.0,M11.1.0',
  'America/Chicago': 'CST6CDT,M3.2.0,M11.1.0', 'America/Denver': 'MST7MDT,M3.2.0,M11.1.0',
  'America/Phoenix': 'MST7', 'America/Los_Angeles': 'PST8PDT,M3.2.0,M11.1.0',
  'America/Vancouver': 'PST8PDT,M3.2.0,M11.1.0', 'America/Anchorage': 'AKST9AKDT,M3.2.0,M11.1.0',
  'Pacific/Honolulu': 'HST10',
};

// Fixed offset for zones not in the list (no daylight saving).
function fixedOffsetTz() {
  const off = new Date().getTimezoneOffset();  // minutes west of UTC
  const sign = off <= 0 ? '+' : '-';
  const a = Math.abs(off), h = Math.floor(a / 60), m = a % 60;
  const name = `<${sign}${String(h).padStart(2, '0')}${m ? String(m).padStart(2, '0') : ''}>`;
  return name + (off / 60 >= 0 ? '' : '-') + h + (m ? ':' + String(m).padStart(2, '0') : '');
}

function browserTz() {
  const zone = Intl.DateTimeFormat().resolvedOptions().timeZone;
  return ZONES[zone] ? { zone, tz: ZONES[zone] } : { zone: zone || '?', tz: fixedOffsetTz() };
}

async function postTz(tz) {
  const r = await fetch('/api/tz', { method: 'POST', headers: { 'Content-Type': 'text/plain' }, body: tz });
  if (!r.ok) throw new Error(await r.text());
}

async function loadSettings() {
  try {
    const r = await fetch('/api/settings', { cache: 'no-store' });
    const s = Object.fromEntries((await r.text()).split('\n').filter(Boolean).map(l => [l.slice(0, l.indexOf('=')), l.slice(l.indexOf('=') + 1)]));
    lang = LANGS.indexOf(s.lang);
    if (lang < 0) lang = DEFAULT;
    translate();
    const sel = $('tz');
    const b = browserTz();
    const opts = [[b.tz, tr('here', b.zone)]];
    for (const [z, tz] of Object.entries(ZONES)) opts.push([tz, z]);
    if (s.tz && !opts.some(o => o[0] === s.tz)) opts.unshift([s.tz, tr('present', s.tz)]);
    sel.replaceChildren(...opts.map(([v, l]) => new Option(l, v)));
    sel.value = s.tz || b.tz;
    $('devtime').textContent = s.time ? tr('time', s.time) : tr('notime');
    if (!s.tz) { await postTz(b.tz); setTimeout(loadSettings, 1500); }  // first visit: use this browser's zone
  } catch (e) { $('devtime').textContent = ''; }
}

$('tzsave').addEventListener('click', async () => {
  try { await postTz($('tz').value); setTimeout(loadSettings, 1000); setMsg(tr('zoneset')); }
  catch (e) { setMsg(tr('error', e.message), true); }
});

translate();
loadSettings().then(load);  // first the language
</script>
</body>
</html>
)rawliteral";
