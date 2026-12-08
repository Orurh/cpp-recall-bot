// Standalone UI SIMULATION: fake API, synthetic identity, no database or external network.
// Node 22+ and Chromium. Run inside an isolated network namespace for strict egress isolation.
import assert from 'node:assert/strict';
import { createServer } from 'node:http';
import { mkdir, mkdtemp, readFile, writeFile } from 'node:fs/promises';
import { tmpdir } from 'node:os';
import path from 'node:path';
import { launchChromium } from './browser_launch.mjs';
import { checkCodingReports } from './browser_coding_check_checks.mjs';
import { checkDelayedPractice } from './browser_delayed_practice_checks.mjs';
import { checkCppCurriculum, curriculumResponse } from './browser_cpp_curriculum_checks.mjs';

const artifacts = process.env.CPP_RECALL_UI_ARTIFACTS || await mkdtemp(path.join(tmpdir(), 'cpp-recall-coding-ui-'));
await mkdir(artifacts, { recursive: true });
const calls = [], errors = [];
const fixture = id => ({ user: { id, first_name: 'Проверка' }, feedback_admin: false,
  delayed_practice: [108,109].includes(id) ? {id:'raii_state_restore/v1', status:id===109 ? 'in_progress' : 'ready', familiar:id===109} : null,
  directions: id === 107 ? [{ id: 'cpp', title: 'C++ Engineering' }, { id: 'system_design', title: 'System Design' }] : [],
  summary: { xp: { total: 1000, next_reward: null }, skills: [], topics: [], due_review: 0,
    skill_mastery: { demonstrated: 0, retained: 0 }, unlocked_level: 3, adaptive_level: 3 },
  skills: [], topics: [], modes: [], levels: [], learning_routes: [],
  achievement_share_available: id === 110,
  friends_available: [211, 212].includes(id),
  friend_invite: id === 212 ? '0123456789abcdef0123456789abcdef' : null,
  rewards: { profile: { selected_frame: 'none', frames: [], showcase: [] }, presets: [], preset_slots: 0,
    newly_unlocked: [], catalog: [], achievements: id === 110 ? [
      { id: 'first_step', title: 'Первый шаг', description: 'Первая карточка.', tier: 'bronze',
        icon: 'step', completed: true, unseen: false, progress: 1, target: 1 },
      { id: 'explorer', title: 'Исследователь', description: '25 вопросов.', tier: 'bronze',
        icon: 'compass', completed: false, progress: 1, target: 25 },
    ] : [] },
  session: id === 301 ? null : { session_id: 88, phase: 'question' },
  saved_sessions: [{ id: 88, available: true, completed: 1, total: 5, topics: [], modes: [] }],
  coding_practice: { id: 'take_prefix', revision: 1, level: 3,
    available: id !== 103, reason: 'Сначала закрепи основы работы с вектором.' },
});
let recoveryResult = {};
let mixedActive = null;
const mixedSaved = new Map();
let linuxAvailable = true;
let helpStage = 0;
let helpOpened = false;
const helpQuestion = { id: 'help.test', public_id: 'CR-000001', content_revision: 'b'.repeat(64),
  level: 3, topic_title: 'C++', standard: 'C++23', text: 'Тест раскрытия',
  kind: 'code_reading', task: { type: 'single_choice', options: [{ id: 'a', text: 'Один' }, { id: 'b', text: 'Два' }] } };
function helpSession(id, phase) {
  const tokens = helpStage < 2 ? 1 : 0;
  const free = helpStage === 0 && !helpOpened;
  const revealed = phase === 'feedback' && helpOpened;
  const budget = { tokens: helpStage === 1 && helpOpened ? 0 : tokens, free_available: free,
    already_revealed: revealed, can_reveal: revealed || free || tokens > 0,
    token_cost: revealed || free ? 0 : tokens > 0 ? 1 : null };
  return { session_id: 501, subject_id: 'cpp', status: 'active', phase,
    ...(id === 501 ? { answer_reveal_budget: budget } : {}),
    progress: { question_number: helpStage + 1, session_goal: 3, completed: 0, attempt: 1,
      total_attempts: helpStage + (phase === 'feedback' ? 1 : 0) },
    ...(phase === 'question' ? { question: helpQuestion } : { feedback: {
      question_id: helpQuestion.id, content_revision: helpQuestion.content_revision, public_id: helpQuestion.public_id,
      correct: false, answer: 'Два', attempts: 1, answer_available: true, explanation_available: true,
      theory_available: true, answer_revealed: revealed, theory_viewed: revealed,
      ...(revealed ? { correct_answer: 'Один', explanation: 'Пример объяснения' } : {}),
    } }),
  };
}
const simulatedFriends = new Map();
const simulatedDiscovery = new Map();
const server = createServer(async (request, response) => {
  const url = new URL(request.url, 'http://localhost');
  if (url.pathname.startsWith('/api/v1/')) {
    const route = url.pathname.slice('/api/v1/'.length);
    const chunks = []; for await (const chunk of request) chunks.push(chunk);
    const body = JSON.parse(Buffer.concat(chunks).toString() || '{}');
    const id = Number(request.headers.authorization?.replace('tma fake-', ''));
    calls.push({ route, id, body });
    if ([501, 502].includes(id)) {
      let result;
      if (route === 'bootstrap') result = { ...fixture(id), session: null, saved_sessions: [],
        ...(id === 501 ? { help_token_balance: helpStage === 3 ? 1 : 0 } : {}) };
      if (route === 'sessions') { helpStage = 0; helpOpened = false; result = helpSession(id, 'question'); }
      if (route === 'session/answer') result = { session: helpSession(id, 'feedback') };
      if (route === 'session/theory' && body.kind === 'answer') {
        assert(helpStage < 2, 'disabled disclosure emitted a server request');
        helpOpened = true;
        result = { session: helpSession(id, 'feedback') };
      }
      if (route === 'session/next') {
        helpStage++;
        helpOpened = false;
        result = helpStage === 3 ? { status: 'completed', session_id: 501, subject_id: 'cpp',
          summary: fixture(id).summary, help_token_granted: true } : helpSession(id, 'question');
      }
      if (result) {
        response.writeHead(200, {'Content-Type':'application/json'});
        response.end(JSON.stringify(result)); return;
      }
    }
    if (route === 'subjects') {
      const linux = id === 401 && body.subject_id === 'linux';
      if (linux && !linuxAvailable) {
        response.writeHead(400, {'Content-Type':'application/json'});
        response.end(JSON.stringify({ message: 'Subject disabled' })); return;
      }
      const subjects = [{ id: 'cpp', title: 'C++ Engineering' }];
      if (id === 401 && linuxAvailable) subjects.push({ id: 'linux', title: 'Linux' });
      const data = { subjects, subject_id: linux ? 'linux' : 'cpp',
        summary: { ...fixture(id).summary, due_review: linux ? 7 : 0 },
        skills: linux ? [{ id: 'linux.process_io.descriptors', title: 'Дескрипторы', topic: 'linux.process_io' }] : [],
        topics: linux ? [{ id: 'linux.process_io', title: 'Процессы и ввод-вывод' }] : [],
        modes: linux ? ['theory', 'code'] : [],
        levels: linux ? [{ level: 1, question_count: 6, ready: true }] : [],
        recommendation: linux ? { plan: { new_shortage: false } } : null };
      response.writeHead(200, {'Content-Type':'application/json'});
      response.end(JSON.stringify(data)); return;
    }
    if (id === 401 && (route === 'sessions' || route === 'session/resume')) {
      const linux = route === 'sessions' ? body.subject_id === 'linux' : body.session_id === 402;
      const question = { id: linux ? 'linux.test' : 'cpp.test', public_id: 'CR-000001',
        content_revision: 'a'.repeat(64), level: 1, topic_title: linux ? 'Процессы' : 'C++',
        standard: linux ? 'Linux man-pages 6.15' : 'C++23', text: 'Тест',
        code: 'int fd = 1;', sample_language: linux ? 'c' : 'cpp',
        kind: 'code_reading', task: { type: 'single_choice', options: [{ id: 'a', text: 'Один' }, { id: 'b', text: 'Два' }] } };
      response.writeHead(200, {'Content-Type':'application/json'});
      const next = { session_id: linux ? 402 : 88, subject_id: linux ? 'linux' : 'cpp',
        status: 'active', phase: 'question', question, progress: { question_number: 1, session_goal: 3, completed: 0, attempt: 1 } };
      if (mixedActive && mixedActive.session_id !== next.session_id) mixedSaved.set(mixedActive.session_id, mixedActive);
      mixedSaved.delete(next.session_id);
      mixedActive = next;
      response.end(JSON.stringify(next));
      return;
    }
    if (id === 401 && route === 'bootstrap') {
      const data = fixture(id);
      data.session = mixedActive;
      data.saved_sessions = [...mixedSaved.values()].map(s => ({ id: s.session_id, subject_id: s.subject_id,
        available: true, completed: s.progress.completed, total: s.progress.session_goal, topics: [], modes: [] }));
      response.writeHead(200, {'Content-Type':'application/json'});
      response.end(JSON.stringify(data)); return;
    }
    if (route === 'friends') {
      if (body.action === 'discovery' || body.action === 'discovery_set') {
        if (body.action === 'discovery_set') simulatedDiscovery.set(id, body.enabled);
        response.writeHead(200, {'Content-Type':'application/json'});
        response.end(JSON.stringify({ enabled: simulatedDiscovery.get(id) || false })); return;
      }
      let friends = simulatedFriends.get(id) || [];
      let result = { friends };
      if (body.action === 'invite') result = { url: 'https://t.me/cpp_recall_bot?startapp=friend_0123456789abcdef0123456789abcdef' };
      if (body.action === 'accept') {
        friends = [{ id: '42' }];
        simulatedFriends.set(id, friends);
        result = { friends };
      }
      if (body.action === 'remove' || body.action === 'block') {
        simulatedFriends.set(id, []);
        result = { friends: [] };
      }
      response.writeHead(200, {'Content-Type':'application/json'});
      response.end(JSON.stringify(result)); return;
    }
    if (route === 'curriculum') {
      const result = curriculumResponse(body,id);
      response.writeHead(result.status || 200, {'Content-Type':'application/json'});
      response.end(JSON.stringify(result.data)); return;
    }
    if (route === 'session/result' && id === 301) {
      response.writeHead(200, {'Content-Type': 'application/json'});
      response.end(JSON.stringify(recoveryResult)); return;
    }
    const data = route === 'system-design/bootstrap' ? { statistics: { started: 0, completed: 0, in_progress: 0 },
      module: { title: 'Тестовый вводный модуль', completed: false },
      case: { title: 'Тестовый кейс', brief: 'Синтетические данные проверки интерфейса.', available: false }, history: [] }
      : route === 'system-design/current' ? { session: null }
      : route === 'bootstrap' ? fixture(id)
      : route === 'rewards/showcase' ? { showcase: body.achievement_ids }
      : route === 'rewards/share' ? { url: 'https://t.me/cpp_recall_bot?startapp=medal', text: 'Первый шаг', kind: 'achievement' }
      : route === 'daily' ? { status: 'unavailable', timezone: 'UTC', local_day: '2026-11-05' } : {};
    response.writeHead(200, { 'Content-Type': 'application/json' }); response.end(JSON.stringify(data)); return;
  }
  const files = { '/': ['index.html', 'text/html'], '/app.js': ['app.js', 'text/javascript'],
    '/coding-practice.js': ['coding-practice.js', 'text/javascript'], '/style.css': ['style.css', 'text/css'],
    '/coding-check.js': ['coding-check.js', 'text/javascript'], '/coding-check-cases.json': ['coding-check-cases.json', 'application/json'],
    '/system-design.js': ['system-design.js', 'text/javascript'] };
  const file = files[url.pathname];
  if (!file) { response.writeHead(404); response.end(); return; }
  response.writeHead(200, { 'Content-Type': file[1] }); response.end(await readFile(path.join('docs/miniapp', file[0])));
});
await new Promise(resolve => server.listen(0, '127.0.0.1', resolve));
const origin = `http://127.0.0.1:${server.address().port}/`;
let browser, ws;
const pending = new Map(); let sequence = 0;
const pause = ms => new Promise(resolve => setTimeout(resolve, ms));
const until = async (check, description, timeoutMs = 10000) => {
  const deadline = Date.now() + timeoutMs;
  while (Date.now() < deadline) { try { if (await check()) return; } catch {} await pause(40); }
  throw new Error(`Timed out: ${description}`);
};
try {
  const launched = await launchChromium(artifacts);
  browser = launched.browser;
  const debugPort = launched.port;
  const target = await (await fetch(`http://127.0.0.1:${debugPort}/json/new?about:blank`, { method: 'PUT' })).json();
  ws = new WebSocket(target.webSocketDebuggerUrl);
  await new Promise((resolve, reject) => { ws.addEventListener('open', resolve, { once: true }); ws.addEventListener('error', reject, { once: true }); });
  ws.addEventListener('message', ({ data }) => {
    const message = JSON.parse(data);
    if (message.id) {
      const item = pending.get(message.id); if (!item) return;
      pending.delete(message.id); clearTimeout(item.timer);
      if (message.error) item.reject(new Error(JSON.stringify(message.error))); else item.resolve(message.result);
    } else if (message.method === 'Runtime.exceptionThrown') errors.push(message.params.exceptionDetails);
  });
  const send = (method, params = {}) => new Promise((resolve, reject) => {
    const id = ++sequence;
    const timer = setTimeout(() => { pending.delete(id); reject(new Error(`CDP timeout: ${method}`)); }, 10000);
    pending.set(id, { resolve, reject, timer }); ws.send(JSON.stringify({ id, method, params }));
  });
  const evaluate = async expression => {
    const result = await send('Runtime.evaluate', { expression, returnByValue: true, awaitPromise: true });
    if (result.exceptionDetails) throw new Error(JSON.stringify(result.exceptionDetails));
    return result.result.value;
  };
  await send('Runtime.enable'); await send('Page.enable'); await send('Network.enable');
  await send('Network.setBlockedURLs', { urls: ['https://*', 'http://telegram.org/*'] });
  await send('Page.addScriptToEvaluateOnNewDocument', { source: `
    const params = new URL(location.href).searchParams;
    const user = Number(params.get('user') || 101);
    window.Telegram = { WebApp: { initData: 'fake-' + user, colorScheme: 'dark',
      ready() {}, expand() {}, setHeaderColor() {}, setBackgroundColor() {},
      onEvent(name, callback) { if (name === 'themeChanged') window.__codingTheme = callback; },
      enableClosingConfirmation() {}, disableClosingConfirmation() {},
      BackButton: { show() {}, hide() {}, onClick(callback) { window.__codingBack = callback; } } } };
    if (params.has('blocked')) {
      Storage.prototype.setItem = function() { throw new DOMException('Blocked', 'SecurityError'); };
    }
    if (params.has('readblocked')) {
      window.__realGetItem = Storage.prototype.getItem;
      Storage.prototype.getItem = function(key) {
        if (key.startsWith('cpp-recall-coding-v1:')) throw new DOMException('Read blocked', 'SecurityError');
        return window.__realGetItem.call(this, key);
      };
    }
    Object.defineProperty(navigator, 'clipboard', { configurable: true, value: {
      writeText: async () => { throw new DOMException('Denied', 'NotAllowedError'); } } });
  ` });
  const home = () => until(() => evaluate('!document.getElementById("home").hidden'), 'home');
  const open = async () => {
    await evaluate('document.getElementById("open-coding").click()');
    await until(() => evaluate('!document.getElementById("coding").hidden'), 'coding workspace');
  };
  const recoveryMeasurements = [];
  const checkRecovery = async state => {
    for (const width of [390, 768, 1440]) {
      await send('Emulation.setDeviceMetricsOverride', { width, height: 1000, deviceScaleFactor: 1, mobile: width < 600 });
      await evaluate('window.scrollTo(0,0)');
      const recovery = await evaluate(`(() => {
        const button = document.getElementById('coding-recover');
        const rect = button.getBoundingClientRect();
        return { visible: !button.hidden, height: rect.height, width: rect.width };
      })()`);
      assert(recovery.visible && recovery.height >= 44, `${state} recovery target ${width}: ${JSON.stringify(recovery)}`);
      assert.equal(await evaluate('document.documentElement.scrollWidth <= innerWidth'), true, `${state} overflow ${width}`);
      recoveryMeasurements.push({ state, viewportWidth: width, ...recovery });
      const shot = await send('Page.captureScreenshot', { format: 'png', captureBeyondViewport: true,
        clip: { x: 0, y: 0, width, height: await evaluate('document.documentElement.scrollHeight'), scale: 1 } });
      await writeFile(path.join(artifacts, `coding-recovery-${state}-${width}.png`), Buffer.from(shot.data, 'base64'));
    }
  };
  const input = code => evaluate(`{
    const field = document.getElementById('coding-draft'); field.value = ${JSON.stringify(code)};
    field.dispatchEvent(new Event('input', { bubbles: true }));
  }`);
  const key = 'cpp-recall-coding-v1:101:take_prefix:1';
  await send('Page.navigate', { url: origin }); await home();
  assert.equal(await evaluate('document.getElementById("stat-xp").textContent'), '1000');
  // Capture actual headless Chromium layout with a synthetic Telegram identity.
  // This checks rendering, not real Telegram authentication or user data.
  for (const theme of ['dark', 'light']) {
    await evaluate(`{
      const colors = ${JSON.stringify({dark:{bg:'#17212b',surface:'#232e3c',text:'#f5f5f5',link:'#73a9ff'},light:{bg:'#ffffff',surface:'#f0f2f5',text:'#1f2937',link:'#245ea8'}})}[${JSON.stringify(theme)}];
      for (const [name,value] of Object.entries({'bg-color':colors.bg,'secondary-bg-color':colors.surface,'text-color':colors.text,'link-color':colors.link}))
        document.documentElement.style.setProperty('--tg-theme-'+name,value);
      window.Telegram.WebApp.colorScheme=${JSON.stringify(theme)};
      window.__codingTheme();
    }`);
    for (const width of [390, 430]) {
      await send('Emulation.setDeviceMetricsOverride', { width, height: 900, deviceScaleFactor: 1, mobile: true });
      await evaluate('window.scrollTo(0,0)');
      const homeLayout = await evaluate(`(() => ({
        overflow: document.documentElement.scrollWidth > innerWidth,
        chart: Boolean(document.querySelector('#skill-map-chart svg[role="img"]')),
        tabs: document.querySelectorAll('#main-tabs .tab-button:not([hidden])').length,
        mainActionHeight: document.getElementById('quick-start').getBoundingClientRect().height
      }))()`);
      assert.equal(homeLayout.overflow, false, `home overflow ${width}/${theme}`);
      assert.equal(homeLayout.chart, true, 'skill graph must render an accessible SVG');
      assert.equal(homeLayout.tabs, 3, 'learner navigation should expose 3 tabs');
      assert(homeLayout.mainActionHeight >= 44, `main CTA touch target ${width}/${theme}`);
      const screenshot = await send('Page.captureScreenshot', { format: 'png', captureBeyondViewport: true });
      await writeFile(path.join(artifacts, `home-${width}-${theme}.png`), Buffer.from(screenshot.data, 'base64'));
    }
  }
  await open();
  assert.equal(await evaluate('document.activeElement.id'), 'coding-title');
  assert.equal(await evaluate('document.getElementById("coding-help").hidden'), true);
  assert.equal(await evaluate('document.getElementById("coding-solution").hidden'), true);
  const malicious = '// <img src=x onerror="window.__executed=true">\nstd::vector<int> TakePrefix(std::vector<int>& pending, std::size_t limit) { return {}; }';
  await input(malicious);
  await evaluate('document.getElementById("coding-show-help").click()');
  assert.equal(await evaluate(`JSON.parse(localStorage.getItem('${key}')).helpOpened`), true);
  await send('Page.reload'); await home(); await open();
  assert.equal(await evaluate('document.getElementById("coding-draft").value'), malicious);
  assert.equal(await evaluate('document.getElementById("coding-help").hidden'), false);
  assert.equal(await evaluate('window.__executed === true'), false);
  assert.equal(await evaluate('document.getElementById("coding-solution").hidden'), true);
  await evaluate('document.getElementById("coding-copy").click()');
  await until(() => evaluate('document.getElementById("coding-export-status").textContent.includes("вручную")'), 'manual clipboard fallback');
  const exported = await evaluate('document.getElementById("coding-source").value');
  assert(exported.includes(malicious) && exported.includes('CheckCase('));
  assert.equal(await evaluate('document.getElementById("coding-source").readOnly'), true);
  await evaluate('document.getElementById("coding-show-solution").click()');
  await send('Page.reload'); await home(); await open();
  assert.equal(await evaluate('document.getElementById("coding-solution").hidden'), false);

  // Two independent same-origin pages: a stale buffer must not silently replace newer storage.
  const otherTarget = await (await fetch(`http://127.0.0.1:${debugPort}/json/new?${encodeURIComponent(origin)}`, { method: 'PUT' })).json();
  const other = new WebSocket(otherTarget.webSocketDebuggerUrl);
  await new Promise((resolve, reject) => { other.addEventListener('open', resolve, { once: true }); other.addEventListener('error', reject, { once: true }); });
  let otherSequence = 0;
  const otherEvaluate = expression => new Promise((resolve, reject) => {
    const id = ++otherSequence;
    const timer = setTimeout(() => reject(new Error('Second page timeout')), 10000);
    const listener = ({ data }) => {
      const message = JSON.parse(data); if (message.id !== id) return;
      clearTimeout(timer); other.removeEventListener('message', listener);
      if (message.error || message.result?.exceptionDetails) reject(new Error(JSON.stringify(message)));
      else resolve(message.result.result.value);
    };
    other.addEventListener('message', listener);
    other.send(JSON.stringify({ id, method: 'Runtime.evaluate', params: { expression, returnByValue: true } }));
  });
  try {
    await until(() => otherEvaluate('location.origin === ' + JSON.stringify(new URL(origin).origin)), 'second page origin');
    await otherEvaluate(`{
      const draft = JSON.parse(localStorage.getItem('${key}')); draft.code = '// newer other window';
      localStorage.setItem('${key}', JSON.stringify(draft));
    }`);
    await until(() => evaluate('document.getElementById("coding-storage").textContent.includes("другом окне")'), 'storage conflict shown');
    await checkRecovery('conflict');
    await input('// stale local edit');
    assert.equal(await evaluate(`JSON.parse(localStorage.getItem('${key}')).code`), '// newer other window');
    await evaluate('window.__codingBack()'); await home();
    assert.equal(await evaluate(`JSON.parse(localStorage.getItem('${key}')).code`), '// newer other window');
    await open();
    assert.equal(await evaluate('document.getElementById("coding-draft").value'), '// stale local edit');
    await evaluate('document.getElementById("coding-recover").click()');
    assert.equal(await evaluate(`JSON.parse(localStorage.getItem('${key}')).code`), '// stale local edit');
    await input(malicious);
  } finally { other.close(); await fetch(`http://127.0.0.1:${debugPort}/json/close/${otherTarget.id}`); }

  for (const theme of ['dark', 'light']) {
    await evaluate(`{
      const colors = ${JSON.stringify({ dark: { bg: '#17212b', surface: '#232e3c', text: '#f5f5f5', link: '#73a9ff' },
        light: { bg: '#ffffff', surface: '#f0f2f5', text: '#1f2937', link: '#245ea8' } })}['${theme}'];
      for (const [name, value] of Object.entries({ 'bg-color': colors.bg, 'secondary-bg-color': colors.surface,
        'text-color': colors.text, 'link-color': colors.link })) document.documentElement.style.setProperty('--tg-theme-' + name, value);
      Telegram.WebApp.colorScheme = '${theme}'; window.__codingTheme();
    }`);
    for (const width of [390, 768, 1440]) {
      await send('Emulation.setDeviceMetricsOverride', { width, height: 1000, deviceScaleFactor: 1, mobile: width < 600 });
      await evaluate('window.scrollTo(0,0)');
      assert.equal(await evaluate('document.documentElement.scrollWidth <= innerWidth'), true, `overflow ${theme}/${width}`);
      assert.equal(await evaluate('document.getElementById("coding-download").getBoundingClientRect().height >= 44'), true);
      const screenshot = await send('Page.captureScreenshot', { format: 'png', captureBeyondViewport: true,
        clip: { x: 0, y: 0, width, height: await evaluate('document.documentElement.scrollHeight'), scale: 1 } });
      await writeFile(path.join(artifacts, `coding-${theme}-${width}.png`), Buffer.from(screenshot.data, 'base64'));
    }
  }
  await send('Emulation.setEmulatedMedia', { features: [{ name: 'prefers-reduced-motion', value: 'reduce' }] });
  assert.equal(await evaluate('matchMedia("(prefers-reduced-motion: reduce)").matches'), true);
  await input('x'.repeat(16385));
  assert.equal(await evaluate('document.getElementById("coding-download").disabled'), true);
  assert.equal(await evaluate(`JSON.parse(localStorage.getItem('${key}')).code`), malicious);
  await input(malicious);
  await evaluate('window.__codingBack()'); await home();
  assert.equal(await evaluate('document.activeElement.id'), 'open-coding');
  assert.equal(await evaluate('document.getElementById("quick-start").textContent'), 'Продолжить тренировку');
  assert.equal(await evaluate('document.getElementById("saved-training-count").textContent'), '1');
  assert.equal(await evaluate('document.getElementById("stat-xp").textContent'), '1000');
  await send('Page.navigate', { url: `${origin}?user=102` }); await home(); await open();
  assert.notEqual(await evaluate('document.getElementById("coding-draft").value'), malicious);
  assert.equal(await evaluate('document.getElementById("coding-help").hidden'), true);
  await send('Page.navigate', { url: `${origin}?user=103` }); await home();
  assert.equal(await evaluate('document.getElementById("open-coding").disabled'), true);
  await evaluate(`localStorage.setItem('${key}', '{broken')`);
  await send('Page.navigate', { url: origin }); await home(); await open();
  await input('// replacement');
  assert.equal(await evaluate(`localStorage.getItem('${key}')`), '{broken');
  assert.equal(await evaluate('document.getElementById("coding-recover").hidden'), false);
  await checkRecovery('corrupt');
  await evaluate('document.getElementById("coding-recover").click()');
  assert.equal(await evaluate(`JSON.parse(localStorage.getItem('${key}')).code`), '// replacement');
  const mismatched = { version: 1, userId: 101, exerciseId: 'take_prefix', revision: 2,
    code: '// old revision', helpOpened: false, solutionOpened: false };
  await evaluate(`localStorage.setItem('${key}', ${JSON.stringify(JSON.stringify(mismatched))})`);
  await send('Page.reload'); await home(); await open();
  assert.equal(await evaluate('document.getElementById("coding-recover").hidden'), false);
  assert.notEqual(await evaluate('document.getElementById("coding-draft").value'), '// old revision');
  await send('Page.navigate', { url: `${origin}?blocked=1&user=104` }); await home(); await open();
  await input('// unsaved');
  assert.equal(await evaluate('document.getElementById("coding-storage").textContent.includes("Не удалось сохранить")'), true);
  assert.equal(await evaluate('document.getElementById("coding-draft").value'), '// unsaved');
  const readKey = 'cpp-recall-coding-v1:106:take_prefix:1';
  const protectedDraft = JSON.stringify({ version: 1, userId: 106, exerciseId: 'take_prefix', revision: 1,
    code: '// existing read-protected', helpOpened: false, solutionOpened: false });
  // A navigation restores native storage methods before the read-only failure scenario.
  await send('Page.navigate', { url: `${origin}?user=106` }); await home();
  await evaluate(`localStorage.setItem('${readKey}', ${JSON.stringify(protectedDraft)})`);
  await send('Page.navigate', { url: `${origin}?user=106&readblocked=1` }); await home(); await open();
  await input('// must not replace unread version');
  assert.equal(await evaluate(`window.__realGetItem.call(localStorage, '${readKey}')`), protectedDraft);
  assert.equal(await evaluate('document.getElementById("coding-storage").textContent.includes("Не удалось сохранить")'), true);
  await send('Page.navigate', { url: `${origin}?user=107` }); await home(); await open();
  await send('Emulation.setDeviceMetricsOverride', { width: 390, height: 1000, deviceScaleFactor: 1, mobile: true });
  assert.equal(await evaluate('document.getElementById("coding-full-contract").textContent === CppRecallCodingPractice.prompt'), true);
  assert.equal(await evaluate('document.getElementById("coding-description").textContent === CppRecallCodingPractice.summary'), true);
  const editorTop = await evaluate('document.getElementById("coding-draft").getBoundingClientRect().top');
  assert(editorTop < 600, `Initial 390 editor begins too low: ${editorTop}`);
  await writeFile(path.join(artifacts, 'coding-layout-measurements.json'), JSON.stringify({ editorTop390: editorTop, recoveryMeasurements }, null, 2));
  const takeShot = async name => {
    await evaluate('window.scrollTo(0,0)');
    const shot = await send('Page.captureScreenshot', { format: 'png', captureBeyondViewport: true,
      clip: { x: 0, y: 0, width: 390, height: await evaluate('document.documentElement.scrollHeight'), scale: 1 } });
    await writeFile(path.join(artifacts, name), Buffer.from(shot.data, 'base64'));
  };
  await takeShot('coding-initial-390.png');
  await evaluate('URL.createObjectURL = () => { throw new Error("download blocked"); }; document.getElementById("coding-download").click()');
  assert.equal(await evaluate('document.getElementById("coding-export-status").textContent.includes("Не удалось начать загрузку")'), true);
  assert.equal(await evaluate('document.getElementById("coding-source-panel").hidden'), false);
  await takeShot('coding-export-fallback-390.png');
  await checkCodingReports({ send, evaluate, until, input, artifacts });
  assert(calls.some(call => call.route === 'activity' && call.body.context === 'coding'));
  assert.deepEqual(calls.filter(call => !['bootstrap', 'subjects', 'daily', 'activity', 'system-design/bootstrap', 'system-design/current'].includes(call.route)), [], 'coding emitted mutation API calls');
  assert.deepEqual(errors, [], 'browser runtime errors');
  await checkDelayedPractice({send, evaluate, until, origin, artifacts});
  assert.deepEqual(errors, [], 'delayed-practice browser runtime errors');
  const beforeCurriculum = calls.length;
  await checkCppCurriculum({send,evaluate,until,origin,artifacts});
  assert(calls.slice(beforeCurriculum).every(call => ['bootstrap','subjects','daily','activity','curriculum','system-design/bootstrap','system-design/current'].includes(call.route)), 'curriculum browsing emitted a training mutation');
  assert.deepEqual(errors, [], 'curriculum browser runtime errors');
  // The required browser job exercises the real busy guard, not merely the API shape.
  await send('Page.navigate', { url: `${origin}?user=110` }); await home();
  await evaluate('document.getElementById("open-profile").click()');
  await until(() => evaluate('!document.getElementById("achievements").hidden'), 'medal collection');
  assert.equal(await evaluate('document.querySelector("[data-tab=achievements]").textContent.trim()'), 'Профиль');
  assert.equal(await evaluate('document.getElementById("profile-overview").hidden'), false);
  assert.equal(await evaluate('document.getElementById("profile-medals").hidden'), true);
  await takeShot('profile-overview-390.png');
  await evaluate('document.querySelector(".profile-tabs [data-profile-tab=medals]").click()');
  assert.equal(await evaluate('document.getElementById("profile-medals").hidden'), false);
  assert.equal(await evaluate('document.getElementById("profile-overview").hidden'), true);
  await takeShot('profile-medals-390.png');
  await evaluate('document.querySelector("#achievement-list details summary").click()');
  await evaluate('document.querySelector(".achievement-pin").click()');
  await until(() => evaluate('document.querySelectorAll("#showcase-list .showcase-item").length === 1'), 'showcase save');
  assert(calls.some(call => call.id === 110 && call.route === 'rewards/showcase' && call.body.achievement_ids[0] === 'first_step'));
  assert.equal(await evaluate('document.getElementById("top-profile-medal").hidden'), false);
  assert.equal(await evaluate('document.querySelectorAll(".achievement-share").length'), 1);
  await evaluate('document.querySelector(".achievement-share").click()');
  await until(() => evaluate('Boolean(document.querySelector(".medal-share-preview"))'), 'medal share preview');
  assert(calls.some(call => call.id === 110 && call.route === 'rewards/share' && call.body.achievement_id === 'first_step'));
  assert.equal(await evaluate('document.querySelector(".medal-share-preview").textContent'), 'Первый шаг');
  await until(() => evaluate('Boolean(document.querySelector(".medal-image-save"))'), 'PNG export ready');
  const png = await evaluate('document.querySelector(".medal-share-image").toDataURL("image/png")');
  const bytes = Buffer.from(png.split(',')[1], 'base64');
  assert.equal(bytes.subarray(0, 8).toString('hex'), '89504e470d0a1a0a');
  assert.equal(bytes.readUInt32BE(16), 1080);
  assert.equal(bytes.readUInt32BE(20), 1080);
  await writeFile(path.join(artifacts, 'achievement-first-step.png'), bytes);
  await evaluate('URL.createObjectURL = () => { throw new Error("blocked download"); }; document.querySelector(".medal-image-save").click()');
  assert.match(await evaluate('document.querySelector(".medal-image-panel").textContent'), /Сохранение недоступно/);
  await evaluate('HTMLCanvasElement.prototype.toBlob = callback => callback(null); document.querySelector(".achievement-share").click()');
  await until(() => evaluate('document.querySelector(".medal-image-panel")?.textContent.includes("PNG недоступен")'), 'PNG failure fallback');
  assert.equal(await evaluate('Boolean(document.querySelector(".medal-share-preview"))'), true);
  assert.equal(await evaluate('Boolean(document.querySelector(".medal-image-save"))'), false);

  await evaluate('document.querySelector(".medal-share-actions button").click()');
  await until(() => evaluate('!document.querySelector(".medal-share-status textarea").hidden'), 'manual share fallback');
  assert.equal(await evaluate('document.documentElement.scrollWidth <= window.innerWidth'), true);
  assert.deepEqual(errors, [], 'profile browser runtime errors');
  await send('Page.navigate', { url: `${origin}?user=211` }); await home();
  await evaluate('document.getElementById("open-profile").click()');
  await until(() => evaluate('!document.getElementById("profile-overview").hidden && !document.querySelector(".profile-tabs [data-profile-tab=friends]").hidden && !document.querySelector(".profile-tabs [data-profile-tab=friends]").disabled'), 'profile overview ready');
  assert.equal(await evaluate('document.getElementById("profile-friends").hidden'), true);
  await evaluate('document.querySelector(".profile-tabs [data-profile-tab=friends]").click()');
  await until(() => evaluate('document.getElementById("friends-list").textContent.includes("Пока нет друзей")'), 'friends empty state');
  assert.equal(await evaluate('document.getElementById("friends-panel").hidden'), false);
  assert.equal(await evaluate('document.getElementById("profile-friends").hidden'), false);
  assert.equal(await evaluate('document.getElementById("profile-overview").hidden'), true);
  for (const width of [320, 390, 768, 1440]) {
    await send('Emulation.setDeviceMetricsOverride', { width, height: 900, deviceScaleFactor: 1, mobile: width < 600 });
    assert.equal(await evaluate('document.documentElement.scrollWidth <= innerWidth'), true, 'profile overflow ' + width);
    assert(await evaluate('document.getElementById("friend-invite").getBoundingClientRect().height >= 44'));
  }
  await send('Emulation.setDeviceMetricsOverride', { width: 390, height: 900, deviceScaleFactor: 1, mobile: true });
  await until(() => evaluate('!document.getElementById("friend-discovery-enabled").disabled && !document.getElementById("friend-invite").disabled'), 'discovery preference ready');
  assert.equal(await evaluate('document.getElementById("friend-discovery-enabled").checked'), false);
  await evaluate('document.getElementById("friend-discovery-enabled").click()');
  await until(() => evaluate('document.getElementById("friend-discovery-status").textContent === "Настройка сохранена." && !document.getElementById("friend-invite").disabled'), 'discovery preference saved');
  assert.equal(simulatedDiscovery.get(211), true);
  await takeShot('profile-friends-empty-390.png');
  await evaluate('document.getElementById("friend-invite").click()');
  await until(() => evaluate('!document.getElementById("friend-link-panel").hidden'), 'invite link');
  await evaluate('document.getElementById("friend-copy").click()');
  await until(() => evaluate('document.getElementById("friends-status").textContent.includes("вручную")'), 'invite clipboard fallback');
  await takeShot('friends-invite-390.png');
  await evaluate('document.getElementById("friend-revoke").click()');
  await until(() => evaluate('document.getElementById("friend-link-panel").hidden'), 'invite revoked');
  await send('Page.navigate', { url: `${origin}?user=212` });
  await until(() => evaluate('!document.getElementById("achievements").hidden && !document.getElementById("profile-friends").hidden && !document.getElementById("friend-incoming").hidden && !document.getElementById("friend-accept").disabled'), 'incoming friend invite');
  assert(!calls.some(call => call.id === 212 && call.route === 'friends' && call.body.action === 'accept'));
  await evaluate('document.getElementById("friend-decline").click()');
  assert.equal(await evaluate('document.getElementById("friend-incoming").hidden'), true);
  assert(!calls.some(call => call.id === 212 && call.route === 'friends' && call.body.action === 'accept'));
  await send('Page.reload');
  await until(() => evaluate('!document.getElementById("achievements").hidden && !document.getElementById("profile-friends").hidden && !document.getElementById("friend-incoming").hidden && !document.getElementById("friend-accept").disabled'), 'incoming after reopen');
  await evaluate('document.getElementById("friend-accept").click()');
  await until(() => evaluate('document.getElementById("friends-list").textContent.includes("Друг №42")'), 'friend accepted');
  assert(calls.some(call => call.id === 212 && call.route === 'friends' && call.body.action === 'accept' && call.body.token === '0123456789abcdef0123456789abcdef'));
  assert.equal(await evaluate('document.getElementById("friend-incoming").hidden'), true);
  await takeShot('friends-accepted-390.png');
  await evaluate('window.confirm = () => true; document.querySelector(".friend-row button").click()');
  await until(() => evaluate('document.getElementById("friends-list").textContent.includes("Пока нет друзей")'), 'friend removed');
  assert(calls.some(call => call.id === 212 && call.route === 'friends' && call.body.action === 'remove'));
  assert.deepEqual(errors, [], 'friends browser runtime errors');

  // A malformed successful receipt response must not discard a pending result.
  const recoveryKey = 'cpp-recall-pending-next-v1';
  await evaluate(`sessionStorage.setItem('${recoveryKey}', JSON.stringify({userId:301,sessionId:9001}))`);
  const recoveryStart = calls.length;
  await send('Page.navigate', { url: `${origin}?user=301` });
  await home();
  await until(() => evaluate('document.getElementById("home-notice").textContent.includes("Не удалось загрузить итог")'), 'invalid receipt recovery notice');
  assert.equal(await evaluate(`JSON.parse(sessionStorage.getItem('${recoveryKey}')).sessionId`), 9001);
  recoveryResult = { status: 'completed', session_id: 9002, summary: fixture(301).summary };
  await send('Page.reload');
  await home();
  await until(() => evaluate('document.getElementById("home-notice").textContent.includes("Не удалось загрузить итог")'), 'wrong receipt recovery notice');
  assert.equal(await evaluate(`JSON.parse(sessionStorage.getItem('${recoveryKey}')).sessionId`), 9001);
  recoveryResult = { status: 'completed', session_id: 9001, summary: fixture(301).summary,
    xp_gained: 7, learning: { completed: 2, first_try_correct: 1, corrected_after_error: 1, theory_opened: 0 } };
  await send('Page.reload');
  await until(() => evaluate('!document.getElementById("completed").hidden'), 'recovered completion');
  assert.match(await evaluate('document.getElementById("completed-copy").textContent'), /Карточек завершено: 2.*\+7 XP/);
  assert.equal(await evaluate(`sessionStorage.getItem('${recoveryKey}')`), null);
  await evaluate(`sessionStorage.setItem('${recoveryKey}', JSON.stringify({userId:301,sessionId:9001}))`);
  recoveryResult = { status: 'unavailable' };
  await send('Page.reload');
  await home();
  assert.equal(await evaluate(`sessionStorage.getItem('${recoveryKey}')`), null);
  assert(calls.slice(recoveryStart).every(call => ['bootstrap', 'subjects', 'daily', 'activity', 'session/result'].includes(call.route)), 'recovery emitted training mutation');
  assert.equal(calls.slice(recoveryStart).filter(call => call.route === 'session/result' && call.id === 301 && call.body.session_id === 9001).length, 4);
  assert.deepEqual(errors, [], 'completion recovery browser runtime errors');
  await send('Page.navigate', { url: `${origin}?user=401` }); await home();
  const chooseSubject = async subject => {
    await evaluate(`{ const select = document.getElementById('education-direction'); select.value = ${JSON.stringify(subject)}; select.dispatchEvent(new Event('change')); }`);
    await until(() => evaluate(`!document.getElementById('home').hidden && document.getElementById('greeting').textContent === 'Практика ${subject === 'linux' ? 'Linux' : 'C++'}'`), 'subject home');
  };
  await chooseSubject('linux');
  assert.equal(await evaluate('document.getElementById("stat-due").textContent'), '7');
  assert.equal(await evaluate('document.getElementById("daily-task").hidden && document.getElementById("cpp-presets").hidden && document.getElementById("open-curriculum").hidden'), true);
  assert.equal(await evaluate('document.getElementById("skill-map-legend").textContent.includes("Дескрипторы")'), true);
  await evaluate('document.getElementById("quick-start").click()');
  await until(() => evaluate('!document.getElementById("training").hidden'), 'Linux question');
  assert(calls.some(call => call.id === 401 && call.route === 'sessions' && call.body.subject_id === 'linux'));
  assert.equal(await evaluate('document.querySelector("#question-code code").dataset.language'), 'c');
  assert.equal(await evaluate('document.querySelector("#question-code code").textContent'), 'int fd = 1;');
  await chooseSubject('cpp');
  assert.equal(await evaluate('document.getElementById("stat-due").textContent'), '0');
  assert.equal(await evaluate('document.getElementById("daily-task").hidden'), false);
  await evaluate('document.querySelector("[data-session-id=\\\"402\\\"]").click()');
  await until(() => evaluate('!document.getElementById("training").hidden'), 'cross-subject resume');
  assert.equal(await evaluate('document.getElementById("education-direction").value'), 'linux');
  await chooseSubject('cpp');
  await evaluate('document.getElementById("quick-start").click()');
  await until(() => evaluate('!document.getElementById("training").hidden'), 'C++ training parks Linux');
  await chooseSubject('linux');
  await chooseSubject('cpp');
  assert.equal(await evaluate('Boolean(document.querySelector("[data-session-id=\\\"402\\\"]"))'), true,
    'parked Linux missing before reload');
  linuxAvailable = false;
  await send('Page.reload'); await home();
  await evaluate('document.querySelector("[data-session-id=\\\"402\\\"]").click()');
  await until(() => evaluate('!document.getElementById("training").hidden'), 'disabled parked Linux resumes');
  assert.equal(await evaluate('document.querySelector("#question-code code").dataset.language'), 'c');
  await send('Page.reload'); await home();
  await evaluate('document.querySelector("[data-session-id=\\\"402\\\"]").click()');
  await until(() => evaluate('!document.getElementById("training").hidden'), 'disabled active Linux resumes');
  assert.deepEqual(errors, [], 'subject browser runtime errors');

  // Synthetic budget contract: no DB or production activation.
  await send('Emulation.setDeviceMetricsOverride', { width: 390, height: 844, deviceScaleFactor: 1, mobile: true });
  for (const id of [501, 502]) {
    await send('Page.navigate', { url: `${origin}?user=${id}` }); await home();
    assert.equal(await evaluate('document.getElementById("home-help-tokens").hidden'), id === 502);
    if (id === 501) {
      assert.equal(await evaluate('document.getElementById("home-help-token-balance").textContent'), '0');
      await evaluate('document.querySelector("#home-help-tokens summary").click()');
      assert.equal(await evaluate('document.getElementById("home-help-tokens").open'), true);
      assert.equal(await evaluate('document.documentElement.scrollWidth <= innerWidth'), true);
    }
    await evaluate('document.getElementById("quick-start").click()');
    await until(() => evaluate('!document.getElementById("training").hidden'), 'help budget question');
    assert.equal(await evaluate('document.getElementById("question-reveal-budget").hidden'), id === 502);
    for (let stage = 0; stage < (id === 501 ? 3 : 1); stage++) {
      await evaluate('document.querySelector("input[name=answer][value=b]").click(); document.getElementById("submit-answer").click()');
      await until(() => evaluate('!document.getElementById("feedback").hidden'), 'help feedback');
      assert.equal(await evaluate('document.getElementById("feedback-reveal-budget").hidden'), id === 502);
      assert.equal(await evaluate('document.getElementById("reveal-answer").hidden'), false);
      assert.equal(await evaluate('document.getElementById("open-theory").disabled'), false);
      const label = await evaluate('document.getElementById("reveal-answer").textContent');
      if (id === 502) {
        assert.equal(label, 'Показать ответ и объяснение');
        assert.equal(await evaluate('document.getElementById("reveal-answer").disabled'), false);
        break;
      }
      if (stage < 2) {
        assert.match(label, stage === 0 ? /бесплатно/ : /1 жетон/);
        await evaluate('document.getElementById("reveal-answer").click()');
        await until(() => evaluate('!document.getElementById("explanation").hidden'), 'disclosed answer');
        assert.equal(await evaluate('document.getElementById("reveal-answer").hidden'), true);
        assert.match(await evaluate('document.getElementById("feedback-reveal-budget").textContent'),
          stage === 0 ? /Жетоны: 1.*использовано/ : /Жетоны: 0.*использовано/);
      } else {
        const before = calls.length;
        assert.equal(await evaluate('document.getElementById("reveal-answer").disabled'), true);
        assert.match(await evaluate('document.getElementById("answer-help-note").textContent'), /Нет доступных раскрытий/);
        await evaluate('document.getElementById("reveal-answer").click()');
        assert.equal(calls.slice(before).filter(call => call.route === 'session/theory').length, 0);
        assert.equal(await evaluate('document.getElementById("next-question").disabled'), false);
      }
      assert.equal(await evaluate('document.documentElement.scrollWidth <= innerWidth'), true);
      await evaluate('document.getElementById("next-question").click()');
      const screen = stage === 2 ? 'completed' : 'training';
      await until(() => evaluate(`!document.getElementById("${screen}").hidden`), 'help next');
    }
    if (id === 501) {
      assert.equal(await evaluate('document.getElementById("completed-help-credit").textContent'), '+1 жетон для раскрытия ответа');
      assert.equal(await evaluate('document.getElementById("completed-help-credit").hidden'), false);
      await evaluate('document.getElementById("back-home").click()');
      await home();
      assert.equal(await evaluate('document.getElementById("home-help-token-balance").textContent'), '1');
    }
  }
  assert.deepEqual(errors, [], 'help budget browser runtime errors');

  console.log(`PASS coding UI SIMULATION: draft/reload, identity/revision, assistance, recovery, blocked storage, export fallback, six viewports, reduced motion, no training writes; screenshots: ${artifacts}`);
} finally {
  ws?.close(); browser?.kill('SIGTERM'); await new Promise(resolve => server.close(resolve));
}
