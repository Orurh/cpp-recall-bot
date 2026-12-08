'use strict';

(() => {
  const tg = window.Telegram?.WebApp;
  const byId = (id) => document.getElementById(id);
  const apiBase = new URL('./api/v1/', window.location.href);
  const state = { bootstrap: null, session: null, daily: null, busy: false, activeTab: 'home', direction: 'cpp' };
  const screens = ['loading', 'auth-error', 'home', 'curriculum', 'coding', 'achievements', 'editorial', 'statistics', 'card-catalog', 'shared-challenge', 'training', 'feedback', 'completed', 'system-design'];
  let reportDraft = null;
  let reviewCursor = 0;
  let currentScreen = 'loading';
  let startDraft = null;
  let visitId = newRequestId();
  let activitySequence = 0;
  let activityBusy = false;
  let helpReturnFocus = null;
  let trainingSelectionChanged = false;
  let selectedLearningRouteId = null;
  let selectedLearningSectionId = null;
  let completedChallengeSessionId = null;
  let delayedPracticeRequest = null;
  let delayedPracticeStarting = false;
  let shareOperation = 0;
  const pendingNextKey = 'cpp-recall-pending-next-v1';
  let codingDraft = null;
  let codingExportOperation = 0;
  let codingCheck = null;
  let codingCheckOperation = 0;
  let codingCheckManifest = null;
  let systemDesign = null;
  let cppReturnScreen = 'home', cppReturnScroll = 0;
  let curriculumOperation = 0;
  let cppBootstrap = null;
  let cardReturnSubject = 'cpp';
  let cardSubjects = [];
  let subjectSwitching = false;
  let savedSessionsDirty = false;

  function directions() {
    const entries = (cppBootstrap?.directions || state.bootstrap?.directions || []).filter(entry => ['cpp', 'system_design'].includes(entry.id));
    const linux = cardSubjects.find(entry => entry.id === 'linux');
    return linux ? [...(entries.some(entry => entry.id === 'cpp') ? entries : [{ id: 'cpp', title: 'C++ Engineering' }, ...entries]), linux] : entries;
  }

  function cppDraftKey() {
    const question = state.session?.question;
    if (directions().length < 2 || !question?.content_revision) return null;
    return `cpp-recall-direction-draft-v1:${state.bootstrap.user.id}:${state.session.session_id}:${question.id}:${question.content_revision}`;
  }

  function rememberCppDraft() {
    if (state.direction === 'system_design' || currentScreen !== 'training') return;
    const key = cppDraftKey(); if (!key) return;
    const values = [...byId('answer-area').querySelectorAll('input,textarea')].map(input => ({
      type: input.type, value: input.value, checked: input.checked,
    }));
    try { localStorage.setItem(key, JSON.stringify(values)); }
    catch { byId('direction-error').textContent = 'Черновик остаётся в этом окне; сохранить на устройстве не удалось.'; }
  }

  function restoreCppDraft() {
    const key = cppDraftKey(); if (!key) return;
    try {
      const raw = localStorage.getItem(key); if (!raw || raw.length > 64000) return;
      const values = JSON.parse(raw); if (!Array.isArray(values)) return;
      for (const input of byId('answer-area').querySelectorAll('input,textarea')) {
        const value = values.find(item => item.type === input.type &&
          (!['radio', 'checkbox'].includes(input.type) || item.value === input.value));
        if (!value) continue;
        if (['radio', 'checkbox'].includes(input.type)) input.checked = value.checked === true;
        else if (typeof value.value === 'string') input.value = value.value.slice(0, input.maxLength > 0 ? input.maxLength : 4096);
      }
    } catch { /* A corrupt optional draft never changes the server session. */ }
  }

  async function directionApi(path, body) {
    // Share authentication/transport without sending a C++ session ID to SD.
    while (state.busy) await new Promise(resolve => window.setTimeout(resolve, 50));
    return api(path, body);
  }

  const subjectModeTitles = { theory: 'Теория', api: 'Системные вызовы (API)', code: 'Разбор кода', matching: 'Сопоставление' };
  const sessionSubject = (session = state.session) => session?.subject_id || 'cpp';

  async function loadSubjectCatalog() {
    try {
      const data = await api('subjects');
      cardSubjects = Array.isArray(data.subjects) ? data.subjects : [];
    } catch {
      cardSubjects = [];
    }
  }

  async function selectCardSubject(next) {
    if (next === 'cpp') {
      state.bootstrap = cppBootstrap;
    } else {
      const data = await api('subjects', { subject_id: next });
      if (data.subject_id !== next) throw new Error('Сервер вернул другой предмет.');
      state.bootstrap = {
        ...cppBootstrap, ...data,
        modes: data.modes.map(id => ({ id, title: subjectModeTitles[id] || id })),
        skills: data.skills.map(skill => ({ ...skill, assessable: true })),
        modules: [], learning_route: null, learning_routes: [],
        coding_practice: null, delayed_practice: null, vector_generator: null,
      };
    }
    state.direction = next;
    byId('education-direction').value = next;
  }

  async function reloadCardHome() {
    const selected = state.direction === 'linux' ? 'linux' : 'cpp';
    cppBootstrap = await api('bootstrap');
    savedSessionsDirty = false;
    state.bootstrap = cppBootstrap;
    state.session = cppBootstrap.session;
    await loadSubjectCatalog();
    await selectCardSubject(selected === 'linux' && cardSubjects.some(item => item.id === 'linux') ? 'linux' : 'cpp');
    setupDirections();
  }

  async function switchDirection(next) {
    const select = byId('education-direction');
    if (next === state.direction || subjectSwitching || state.busy) { select.value = state.direction; return; }
    if (!directions().some(entry => entry.id === next)) { select.value = state.direction; return; }
    byId('direction-error').textContent = '';
    subjectSwitching = true;
    const previous = state.direction;
    try {
      if (next === 'system_design') {
        if (!window.CppRecallSystemDesign) throw new Error('Не удалось загрузить раздел. Открой приложение заново.');
        rememberCppDraft(); cardReturnSubject = state.direction; cppReturnScreen = currentScreen; cppReturnScroll = window.scrollY;
        if (!systemDesign) systemDesign = window.CppRecallSystemDesign.create({
          root: byId('system-design'), api: directionApi, userId: state.bootstrap.user.id, requestId: newRequestId,
        });
        state.direction = next; show('system-design'); await systemDesign.enter();
      } else {
        await systemDesign?.flush();
        rememberCppDraft();
        if (savedSessionsDirty) {
          cppBootstrap = await api('bootstrap');
          state.session = cppBootstrap.session;
          savedSessionsDirty = false;
        }
        await selectCardSubject(next);
        visitId = newRequestId(); activitySequence = 0;
        if (previous === 'system_design' && next === cardReturnSubject) {
          if (['training', 'feedback'].includes(cppReturnScreen) && state.session && sessionSubject() === next) renderSession(cppReturnScroll);
          else if (next === 'cpp') show(cppReturnScreen, cppReturnScroll);
          else renderHome();
        } else renderHome();
        if (next === 'cpp') void loadDaily();
      }
      select.value = state.direction;
      try { localStorage.setItem(`cpp-recall-direction-v1:${state.bootstrap.user.id}`, state.direction); }
      catch { /* Selection is optional; educational progress is server-side. */ }
    } catch (error) {
      select.value = state.direction; byId('direction-error').textContent = error.message;
    } finally { subjectSwitching = false; }
  }

  function setupDirections() {
    const available = directions();
    byId('direction-picker').hidden = available.length < 2;
    byId('education-direction').replaceChildren(...available.map(entry => {
      const option = document.createElement('option'); option.value = entry.id; option.textContent = entry.title; return option;
    }));
    byId('education-direction').value = state.direction;
  }

  byId('education-direction').addEventListener('change', event => { void switchDirection(event.target.value); });
  window.addEventListener('pagehide', rememberCppDraft);
  document.addEventListener('visibilitychange', () => {
    if (document.visibilityState === 'hidden') { rememberCppDraft(); systemDesign?.persistLocal(); }
  });

  function rememberNext(session) {
    try {
      // No answers or Telegram credentials; only this tab's recovery intent.
      sessionStorage.setItem(pendingNextKey, JSON.stringify({ userId: state.bootstrap.user.id,
        sessionId: session.session_id }));
    } catch { /* Storage may be unavailable in a WebView; in-page retry still works. */ }
  }

  function forgetNext() {
    try { sessionStorage.removeItem(pendingNextKey); } catch { /* Optional storage. */ }
  }

  function pendingNext() {
    try {
      const pending = JSON.parse(sessionStorage.getItem(pendingNextKey));
      if (pending?.userId === state.bootstrap.user.id && Number.isSafeInteger(pending.sessionId) && pending.sessionId > 0)
        return pending.sessionId;
    } catch { /* Ignore invalid or unavailable storage. */ }
    forgetNext();
    return null;
  }

  async function loadCompletionReceipt(sessionId) {
    const result = await api('session/result', { session_id: sessionId });
    // A successful HTTP response is not necessarily a valid application result.
    // Only an explicit unavailable result permits abandoning recovery.
    if (result?.status === 'unavailable') return null;
    if (result?.status === 'completed' && result.session_id === sessionId &&
        Number.isFinite(result.summary?.skill_mastery?.demonstrated) &&
        Number.isFinite(result.summary?.skill_mastery?.retained)) {
      return result;
    }
    throw new Error('Некорректный ответ при восстановлении итога тренировки.');
  }

  function updateQuickStart() {
    const continuing = Boolean(state.session && sessionSubject() === state.direction && !trainingSelectionChanged);
    byId('quick-start').textContent = continuing ? 'Продолжить тренировку' : 'Тренировать';
    if (state.direction === 'linux') byId('quick-start').disabled = !continuing && !trainingSelectionChanged && !state.bootstrap.recommendation;
    else byId('quick-start').disabled = false;
    byId('next-action-title').textContent = continuing ? 'Начатая тренировка'
      : trainingSelectionChanged ? 'Тренировка по выбору' : 'Твоя тренировка';
  }

  async function recordActivity() {
    if (!state.bootstrap || !tg?.initData || activityBusy || state.direction !== 'cpp') return;
    const controller = new AbortController();
    const timeout = window.setTimeout(() => controller.abort(), 4000);
    activityBusy = true;
    const context = byId('card-report-dialog').open ? 'report'
      : !byId('theory-dialog').hidden ? 'theory'
      : ['editorial', 'statistics', 'card-catalog'].includes(currentScreen) ? 'admin' : currentScreen;
    try {
      await fetch(new URL('activity', apiBase), {
        method: 'POST', headers: { Authorization: `tma ${tg.initData}`, 'Content-Type': 'application/json' },
        body: JSON.stringify({ visit_id: visitId, sequence: ++activitySequence,
          visible: document.visibilityState === 'visible', context }),
        signal: controller.signal, cache: 'no-store', keepalive: true,
      });
    } catch { /* Telemetry must never block training or show network errors. */ }
    finally { window.clearTimeout(timeout); activityBusy = false; }
  }

  tg?.ready();
  tg?.expand();
  tg?.setHeaderColor?.('secondary_bg_color');
  tg?.setBackgroundColor?.('bg_color');

  function syncColorScheme() {
    const scheme = tg?.colorScheme === 'light' ? 'light' : 'dark';
    const root = document.documentElement;
    root.style.colorScheme = scheme;
    root.dataset.theme = scheme;
    root.style.removeProperty('--action-ink');
    // Keep Telegram's button color. Only replace an unreadable text color.
    const context = document.createElement('canvas').getContext('2d');
    if (!context) return;
    const pixels = color => {
      context.clearRect(0, 0, 1, 1);
      context.fillStyle = color;
      context.fillRect(0, 0, 1, 1);
      return [...context.getImageData(0, 0, 1, 1).data];
    };
    const style = getComputedStyle(byId('quick-start'));
    const background = pixels(style.backgroundColor);
    if (background[3] !== 255) return; // Telegram provides opaque button colors.
    const luminance = rgba => {
      const alpha = rgba[3] / 255;
      const channels = rgba.slice(0, 3).map((value, i) => {
        const channel = (value * alpha + background[i] * (1 - alpha)) / 255;
        return channel <= 0.04045 ? channel / 12.92 : ((channel + 0.055) / 1.055) ** 2.4;
      });
      return channels[0] * 0.2126 + channels[1] * 0.7152 + channels[2] * 0.0722;
    };
    const ground = luminance(background);
    const contrast = color => {
      const ink = luminance(pixels(color));
      return (Math.max(ink, ground) + 0.05) / (Math.min(ink, ground) + 0.05);
    };
    if (contrast(style.color) >= 4.5) return;
    const ink = ['#ffffff', '#111827', '#000000'].find(color => contrast(color) >= 4.5);
    if (ink) root.style.setProperty('--action-ink', ink);
  }
  syncColorScheme();
  tg?.onEvent?.('themeChanged', syncColorScheme);

  function show(name, scrollTop = 0) {
    if (currentScreen === 'coding' && name !== 'coding') {
      ++codingExportOperation;
      ++codingCheckOperation;
      codingCheck?.invalidate();
    }
    currentScreen = name;
    const nativeSettings = tg?.isVersionAtLeast?.('7.0') ? tg.SettingsButton : null;
    if (nativeSettings) {
      const visible = Boolean(state.bootstrap?.user) && !['loading', 'auth-error'].includes(name);
      if (visible !== nativeSettings.isVisible) {
        if (visible) nativeSettings.show();
        else nativeSettings.hide();
      }
    }
    byId('direction-footer').textContent = name === 'system-design'
      ? 'Сервер сохраняет решения · Разбор для самопроверки · Telegram-профиль используется только для входа'
      : name === 'coding'
        ? 'Код остаётся на твоём устройстве · Локальная проверка не подтверждает навык'
        : 'Сервер проверяет ответы · Telegram-профиль используется только для входа';
    for (const id of screens) byId(id).hidden = id !== name;
    renderXpRank(name);
    renderHomeHelpTokens(name);
    const tabsVisible = ['home', 'curriculum', 'achievements', 'editorial', 'statistics', 'card-catalog'].includes(name);
    byId('main-tabs').hidden = !tabsVisible;
    byId('open-profile').disabled = !tabsVisible;
    byId('editorial-tab').hidden = !state.bootstrap?.feedback_admin;
    byId('statistics-tab').hidden = !state.bootstrap?.feedback_admin;
    byId('catalog-tab').hidden = !state.bootstrap?.feedback_admin;
    byId('main-tabs').classList.toggle('with-editorial', Boolean(state.bootstrap?.feedback_admin));
    for (const button of document.querySelectorAll('.tab-button')) {
      if (button.dataset.tab === 'curriculum') button.hidden = state.direction === 'linux';
      button.classList.toggle('active', button.dataset.tab === name);
      if (button.dataset.tab === name) button.setAttribute('aria-current', 'page');
      else button.removeAttribute('aria-current');
    }
    window.scrollTo({ top: scrollTop, behavior: 'auto' });
    recordActivity();
    if (name === 'training' || name === 'feedback' || name === 'coding') {
      tg?.BackButton?.show();
      tg?.enableClosingConfirmation?.();
    } else {
      tg?.BackButton?.hide();
      tg?.disableClosingConfirmation?.();
    }
    if (name === 'coding') void renderCodingCheck();
  }

  function openTab(name) {
    state.activeTab = name;
    if (name === 'card-catalog' && state.bootstrap?.feedback_admin) {
      show('card-catalog');
      void loadCardCatalog();
    } else if (name === 'editorial' && state.bootstrap?.feedback_admin) {
      show('editorial');
      loadReviews();
    } else if (name === 'statistics' && state.bootstrap?.feedback_admin) {
      show('statistics');
      loadStatistics();
    } else if (name === 'achievements') renderAchievements();
    else if (name === 'curriculum' && state.direction === 'cpp') { show('curriculum'); void loadCurriculum(); }
    else show('home');
  }

  function setBusy(value) {
    state.busy = value;
    document.body.classList.toggle('busy', value);
    byId('education-direction').disabled = value;
    for (const button of document.querySelectorAll('button')) {
      if (value) {
        button.dataset.disabledBeforeBusy = button.disabled ? 'true' : 'false';
        button.disabled = true;
      } else if (button.dataset.disabledBeforeBusy !== undefined) {
        button.disabled = button.dataset.disabledBeforeBusy === 'true';
        delete button.dataset.disabledBeforeBusy;
      }
    }
  }

  function setShareActionDisabled(button, value) {
    if (button.dataset.disabledBeforeBusy !== undefined) {
      // The native dialog/clipboard can finish while another API request is pending.
      button.dataset.disabledBeforeBusy = value ? 'true' : 'false';
    } else button.disabled = value;
  }

  async function api(path, body = {}) {
    if (path.startsWith('session/') && !['session/resume', 'session/result'].includes(path) && state.session?.session_id) {
      body = { ...body, session_id: state.session.session_id };
    }
    if (!tg?.initData) throw new Error('Нет данных авторизации Telegram.');
    if (state.busy) throw new Error('Предыдущий запрос ещё выполняется.');
    const controller = new AbortController();
    const timeout = window.setTimeout(() => controller.abort(), 15000);
    setBusy(true);
    try {
      const response = await fetch(new URL(path, apiBase), {
        method: 'POST',
        headers: {
          'Authorization': `tma ${tg.initData}`,
          'Content-Type': 'application/json',
        },
        body: JSON.stringify(body),
        cache: 'no-store',
        signal: controller.signal,
      });
      const payload = await response.json().catch(() => ({}));
      if (!response.ok) {
        const reference = typeof payload.error_id === 'string' ? ` Код ошибки: ${payload.error_id.slice(0, 128)}.` : '';
        const error = new Error((payload.message || `HTTP ${response.status}`) + reference);
        error.status = response.status; throw error;
      }
      if (path === 'sessions' || path === 'session/resume') savedSessionsDirty = true;
      return payload;
    } catch (error) {
      if (error.name === 'AbortError') throw new Error('Сервер не ответил вовремя. Попробуй ещё раз.');
      throw error;
    } finally {
      window.clearTimeout(timeout);
      setBusy(false);
    }
  }

  // Presentation preferences are device-local, not part of training progress.
  const feedbackSoundKey = 'cpp-recall-feedback-sound-v1';
  const feedbackVibrationKey = 'cpp-recall-feedback-vibration-v1';
  const feedbackAnimationKey = 'cpp-recall-feedback-animation-v1';
  function readPreference(key, fallback) {
    try {
      const value = localStorage.getItem(key);
      return value === 'on' ? true : value === 'off' ? false : fallback;
    } catch { return fallback; }
  }
  function savePreference(key, value) {
    try { localStorage.setItem(key, value ? 'on' : 'off'); } catch { /* Optional preference. */ }
  }
  let feedbackSoundEnabled = readPreference(feedbackSoundKey, false);
  let feedbackVibrationEnabled = readPreference(feedbackVibrationKey, true);
  let feedbackAnimationEnabled = readPreference(feedbackAnimationKey, true);
  let feedbackAudio = null;
  let feedbackGain = null;
  let feedbackReady = null;
  let audioGeneration = 0;

  function prepareFeedbackAudio() {
    if (!feedbackSoundEnabled) return Promise.resolve(false);
    try {
      const Audio = window.AudioContext || window.webkitAudioContext;
      if (!Audio) return Promise.resolve(false);
      if (!feedbackAudio || feedbackAudio.state === 'closed') {
        feedbackAudio = new Audio();
        feedbackGain = feedbackAudio.createGain();
        feedbackGain.connect(feedbackAudio.destination);
      }
      const context = feedbackAudio;
      feedbackGain.gain.value = 1;
      // Call resume synchronously from the actual user gesture, including
      // interrupted (iOS) contexts. The response may arrive before it resolves.
      feedbackReady = context.state === 'running' ? Promise.resolve(true)
        : Promise.resolve(context.resume()).then(() => context.state === 'running', () => false);
      return feedbackReady;
    } catch {
      feedbackReady = null;
      return Promise.resolve(false);
    }
  }

  async function playFeedbackSound(kind) {
    if (!feedbackSoundEnabled || !feedbackAudio) return false;
    const generation = audioGeneration;
    const context = feedbackAudio;
    if (context.state !== 'running') {
      let timer;
      try {
        const ready = await Promise.race([feedbackReady || Promise.resolve(false),
          new Promise(resolve => { timer = window.setTimeout(() => resolve(false), 800); })]);
        if (!ready) return false;
      } finally { window.clearTimeout(timer); }
    }
    if (!feedbackSoundEnabled || generation !== audioGeneration ||
        context !== feedbackAudio || context.state !== 'running') return false;
    try {
      const notes = kind === 'error' ? [330] : kind === 'milestone' ? [523, 659, 784] : [523, 659];
      const start = context.currentTime;
      notes.forEach((frequency, index) => {
        const oscillator = context.createOscillator();
        const gain = context.createGain();
        const at = start + index * 0.11;
        oscillator.type = 'sine';
        oscillator.frequency.value = frequency;
        gain.gain.setValueAtTime(0.001, at);
        gain.gain.exponentialRampToValueAtTime(0.13, at + 0.015);
        gain.gain.exponentialRampToValueAtTime(0.001, at + 0.105);
        oscillator.connect(gain);
        gain.connect(feedbackGain);
        oscillator.onended = () => { oscillator.disconnect(); gain.disconnect(); };
        oscillator.start(at);
        oscillator.stop(at + 0.115);
      });
      return true;
    } catch { return false; }
  }

  let settingsBackWasVisible = false;
  function syncUserPreferences() {
    byId('feedback-sound').checked = feedbackSoundEnabled;
    byId('feedback-vibration').checked = feedbackVibrationEnabled;
    byId('feedback-animation').checked = feedbackAnimationEnabled;
    byId('test-feedback-sound').disabled = !feedbackSoundEnabled;
    document.body.classList.toggle('practice-no-animation', !feedbackAnimationEnabled);
  }

  function openUserSettings() {
    const dialog = byId('user-settings-dialog');
    if (!state.bootstrap?.user || state.busy || dialog.open || byId('card-report-dialog').open ||
        !byId('theory-dialog').hidden) return;
    syncUserPreferences();
    byId('feedback-sound-status').textContent = '';
    settingsBackWasVisible = tg?.BackButton?.isVisible ??
      ['training', 'feedback', 'coding'].includes(currentScreen);
    dialog.showModal();
    tg?.BackButton?.show();
  }

  async function previewFeedbackSound() {
    const generation = audioGeneration;
    prepareFeedbackAudio();
    const played = await playFeedbackSound('correct');
    if (generation !== audioGeneration || !byId('user-settings-dialog').open) return;
    byId('feedback-sound-status').textContent = played
      ? 'Тестовый сигнал отправлен. Если не слышно, проверь громкость мультимедиа.'
      : 'Звук недоступен. Проверь громкость и нажми «Проверить звук» ещё раз.';
  }

  function changeFeedbackSound() {
    feedbackSoundEnabled = byId('feedback-sound').checked;
    ++audioGeneration;
    savePreference(feedbackSoundKey, feedbackSoundEnabled);
    if (!feedbackSoundEnabled && feedbackGain) feedbackGain.gain.value = 0;
    syncUserPreferences();
    byId('feedback-sound-status').textContent = '';
    if (feedbackSoundEnabled) return previewFeedbackSound();
  }

  const feedbackSeen = new Set();
  function claimFeedback(sessionId, event) {
    const userId = state.bootstrap?.user?.id;
    if (!Number.isSafeInteger(userId) || !Number.isSafeInteger(sessionId) || sessionId <= 0) return false;
    const key = `cpp-recall-feedback-events-v1:${userId}`;
    const id = `${sessionId}:${event}`;
    if (feedbackSeen.has(key + ':' + id)) return false;
    try {
      const raw = JSON.parse(localStorage.getItem(key) || '[]');
      const previous = Array.isArray(raw) ? raw.filter(x => typeof x === 'string').slice(-127) : [];
      if (previous.includes(id)) return false;
      localStorage.setItem(key, JSON.stringify([...previous, id]));
    } catch { /* Keep in-memory deduplication when storage is unavailable. */ }
    feedbackSeen.add(key + ':' + id);
    if (feedbackSeen.size > 128) feedbackSeen.delete(feedbackSeen.values().next().value);
    return true;
  }

  function showPracticeMilestone(id, message) {
    const node = byId(id);
    node.textContent = message;
    node.hidden = false;
  }

  function celebrateAnswer(previous, current) {
    if (previous?.phase !== 'question' || current?.phase !== 'feedback' ||
        previous.session_id !== current.session_id || previous.question?.id !== current.feedback?.question_id) return;
    const cursor = current.progress?.total_attempts;
    if (!Number.isSafeInteger(cursor) || cursor !== previous.progress?.total_attempts + 1 ||
        !claimFeedback(current.session_id, 'answer-' + cursor)) return;
    const feedback = current.feedback;
    const clean = feedback.correct === true && feedback.completed === true &&
      feedback.assisted === false && feedback.attempts === 1;
    if (clean && current.progress.clean_streak === 5) {
      showPracticeMilestone('practice-streak', '5 самостоятельных ответов подряд!');
      playFeedbackSound('milestone');
    } else {
      playFeedbackSound(feedback.correct ? 'correct' : 'error');
    }
  }

  function celebrateCompletion(receipt) {
    const learning = receipt?.learning;
    if (receipt?.status !== 'completed' || learning?.completed !== 10 || learning.first_try_correct !== 10 ||
        learning.corrected_after_error !== 0 || learning.assisted_first_try !== 0 ||
        !claimFeedback(receipt.session_id, 'perfect-ten')) return;
    showPracticeMilestone('practice-perfect', '10 из 10 — самостоятельно и без ошибок!');
    playFeedbackSound('milestone');
  }

  function haptic(kind) {
    if (feedbackVibrationEnabled) tg?.HapticFeedback?.notificationOccurred?.(kind);
  }

  function element(tag, className, text) {
    const node = document.createElement(tag);
    if (className) node.className = className;
    if (text !== undefined) node.textContent = text;
    return node;
  }

  const skillDirections = [
    { title: 'Основы', topics: ['language_core'] },
    { title: 'ООП', topics: ['oop'] },
    { title: 'Библиотека', topics: ['containers'] },
    { title: 'Память', topics: ['lifetime', 'references', 'move_semantics', 'special_member_functions'] },
    { title: 'Шаблоны', topics: ['templates'] },
    { title: 'Потоки', topics: ['concurrency'] },
  ];

  const masteryLabels = {
    unassessed: 'Недостаточно данных',
    encountered: 'Встречалось',
    applying: 'Применяется',
    demonstrated: 'Подтверждено',
    retained: 'Закреплено',
    needs_recovery: 'Нужно восстановить',
  };

  function svgElement(tag, attributes = {}) {
    const node = document.createElementNS('http://www.w3.org/2000/svg', tag);
    for (const [name, value] of Object.entries(attributes)) node.setAttribute(name, String(value));
    return node;
  }

  function polarPoint(center, radius, index, count) {
    const angle = -Math.PI / 2 + index * 2 * Math.PI / count;
    return { x: center + Math.cos(angle) * radius, y: center + Math.sin(angle) * radius };
  }

  function renderSkillMap(summary) {
    const breakdown = byId('skill-map-breakdown');
    if (!breakdown.dataset.responsiveReady) {
      breakdown.dataset.responsiveReady = '1';
      const mobile = window.matchMedia('(max-width: 600px)');
      let manuallyChanged = false;
      const sync = () => { if (!manuallyChanged) breakdown.open = !mobile.matches; };
      breakdown.querySelector('summary').addEventListener('click', () => { manuallyChanged = true; });
      mobile.addEventListener('change', sync);
      sync();
    }
    const progressBySkill = new Map(summary.skills.map((skill) => [skill.id, skill]));
    const directions = skillDirections.map((direction) => {
      const catalogSkills = state.bootstrap.skills.filter(skill => direction.topics.includes(skill.topic));
      const skills = state.bootstrap.skills.filter(
        (skill) => skill.assessable && direction.topics.includes(skill.topic),
      );
      const statuses = skills.map((skill) => progressBySkill.get(skill.id)?.mastery_status || 'unassessed');
      const demonstrated = statuses.filter((status) => status === 'demonstrated').length;
      const retained = statuses.filter((status) => status === 'retained').length;
      const recovery = statuses.filter((status) => status === 'needs_recovery').length;
      const learning = statuses.filter((status) => status === 'encountered' || status === 'applying').length;
      const confirmed = demonstrated + retained;
      const inProgress = learning + recovery;
      const assessed = confirmed + inProgress;
      return {
        ...direction,
        catalogSkills,
        total: skills.length,
        confirmed,
        retained,
        recovery,
        learning,
        inProgress,
        assessed,
        confirmedRatio: skills.length ? confirmed / skills.length : 0,
        assessedRatio: skills.length ? assessed / skills.length : 0,
      };
    });

    const total = directions.reduce((sum, direction) => sum + direction.total, 0);
    const confirmed = directions.reduce((sum, direction) => sum + direction.confirmed, 0);
    const assessed = directions.reduce((sum, direction) => sum + direction.assessed, 0);
    byId('skill-map-total').textContent = `подтверждено ${confirmed} из ${total} · охвачено ${assessed}`;

    const size = 360;
    const center = size / 2;
    const radius = 112;
    const labelRadius = 151;
    const svg = svgElement('svg', {
      viewBox: `0 0 ${size} ${size}`,
      role: 'img',
      'aria-label': `Карта навыков: подтверждено ${confirmed} из ${total}, охвачено ${assessed}`,
    });

    for (const fraction of [.25, .5, .75, 1]) {
      svg.append(svgElement('circle', { cx: center, cy: center, r: radius * fraction, class: 'radar-ring' }));
    }

    directions.forEach((direction, index) => {
      const edge = polarPoint(center, radius, index, directions.length);
      svg.append(svgElement('line', { x1: center, y1: center, x2: edge.x, y2: edge.y, class: 'radar-axis' }));

      const position = polarPoint(center, labelRadius, index, directions.length);
      const label = svgElement('text', {
        x: position.x,
        y: position.y - 2,
        class: 'radar-label',
        'text-anchor': position.x < center - 10 ? 'end' : position.x > center + 10 ? 'start' : 'middle',
      });
      label.textContent = direction.title;
      const value = svgElement('tspan', { x: position.x, dy: 13, class: 'radar-value' });
      value.textContent = `${direction.confirmed}/${direction.total}`;
      label.append(value);
      svg.append(label);
    });

    const assessedPoints = directions.map((direction, index) => {
      const point = polarPoint(center, radius * direction.assessedRatio, index, directions.length);
      return `${point.x},${point.y}`;
    });
    if (assessed) {
      svg.append(svgElement('polygon', { points: assessedPoints.join(' '), class: 'radar-evidence-area' }));
      directions.forEach((direction, index) => {
        if (!direction.assessed) return;
        const point = polarPoint(center, radius * direction.assessedRatio, index, directions.length);
        svg.append(svgElement('circle', { cx: point.x, cy: point.y, r: 3.5, class: 'radar-evidence-point' }));
      });
    }

    const confirmedPoints = directions.map((direction, index) => {
      const point = polarPoint(center, radius * direction.confirmedRatio, index, directions.length);
      return `${point.x},${point.y}`;
    });
    if (confirmed) {
      svg.append(svgElement('polygon', { points: confirmedPoints.join(' '), class: 'radar-area' }));
      directions.forEach((direction, index) => {
        if (!direction.confirmed) return;
        const point = polarPoint(center, radius * direction.confirmedRatio, index, directions.length);
        svg.append(svgElement('circle', { cx: point.x, cy: point.y, r: 4, class: 'radar-point' }));
      });
    }

    if (!confirmed) {
      const empty = svgElement('text', { x: center, y: center + 24, class: 'radar-empty', 'text-anchor': 'middle' });
      empty.textContent = assessed ? `Охвачено: ${assessed}` : 'Пока нет данных';
      svg.append(empty);
    }
    byId('skill-map-chart').replaceChildren(svg);

    const legend = directions.map((direction) => {
      const row = element('div', 'skill-legend-row');
      row.append(element('strong', '', direction.title), element('span', '', `${direction.confirmed} / ${direction.total}`));
      const details = [`закреплено: ${direction.retained}`, `изучается: ${direction.learning}`];
      if (direction.recovery) details.push(`восстановить: ${direction.recovery}`);
      row.append(element('span', 'skill-legend-detail', details.join(' · ')));
      const track = element('div', 'skill-legend-track');
      const evidenceFill = element('div', 'skill-legend-evidence-fill');
      evidenceFill.style.width = `${direction.assessedRatio * 100}%`;
      const confirmedFill = element('div', 'skill-legend-fill');
      confirmedFill.style.width = `${direction.confirmedRatio * 100}%`;
      track.append(evidenceFill, confirmedFill);
      row.append(track);
      const composition = element('details', 'skill-composition');
      composition.append(element('summary', '', 'Какие навыки считаются'));
      const list = element('ul', 'skill-composition-list');
      for (const skill of direction.catalogSkills) {
        const status = skill.assessable
          ? masteryLabels[progressBySkill.get(skill.id)?.mastery_status || 'unassessed']
          : 'пока вне оценки';
        list.append(element('li', '', `${skill.title} — ${status}`));
      }
      composition.append(element('p', 'muted', `В оценке: ${direction.total}; в каталоге направления: ${direction.catalogSkills.length}. Каталог тоже не охватывает весь C++.`), list);
      for (const route of state.bootstrap.learning_routes || []) {
        if (route.practice_only || route.status === 'unavailable' || !route.topics.some(topic => direction.topics.includes(topic))) continue;
        const button = element('button', 'text-button', `Учебный путь: ${route.title}`);
        button.type = 'button';
        button.addEventListener('click', () => {
          selectedLearningRouteId = route.id;
          selectedLearningSectionId = route.section_id || route.topics?.[0] || 'other';
          renderLearningRoute(state.bootstrap);
          byId('learning-route').scrollIntoView({ block: 'start', behavior: 'smooth' });
        });
        composition.append(button);
      }
      row.append(composition);
      return row;
    });
    byId('skill-map-legend').replaceChildren(...legend);
  }

  function renderSummary(summary) {
    const xp = summary.xp || { total: 0, next_reward: null };
    byId('stat-xp').textContent = String(xp.total);
    byId('stat-confirmed').textContent = String(
      summary.skill_mastery.demonstrated + summary.skill_mastery.retained,
    );
    byId('stat-accuracy').textContent = summary.first_answer_accuracy == null ? '—' : `${summary.first_answer_accuracy}%`;
    byId('stat-accuracy').title = summary.first_answer_count
      ? `${summary.correct_first_answer_count} из ${summary.first_answer_count} первых ответов, включая незавершённые карточки`
      : 'Пока нет оценённых ответов';
    byId('stat-first-answer-label').textContent = summary.first_answer_count
      ? `с первого ответа (${summary.correct_first_answer_count}/${summary.first_answer_count})` : 'с первого ответа';
    byId('stat-due').textContent = String(summary.due_review);

    const recommendation = state.bootstrap.recommendation;
    if (recommendation) {
      byId('today-copy').textContent = recommendation.plan?.new_shortage ? recommendation.plan.description : '';
      byId('today-copy').hidden = !recommendation.plan?.new_shortage;
      updateQuickStart();
    } else {
      byId('today-copy').textContent = 'Выбери тему и сложность в свободной практике.';
      byId('today-copy').hidden = false;
      updateQuickStart();
    }

    const reward = xp.next_reward;
    byId('open-rewards').classList.toggle('rewards-complete', !reward);
    byId('next-reward-track').hidden = !reward;
    if (reward) {
      byId('next-reward-title').textContent = reward.title;
      byId('next-reward-copy').textContent = `ещё ${reward.remaining} XP`;
      byId('reward-fill').style.transform = `scaleX(${Math.max(0, Math.min(1, reward.progress_percent / 100))})`;
    } else {
      byId('next-reward-title').textContent = 'Все доступные награды получены';
      byId('next-reward-copy').textContent = 'Достижения →';
      byId('reward-fill').style.transform = 'scaleX(1)';
    }

    if (state.direction === 'linux') {
      const progress = new Map(summary.skills.map(skill => [skill.id, skill]));
      const legend = byId('skill-map-legend');
      legend.replaceChildren(...state.bootstrap.skills.map(skill => {
        const row = element('article', 'topic-row');
        row.append(element('strong', '', skill.title), element('small', '', {
          unassessed: 'Не проверен', encountered: 'Знакомство', applying: 'Применение',
          demonstrated: 'Подтверждён', retained: 'Закреплён', needs_recovery: 'Нужно повторить',
        }[progress.get(skill.id)?.mastery_status || 'unassessed']));
        return row;
      }));
      byId('skill-map-total').textContent = `${summary.skill_mastery.demonstrated + summary.skill_mastery.retained} из ${state.bootstrap.skills.length}`;
      byId('skill-map-chart').replaceChildren();
    } else renderSkillMap(summary);
    const container = byId('topic-progress');
    container.replaceChildren();
    if (!summary.topics.length) return;
    container.append(element('p', 'eyebrow', 'ПРОГРЕСС ПО ТЕМАМ'));
    for (const topic of summary.topics.slice(0, 6)) {
      const row = element('article', 'topic-row');
      const name = element('div');
      name.append(element('strong', '', topic.title), element('small', '', `${topic.completed} завершено`));
      const level = element('span', 'level-pill', `сложность L${topic.level}`);
      row.append(name, level);
      container.append(row);
    }
  }

  function renderRewardNotice() {
    const newlyUnlocked = state.bootstrap.rewards?.newly_unlocked || [];
    const notice = byId('reward-notice');
    notice.hidden = !newlyUnlocked.length;
    if (!newlyUnlocked.length) return;
    byId('reward-notice-title').textContent = newlyUnlocked.length === 1
      ? `Получена награда: ${newlyUnlocked[0].title}`
      : `Получено наград: ${newlyUnlocked.length}`;
  }

  function profileInitials(user) {
    const parts = [user.first_name, user.last_name].filter(Boolean);
    if (!parts.length) return 'C++';
    return parts.map((part) => [...part][0]).join('').slice(0, 2).toUpperCase();
  }

  // Cosmetic profile levels, independent of adaptive learning difficulty and
  // reward availability. Do not derive eligibility or XP awards on the client.
  const profileXpThresholds = [0, 150, 400, 800, 1500, 3000, 5000];

  function profileXpRank(total) {
    if (!Number.isSafeInteger(total) || total < 0) return null;
    let index = 0;
    while (index + 1 < profileXpThresholds.length && total >= profileXpThresholds[index + 1]) ++index;
    return { level: index + 1, floor: profileXpThresholds[index],
      next: profileXpThresholds[index + 1] ?? null };
  }

  function renderXpRank(screen = currentScreen) {
    const total = state.bootstrap?.summary?.xp?.total;
    const rank = profileXpRank(total);
    const root = byId('profile-xp-overview');
    root.hidden = !rank || !['home', 'curriculum', 'achievements', 'completed'].includes(screen);
    if (root.hidden) return;
    byId('profile-rank-title').textContent = `Уровень ${rank.level}`;
    byId('profile-rank-total').textContent = `${total.toLocaleString('ru-RU')} XP`;
    const progress = byId('profile-rank-progress');
    const max = rank.next === null ? 1 : rank.next - rank.floor;
    progress.max = max;
    progress.value = rank.next === null ? 1 : total - rank.floor;
    byId('profile-rank-next').textContent = rank.next === null
      ? 'Максимальный уровень'
      : `До уровня ${rank.level + 1}: ${(rank.next - total).toLocaleString('ru-RU')} XP`;
  }

  function renderHomeHelpTokens(screen) {
    const balance = cppBootstrap?.help_token_balance;
    const root = byId('home-help-tokens');
    root.hidden = screen !== 'home' || !Number.isSafeInteger(balance) || balance < 0;
    if (root.hidden) {
      root.open = false;
      return;
    }
    byId('home-help-token-balance').textContent = balance.toLocaleString('ru-RU');
  }

  function selectedShowcase() {
    const rewards = state.bootstrap?.rewards;
    const ids = rewards?.profile?.showcase;
    if (!Array.isArray(ids)) return [];
    return ids.filter(id => rewards.achievements?.some(item => item.id === id && item.completed)).slice(0, 3);
  }

  async function saveShowcase(ids) {
    if (state.busy || currentScreen !== 'achievements') return;
    const userId = state.bootstrap?.user?.id;
    const expanded = Array.from(byId('achievement-list').querySelectorAll('details[open]'), node => node.dataset.achievementId);
    byId('showcase-error').textContent = '';
    // api() owns the busy flag; setting it here would reject the request.
    try {
      const response = await api('rewards/showcase', { achievement_ids: ids });
      if (!Array.isArray(response.showcase) || JSON.stringify(response.showcase) !== JSON.stringify(ids)) {
        throw new Error('Не удалось сохранить витрину.');
      }
      if (state.bootstrap?.user?.id !== userId) return;
      state.bootstrap.rewards.profile.showcase = response.showcase;
      renderProfileAppearance();
    } catch (error) {
      if (state.bootstrap?.user?.id === userId) byId('showcase-error').textContent = error.message;
      return;
    }
    if (currentScreen === 'achievements') {
      renderAchievements(false);
      for (const node of byId('achievement-list').querySelectorAll('details')) {
        node.open = expanded.includes(node.dataset.achievementId);
      }
    }
  }

  function renderShowcase() {
    const ids = selectedShowcase();
    const rewards = state.bootstrap.rewards;
    byId('showcase-count').textContent = `${ids.length} из 3`;
    const cards = ids.map((id, index) => {
      const item = rewards.achievements.find(achievement => achievement.id === id);
      const card = element('div', 'showcase-item');
      card.append(achievementMedal(item), element('strong', '', item.title));
      if (index === 0) card.append(element('small', '', 'На аватаре'));
      else {
        const primary = element('button', 'text-button', 'На аватар');
        primary.type = 'button';
        primary.addEventListener('click', () => saveShowcase([id, ...ids.filter(other => other !== id)]));
        card.append(primary);
      }
      const remove = element('button', 'text-button', 'Убрать');
      remove.type = 'button';
      remove.setAttribute('aria-label', `Убрать медаль «${item.title}» из витрины`);
      remove.addEventListener('click', () => saveShowcase(ids.filter(other => other !== id)));
      card.append(remove);
      return card;
    });
    byId('showcase-list').replaceChildren(...cards);
  }

  function updateAchievementIndicator() {
    const hasNew = Boolean(state.bootstrap?.rewards?.achievements?.some(item => item.completed && item.unseen));
    byId('profile-achievement-dot').hidden = !hasNew;
    byId('open-profile').setAttribute('aria-label', hasNew
      ? 'Открыть профиль и достижения — есть новые медали' : 'Открыть профиль и достижения');
  }

  async function acknowledgeAchievement(achievement, button, status) {
    if (state.busy || button.disabled || !achievement.completed || !achievement.unseen) return;
    const userId = state.bootstrap?.user?.id;
    button.disabled = true;
    byId('achievement-notice-error').textContent = '';
    try {
      const result = await api('rewards/achievement-seen', { achievement_id: achievement.id });
      if (result.acknowledged !== true) throw new Error('Не удалось подтвердить просмотр.');
      if (state.bootstrap?.user?.id !== userId) return;
      const current = state.bootstrap.rewards.achievements.find(item => item.id === achievement.id);
      if (current) current.unseen = false;
      achievement.unseen = false;
      status.textContent = 'Получено';
      button.hidden = true;
      updateAchievementIndicator();
      // A different profile render may have replaced the original elements while the request was pending.
      if (currentScreen === 'achievements' && !button.isConnected) renderAchievements(false);
    } catch (error) {
      if (state.bootstrap?.user?.id === userId && currentScreen === 'achievements') {
        byId('achievement-notice-error').textContent = error.message;
      }
      button.disabled = false;
    }
  }

  function renderProfileAppearance() {
    updateAchievementIndicator();
    const data = state.bootstrap;
    if (!data?.rewards) return;
    const selectedFrame = data.rewards.profile.selected_frame;
    const initials = profileInitials(data.user);
    const topAvatar = byId('open-profile');
    topAvatar.className = `mini-profile frame-${selectedFrame}`;
    byId('top-profile-initials').textContent = initials;

    const profileAvatar = byId('profile-avatar');
    profileAvatar.className = `profile-avatar frame-${selectedFrame}`;
    byId('profile-initials').textContent = initials;
    const medal = data.rewards.achievements?.find(item => item.id === selectedShowcase()[0] && item.completed);
    const topMedal = byId('top-profile-medal');
    topMedal.replaceChildren(...(medal ? [achievementMedal(medal)] : []));
    topMedal.hidden = !medal;
  }

  function achievementMedal(achievement) {
    const svg = document.createElementNS('http://www.w3.org/2000/svg', 'svg');
    svg.setAttribute('viewBox', '0 0 64 72');
    svg.setAttribute('aria-hidden', 'true');
    svg.classList.add('achievement-medal', achievement.tier === 'silver' ? 'silver' : 'bronze');
    const shape = (tag, attrs) => {
      const child = document.createElementNS('http://www.w3.org/2000/svg', tag);
      for (const [key, value] of Object.entries(attrs)) child.setAttribute(key, value);
      svg.append(child);
    };
    shape('path', {d: 'M18 44 14 69 32 61 50 69 46 44', class: 'medal-ribbon'});
    shape('path', {d: 'M32 3 57 17 57 45 32 59 7 45 7 17Z', class: 'medal-shell'});
    shape('circle', {cx: '32', cy: '31', r: '18', class: 'medal-core'});
    const symbols = {
      step: 'M19 42 28 33 34 39 45 24 M36 24H45V33',
      compass: 'M24 24 42 21 39 39 21 42Z M24 24 39 39',
      target: 'M32 19V43 M20 31H44 M23 22 41 40 M41 22 23 40',
      shield: 'M32 19 43 23V32Q43 39 32 44 21 39 21 32V23Z M26 31 30 35 38 27',
      calendar: 'M21 25H43V42H21Z M21 30H43 M26 20V28 M38 20V28 M26 36H29 M35 36H38',
    };
    shape('path', {d: symbols[achievement.icon] || symbols.step, class: 'medal-symbol'});
    return svg;
  }

  // Local, non-attesting export. No account data or external image requests.
  function achievementShareCanvas(achievement, link) {
    const canvas = document.createElement('canvas');
    canvas.width = 1080;
    canvas.height = 1080;
    canvas.className = 'medal-share-image';
    canvas.setAttribute('role', 'img');
    canvas.setAttribute('aria-label', 'Карточка достижения: ' + achievement.title);
    const ctx = canvas.getContext('2d');
    if (!ctx) throw new Error('Canvas unavailable');
    const silver = achievement.tier === 'silver';
    const accent = silver ? '#c8dcf4' : '#f1b574';
    const gradient = ctx.createLinearGradient(0, 0, 1080, 1080);
    gradient.addColorStop(0, '#20334c');
    gradient.addColorStop(1, '#0b1424');
    ctx.fillStyle = gradient;
    ctx.fillRect(0, 0, 1080, 1080);
    ctx.strokeStyle = accent;
    ctx.lineWidth = 3;
    ctx.strokeRect(40, 40, 1000, 1000);
    ctx.textAlign = 'center';
    ctx.textBaseline = 'middle';
    const line = (text, y, size, color, weight = 400) => {
      ctx.fillStyle = color;
      ctx.font = weight + ' ' + size + 'px sans-serif';
      ctx.fillText(text, 540, y, 920);
    };
    line('C++ RECALL', 110, 42, '#ffffff', 700);
    line('ДОСТИЖЕНИЕ', 182, 28, accent, 600);
    // Reuse the existing medal geometry, with explicit export colors.
    const medal = achievementMedal(achievement);
    ctx.save();
    ctx.translate(396, 238);
    ctx.scale(4.5, 4.5);
    const paths = medal.querySelectorAll('path');
    ctx.fillStyle = silver ? '#637fa2' : '#a9633d';
    ctx.fill(new Path2D(paths[0].getAttribute('d')));
    ctx.fillStyle = accent;
    ctx.fill(new Path2D(paths[1].getAttribute('d')));
    ctx.fillStyle = '#172337';
    ctx.beginPath();
    ctx.arc(32, 31, 18, 0, Math.PI * 2);
    ctx.fill();
    ctx.strokeStyle = accent;
    ctx.lineWidth = 2.5;
    ctx.lineJoin = 'round';
    ctx.lineCap = 'round';
    ctx.stroke(new Path2D(paths[2].getAttribute('d')));
    ctx.restore();
    line(silver ? 'Серебряная медаль' : 'Бронзовая медаль', 610, 34, accent, 600);
    // Wrap by measured width; fillText constrains unusually long words.
    const wrapped = (text, y, size, maxLines, weight, color) => {
      ctx.font = weight + ' ' + size + 'px sans-serif';
      const rows = [];
      let row = '';
      for (const word of String(text).trim().split(/\s+/u)) {
        const candidate = row ? row + ' ' + word : word;
        if (row && ctx.measureText(candidate).width > 880) {
          rows.push(row);
          row = word;
        } else row = candidate;
      }
      if (row) rows.push(row);
      if (rows.length > maxLines) {
        rows.length = maxLines;
        rows[maxLines - 1] += '…';
      }
      rows.forEach((value, i) => line(value, y + i * (size + 12), size, color, weight));
    };
    wrapped(achievement.title, 690, 58, 2, 700, '#ffffff');
    wrapped(achievement.description, 835, 30, 2, 400, '#d6e0ed');
    line('Практика C++ · не аттестация', 955, 26, '#d6e0ed');
    line('t.me/' + link.pathname.slice(1), 1000, 26, accent, 600);
    return canvas;
  }

  async function addAchievementImage(achievement, link, panel, current) {
    try {
      const canvas = achievementShareCanvas(achievement, link);
      panel.append(canvas);
      const blob = await new Promise((resolve, reject) => {
        canvas.toBlob(value => value ? resolve(value) : reject(new Error('PNG unavailable')), 'image/png');
      });
      if (!current()) return;
      const fileName = 'cpp-recall-medal.png';
      const hint = element('p', 'muted', 'Изображение можно отправить отдельно от текстового сообщения.');
      const save = element('button', 'text-button medal-image-save', 'Сохранить PNG');
      save.type = 'button';
      save.addEventListener('click', () => {
        if (!current()) return;
        let objectUrl;
        try {
          objectUrl = URL.createObjectURL(blob);
          const anchor = element('a', '');
          anchor.href = objectUrl;
          anchor.download = fileName;
          document.body.append(anchor);
          try { anchor.click(); } finally { anchor.remove(); }
          hint.textContent = 'Запрошено сохранение PNG.';
        } catch {
          hint.textContent = 'Сохранение недоступно. Можно сделать снимок карточки или отправить текст.';
        } finally {
          if (objectUrl) window.setTimeout(() => URL.revokeObjectURL(objectUrl), 30000);
        }
      });
      panel.append(save);
      if (typeof File === 'function' && typeof navigator.share === 'function' && typeof navigator.canShare === 'function') {
        try {
          const file = new File([blob], fileName, { type: 'image/png' });
          const payload = { files: [file], title: 'C++ Recall', text: link.href };
          if (navigator.canShare(payload)) {
            const send = element('button', 'text-button medal-image-send', 'Поделиться изображением');
            send.type = 'button';
            send.addEventListener('click', async () => {
              if (!current() || send.disabled) return;
              send.disabled = true;
              try {
                await navigator.share(payload);
                if (current()) hint.textContent = 'Системное окно отправки завершено.';
              } catch (error) {
                if (current()) hint.textContent = error.name === 'AbortError'
                  ? 'Отправка отменена.' : 'Отправка изображения недоступна. Сохрани PNG или отправь текст.';
              } finally { send.disabled = false; }
            });
            panel.append(send);
          }
        } catch { /* File sharing is optional; PNG download remains available. */ }
      }
      panel.append(hint);
    } catch {
      if (current()) panel.append(element('p', 'muted', 'PNG недоступен. Текстовая отправка работает отдельно.'));
    }
  }

  async function prepareAchievementShare(achievement, card, status) {
    if (state.busy || currentScreen !== 'achievements' || !achievement.completed) return;
    const operation = ++shareOperation;
    const userId = state.bootstrap?.user?.id;
    const current = () => operation === shareOperation && currentScreen === 'achievements'
      && state.bootstrap?.user?.id === userId && card.isConnected && card.open;
    const nativeSupported = typeof tg?.shareMessage === 'function' && tg?.isVersionAtLeast?.('8.0') === true;
    status.hidden = false;
    status.textContent = 'Готовим публикацию…';
    try {
      const share = await api('rewards/share', { achievement_id: achievement.id, native: nativeSupported });
      if (!current()) { status.hidden = true; return; }
      const link = new URL(share.url);
      if (link.protocol !== 'https:' || link.hostname !== 't.me' || typeof share.text !== 'string') {
        throw new Error('Не удалось подготовить публикацию.');
      }
      const url = new URL('https://t.me/share/url');
      url.searchParams.set('url', share.url);
      url.searchParams.set('text', share.text);
      const preview = element('p', 'medal-share-preview', share.text);
      const open = element('a', 'text-button', 'Выбрать получателя');
      open.href = url.href;
      open.target = '_blank';
      open.rel = 'noopener noreferrer';
      const message = element('p', 'muted', 'Предпросмотр: имя и личный профиль не отправляются.');
      open.addEventListener('click', event => {
        if (!current()) { event.preventDefault(); return; }
        if (typeof tg?.openTelegramLink === 'function') {
          event.preventDefault();
          try { tg.openTelegramLink(url.href); }
          catch { message.textContent = 'Не удалось открыть Telegram. Скопируй сообщение.'; }
        }
      });
      const copy = element('button', 'text-button', 'Скопировать сообщение');
      copy.type = 'button';
      const manual = element('textarea', 'share-link');
      manual.value = share.text + '\n\n' + share.url;
      manual.readOnly = true;
      manual.hidden = true;
      manual.setAttribute('aria-label', 'Сообщение для копирования');
      copy.addEventListener('click', async () => {
        if (!current() || copy.disabled) return;
        setShareActionDisabled(copy, true);
        try {
          await navigator.clipboard.writeText(manual.value);
          if (current()) message.textContent = 'Сообщение скопировано.';
        } catch {
          if (current()) {
            manual.hidden = false;
            manual.focus();
            manual.select();
            message.textContent = 'Скопируй выделенный текст вручную.';
          }
        } finally { setShareActionDisabled(copy, false); }
      });
      const actions = element('div', 'medal-share-actions');
      actions.append(open, copy);
      const prepared = share.prepared_message;
      if (nativeSupported && typeof prepared?.id === 'string' && prepared.id
          && Number.isSafeInteger(prepared.expiration_date) && prepared.expiration_date * 1000 > Date.now()) {
        const native = element('button', 'text-button', 'Отправить в Telegram');
        native.type = 'button';
        native.addEventListener('click', () => {
          if (!current() || native.disabled) return;
          if (prepared.expiration_date * 1000 <= Date.now()) {
            message.textContent = 'Срок отправки истёк. Выбери получателя или подготовь сообщение заново.';
            return;
          }
          setShareActionDisabled(native, true);
          let settled = false;
          const finish = sent => {
            if (settled) return;
            settled = true;
            window.clearTimeout(timer);
            setShareActionDisabled(native, false);
            if (current()) message.textContent = sent === true
              ? 'Telegram подтвердил отправку.' : 'Отправка не подтверждена. Можно повторить.';
          };
          const timer = window.setTimeout(() => finish(false), 20000);
          try { tg.shareMessage(prepared.id, finish); }
          catch { finish(false); }
        });
        actions.prepend(native);
      }
      const imagePanel = element('div', 'medal-image-panel');
      status.replaceChildren(preview, imagePanel, actions, manual, message);
      void addAchievementImage(achievement, link, imagePanel, current);
    } catch (error) {
      if (current()) status.textContent = error.message;
    }
  }

  let profileTab = 'overview';

  function selectProfileTab(next, refresh = true) {
    if (!['overview', 'medals', 'friends'].includes(next)) return;
    if (next === 'friends' && state.bootstrap?.friends_available !== true) next = 'overview';
    if (profileTab === 'medals' && next !== 'medals') ++shareOperation;
    profileTab = next;
    for (const name of ['overview', 'medals', 'friends']) byId('profile-' + name).hidden = name !== next;
    for (const button of document.querySelectorAll('.profile-tabs button')) {
      if (button.dataset.profileTab === next) button.setAttribute('aria-current', 'true');
      else button.removeAttribute('aria-current');
    }
    if (next === 'friends' && refresh && currentScreen === 'achievements') void friendRequest('list');
  }

  for (const button of document.querySelectorAll('[data-profile-tab]')) {
    button.addEventListener('click', () => {
      if (state.busy || currentScreen !== 'achievements') return;
      selectProfileTab(button.dataset.profileTab);
      window.scrollTo({ top: 0, behavior: 'auto' });
    });
  }

  let dismissedFriendInvite = null;
  let friendInviteLink = '';
  let friendsOperation = 0;

  function renderFriends() {
    const panel = byId('friends-panel');
    panel.hidden = state.bootstrap?.friends_available !== true;
    document.querySelector('.profile-tabs [data-profile-tab="friends"]').hidden = panel.hidden;
    byId('profile-friends-link').hidden = panel.hidden;
    if (panel.hidden) return;
    const token = state.bootstrap.friend_invite;
    byId('friend-incoming').hidden = typeof token !== 'string' || token === dismissedFriendInvite;
    byId('friend-link-panel').hidden = !friendInviteLink;
    byId('friend-link').value = friendInviteLink;
  }

  function renderFriendList(friends) {
    if (!Array.isArray(friends)) throw new Error('Не удалось загрузить список друзей.');
    byId('friends-count').textContent = String(friends.length);
    byId('profile-friends-summary').textContent = friends.length ? 'Друзей: ' + friends.length : 'Пригласить знакомых';
    const rows = friends.map(friend => {
      const row = element('div', 'friend-row');
      // Stable relationship label, not a Telegram identifier or a public profile.
      row.append(element('strong', '', 'Друг №' + friend.id));
      const actions = element('div', 'friends-actions');
      for (const [action, title] of [['remove', 'Удалить'], ['block', 'Заблокировать']]) {
        const button = element('button', 'secondary', title);
        button.type = 'button';
        button.addEventListener('click', () => {
          const prompt = action === 'block'
            ? 'Заблокировать друга и удалить связь? Повторные приглашения между вами будут недоступны. Разблокировка пока не доступна в приложении.'
            : 'Удалить друга? Для восстановления потребуется новое приглашение.';
          if (window.confirm(prompt)) void friendRequest(action, { friendship_id: friend.id });
        });
        actions.append(button);
      }
      row.append(actions);
      return row;
    });
    byId('friends-list').replaceChildren(...(rows.length ? rows : [element('p', 'muted', 'Пока нет друзей.')]));
  }

  async function friendRequest(action, fields = {}) {
    if (state.busy || currentScreen !== 'achievements' || state.bootstrap?.friends_available !== true) return;
    const operation = ++friendsOperation;
    const userId = state.bootstrap.user.id;
    const current = () => operation === friendsOperation && state.bootstrap?.user?.id === userId
      && currentScreen === 'achievements';
    byId('friends-status').textContent = 'Загрузка…';
    try {
      const result = await api('friends', { action, ...fields });
      if (!current()) return;
      if (action === 'invite') {
        const url = new URL(result.url);
        if (url.protocol !== 'https:' || url.hostname !== 't.me' ||
            !/^friend_[0-9a-f]{32}$/.test(url.searchParams.get('startapp') || '')) {
          throw new Error('Некорректная ссылка приглашения.');
        }
        friendInviteLink = url.href;
        renderFriends();
        byId('friends-status').textContent = 'Приглашение готово.';
        return;
      }
      if (action === 'revoke') friendInviteLink = '';
      if (action === 'accept') dismissedFriendInvite = fields.token;
      renderFriends();
      renderFriendList(result.friends);
      if (action === 'list') await loadDiscoveryPreference();
      byId('friends-status').textContent = ({
        accept: 'Друг добавлен.', remove: 'Друг удалён.', block: 'Друг заблокирован.',
        revoke: 'Приглашение отозвано.', list: ''
      })[action] || '';
    } catch (error) {
      if (current()) byId('friends-status').textContent = error.message;
    }
  }

  async function loadDiscoveryPreference() {
    const input = byId('friend-discovery-enabled');
    input.disabled = true;
    try {
      const result = await api('friends', { action: 'discovery' });
      input.checked = result.enabled === true;
      input.disabled = false;
      byId('friend-discovery-status').textContent = '';
    } catch (error) {
      byId('friend-discovery-status').textContent = error.message;
    }
  }

  byId('friend-discovery-enabled').addEventListener('change', async event => {
    const input = event.target;
    const enabled = input.checked;
    input.disabled = true;
    try {
      const result = await api('friends', { action: 'discovery_set', enabled });
      input.checked = result.enabled === true;
      byId('friend-discovery-status').textContent = 'Настройка сохранена.';
    } catch (error) {
      input.checked = !enabled;
      byId('friend-discovery-status').textContent = error.message;
    } finally {
      input.disabled = false;
    }
  });

  byId('friend-discover').addEventListener('click', async () => {
    if (state.busy) return;
    try {
      const result = await api('friends', { action: 'discover' });
      const url = new URL(result.url);
      if (url.protocol !== 'https:' || url.hostname !== 't.me' ||
          url.searchParams.get('start') !== 'find_friends') throw new Error('Некорректная ссылка.');
      if (tg?.openTelegramLink) tg.openTelegramLink(url.href);
      else window.location.href = url.href;
      byId('friend-discovery-status').textContent = 'Выбери знакомых в чате бота.';
    } catch (error) {
      byId('friend-discovery-status').textContent = error.message;
    }
  });

  byId('friend-invite').addEventListener('click', () => friendRequest('invite'));
  byId('friend-refresh').addEventListener('click', () => friendRequest('list'));
  byId('friend-revoke').addEventListener('click', () => friendRequest('revoke'));
  byId('friend-accept').addEventListener('click', () => {
    const token = state.bootstrap?.friend_invite;
    if (typeof token === 'string' && token !== dismissedFriendInvite) void friendRequest('accept', { token });
  });
  byId('friend-decline').addEventListener('click', () => {
    dismissedFriendInvite = state.bootstrap?.friend_invite;
    renderFriends();
    byId('friends-status').textContent = 'Приглашение не принято.';
  });
  byId('friend-share').addEventListener('click', () => {
    if (!friendInviteLink || currentScreen !== 'achievements') return;
    const url = new URL('https://t.me/share/url');
    url.searchParams.set('url', friendInviteLink);
    url.searchParams.set('text', 'Давай учиться C++ вместе!');
    try {
      if (typeof tg?.openTelegramLink === 'function') tg.openTelegramLink(url.href);
      else window.open(url.href, '_blank', 'noopener,noreferrer');
    } catch { byId('friends-status').textContent = 'Не удалось открыть Telegram. Скопируй ссылку.'; }
  });
  byId('friend-copy').addEventListener('click', async () => {
    if (!friendInviteLink || currentScreen !== 'achievements') return;
    const link = friendInviteLink;
    try {
      await navigator.clipboard.writeText(link);
      if (currentScreen === 'achievements' && friendInviteLink === link)
        byId('friends-status').textContent = 'Ссылка скопирована.';
    } catch {
      if (currentScreen !== 'achievements' || friendInviteLink !== link) return;
      byId('friend-link').focus();
      byId('friend-link').select();
      byId('friends-status').textContent = 'Скопируй выделенную ссылку вручную.';
    }
  });

  function renderAchievements(showScreen = true) {
    const data = state.bootstrap;
    const rewards = data.rewards;
    const xp = data.summary.xp.total;
    const selectedFrame = rewards.profile.selected_frame;
    renderProfileAppearance();
    byId('profile-name').textContent = [data.user.first_name, data.user.last_name].filter(Boolean).join(' ') || 'Профиль C++';
    byId('profile-xp').textContent = `${xp.toLocaleString('ru-RU')} XP`;
    const firstReward = rewards.catalog.find((reward) => reward.id === 'profile_frames');
    byId('profile-badge').hidden = firstReward?.status !== 'unlocked';

    const availableRewards = rewards.catalog.filter((reward) => reward.status !== 'planned');
    const unlockedCount = availableRewards.filter((reward) => reward.status === 'unlocked').length;
    byId('reward-count').textContent = `${unlockedCount} из ${availableRewards.length} доступных`;
    const rewardCards = availableRewards.map((reward) => {
      const card = element('article', `reward-card ${reward.status}`);
      const icon = element('span', 'reward-icon', reward.status === 'unlocked' ? '✓' : '◇');
      const copy = element('div', 'reward-card-copy');
      copy.append(element('strong', '', reward.title), element('p', '', reward.description));
      const status = reward.status === 'unlocked'
        ? 'Получено'
        : `${reward.threshold.toLocaleString('ru-RU')} XP · ещё ${reward.remaining} XP`;
      copy.append(element('small', '', status));
      card.append(icon, copy);
      return card;
    });
    byId('reward-list').replaceChildren(...rewardCards);

    const frameCards = rewards.profile.frames.map((frame) => {
      const label = element('label', `frame-choice frame-${frame.id}${frame.unlocked ? '' : ' locked'}`);
      const input = document.createElement('input');
      input.type = 'radio';
      input.name = 'profile-frame';
      input.value = frame.id;
      input.checked = frame.id === selectedFrame;
      input.disabled = !frame.unlocked;
      label.append(input, element('span', 'frame-preview', profileInitials(data.user)), element('strong', '', frame.title));
      if (!frame.unlocked) label.append(element('small', '', '150 XP'));
      return label;
    });
    byId('frame-list').replaceChildren(...frameCards);

    renderShowcase();
    const showcase = selectedShowcase();
    const completed = rewards.achievements.filter((achievement) => achievement.completed).length;
    byId('achievement-count').textContent = `${completed} из ${rewards.achievements.length}`;
    const achievements = rewards.achievements.map((achievement) => {
      const card = element('details', `achievement-card${achievement.completed ? ' completed' : ''}`);
      card.dataset.achievementId = achievement.id;
      const heading = element('summary', 'achievement-heading');
      heading.append(achievementMedal(achievement));
      const copy = element('div', 'achievement-medal-copy');
      const status = element('small', '', achievement.completed
        ? (achievement.unseen ? 'Новое' : 'Получено') : `${achievement.progress} / ${achievement.target}`);
      copy.append(element('strong', '', achievement.title), status);
      heading.append(copy);
      const track = element('progress', 'achievement-progress');
      track.max = achievement.target;
      track.value = achievement.progress;
      track.setAttribute('aria-label', achievement.title);
      heading.append(track);
      const description = element('div', 'achievement-description');
      description.append(element('p', '', achievement.description),
        element('small', '', achievement.tier === 'silver' ? 'Серебряная медаль' : 'Бронзовая медаль'));
      if (achievement.completed && achievement.unlocked_at) {
        const date = new Date(achievement.unlocked_at);
        if (!Number.isNaN(date.getTime())) {
          description.append(element('p', '', `Зафиксировано: ${date.toLocaleDateString('ru-RU')}`));
        }
      }
      if (achievement.completed && achievement.unseen) {
        const seen = element('button', 'text-button achievement-seen', 'Отметить просмотренным');
        seen.type = 'button';
        seen.addEventListener('click', () => acknowledgeAchievement(achievement, seen, status));
        description.append(seen);
      }
      if (achievement.completed) {
        const pinned = showcase.includes(achievement.id);
        const pin = element('button', 'text-button achievement-pin', pinned ? 'Убрать из витрины' : 'В витрину');
        pin.type = 'button';
        pin.disabled = !pinned && showcase.length >= 3;
        pin.setAttribute('aria-pressed', String(pinned));
        if (pin.disabled) pin.title = 'Сначала убери одну медаль из витрины';
        pin.addEventListener('click', () => {
          const current = selectedShowcase();
          if (current.includes(achievement.id)) saveShowcase(current.filter(id => id !== achievement.id));
          else if (current.length < 3) saveShowcase([...current, achievement.id]);
        });
        description.append(pin);
        if (data.achievement_share_available) {
          const share = element('button', 'text-button achievement-share', 'Поделиться');
          share.type = 'button';
          const shareStatus = element('div', 'medal-share-status');
          shareStatus.hidden = true;
          shareStatus.setAttribute('role', 'status');
          share.addEventListener('click', () => prepareAchievementShare(achievement, card, shareStatus));
          description.append(share, shareStatus);
        }
      }
      card.append(heading, description);
      return card;
    });
    byId('achievement-list').replaceChildren(...achievements);
    renderFriends();
    selectProfileTab(profileTab, false);
    if (showScreen) {
      show('achievements');
      selectProfileTab(profileTab);
    }
  }

  function presetDescription(preset) {
    const modeTitles = new Map(state.bootstrap.modes.map((mode) => [mode.id, mode.title]));
    const topicTitles = new Map(state.bootstrap.topics.map((topic) => [topic.id, topic.title]));
    const modes = preset.modes.map((mode) => modeTitles.get(mode) || mode).join(', ');
    const topics = preset.topics.length
      ? preset.topics.map((topic) => topicTitles.get(topic) || topic).join(', ')
      : 'все темы';
    return `L${preset.level} · ${modes} · ${topics}`;
  }

  function renderPresets() {
    const rewards = state.bootstrap.rewards;
    const presets = new Map(rewards.presets.map((preset) => [preset.slot, preset]));
    byId('preset-limit-copy').textContent = `${rewards.preset_slots} ${rewards.preset_slots === 1 ? 'набор' : 'набора'}`;
    const cards = [1, 2].map((slot) => {
      const unlocked = slot <= rewards.preset_slots;
      const preset = presets.get(slot);
      const card = element('article', `preset-card${unlocked ? '' : ' locked'}`);
      const copy = element('div');
      let nameInput = null;
      if (unlocked) {
        nameInput = document.createElement('input');
        nameInput.className = 'preset-name';
        nameInput.type = 'text';
        nameInput.maxLength = 32;
        nameInput.value = preset?.name || '';
        nameInput.placeholder = `Название набора ${slot}`;
        nameInput.setAttribute('aria-label', `Название набора ${slot}`);
        copy.append(nameInput);
      } else {
        copy.append(element('strong', '', `Набор ${slot}`));
      }
      copy.append(element('small', '', !unlocked
        ? 'Откроется за 400 XP'
        : preset ? presetDescription(preset) : 'Пока не сохранён'));
      const actions = element('div', 'preset-actions');
      if (preset && unlocked) {
        const apply = element('button', 'text-button', 'Применить');
        apply.type = 'button';
        apply.addEventListener('click', () => applyPreset(preset));
        actions.append(apply);
      }
      const save = element('button', 'text-button', preset ? 'Обновить' : 'Сохранить текущие');
      save.type = 'button';
      save.disabled = !unlocked;
      save.addEventListener('click', () => savePreset(slot, nameInput?.value || ''));
      nameInput?.addEventListener('keydown', (event) => {
        if (event.key === 'Enter') {
          event.preventDefault();
          save.click();
        }
      });
      actions.append(save);
      card.append(copy, actions);
      return card;
    });
    byId('preset-list').replaceChildren(...cards);
  }

  function applyPreset(preset) {
    trainingSelectionChanged = true;
    updateQuickStart();
    for (const input of document.querySelectorAll('input[name="mode"]')) {
      input.checked = preset.modes.includes(input.value);
    }
    for (const input of document.querySelectorAll('input[name="topic"]')) {
      input.checked = preset.topics.includes(input.value);
    }
    for (const input of document.querySelectorAll('input[name="level"]')) {
      input.checked = Number(input.value) === preset.level;
    }
    byId('preset-status').textContent = `Применён «${preset.name}».`;
  }

  async function savePreset(slot, name) {
    const level = Number(document.querySelector('input[name="level"]:checked')?.value);
    const modes = selectedValues('mode');
    const normalizedName = name.trim();
    byId('preset-status').textContent = '';
    byId('setup-error').textContent = '';
    if (!normalizedName) {
      byId('setup-error').textContent = 'Введи название набора.';
      return;
    }
    if (!level || !modes.length) {
      byId('setup-error').textContent = 'Для сохранения выбери сложность и хотя бы один формат.';
      return;
    }
    try {
      const response = await api('training-presets', {
        slot,
        name: normalizedName,
        level,
        modes,
        topics: selectedValues('topic'),
      });
      state.bootstrap.rewards = response.rewards;
      renderPresets();
      byId('preset-status').textContent = `«${normalizedName}» сохранён.`;
    } catch (error) {
      byId('setup-error').textContent = error.message;
    }
  }

  async function selectProfileFrame(frameId) {
    byId('frame-error').textContent = '';
    try {
      const response = await api('rewards/profile-frame', { frame_id: frameId });
      state.bootstrap.rewards = response.rewards;
      renderAchievements(false);
    } catch (error) {
      byId('frame-error').textContent = error.message;
      renderAchievements(false);
    }
  }

  function chip(item, group, checked) {
    const label = element('label', 'chip');
    const input = document.createElement('input');
    input.type = 'checkbox';
    input.name = group;
    input.value = item.id;
    input.checked = checked;
    label.append(input, element('span', '', item.title));
    return label;
  }

  function renderLevels() {
    const summary = state.bootstrap.summary;
    const levels = state.bootstrap.levels;
    for (const item of levels) {
      item.unlocked = item.ready && item.level <= summary.unlocked_level;
      item.current = item.level === summary.adaptive_level;
    }

    const selectable = levels.filter((item) => item.unlocked && item.question_count > 0);
    const defaultLevel = selectable.some((item) => item.current)
      ? summary.adaptive_level
      : selectable.at(-1)?.level;
    const cards = levels.map((item) => {
      const label = element('label', `level-card${item.unlocked ? '' : ' locked'}`);
      const input = document.createElement('input');
      input.type = 'radio';
      input.name = 'level';
      input.value = String(item.level);
      input.disabled = !item.unlocked || item.question_count === 0;
      input.checked = item.level === defaultLevel;
      const badge = element('span', 'level-number', item.unlocked ? `L${item.level}` : item.ready ? '🔒' : '…');
      const detail = element('span', 'level-detail', !item.ready
        ? `L${item.level} · пополняется`
        : item.unlocked ? `${item.question_count} ${questionWord(item.question_count)}` : `L${item.level} · закрыт`);
      label.append(input, badge, detail);
      return label;
    });
    byId('level-list').replaceChildren(...cards);
    const availableLevel = selectable.at(-1)?.level;
    byId('level-unlock-copy').textContent = availableLevel ? `доступно до L${availableLevel}` : 'нет готовых ступеней';
  }

  function questionWord(count) {
    const lastTwo = count % 100;
    const last = count % 10;
    if (lastTwo >= 11 && lastTwo <= 14) return 'вопросов';
    if (last === 1) return 'вопрос';
    if (last >= 2 && last <= 4) return 'вопроса';
    return 'вопросов';
  }

  function renderLearningRoute(data) {
    const routes = (data.learning_routes || (data.learning_route ? [data.learning_route] : []))
      .filter(route => !route.practice_only && route.status !== 'unavailable');
    const sectionOf = route => route.section_id || route.topics?.[0] || 'other';
    const sectionIds = [...new Set(routes.map(sectionOf))];
    const preferred = routes.find(item => item.id === selectedLearningRouteId)
      || routes.find(item => item.id === state.session?.learning_route_id);
    const sectionId = sectionIds.includes(selectedLearningSectionId) ? selectedLearningSectionId
      : preferred ? sectionOf(preferred) : sectionIds[0];
    const units = routes.filter(item => sectionOf(item) === sectionId);
    const route = units.find(item => item.id === selectedLearningRouteId)
      || units.find(item => item.id === state.session?.learning_route_id) || units[0];
    byId('learning-route').hidden = !route;
    if (route) {
      selectedLearningRouteId = route.id;
      selectedLearningSectionId = sectionId;
      byId('learning-section-select').replaceChildren(...sectionIds.map(id => {
        const option = element('option', '', data.topics?.find(topic => topic.id === id)?.title || 'Другие темы');
        option.value = id;
        option.selected = id === sectionId;
        return option;
      }));
      byId('learning-unit-field').hidden = units.length === 1;
      byId('learning-route-select').replaceChildren(...units.map(item => {
        const option = element('option', '', item.title);
        option.value = item.id;
        option.selected = item.id === route.id;
        return option;
      }));
      byId('learning-route-title').textContent = route.title;
      byId('learning-route-title').classList.toggle('sr-only', units.length > 1);
      byId('learning-route-next').textContent = route.next_action;
      byId('learning-route-description').textContent = route.description;
      byId('learning-route-steps').replaceChildren(...route.steps.map(step =>
        element('li', step.completed ? 'muted' : '', `${step.completed ? '✓ ' : ''}${step.title}`)));
      const unfinishedRoute = state.session?.learning_route_id === route.id ? state.session.session_id
        : data.saved_sessions?.find(session => session.available && session.learning_route_id === route.id)?.id;
      byId('start-learning-route').dataset.sessionId = unfinishedRoute || '';
      byId('start-learning-route').dataset.routeId = route.id;
      byId('start-learning-route').dataset.available = Boolean(unfinishedRoute || route.status === 'ready');
      byId('learning-route-methods').textContent = `Основные операции: ${(route.methods || []).join(' · ')}`;
      byId('start-learning-route').textContent = unfinishedRoute ? 'Продолжить начатый шаг' : 'Тренировать следующий шаг';
      byId('start-learning-route').disabled = !unfinishedRoute && route.status !== 'ready';
      byId('learning-route-error').textContent = '';
    }
  }

  byId('learning-section-select').addEventListener('change', event => {
    selectedLearningSectionId = event.target.value;
    selectedLearningRouteId = null;
    renderLearningRoute(state.bootstrap);
  });

  byId('learning-route-select').addEventListener('change', event => {
    selectedLearningRouteId = event.target.value;
    renderLearningRoute(state.bootstrap);
  });

  function renderDelayedPractice() {
    const proposal = state.bootstrap?.delayed_practice;
    const available = proposal && ['ready', 'in_progress'].includes(proposal.status);
    byId('delayed-practice').hidden = !available;
    if (!available) { delayedPracticeRequest = null; return; }
    byId('delayed-practice-title').textContent = proposal.familiar ? 'Повторная проверка' : 'Проверка после паузы';
    byId('start-delayed-practice').textContent = proposal.status === 'in_progress' ? 'Продолжить проверку' : 'Решить задание';
    byId('start-delayed-practice').disabled = delayedPracticeStarting;
    byId('delayed-practice-error').textContent = '';
  }

  async function startDelayedPractice() {
    if (state.busy || delayedPracticeStarting || !state.bootstrap?.delayed_practice) return;
    const proposal = state.bootstrap.delayed_practice;
    delayedPracticeRequest ||= {delayed_practice: proposal.id, request_id: newRequestId()};
    delayedPracticeStarting = true;
    byId('start-delayed-practice').disabled = true;
    byId('delayed-practice-error').textContent = '';
    try {
      const session = await api('sessions', delayedPracticeRequest);
      state.session = session;
      delayedPracticeRequest = null;
      renderSession();
    } catch (error) {
      byId('delayed-practice-error').textContent = error.message;
    } finally {
      delayedPracticeStarting = false;
      byId('start-delayed-practice').disabled = false;
    }
  }
  byId('start-delayed-practice').addEventListener('click', startDelayedPractice);

  function renderHome() {
    byId('home-notice').hidden = true;
    byId('home-notice').textContent = '';
    trainingSelectionChanged = false;
    const data = state.bootstrap;
    state.activeTab = 'home';
    renderProfileAppearance();
    const linux = state.direction === 'linux';
    byId('greeting').textContent = linux ? 'Практика Linux' : 'Практика C++';
    byId('open-curriculum').hidden = linux;
    byId('daily-task').hidden = linux;
    byId('cpp-presets').hidden = linux;
    byId('skill-map-chart').hidden = linux;
    document.querySelector('.skill-map-key').hidden = linux;
    document.querySelector('.map-explainer').hidden = linux;
    byId('skill-map-breakdown').querySelector('summary').textContent = linux ? 'Навыки Linux' : 'По направлениям';
    if (linux) byId('skill-map-breakdown').open = true;
    renderSummary(data.summary);
    renderLearningRoute(data);
    renderRewardNotice();
    renderLevels();
    renderDaily();
    renderDelayedPractice();
    renderCodingEntry();
    const generated = data.vector_generator;
    byId('vector-generator-entry').hidden = !generated;
    byId('start-vector-generator').disabled = !generated?.available;
    byId('vector-generator-availability').textContent = generated?.reason || '';
    byId('vector-generator-error').textContent = '';

    const modeList = byId('mode-list');
    modeList.replaceChildren(...data.modes.map((mode) => chip(mode, 'mode', mode.default_selected ?? mode.id !== 'matching')));
    modeList.onchange = (event) => {
      if (!event.target.checked) return;
      const matching = event.target.value === 'matching';
      for (const input of modeList.querySelectorAll('input')) {
        const specialized = ['write_code', 'review_code'];
        if (input !== event.target && (matching || input.value === 'matching'
          || (event.target.value === 'code' && specialized.includes(input.value))
          || (specialized.includes(event.target.value) && input.value === 'code'))) input.checked = false;
      }
    };

    byId('topic-list').replaceChildren(...data.topics.map((topic) => chip(topic, 'topic', false)));
    if (!linux) renderPresets();
    const saved = [...(cppBootstrap?.saved_sessions || data.saved_sessions || [])];
    if (state.session && sessionSubject() !== state.direction && !saved.some(item => item.id === state.session.session_id)) {
      const progress = state.session.progress || {};
      saved.unshift({ id: state.session.session_id, subject_id: sessionSubject(), available: true,
        completed: progress.completed || 0, total: progress.session_goal || 0, topics: [] });
    }
    byId('saved-trainings').hidden = !saved.length;
    byId('saved-training-count').textContent = String(saved.length);
    byId('saved-training-list').replaceChildren(...saved.map((training) => {
      const button = element('button', 'saved-training');
      button.type = 'button';
      button.disabled = !training.available;
      button.dataset.sessionId = String(training.id);
      const route = data.learning_routes?.find(item => item.id === training.learning_route_id);
      const copy = element('span', 'saved-training-copy');
      const subjectTitle = training.subject_id === 'linux' ? 'Linux' : 'C++';
      const title = subjectTitle + ' · ' + (training.available ? route?.title || training.topics?.join(' · ') || 'Все темы' : 'Сохранённая тренировка');
      const formats = (training.modes || []).map(id => data.modes.find(mode => mode.id === id)?.title).filter(Boolean);
      copy.append(element('span', 'saved-training-title', title),
        element('span', 'saved-training-detail', training.available
          ? `Тренировка №${training.id} · завершено ${training.completed} из ${training.total}${!route && formats.length ? ' · ' + formats.join(' + ') : ''}`
          : 'Тренировка сохранена, но сейчас не открывается'));
      button.append(copy, element('span', 'saved-training-action', training.available ? 'Продолжить →' : 'Недоступна'));
      button.addEventListener('click', async () => {
        try {
          state.session = await api('session/resume', { session_id: training.id });
          await alignSessionSubject();
          renderSession();
        } catch (error) { byId('home-error').textContent = error.message; }
      });
      return button;
    }));
    show('home');
  }

  function codingExercise() {
    const exercise = window.CppRecallCodingPractice;
    const availability = state.bootstrap?.coding_practice;
    return exercise && availability?.id === exercise.id && availability.revision === exercise.revision
      && Number.isSafeInteger(state.bootstrap?.user.id) ? exercise : null;
  }

  function renderCodingEntry() {
    const exercise = codingExercise();
    byId('coding-entry').hidden = !exercise;
    if (!exercise) return;
    const available = state.bootstrap.coding_practice.available === true;
    byId('open-coding').disabled = !available;
    byId('coding-availability').textContent = available
      ? 'Без оценки: тренировки и прогресс останутся на месте.'
      : state.bootstrap.coding_practice.reason || 'Сначала закрепи основы работы с вектором.';
  }

  function renderCurriculumCodingEntry() {
    const exercise = codingExercise();
    const container = byId('curriculum-coding-entry');
    const isContainers = byId('curriculum-topic').value === 'containers';
    container.hidden = !exercise || !isContainers;
    if (container.hidden) return;
    const available = state.bootstrap?.coding_practice?.available === true;
    byId('curriculum-open-coding').disabled = !available;
    byId('curriculum-coding-availability').textContent = available
      ? 'Без оценки: код и черновик остаются на этом устройстве, прогресс не меняется.'
      : state.bootstrap?.coding_practice?.reason || 'Задание пока недоступно.';
  }

  function codingBytes(code) { return new TextEncoder().encode(code).length; }

  async function renderCodingCheck() {
    const root = byId('coding-check');
    const operation = ++codingCheckOperation;
    const key = codingDraft?.key;
    root.replaceChildren(element('p', 'muted', 'Загружаем открытые тесты…'));
    try {
      if (!window.CppRecallCodingCheck) throw new Error('Модуль локальной проверки не загрузился. Открой приложение заново.');
      if (!codingCheckManifest) {
        const response = await fetch(new URL('./coding-check-cases.json', window.location.href),
          { signal: AbortSignal.timeout(5000), cache: 'no-store' });
        if (!response.ok) throw new Error('Не удалось загрузить открытые тесты.');
        const text = await response.text();
        if (text.length > 65536) throw new Error('Набор открытых тестов слишком большой.');
        codingCheckManifest = JSON.parse(text);
      }
      if (operation !== codingCheckOperation || currentScreen !== 'coding' || codingDraft?.key !== key) return;
      if (!codingCheck) codingCheck = window.CppRecallCodingCheck.create({ root, manifest: codingCheckManifest,
        isActive: () => currentScreen === 'coding',
        getSnapshot: () => {
          const exercise = codingExercise();
          return exercise && codingDraft ? { userId: state.bootstrap.user.id, exerciseId: exercise.id,
            revision: exercise.revision, code: codingDraft.code,
            helpOpened: codingDraft.helpOpened, solutionOpened: codingDraft.solutionOpened } : null;
        },
      });
      codingCheck.render();
    } catch (error) {
      if (operation !== codingCheckOperation || currentScreen !== 'coding') return;
      const retry = element('button', 'text-button', 'Повторить загрузку тестов'); retry.type = 'button';
      retry.addEventListener('click', () => { void renderCodingCheck(); });
      root.replaceChildren(element('p', 'form-error', error.message), retry);
    }
  }

  function codingIdentity(exercise) {
    return `cpp-recall-coding-v1:${state.bootstrap.user.id}:${exercise.id}:${exercise.revision}`;
  }

  function updateCodingStatus() {
    const exercise = codingExercise();
    if (!exercise || !codingDraft) return;
    const oversized = codingBytes(codingDraft.code) > exercise.MAX_CODE_LENGTH;
    byId('coding-size').textContent = `${codingBytes(codingDraft.code)} / ${exercise.MAX_CODE_LENGTH} байт`;
    byId('coding-draft').setAttribute('aria-invalid', String(oversized));
    byId('coding-download').disabled = oversized;
    byId('coding-copy').disabled = oversized;
    byId('coding-storage').textContent = oversized
      ? 'Черновик слишком большой и не сохранён. Сократи его или скопируй текст из поля перед выходом.'
      : codingDraft.corrupt
        ? 'Сохранённый черновик повреждён или относится к другой версии. Он не перезаписан. Новый текст пока остаётся только в открытом окне.'
        : codingDraft.conflict
          ? 'Черновик изменён в другом окне. Текст из этого окна не перезаписал сохранённую версию. Скопируй нужный вариант или явно замени сохранённый черновик.'
        : codingDraft.storageError
          ? 'Не удалось сохранить черновик на устройстве. Скопируй код перед выходом: после закрытия окна он может пропасть.'
          : 'Черновик сохранён на этом устройстве.';
    byId('coding-recover').hidden = !codingDraft.corrupt && !codingDraft.conflict;
    byId('coding-storage').classList.toggle('form-error', oversized || codingDraft.corrupt || codingDraft.conflict || codingDraft.storageError);
  }

  function persistCodingDraft() {
    const exercise = codingExercise();
    if (!exercise || !codingDraft || codingDraft.key !== codingIdentity(exercise)) return;
    if (!codingDraft.dirty || codingDraft.corrupt || codingDraft.conflict
      || codingBytes(codingDraft.code) > exercise.MAX_CODE_LENGTH) {
      updateCodingStatus(); return;
    }
    try {
      if (localStorage.getItem(codingDraft.key) !== codingDraft.raw) {
        codingDraft.conflict = true; updateCodingStatus(); return;
      }
      const raw = JSON.stringify({ version: 1, userId: state.bootstrap.user.id,
        exerciseId: exercise.id, revision: exercise.revision, code: codingDraft.code,
        helpOpened: codingDraft.helpOpened, solutionOpened: codingDraft.solutionOpened });
      localStorage.setItem(codingDraft.key, raw);
      codingDraft.raw = raw; codingDraft.dirty = false;
      codingDraft.storageError = false;
    } catch { codingDraft.storageError = true; }
    updateCodingStatus();
  }

  function renderCodingAssistance() {
    const exercise = codingExercise();
    const help = byId('coding-help'), solution = byId('coding-solution');
    help.hidden = !codingDraft.helpOpened; solution.hidden = !codingDraft.solutionOpened;
    byId('coding-show-help').setAttribute('aria-expanded', String(codingDraft.helpOpened));
    byId('coding-show-solution').setAttribute('aria-expanded', String(codingDraft.solutionOpened));
    byId('coding-show-help').textContent = codingDraft.helpOpened ? 'Справка использована' : 'Открыть справку';
    byId('coding-show-solution').textContent = codingDraft.solutionOpened ? 'Пример решения открыт' : 'Показать пример решения';
    help.replaceChildren(); solution.replaceChildren();
    if (codingDraft.helpOpened) {
      help.append(element('h3', '', exercise.help.title));
      help.append(...exercise.help.paragraphs.map(text => element('p', '', text)));
      const code = element('pre', 'code-block'); code.append(element('code', '', exercise.help.code)); help.append(code);
      for (const source of exercise.help.sources) {
        const link = element('a', '', source.title); link.href = source.url; link.target = '_blank';
        link.rel = 'noopener noreferrer'; help.append(link);
      }
    }
    if (codingDraft.solutionOpened) {
      const code = element('pre', 'code-block'); code.append(element('code', '', exercise.solution)); solution.append(code);
      solution.append(...exercise.explanation.map(text => element('p', '', text)));
      solution.append(element('h3', '', 'Что проверить в своём решении'));
      const rubric = element('ul', ''); rubric.append(...exercise.rubric.map(text => element('li', '', text))); solution.append(rubric);
    }
  }

  let codingReturnScreen = 'home';
  function openCoding() {
    const exercise = codingExercise();
    if (!exercise || state.bootstrap.coding_practice.available !== true || state.busy) return;
    const key = codingIdentity(exercise);
    ++codingExportOperation;
    if (codingDraft?.key !== key || (!codingDraft.dirty && !codingDraft.conflict && !codingDraft.corrupt)) {
      codingDraft = { key, code: exercise.starter, helpOpened: false, solutionOpened: false,
        storageError: false, corrupt: false, conflict: false, dirty: false, raw: null };
      try {
        const raw = localStorage.getItem(key);
        codingDraft.raw = raw;
        codingDraft.dirty = raw === null;
        if (raw !== null) {
          if (raw.length > exercise.MAX_CODE_LENGTH * 8) throw new Error('Invalid draft size');
          const stored = JSON.parse(raw);
          if (!stored || stored.version !== 1 || stored.userId !== state.bootstrap.user.id
            || stored.exerciseId !== exercise.id || stored.revision !== exercise.revision
            || typeof stored.code !== 'string' || codingBytes(stored.code) > exercise.MAX_CODE_LENGTH
            || typeof stored.helpOpened !== 'boolean' || typeof stored.solutionOpened !== 'boolean') {
            throw new Error('Invalid draft');
          }
          Object.assign(codingDraft, { code: stored.code, helpOpened: stored.helpOpened,
            solutionOpened: stored.solutionOpened });
        }
      } catch (error) {
        // Read access errors are not corruption; neither path silently overwrites a draft.
        if (error.name === 'SecurityError' || error.name === 'QuotaExceededError') codingDraft.storageError = true;
        else codingDraft.corrupt = true;
      }
    }
    byId('coding-title').textContent = exercise.title;
    byId('coding-description').textContent = exercise.summary;
    byId('coding-full-contract').textContent = exercise.prompt;
    byId('coding-compile-command').textContent = exercise.compileCommand;
    byId('coding-prerequisites').replaceChildren(...exercise.prerequisites.map(text => element('li', '', text)));
    byId('coding-examples').replaceChildren(...exercise.examples.map(example => {
      const paragraph = element('p', '');
      paragraph.append(element('code', '', example.input), document.createTextNode(` → ${example.output}; остаётся ${example.remaining}`));
      return paragraph;
    }));
    byId('coding-draft').value = codingDraft.code;
    byId('coding-source-panel').hidden = true;
    byId('coding-export-status').textContent = '';
    codingReturnScreen = currentScreen === 'curriculum' ? 'curriculum' : 'home';
    byId('coding-home').textContent = codingReturnScreen === 'curriculum' ? '← К темам и уровням' : 'На главную';
    renderCodingAssistance(); persistCodingDraft(); show('coding'); byId('coding-title').focus();
  }

  function leaveCoding() {
    ++codingExportOperation;
    persistCodingDraft();
    show(codingReturnScreen);
    byId(codingReturnScreen === 'curriculum' ? 'curriculum-open-coding' : 'open-coding').focus();
  }

  function codingSource() {
    const exercise = codingExercise();
    if (!exercise || !codingDraft || codingDraft.key !== codingIdentity(exercise)
      || codingBytes(codingDraft.code) > exercise.MAX_CODE_LENGTH) return null;
    const source = exercise.buildSource(codingDraft.code);
    byId('coding-source').value = source;
    byId('coding-source-panel').hidden = false;
    return source;
  }

  byId('open-coding').addEventListener('click', openCoding);
  byId('curriculum-open-coding').addEventListener('click', openCoding);
  byId('coding-home').addEventListener('click', leaveCoding);
  byId('coding-draft').addEventListener('input', event => {
    if (!codingDraft) return;
    ++codingExportOperation;
    codingCheck?.invalidate();
    codingDraft.code = event.target.value;
    codingDraft.dirty = true;
    byId('coding-source-panel').hidden = true;
    byId('coding-export-status').textContent = '';
    persistCodingDraft();
  });
  byId('coding-recover').addEventListener('click', () => {
    if (!codingDraft) return;
    try {
      codingDraft.raw = localStorage.getItem(codingDraft.key);
      codingDraft.corrupt = false; codingDraft.conflict = false; codingDraft.dirty = true;
      persistCodingDraft();
    } catch { codingDraft.storageError = true; updateCodingStatus(); }
  });
  for (const [id, flag] of [['coding-show-help', 'helpOpened'], ['coding-show-solution', 'solutionOpened']]) {
    byId(id).addEventListener('click', () => {
      if (!codingDraft) return;
      if (!codingDraft[flag]) codingCheck?.invalidate();
      codingDraft[flag] = true; codingDraft.dirty = true; persistCodingDraft(); renderCodingAssistance();
    });
  }
  window.addEventListener('storage', event => {
    if (codingDraft && (event.key === codingDraft.key || event.key === null)
      && event.newValue !== codingDraft.raw) {
      codingDraft.conflict = true;
      if (currentScreen === 'coding') updateCodingStatus();
    }
  });
  byId('coding-download').addEventListener('click', () => {
    const source = codingSource(); if (source === null) return;
    try {
      const url = URL.createObjectURL(new Blob([source], { type: 'text/plain;charset=utf-8' }));
      const link = element('a', ''); link.href = url; link.download = 'take_prefix.cpp';
      document.body.append(link);
      try { link.click(); } finally { link.remove(); window.setTimeout(() => URL.revokeObjectURL(url), 10000); }
      byId('coding-export-status').textContent = 'Исходник подготовлен. Если Telegram не начал загрузку, скопируй его кнопкой или из поля ниже. Код ещё не проверен.';
    } catch {
      byId('coding-export-status').textContent = 'Не удалось начать загрузку. Скопируй исходник кнопкой или из поля ниже.';
    }
  });
  byId('coding-copy').addEventListener('click', async () => {
    const source = codingSource(); if (source === null) return;
    const operation = ++codingExportOperation;
    const current = () => operation === codingExportOperation && currentScreen === 'coding'
      && codingDraft?.key === codingIdentity(codingExercise());
    const status = byId('coding-export-status');
    try {
      if (!navigator.clipboard?.writeText) throw new Error('Clipboard unavailable');
      await navigator.clipboard.writeText(source);
      if (!current()) return;
      status.textContent = 'Исходник с тестами скопирован. Собери и запусти его в своей среде. Код ещё не проверен.';
    } catch {
      if (!current()) return;
      status.textContent = 'Буфер обмена недоступен. Выдели исходник в поле ниже и скопируй вручную.';
      byId('coding-source').focus(); byId('coding-source').select();
    }
  });

  function dailyState() {
    const userId = state.bootstrap?.user.id;
    if (!state.daily || state.daily.userId !== userId || state.daily.auth !== tg?.initData) {
      state.daily = { userId, auth: tg?.initData, data: null, loading: false, starting: false,
        error: '', operation: 0, sessionIds: new Set() };
    }
    return state.daily;
  }

  function isDailySession(session = state.session) {
    const daily = dailyState();
    return Boolean(session?.session_id && (/^\d{4}-\d{2}-\d{2}$/.test(session.daily_day || '')
      || daily.sessionIds.has(session.session_id)));
  }

  function renderDaily() {
    const daily = dailyState();
    const data = daily.data;
    const button = byId('start-daily');
    const canStart = data && ['ready', 'in_progress'].includes(data.status) && !daily.error;
    byId('daily-task').setAttribute('aria-busy', String(daily.loading || daily.starting));
    byId('daily-status').textContent = !data
      ? daily.loading || !daily.error ? 'Загружаем задание дня…' : 'Задание дня пока не загрузилось.'
      : data.status === 'ready' ? 'Одно задание C++ на сегодня. Начни, когда будет удобно.'
      : data.status === 'in_progress' ? data.practiced
        ? 'Практика начата. Можно продолжить задание.' : 'Задание начато. Продолжим с того же места.'
      : data.status === 'completed' ? 'Задание дня завершено. Можно вернуться к свободной практике.'
      : data.status === 'closed' ? 'Задание дня закрыто. Можно выбрать свободную практику.'
      : 'Задание дня сейчас недоступно. Можно выбрать свободную практику.';
    button.hidden = !canStart;
    button.textContent = daily.starting ? 'Открываем…' : data?.status === 'in_progress'
      ? 'Продолжить задание' : 'Начать задание';
    setShareActionDisabled(button, !canStart || daily.loading || daily.starting);
    byId('daily-error').textContent = daily.error;
    byId('daily-error').hidden = !daily.error;
    const retry = byId('retry-daily');
    retry.hidden = !daily.error;
    setShareActionDisabled(retry, daily.loading || daily.starting);
    byId('daily-details').hidden = !data;
    // A metadata response can arrive after a saved session has opened.
    byId('finish-session').textContent = isDailySession() ? 'Отложить задание' : 'Завершить досрочно';
  }

  async function loadDaily() {
    if (!state.bootstrap || !tg?.initData || state.direction !== 'cpp') return;
    const daily = dailyState();
    const bootstrap = state.bootstrap;
    const operation = ++daily.operation;
    const auth = tg.initData;
    const current = () => state.daily === daily && state.bootstrap === bootstrap
      && tg.initData === auth && daily.operation === operation;
    daily.loading = true;
    daily.error = '';
    renderDaily();
    const controller = new AbortController();
    const timeout = window.setTimeout(() => controller.abort(), 15000);
    try {
      const response = await fetch(new URL('daily', apiBase), {
        method: 'POST', headers: { Authorization: `tma ${auth}`, 'Content-Type': 'application/json' },
        body: JSON.stringify({ timezone: daily.data?.timezone || browserTimezone() }),
        signal: controller.signal, cache: 'no-store',
      });
      const data = await response.json();
      if (!response.ok) throw new Error();
      if (!['ready', 'in_progress', 'completed', 'closed', 'unavailable'].includes(data.status)
        || !/^\d{4}-\d{2}-\d{2}$/.test(data.local_day) || typeof data.timezone !== 'string') throw new Error();
      if (!current()) return;
      daily.data = data;
      if (Number.isSafeInteger(data.session_id) && data.session_id > 0) daily.sessionIds.add(data.session_id);
    } catch {
      if (current()) daily.error = 'Не удалось обновить задание дня. Попробуй загрузить ещё раз.';
    } finally {
      window.clearTimeout(timeout);
      if (current()) { daily.loading = false; renderDaily(); }
    }
  }

  function browserTimezone() {
    try { return Intl.DateTimeFormat().resolvedOptions().timeZone || 'UTC'; }
    catch { return 'UTC'; }
  }

  async function startDaily() {
    const daily = dailyState();
    const data = daily.data;
    if (state.busy || daily.loading || daily.starting || daily.error
      || !data || !['ready', 'in_progress'].includes(data.status)) return;
    const bootstrap = state.bootstrap;
    const auth = tg.initData;
    const operation = ++daily.operation;
    const current = () => state.daily === daily && state.bootstrap === bootstrap
      && tg.initData === auth && daily.operation === operation;
    daily.starting = true;
    renderDaily();
    try {
      const session = await requestSession({ daily: true, daily_day: data.local_day, timezone: data.timezone });
      if (!current()) return;
      daily.data = { ...data, session_id: session.session_id, status: 'in_progress' };
      daily.sessionIds.add(session.session_id);
      state.session = session;
      renderSession();
    } catch (error) {
      if (current()) daily.error = error.message;
    } finally {
      if (current()) { daily.starting = false; renderDaily(); }
    }
  }

  function selectedValues(name) {
    return [...document.querySelectorAll(`input[name="${name}"]:checked`)].map((item) => item.value);
  }

  async function startSession(errorTarget) {
    const modes = selectedValues('mode');
    const level = Number(document.querySelector('input[name="level"]:checked')?.value);
    byId('home-error').textContent = '';
    byId('setup-error').textContent = '';
    if (!level) {
      byId(errorTarget).textContent = 'Выбери доступную сложность.';
      return;
    }
    if (!modes.length) {
      byId(errorTarget).textContent = 'Выбери хотя бы один формат.';
      return;
    }
    try {
      state.session = await requestSession({ modes, topics: selectedValues('topic'), level, balanced: true });
      renderSession();
    } catch (error) {
      byId(errorTarget).textContent = error.message;
    }
  }

  async function startRecommendedSession() {
    byId('home-error').textContent = '';
    try {
      state.session = await requestSession({ recommended: true });
      renderSession();
    } catch (error) {
      byId('home-error').textContent = error.message;
    }
  }

  byId('start-learning-route').addEventListener('click', async () => {
    const button = byId('start-learning-route');
    if (state.busy || button.disabled) return;
    button.disabled = true;
    byId('learning-route-error').textContent = '';
    try {
      const sessionId = Number(button.dataset.sessionId);
      state.session = sessionId
        ? await api('session/resume', { session_id: sessionId })
        : await requestSession({ route_id: button.dataset.routeId });
      renderSession();
    } catch (error) {
      byId('learning-route-error').textContent = error.message;
    } finally {
      button.disabled = button.dataset.available !== 'true';
    }
  });

  async function requestSession(body) {
    if (state.direction === 'linux') body = { ...body, subject_id: 'linux' };
    const signature = JSON.stringify(body);
    if (!startDraft || startDraft.signature !== signature) startDraft = { signature, requestId: newRequestId() };
    const result = await api('sessions', { ...body, request_id: startDraft.requestId });
    startDraft = null;
    return result;
  }

  async function alignSessionSubject() {
    const next = sessionSubject();
    if (next === state.direction) return;
    if (next === 'linux') {
      // A durable session is independent of discovery/new-start availability.
      if (!cardSubjects.some(item => item.id === next)) return;
      try { await selectCardSubject(next); }
      catch { /* The saved presentation is sufficient to continue training. */ }
    } else await selectCardSubject(next);
  }

  function renderSession(scrollTop = 0) {
    if (!state.session) return renderHome();
    byId('finish-session').textContent = isDailySession() ? 'Отложить задание' : 'Завершить досрочно';
    if (state.session.status === 'completed') {
      return renderCompleted(state.session.summary, state.session.xp_gained, state.session.learning, state.session);
    }
    if (state.session.phase === 'feedback') return renderFeedback(state.session.feedback);
    const planCopy = byId('training-plan-copy');
    if (planCopy) {
      planCopy.hidden = !state.session.training_plan?.new_shortage;
      planCopy.textContent = state.session.training_plan?.description || '';
    }
    renderQuestion(state.session.question, state.session.progress, scrollTop);
  }

  function optionControl(option, type) {
    const label = element('label', 'answer-option');
    const input = document.createElement('input');
    input.type = type;
    input.name = 'answer';
    input.value = option.id;
    label.append(input, element('span', 'answer-marker'), element('span', 'answer-text', option.text));
    return label;
  }

  function bugHunterLines(question) {
    if (question.kind !== 'debugging' || !question.tags?.includes('bug_hunter_line')
      || question.task?.type !== 'single_choice' || typeof question.code !== 'string' || !question.code.trim()) return null;
    const lines = question.code.split('\n');
    const options = question.task.options;
    if (!Array.isArray(options) || options.length < 2 || options.length > 10) return null;
    const choices = new Map();
    for (const option of options) {
      const match = typeof option.id === 'string' && /^line_([1-9][0-9]*)$/.exec(option.id);
      if (!match) return null;
      const number = Number(match[1]);
      if (!Number.isSafeInteger(number) || number > lines.length || !lines[number - 1].trim()
        || choices.has(number) || option.text !== `Строка ${number}: ${lines[number - 1].trim()}`) return null;
      choices.set(number, option.id);
    }
    return { lines, choices };
  }

  function renderBugHunter({ lines, choices }) {
    const group = element('fieldset', 'bug-hunter');
    group.append(element('legend', 'sr-only', 'Выбери ошибочную строку'));
    group.setAttribute('aria-describedby', 'instructions');
    lines.forEach((line, index) => {
      const number = index + 1;
      const option = choices.get(number);
      const row = element(option ? 'label' : 'div', `bug-code-line${option ? ' bug-code-choice' : ''}`);
      const gutter = element('span', 'bug-line-number', String(number));
      gutter.setAttribute('aria-hidden', 'true');
      row.append(gutter, element('code', 'bug-line-code', line));
      if (option) {
        const input = document.createElement('input');
        input.type = 'radio';
        input.name = 'answer';
        input.value = option;
        input.setAttribute('aria-label', `Строка ${number}: ${line.trim()}`);
        row.append(input);
      }
      group.append(row);
    });
    return group;
  }

  function matchingButton(item, side, board, presentation) {
    const button = element('button', 'match-option');
    button.type = 'button';
    if (item.matched) button.classList.add('matched');
    if (item.selected) button.classList.add('selected');
    button.disabled = item.matched || state.busy;
    const marker = element('span', 'match-marker', item.matched ? '✓' : side === 'left'
      ? String.fromCharCode(65 + item.position) : String(item.position + 1));
    button.append(marker, element('span', '', item.text));
    button.addEventListener('click', () => selectMatch(presentation, side, item.position, board.revision));
    return button;
  }

  function renderMatching(question) {
    const board = question.task.board;
    const presentation = {
      sessionId: state.session.session_id, questionId: question.id,
      contentRevision: question.content_revision, attempt: state.session.progress.attempt,
    };
    const root = element('div', 'matching');
    const summary = element('div', 'matching-summary');
    summary.append(
      element('strong', '', `${board.matched} / ${board.total} пар`),
      element('span', board.last_mismatch ? 'error-text' : '', `${board.mistakes} ошибок`),
    );
    root.append(summary);
    const columns = element('div', 'matching-columns');
    for (const [side, title] of [['left', 'Понятия'], ['right', 'Описания']]) {
      const column = element('section', 'match-column');
      column.append(element('h2', '', title));
      for (const item of board[side]) column.append(matchingButton(item, side, board, presentation));
      columns.append(column);
    }
    root.append(columns);
    return root;
  }

  function renderCodeSample(node, source, language) {
    node.textContent = source;
    if (!['c', 'cpp', 'shell'].includes(language)) return;
    const pattern = language === 'shell'
      ? /#[^\n]*|'[^'\n]*'|"[^"\n]*"|\b(?:if|then|else|fi|for|do|done|case|esac|while|export|echo|exec)\b|\$\w+|\b\d+\b/g
      : /\/\/[^\n]*|\/\*[\s\S]*?\*\/|"(?:\\.|[^"\\])*"|'(?:\\.|[^'\\])*'|\b(?:int|char|void|long|short|unsigned|signed|float|double|const|static|struct|enum|return|if|else|for|while|switch|case|break|continue|sizeof|auto|bool|class|template|typename|namespace|nullptr|true|false)\b|\b\d+\b/g;
    let offset = 0;
    const fragments = [];
    for (const match of source.matchAll(pattern)) {
      fragments.push(document.createTextNode(source.slice(offset, match.index)));
      const value = match[0];
      const kind = /^(?:\/\/|\/\*|#)/.test(value) ? 'comment' : /^['"]/.test(value) ? 'string'
        : /^\d/.test(value) ? 'number' : 'keyword';
      fragments.push(element('span', 'syntax-' + kind, value));
      offset = match.index + value.length;
    }
    fragments.push(document.createTextNode(source.slice(offset)));
    node.replaceChildren(...fragments);
  }

  function renderRevealBudget(id) {
    const budget = state.session?.answer_reveal_budget;
    const label = byId(id);
    label.hidden = !budget;
    label.textContent = budget
      ? `Жетоны: ${budget.tokens} · Бесплатное раскрытие: ${budget.free_available ? 'доступно' : 'использовано'}`
      : '';
    return budget;
  }

  function renderQuestion(question, progress, scrollTop = 0) {
    renderRevealBudget('question-reveal-budget');
    ++shareOperation;
    setShareActionDisabled(byId('share-question'), false);
    byId('share-question').hidden = !question.shareable;
    byId('share-question-status').hidden = true;
    const referenceHelp = byId('reference-help');
    referenceHelp.hidden = !question.references?.length;
    referenceHelp.open = false;
    byId('reference-assisted').hidden = !question.assisted;
    byId('reference-links').replaceChildren(...(question.references || []).map((entry) => {
      const button = element('button', 'secondary', entry.title);
      button.type = 'button';
      button.addEventListener('click', () => openReference(question.id, question.content_revision, entry.id, button));
      return button;
    }));
    byId('question-public-id').textContent = question.public_id || '';
    byId('report-question').hidden = !question.public_id || !question.content_revision;
    byId('progress-label').textContent = progress.repair_phase
      ? `Основная часть завершена · осталось исправить: ${progress.repairs_remaining}`
      : `Вопрос ${progress.question_number} из ${progress.session_goal}`;
    byId('attempt-label').textContent = progress.attempt === 1
      ? 'Первый ответ'
      : `Исправление · попытка ${progress.attempt}`;
    byId('progress-fill').style.transform = `scaleX(${Math.max(0, Math.min(1, progress.completed / progress.session_goal))})`;
    byId('question-level').textContent = `L${question.level}`;
    byId('question-topic').textContent = question.topic_title;
    byId('question-standard').textContent = question.standard;
    byId('question-text').textContent = question.text;
    const lineChoices = bugHunterLines(question);
    const code = byId('question-code');
    code.hidden = !question.code || Boolean(lineChoices);
    const codeText = code.querySelector('code');
    codeText.dataset.language = question.sample_language || 'cpp';
    renderCodeSample(codeText, question.code || '', codeText.dataset.language);
    byId('answer-error').textContent = '';

    const area = byId('answer-area');
    area.replaceChildren();
    const task = question.task;
    byId('submit-answer').hidden = task.type === 'matching';
    if (lineChoices) {
      byId('instructions').textContent = 'Выбери ошибочную строку в коде, затем проверь ответ.';
      area.append(renderBugHunter(lineChoices));
    } else if (task.type === 'single_choice' || task.type === 'multiple_choice') {
      byId('instructions').textContent = task.type === 'single_choice'
        ? 'Выбери один вариант.' : 'Можно выбрать несколько вариантов.';
      const list = element('div', 'answer-list');
      for (const option of task.options) list.append(optionControl(option, task.type === 'single_choice' ? 'radio' : 'checkbox'));
      area.append(list);
    } else if (task.type === 'short_answer') {
      const implementation = question.kind === 'implementation';
      const numeric = question.tags?.includes('generated_vector_size');
      byId('instructions').textContent = implementation
        ? 'Допиши только недостающий C++-фрагмент.'
        : numeric ? 'Введи итоговый размер — целое неотрицательное число.'
                  : sessionSubject() === 'linux' ? 'Напиши короткий ответ. Регистр и внутренние пробелы важны.'
                    : 'Напиши короткий ответ. Регистр важен только там, где это существенно для C++.';
      const input = document.createElement(numeric ? 'input' : 'textarea');
      input.id = 'short-answer';
      input.setAttribute('aria-label', numeric ? 'Итоговый размер вектора' : 'Твой ответ');
      if (numeric) { input.type = 'text'; input.inputMode = 'numeric'; input.pattern = '[0-9]+'; }
      input.rows = implementation ? 4 : 3;
      input.maxLength = numeric ? 16 : 4096;
      input.placeholder = implementation ? 'Только пропущенный фрагмент…' : numeric ? 'Число' : 'Твой ответ…';
      input.spellcheck = !implementation;
      if (implementation) {
        input.className = 'code-answer';
        input.autocomplete = 'off';
        input.autocapitalize = 'off';
      }
      area.append(input);
    } else if (task.type === 'matching') {
      byId('instructions').textContent = 'Выбери элемент в любой колонке, затем найди ему пару.';
      area.append(renderMatching(question));
    }
    restoreCppDraft();
    show('training', scrollTop);
  }

  byId('start-vector-generator').addEventListener('click', async () => {
    const button = byId('start-vector-generator');
    button.disabled = true;
    byId('vector-generator-error').textContent = '';
    try {
      state.session = await requestSession({ exercise_generator: 'vector_size_v1' });
      renderSession();
    } catch (error) {
      byId('vector-generator-error').textContent = error.message;
    } finally { button.disabled = !state.bootstrap.vector_generator?.available; }
  });

  async function submitAnswer() {
    const question = state.session.question;
    const draftKey = cppDraftKey();
    let answer;
    if (question.task.type === 'single_choice') {
      answer = document.querySelector('input[name="answer"]:checked')?.value;
    } else if (question.task.type === 'multiple_choice') {
      answer = selectedValues('answer');
    } else {
      answer = byId('short-answer')?.value.trim();
    }
    if (!answer || (Array.isArray(answer) && !answer.length)) {
      byId('answer-error').textContent = 'Сначала дай ответ.';
      return;
    }
    if (question.tags?.includes('generated_vector_size') && !/^[0-9]+$/.test(answer)) {
      byId('answer-error').textContent = 'Введи целое неотрицательное число, например 0.';
      return;
    }
    const previous = state.session;
    prepareFeedbackAudio();
    try {
      const response = await api('session/answer', {
        question_id: question.id, content_revision: question.content_revision,
        expected_attempt: previous.progress.attempt, answer,
      });
      try { if (draftKey) localStorage.removeItem(draftKey); } catch { /* Optional device copy. */ }
      state.session = response.session;
      haptic(state.session.feedback.correct ? 'success' : 'error');
      renderSession();
      celebrateAnswer(previous, state.session);
    } catch (error) {
      byId('answer-error').textContent = error.message;
    }
  }

  async function selectMatch(presentation, side, position, revision) {
    const { sessionId: renderedSession, questionId, contentRevision, attempt } = presentation;
    if (state.busy || state.session?.session_id !== renderedSession ||
        state.session?.question?.id !== questionId || state.session.progress.attempt !== attempt ||
        state.session.question.content_revision !== contentRevision) return;
    const previous = state.session;
    const sessionId = previous.session_id;
    prepareFeedbackAudio();
    try {
      const response = await api('session/match', {
        question_id: questionId, content_revision: contentRevision, expected_attempt: attempt,
        side, position, revision,
      });
      // Read the position just before the rerender: the user may have scrolled
      // while waiting for the server. Never carry it into a different card or feedback.
      const sameBoard = currentScreen === 'training' && response.session.session_id === sessionId &&
        response.session.phase === 'question' && response.session.question?.id === questionId &&
        response.session.question.task.type === 'matching';
      const scrollTop = sameBoard ? window.scrollY : 0;
      state.session = response.session;
      if (response.outcome === 'matched' || response.outcome === 'finished') haptic('success');
      if (response.outcome === 'mismatch') haptic('error');
      renderSession(scrollTop);
      if (response.outcome === 'finished') celebrateAnswer(previous, state.session);
    } catch (error) {
      byId('answer-error').textContent = error.message;
    }
  }

  function renderFeedback(feedback) {
    byId('practice-streak').hidden = true;
    byId('explanation-text').classList.toggle('step-trace', Boolean(feedback.generated));
    ++shareOperation;
    setShareActionDisabled(byId('share-feedback'), false);
    byId('share-feedback').hidden = !feedback.shareable;
    byId('share-feedback-status').hidden = true;
    byId('feedback-error').textContent = '';
    byId('feedback-public-id').textContent = feedback.public_id || '';
    byId('report-feedback').hidden = !feedback.public_id || !feedback.content_revision;
    const correct = feedback.correct;
    const singleTask = isDailySession() || Boolean(state.session.shared_challenge_id);
    byId('result-icon').textContent = correct ? '✓' : '↻';
    byId('result-icon').className = `result-icon ${correct ? 'correct' : 'retry'}`;
    byId('result-title').textContent = correct
      ? feedback.assisted ? 'Верно с помощью'
        : feedback.attempts === 1
        ? 'Верно самостоятельно'
        : 'Верно после повторной попытки'
      : singleTask ? 'Неверно. Попробуем ещё раз' : 'Неверно. Карточка вернётся в конце';
    byId('result-answer').textContent = correct ? `Ответ: ${feedback.answer}` : `Твой ответ: ${feedback.answer}`;
    const correctAnswer = byId('result-correct-answer');
    correctAnswer.hidden = correct || !feedback.answer_revealed || typeof feedback.correct_answer !== 'string';
    correctAnswer.textContent = correctAnswer.hidden ? '' : `Правильный ответ: ${feedback.correct_answer}`;

    const changes = [];
    if (correct && feedback.assisted) changes.push('Без XP и подтверждения навыка: использована помощь');
    if (feedback.previous_topic_level !== feedback.topic_level) changes.push(`Сложность темы: L${feedback.previous_topic_level} → L${feedback.topic_level}`);
    if (feedback.previous_adaptive_level !== feedback.adaptive_level) changes.push(`Общая сложность: L${feedback.previous_adaptive_level} → L${feedback.adaptive_level}`);
    if (feedback.skill_mastery?.previous !== feedback.skill_mastery?.current) {
      changes.push(`Навык «${feedback.skill_mastery.skill_title}»: ${masteryLabels[feedback.skill_mastery.current]}`);
    }
    if (feedback.xp_gained) changes.push(`Опыт: +${feedback.xp_gained} XP`);
    for (const reward of feedback.rewards_unlocked || []) changes.push(`Новая награда: ${reward.title}`);
    byId('level-change').hidden = !changes.length;
    byId('level-change').textContent = changes.join(' · ');

    const explanation = byId('explanation');
    explanation.hidden = !correct && !feedback.answer_revealed;
    byId('explanation-text').textContent = explanation.hidden ? '' : feedback.explanation?.trim()
      ? feedback.explanation : 'Объяснение для этой редакции карточки пока недоступно.';
    const source = byId('explanation-source');
    const sourceUrl = explanation.hidden ? null : safeHelpUrl(feedback.source);
    source.hidden = !sourceUrl;
    source.href = sourceUrl || '#';
    const answerButton = byId('reveal-answer');
    answerButton.hidden = correct || !feedback.answer_available || Boolean(feedback.answer_revealed);
    const budget = renderRevealBudget('feedback-reveal-budget');
    const blocked = Boolean(budget && !budget.can_reveal);
    setShareActionDisabled(answerButton, blocked);
    const action = feedback.explanation_available ? 'Показать ответ и объяснение' : 'Показать правильный ответ';
    answerButton.textContent = budget && !blocked
      ? `${action} — ${budget.token_cost === 0 ? 'бесплатно' : '1 жетон'}` : action;
    const helpNote = byId('answer-help-note');
    helpNote.hidden = answerButton.hidden;
    helpNote.textContent = blocked
      ? 'Нет доступных раскрытий. Можно бесплатно разобрать принцип, если он доступен, и продолжить исправление.'
      : 'Это раскроет правильный ответ. Карточка останется в очереди исправления; после помощи за её завершение не будет XP и подтверждения навыка.';
    const theoryButton = byId('open-theory');
    theoryButton.hidden = correct || !feedback.theory_available;
    theoryButton.textContent = feedback.theory_viewed ? 'Открыть разбор ещё раз' : 'Разобрать принцип';
    byId('theory-note').hidden = correct || !feedback.theory_viewed;
    byId('next-question').textContent = singleTask
      ? correct ? 'Завершить задание' : 'Попробовать ещё раз'
      : correct ? 'Следующий вопрос' : 'Продолжить';
    show('feedback');
  }

  function safeHelpUrl(value) {
    try {
      const url = new URL(value);
      return ['https:', 'http:'].includes(url.protocol) ? url.href : null;
    } catch { return null; }
  }

  function closeTheory() {
    byId('theory-dialog').hidden = true;
    document.body.classList.remove('theory-open');
    helpReturnFocus?.focus();
    recordActivity();
  }

  function renderTheory(theory, reference = false) {
    byId('help-kind').textContent = !reference ? 'РАЗБОР ПРИНЦИПА'
      : theory.source_kind === 'design_principle' ? 'СПРАВКА · ПРОЕКТИРОВАНИЕ' : 'СПРАВКА · C++23';
    byId('theory-title').textContent = theory.title;
    byId('theory-principle').textContent = theory.principle;
    byId('theory-mechanism').textContent = theory.mechanism;
    byId('theory-example').textContent = theory.example;
    byId('theory-mistake').textContent = theory.common_mistake;
    const sources = theory.sources.map(safeHelpUrl).filter(Boolean).map((url, index) => {
      const link = element('a', '', `Источник ${index + 1} ↗`);
      link.href = url;
      link.target = '_blank';
      link.rel = 'noreferrer';
      return link;
    });
    byId('theory-sources').replaceChildren(...sources);
    byId('theory-dialog').hidden = false;
    document.body.classList.add('theory-open');
    byId('close-theory').focus();
    recordActivity();
  }

  async function openTheory() {
    const feedback = state.session?.feedback;
    if (!feedback) return;
    helpReturnFocus = byId('open-theory');
    try {
      const response = await api('session/theory', {
        question_id: feedback.question_id, content_revision: feedback.content_revision, expected_attempt: feedback.attempts,
      });
      state.session = response.session;
      renderFeedback(state.session.feedback);
      renderTheory(response.theory);
    } catch (error) {
      byId('feedback-error').textContent = error.message;
    }
  }

  async function revealAnswer() {
    if (state.busy || state.session?.phase !== 'feedback' || !state.session.feedback?.answer_available ||
        state.session.feedback.correct || state.session.feedback.answer_revealed ||
        state.session.answer_reveal_budget?.can_reveal === false) return;
    const previous = state.session;
    try {
      const response = await api('session/theory', {
        question_id: previous.feedback.question_id, content_revision: previous.feedback.content_revision,
        expected_attempt: previous.feedback.attempts, kind: 'answer',
      });
      state.session = response.session;
      renderFeedback(state.session.feedback);
      byId('explanation').focus();
    } catch (error) {
      byId('feedback-error').textContent = error.message;
    }
  }

  async function openReference(questionId, contentRevision, referenceId, button) {
    const sessionId = state.session?.session_id;
    const isCurrent = () => state.session?.session_id === sessionId && state.session?.phase === 'question' &&
      state.session?.question?.id === questionId && state.session.question.content_revision === contentRevision;
    if (state.busy || !isCurrent()) return;
    helpReturnFocus = button;
    button.disabled = true;
    try {
      const response = await api('session/reference', {
        question_id: questionId, content_revision: contentRevision, reference_id: referenceId,
      });
      if (!isCurrent() || response.question_content_revision !== contentRevision) return;
      state.session.question.assisted = response.assisted;
      byId('answer-error').textContent = '';
      byId('reference-assisted').hidden = false;
      // Do not rerender: keep the typed answer and any selected matching pair.
      renderTheory(response.reference, true);
    } catch (error) {
      if (isCurrent()) byId('answer-error').textContent = error.message;
    } finally { button.disabled = false; }
  }

  async function nextQuestion() {
    if (state.busy || state.session?.phase !== 'feedback') return;
    const previous = state.session;
    rememberNext(previous);
    prepareFeedbackAudio();
    byId('feedback-error').textContent = '';
    try {
      state.session = await api('session/next', {
        expected_total_attempts: previous.progress.total_attempts,
      });
      forgetNext();
      const receipt = state.session;
      renderSession();
      celebrateCompletion(receipt);
    } catch (error) {
      // The server may already have committed Next (or completion). Read the
      // authoritative state; never blindly send another advancing operation.
      try {
        const result = await loadCompletionReceipt(previous.session_id);
        if (result) {
          forgetNext();
          renderCompleted(result.summary, result.xp_gained, result.learning, result);
          return;
        }
        await reloadCardHome();
        if (state.session?.session_id === previous.session_id) await alignSessionSubject();
        void loadDaily();
        renderProfileAppearance();
        if (state.session?.session_id === previous.session_id) {
          renderSession();
          if (state.session.phase === 'feedback' &&
              state.session.progress.total_attempts === previous.progress.total_attempts) {
            byId('feedback-error').textContent = error.message;
          } else {
            forgetNext();
          }
        } else {
          forgetNext();
          renderHome();
          // No active session is not proof of completion: another tab may
          // have stopped or switched it. Do not invent a completion receipt.
          const nextAction = state.session ? 'Текущую тренировку можно продолжить с главной.'
            : 'Можно начать новую тренировку.';
          const saved = state.bootstrap.saved_sessions?.length
            ? ' Незавершённые тренировки доступны в списке ниже.' : '';
          byId('home-notice').textContent =
            `Состояние тренировки обновлено. Прогресс загружен с сервера. ${nextAction}${saved}`;
          byId('home-notice').hidden = false;
        }
      } catch {
        byId('feedback-error').textContent =
          'Не удалось проверить состояние тренировки. Дождись связи и нажми «Следующий вопрос» ещё раз.';
      }
    }
  }

  function newRequestId() {
    if (window.crypto.randomUUID) return window.crypto.randomUUID();
    const bytes = window.crypto.getRandomValues(new Uint8Array(16));
    bytes[6] = (bytes[6] & 15) | 64;
    bytes[8] = (bytes[8] & 63) | 128;
    const hex = Array.from(bytes, (byte) => byte.toString(16).padStart(2, '0')).join('');
    return `${hex.slice(0, 8)}-${hex.slice(8, 12)}-${hex.slice(12, 16)}-${hex.slice(16, 20)}-${hex.slice(20)}`;
  }

  function openCardReport() {
    if (state.busy || !state.session) return;
    const phase = state.session.phase;
    const card = phase === 'feedback' ? state.session.feedback : state.session.question;
    const questionId = card.question_id || card.id;
    const key = `${questionId}:${card.content_revision}:${phase}`;
    if (reportDraft?.key !== key) {
      reportDraft = { key, questionId, revision: card.content_revision, phase, payload: null, receipt: null };
      byId('report-category').value = 'technical_error';
      byId('report-comment').value = '';
      byId('report-error').textContent = '';
    }
    byId('report-card-number').textContent = card.public_id;
    const sent = Boolean(reportDraft.receipt);
    byId('report-success').hidden = !sent;
    byId('report-success').textContent = sent ? `Отзыв №${reportDraft.receipt.feedback_id} принят. Спасибо, проверим!` : '';
    byId('report-category').disabled = sent;
    byId('report-comment').disabled = sent;
    byId('send-report').hidden = sent;
    byId('card-report-dialog').showModal();
    (sent ? byId('close-report') : byId('report-comment')).focus();
  }

  async function sendCardReport(event) {
    event.preventDefault();
    if (state.busy || !reportDraft || reportDraft.receipt) return;
    const comment = byId('report-comment').value.trim();
    if (!comment) {
      byId('report-error').textContent = 'Опиши, что стоит проверить.';
      return;
    }
    const category = byId('report-category').value;
    // Keep the same id after a timeout; the first request may already have been saved.
    if (!reportDraft.payload || reportDraft.payload.comment !== comment || reportDraft.payload.category !== category) {
      reportDraft.payload = { request_id: newRequestId(), question_id: reportDraft.questionId,
        content_revision: reportDraft.revision, phase: reportDraft.phase, category, comment };
    }
    byId('report-error').textContent = '';
    byId('report-category').disabled = true;
    byId('report-comment').disabled = true;
    try {
      reportDraft.receipt = await api('card-feedback', reportDraft.payload);
      byId('report-success').textContent = `Отзыв №${reportDraft.receipt.feedback_id} принят. Спасибо, проверим!`;
      byId('report-success').hidden = false;
      byId('send-report').hidden = true;
      byId('close-report').focus();
    } catch (error) {
      byId('report-error').textContent = `${error.message} Текст сохранён в форме, можно отправить повторно.`;
      byId('report-category').disabled = false;
      byId('report-comment').disabled = false;
    }
  }

  const reviewStatuses = { new: 'Новый', in_review: 'Проверяется', resolved: 'Исправлен', rejected: 'Отклонён' };
  const reportCategories = { technical_error: 'Техническая ошибка', unclear_wording: 'Неясная формулировка',
    answer_or_source: 'Ответ или источник', other: 'Другое' };

  function reviewItem(item) {
    const article = element('article', 'panel review-card');
    const heading = element('h2', '', `${item.public_id} · отзыв №${item.feedback_id}`);
    const metadataText = () => `${reportCategories[item.category]} · ${reviewStatuses[item.status]} · ${new Date(item.created_at).toLocaleString('ru-RU')}`;
    const metadata = element('p', 'muted', metadataText());
    article.append(heading, metadata);
    article.append(element('p', 'review-comment', item.comment));
    const details = element('details', 'review-content');
    details.append(element('summary', '', `Редакция ${item.content_revision.slice(0, 12)} · ${item.phase === 'catalog' ? 'из банка карточек' : item.phase === 'question' ? 'во время ответа' : 'в разборе'}`));
    details.append(element('h3', '', item.content.text));
    if (item.content.code) details.append(element('pre', '', item.content.code));
    details.append(element('pre', '', JSON.stringify(item.content.task, null, 2)));
    details.append(element('p', '', item.content.explanation));
    if (item.content.source) details.append(element('p', 'muted', item.content.source));
    article.append(details);

    const referenceHistory = element('details', 'review-content review-reference-history');
    const references = item.references || [];
    referenceHistory.append(element('summary', '', `Справка до отправки отзыва: ${references.length}`));
    if (!references.length) {
      referenceHistory.append(element('p', 'muted',
        'Записей о конкретной статье нет. В старых версиях приложения такие сведения не сохранялись.'));
    }
    for (const view of references) {
      const content = view.content;
      referenceHistory.append(element('h3', '', content.title));
      referenceHistory.append(element('p', 'muted',
        `${view.reference_id} · редакция ${view.reference_content_revision.slice(0, 12)} · попытка ${view.attempt_number} · ${new Date(view.opened_at).toLocaleString('ru-RU')}`));
      referenceHistory.append(element('p', '', content.principle));
      referenceHistory.append(element('p', '', content.mechanism));
      referenceHistory.append(element('pre', '', content.example));
      referenceHistory.append(element('p', '', content.common_mistake));
      for (const source of content.sources) referenceHistory.append(element('p', 'muted', source));
    }
    article.append(referenceHistory);

    const form = element('form', 'review-form');
    const suffix = String(item.feedback_id);
    const status = element('select');
    status.id = `review-status-${suffix}`;
    for (const [value, label] of Object.entries(reviewStatuses)) {
      const option = element('option', '', label);
      option.value = value;
      status.append(option);
    }
    status.value = item.status;
    const statusLabel = element('label', '', 'Состояние');
    statusLabel.htmlFor = status.id;
    const decision = element('textarea');
    decision.id = `review-decision-${suffix}`;
    decision.rows = 3;
    decision.maxLength = 2000;
    decision.value = item.decision;
    const decisionLabel = element('label', '', 'Решение и обоснование');
    decisionLabel.htmlFor = decision.id;
    const source = element('input');
    source.id = `review-source-${suffix}`;
    source.type = 'url';
    source.placeholder = 'https://…';
    source.maxLength = 2048;
    source.value = item.source;
    const sourceLabel = element('label', '', 'Источник проверки');
    sourceLabel.htmlFor = source.id;
    const note = element('p', 'muted report-note', 'Для закрытия нужны решение и источник. Сначала внеси проверенную правку в банк, затем отметь отзыв исправленным.');
    const message = element('p', 'form-error');
    message.setAttribute('role', 'status');
    const save = element('button', 'secondary', 'Сохранить решение');
    save.type = 'submit';
    form.append(statusLabel, status, decisionLabel, decision, sourceLabel, source, note, message, save);
    form.addEventListener('submit', async (event) => {
      event.preventDefault();
      if (state.busy) return;
      try {
        const result = await api('admin/card-feedback/review', { feedback_id: item.feedback_id, version: item.version,
          status: status.value, decision: decision.value.trim(), source: source.value.trim() });
        item.version = result.version;
        item.status = result.status;
        metadata.textContent = metadataText();
        message.textContent = 'Решение сохранено.';
      } catch (error) {
        message.textContent = error.message;
      }
    });
    article.append(form);
    return article;
  }

  const catalog = { items: [], selected: null, detail: null, drafts: new Map(),
    page: 1, pages: 1, pageSize: 20, total: 0, bankTotal: 0, missing: 0, checked: 0, query: {} };

  function catalogFilters() {
    return { query: byId('catalog-search').value.trim(), topic: byId('catalog-topic').value,
      filter: byId('catalog-filter').value, page_size: Number(byId('catalog-page-size').value) };
  }

  function renderCatalogList() {
    const items = catalog.items;
    const first = items.length ? (catalog.page - 1) * catalog.pageSize + 1 : 0;
    const last = items.length ? first + items.length - 1 : 0;
    byId('catalog-count').textContent = `Показано ${first}–${last} из ${catalog.total} · всего ${catalog.bankTotal} · без справки: ${catalog.missing} · проверено: ${catalog.checked}`;
    byId('catalog-list').replaceChildren(...items.map(item => {
      const button = element('button', 'secondary');
      button.type = 'button';
      button.append(element('strong', '', `${item.public_id} · L${item.level} · ${item.topic}`));
      button.append(element('p', '', item.text.slice(0, 180)));
      button.append(element('small', 'muted', `${item.reviewed ? 'Проверено' : 'Не проверено'} · ${item.has_reference ? 'Справка есть' : 'Без справки'} · ${item.has_theory ? 'Теория есть' : 'Без теории'} · замечаний: ${item.open_feedback}`));
      button.addEventListener('click', () => void openCatalogCard(item.id));
      return button;
    }));
    if (!items.length) byId('catalog-list').append(element('p', 'muted', 'Карточки не найдены.'));
    byId('catalog-page-label').textContent = `Страница ${catalog.page} из ${catalog.pages}`;
    byId('catalog-page-prev').disabled = catalog.page <= 1;
    byId('catalog-page-next').disabled = catalog.page >= catalog.pages;
  }

  function showCatalogList() {
    catalog.selected = null;
    catalog.detail = null;
    byId('catalog-detail').hidden = true;
    byId('catalog-controls').hidden = false;
    byId('catalog-list').hidden = false;
    byId('catalog-pages').hidden = false;
    renderCatalogList();
  }

  async function fetchCatalogPage(page, query, navigation = {}) {
    const controls = ['catalog-search', 'catalog-topic', 'catalog-filter', 'catalog-page-size'].map(byId);
    for (const control of controls) control.disabled = true;
    try {
      const result = await api('admin/cards', { ...query, page, ...navigation });
      catalog.items = result.items;
      catalog.page = result.page;
      catalog.pages = result.pages;
      catalog.pageSize = result.page_size;
      catalog.total = result.total;
      catalog.bankTotal = result.bank_total;
      catalog.missing = result.missing;
      catalog.checked = result.checked;
      catalog.query = query;
      const topics = byId('catalog-topic');
      topics.replaceChildren(new Option('Все темы', ''), ...result.topics.map(topic =>
        new Option(`${topic.id.replace(':', ' · ')} (${topic.count})`, topic.id)));
      topics.value = query.topic || '';
      return result;
    } finally {
      for (const control of controls) control.disabled = false;
    }
  }

  async function loadCardCatalog(page = catalog.page, query = catalogFilters(), navigation = {}) {
    if (state.busy || !state.bootstrap?.feedback_admin) return;
    byId('catalog-error').textContent = '';
    try {
      await fetchCatalogPage(page, query, navigation);
      showCatalogList();
    } catch (error) { byId('catalog-error').textContent = error.message; }
  }

  function renderCatalogArticle(entry, label) {
    const details = element('details', 'review-content');
    details.append(element('summary', '', label + ' · ' + entry.title),
      element('p', '', entry.principle), element('p', '', entry.mechanism),
      element('pre', '', entry.example), element('p', '', entry.common_mistake));
    for (const source of entry.sources || []) details.append(element('p', 'muted', source));
    return details;
  }

  function currentCatalogDraft() {
    if (!catalog.selected || !catalog.detail) return null;
    const key = catalog.selected + ':' + catalog.detail.content_revision;
    if (!catalog.drafts.has(key)) catalog.drafts.set(key, { comment: '', category: 'unclear_wording', payload: null });
    return catalog.drafts.get(key);
  }

  function renderCatalogCard() {
    const item = catalog.items.find(row => row.id === catalog.selected);
    const data = catalog.detail;
    if (!item || !data) return;
    const q = data.content;
    const root = byId('catalog-content');
    root.replaceChildren(element('h2', '', q.public_id + ' · L' + q.level),
      element('p', 'muted', q.skill_id + ' · ' + data.content_revision.slice(0, 12)),
      element('p', '', q.text));
    if (q.code) root.append(element('pre', '', q.code));
    root.append(element('h3', '', 'Ответы'));
    const task = q.task;
    if (task.options) {
      for (const option of task.options) {
        const correct = task.correct_option_id === option.id || (task.correct_option_ids || []).includes(option.id);
        root.append(element('p', correct ? 'catalog-answer' : '', (correct ? '✓ ' : '○ ') + option.text));
      }
    } else if (task.accepted_answers) {
      root.append(element('p', 'catalog-answer', task.accepted_answers.join(' / ')));
    } else if (task.pairs) {
      for (const pair of task.pairs) root.append(element('p', 'catalog-answer', pair.left + ' → ' + pair.right));
    }
    root.append(element('h3', '', 'Объяснение'), element('p', '', q.explanation));
    if (q.source) root.append(element('p', 'muted', q.source));
    root.append(element('p', 'muted', `Открытых замечаний: ${item.open_feedback}`));
    if (data.references.length) for (const ref of data.references) root.append(renderCatalogArticle(ref, 'Справка'));
    else root.append(element('p', 'muted', 'Справка отсутствует.'));
    if (data.theory) root.append(renderCatalogArticle(data.theory, 'Теория'));
    else root.append(element('p', 'muted', 'Теория отсутствует.'));
    const draft = currentCatalogDraft();
    byId('catalog-note').value = draft.comment;
    byId('catalog-note-category').value = draft.category;
    byId('catalog-note-status').textContent = '';
    byId('catalog-reviewed').textContent = item.reviewed ? 'Снять отметку проверки' : 'Проверено мной';
    const index = catalog.items.findIndex(row => row.id === item.id);
    const position = (catalog.page - 1) * catalog.pageSize + index;
    byId('catalog-prev').disabled = index < 0 || position <= 0;
    byId('catalog-next').disabled = index < 0 || position >= catalog.total - 1;
    byId('catalog-controls').hidden = true;
    byId('catalog-pages').hidden = true;
    byId('catalog-list').hidden = true;
    byId('catalog-detail').hidden = false;
  }

  async function openCatalogCard(id) {
    if (state.busy || !state.bootstrap?.feedback_admin) return;
    byId('catalog-error').textContent = '';
    try {
      const data = await api('admin/cards/detail', { question_id: id });
      const item = catalog.items.find(row => row.id === id);
      if (!item || item.content_revision !== data.content_revision) throw new Error('Банк изменился. Обнови каталог.');
      catalog.selected = id;
      catalog.detail = data;
      renderCatalogCard();
    } catch (error) { byId('catalog-error').textContent = error.message; }
  }

  async function moveCatalogCard(delta) {
    if (state.busy || !catalog.selected) return;
    byId('catalog-error').textContent = '';
    const anchor = catalog.selected;
    try {
      const result = await fetchCatalogPage(catalog.page, catalog.query,
        { anchor_id: anchor, direction: delta < 0 ? 'prev' : 'next' });
      showCatalogList();
      if (result.selected_id) await openCatalogCard(result.selected_id);
    } catch (error) { byId('catalog-error').textContent = error.message; }
  }

  async function submitCatalogNote(event) {
    event.preventDefault();
    const draft = currentCatalogDraft();
    if (!draft || state.busy) return;
    const comment = draft.comment.trim();
    if (!comment) return;
    if (!draft.payload || draft.payload.comment !== comment || draft.payload.category !== draft.category)
      draft.payload = { request_id: newRequestId(), question_id: catalog.selected, content_revision: catalog.detail.content_revision,
        phase: 'catalog', category: draft.category, comment };
    try {
      const receipt = await api('card-feedback', draft.payload);
      const item = catalog.items.find(row => row.id === draft.payload.question_id);
      if (item) item.open_feedback += 1;
      draft.comment = ''; draft.payload = null;
      renderCatalogCard();
      byId('catalog-note-status').textContent = `Замечание №${receipt.feedback_id} принято.`;
    } catch (error) { byId('catalog-note-status').textContent = error.message + ' Текст сохранён в форме.'; }
  }

  async function markCatalogReviewed() {
    const item = catalog.items.find(row => row.id === catalog.selected);
    if (!item || state.busy) return;
    try {
      const result = await api('admin/cards/reviewed', { question_id: item.id, content_revision: item.content_revision, reviewed: !item.reviewed });
      item.reviewed = result.reviewed;
      renderCatalogCard();
    } catch (error) { byId('catalog-error').textContent = error.message; }
  }

  async function exportOpenReviews() {
    if (state.busy || !state.bootstrap?.feedback_admin) return;
    byId('review-error').textContent = '';
    byId('review-export-text').hidden = true;
    byId('copy-review-export').hidden = true;
    try {
      const items = [];
      for (const status of ['new', 'in_review']) {
        let before = 0;
        do {
          const data = await api('admin/card-feedback', { status, before_id: before });
          items.push(...data.items);
          before = data.next_before_id;
        } while (before);
      }
      const json = JSON.stringify({ schema_version: 1, exported_at: new Date().toISOString(), items }, null, 2);
      byId('review-export-text').value = json;
      byId('review-export-text').hidden = false;
      byId('copy-review-export').hidden = false;
      const url = URL.createObjectURL(new Blob([json], { type: 'application/json' }));
      const anchor = document.createElement('a');
      anchor.href = url; anchor.download = 'card-feedback.json'; document.body.append(anchor);
      anchor.click(); anchor.remove(); window.setTimeout(() => URL.revokeObjectURL(url), 1000);
    } catch (error) { byId('review-error').textContent = error.message; }
  }

  async function loadReviews(append = false) {
    if (state.busy || !state.bootstrap?.feedback_admin) return;
    byId('review-error').textContent = '';
    const filter = byId('review-filter');
    filter.disabled = true;
    try {
      const data = await api('admin/card-feedback', { status: filter.value, before_id: append ? reviewCursor : 0 });
      const cards = data.items.map(reviewItem);
      if (append) byId('review-items').append(...cards);
      else byId('review-items').replaceChildren(...(cards.length ? cards : [element('p', 'muted', 'Отзывов в этой очереди пока нет.')]));
      reviewCursor = data.next_before_id;
      byId('more-reviews').hidden = !reviewCursor;
    } catch (error) {
      byId('review-error').textContent = error.message;
    } finally {
      filter.disabled = false;
    }
  }

  async function loadStatistics() {
    if (state.busy || !state.bootstrap?.feedback_admin) return;
    byId('statistics-error').textContent = '';
    const period = byId('statistics-period');
    period.disabled = true;
    try {
      const data = await api('admin/statistics', { days: Number(period.value) });
      const content = byId('statistics-content');
      const date = (value) => value ? new Date(value).toLocaleString('ru-RU') : 'нет данных';
      const duration = (seconds) => seconds == null ? 'нет данных' : `${Math.round(seconds / 60)} мин`;
      const section = (title, pairs) => {
        const panel = element('section', 'panel');
        panel.append(element('h2', '', title));
        const list = element('dl', 'statistics-values');
        for (const [label, value] of pairs) list.append(element('dt', '', label), element('dd', '', String(value ?? 'нет данных')));
        panel.append(list);
        return panel;
      };
      const s = data.summary;
      const r = data.returns;
      const retention = (days) => r[`d${days}_eligible`]
        ? `${r[`d${days}_returned`]} из ${r[`d${days}_eligible`]} (${Math.round(100 * r[`d${days}_returned`] / r[`d${days}_eligible`])}%)`
        : 'ещё нет зрелой группы';
      const learningPanels = [];
      if (data.learning) {
        const l = data.learning;
        const first = l.first_training;
        const learningReturn = (value) => value.eligible
          ? `${value.returned} из ${value.eligible} (${value.rate}%) · ожидаем: ${value.pending}`
          : value.observed ? `ещё нет зрелой группы · ожидаем: ${value.pending}` : 'нет учебных ответов';
        learningPanels.push(section('Первый учебный опыт', [
          ['Первый принятый ответ (человек)', l.activated_users],
          ['Первую тренировку начали / ответили в ней', `${first.started_users} / ${first.answered_users}`],
          ['Первую тренировку полностью завершили', first.completed_users],
          ['Доля завершений первой тренировки', first.completion_rate == null ? 'нет данных' : `${first.completion_rate}%`],
        ]), element('p', 'muted', 'Активация — первый принятый ответ, в том числе неверный. Первая тренировка — первый наблюдаемый старт, а не первая за жизнь пользователя. Группы по датам первого ответа и первого старта считаются отдельно; повторный старт не становится первым. Доля завершений может расти. Конверсия приглашений не вычисляется: число приглашённых не учитывается.'),
        section('Возвраты к занятиям', [
          ['На следующий день после первого ответа (D1)', learningReturn(l.returns.d1)],
          ['На 7–9-й день после первого ответа', learningReturn(l.returns.d7_9)],
        ]), element('p', 'muted', `Группа первых ответов с ${l.cohort_since}, наблюдение до ${date(l.observed_at)}. Возврат требует принятого ответа, не просто открытия приложения. В знаменатель входят только те, для кого целевой день или всё окно уже закончилось по UTC. Учебная активность не доказывает сохранённое знание.`));
      } else {
        learningPanels.push(element('p', 'muted', 'Учебная статистика станет доступна после обновления сервера.'));
      }
      if (data.shared_challenges) {
        const c = data.shared_challenges;
        learningPanels.push(section('Задания по ссылке', [
          ['Запуски по ссылке / недоступные задания', `${c.opened} / ${c.blocked}`],
          ['Заданий начали / дали ответ', `${c.started} / ${c.answered}`],
          ['Заданий завершили', c.completed],
          ['Ответили в предложенной обычной практике', c.continued],
        ]), element('p', 'muted', 'Открытие — подписанный запуск Telegram, не нажатие ссылки или отправка сообщения. Повторная загрузка с теми же данными входа не создаёт новый запуск. Старты и продолжения отобраны по дате начала за период; ответы и завершения учитываются до текущего момента. Это отдельные счётчики, не конверсия и не доказательство обучения.'));
      }
      content.replaceChildren(element('p', 'muted', `Сбор начат: ${date(data.tracking_since)}. Дни — UTC. Прежняя история не восстановлена. Демонстрационные записи исключены; реальные тестеры Telegram учитываются как обычные пользователи. Автоматические проверки используют отдельную базу. Возвраты оцениваются только после полного окончания соответствующего дня.`),
        section('Пользователи и тренировки', [
          ['Запустили бота', s.bot_users], ['Открыли приложение', s.opened_users],
          ['Начали / завершили (человек)', `${s.started_users} / ${s.completed_users}`],
          ['Тренировок начато / завершено', `${s.sessions_started} / ${s.completed}`],
          ['Доля полных завершений', s.completion_rate == null ? 'нет данных' : `${s.completion_rate}%`],
          ['Незавершённые / истёк срок', `${s.active} / ${s.expired}`],
          ['Остановлены вручную / заменены новой', `${s.stopped} / ${s.replaced}`],
          ['Повреждённые / несовместимые снимки', s.technical_failure], ['Возобновлений', s.resumes],
          ['Открытие приложения на следующий день (D1)', retention(1)], ['Открытие приложения на седьмой день (D7)', retention(7)],
        ]), ...learningPanels, section('Практика и время', [
          ['Ответов / ошибок', `${s.attempts} / ${s.errors}`], ['Исправлений после ошибки', s.corrections],
          ['Карточек с разбором', s.theory_opened], ['Карточек со справкой', s.reference_opened],
          ['Новые / плановые повторения', `${s.new_cards} / ${s.review_cards}`],
          ['Досрочные повторения / попытки исправления', `${s.early_review_cards} / ${s.repair_attempts}`],
          ['Оценка активного времени', duration(s.active_seconds)],
          ['Медиана от старта до завершения, с паузами', duration(s.median_wall_seconds)],
          ...data.time_by_kind.map((row) => [
            `${({question: 'Ответ', feedback: 'Разбор ответа', theory: 'Теория'})[row.context] || row.context} · ${({new: 'новое', review: 'повторение', early_review: 'досрочное повторение', repair: 'исправление'})[row.practice_kind] || 'прочее'}`,
            duration(row.seconds),
          ]),
        ]));
      content.append(element('p', 'muted', 'Активное время — оценка по сигналам видимости приложения, не измерение внимания. Фон, длинные разрывы связи и работа владельца с отзывами не считаются учёбой. Доля завершений включает ещё открытые тренировки выбранной группы стартов и может расти.'));
      const daily = element('section', 'panel');
      daily.append(element('h2', '', 'Активность по дням'));
      const wrap = element('div', 'statistics-table-wrap');
      const table = element('table', 'statistics-table');
      const head = element('tr');
      for (const text of ['Дата', 'Входы¹', 'Отвечали¹', 'Старт', 'Финиш']) head.append(element('th', '', text));
      const thead = element('thead'); thead.append(head); table.append(thead);
      const tbody = element('tbody');
      for (const row of data.activity) {
        const tr = element('tr');
        for (const value of [row.day, row.visitors, row.learners, row.started, row.completed]) tr.append(element('td', '', value));
        tbody.append(tr);
      }
      table.append(tbody); wrap.append(table); daily.append(wrap, element('p', 'muted', '¹ Уникальные люди за день. Старт и финиш — события, поэтому могут относиться к разным тренировкам.'));
      content.append(daily);
      const t = data.technical;
      content.append(section('Состояние процесса', [
        ['Версия', t.version], ['Работает', duration(t.uptime_seconds)],
        ['HTTP-запросов / ошибок сервера', `${t.http_requests} / ${t.http_server_errors}`],
        ['Отказов из-за перегрузки', t.rejected_connections ?? 0],
        ['Ошибок чтения / отправки HTTP', `${t.http_read_errors ?? 0} / ${t.http_write_errors ?? 0}`],
        ['Очередь запросов', t.executor ? `${t.executor.pending} / ${t.executor.pending_limit}` : 'нет данных'],
        ['Занятых потоков', t.executor ? `${t.executor.active} / ${t.executor.workers}` : 'нет данных'],
        ['Соединений с БД: свободно / всего', `${t.pool_available} / ${t.pool_size}`],
        ['Последний успешный опрос Telegram', date(t.telegram_last_success ? t.telegram_last_success * 1000 : null)],
        ['Ошибок опроса Telegram', t.telegram_errors],
      ]));
      content.append(element('p', 'muted', 'Технические счётчики обнуляются при перезапуске процесса; учебные события сохраняются в PostgreSQL.'));
      const m = data.maintenance;
      content.append(section('Наблюдение за сервером', m ? [
        ['Последняя проверка', date(m.checked_at)], ['Проверена копия и восстановление', date(m.backup_verified_at)],
        ['Свободно на диске', m.disk_free_bytes == null ? 'нет данных' : `${(m.disk_free_bytes / 1073741824).toFixed(1)} ГиБ`],
        ['Замечания', m.issues?.join('; ') || 'нет'],
      ] : [['Состояние', 'Наблюдение на сервере ещё не подключено']]));
    } catch (error) { byId('statistics-error').textContent = error.message; }
    finally { period.disabled = false; }
  }

  function renderCompleted(summary, xpGained = 0, learning = null, receipt = null) {
    byId('practice-perfect').hidden = true;
    const dailyCompleted = isDailySession(receipt) || isDailySession();
    completedChallengeSessionId = receipt?.shared_challenge_id ? receipt.session_id : null;
    byId('related-practice').hidden = !completedChallengeSessionId;
    byId('back-home').textContent = completedChallengeSessionId || dailyCompleted ? 'На главную' : 'К новой тренировке';
    byId('back-home').className = completedChallengeSessionId || dailyCompleted ? 'secondary' : 'primary';
    forgetNext();
    const completedSubject = receipt?.subject_id || sessionSubject();
    state.session = null;
    if (completedSubject === state.direction) state.bootstrap.summary = summary;
    const confirmed = summary.skill_mastery.demonstrated + summary.skill_mastery.retained;
    const xpCopy = xpGained ? ` · +${xpGained} XP за тренировку` : '';
    const learningCopy = learning
      ? `Карточек завершено: ${learning.completed}. Самостоятельно с первого ответа: ${learning.first_try_correct}; исправлено после ошибки: ${learning.corrected_after_error}; со справкой с первого ответа: ${learning.assisted_first_try || 0}; разборов открыто: ${learning.theory_opened}; справок открыто: ${learning.reference_opened || 0}. `
      : '';
    byId('completed-copy').textContent = `${learningCopy}Всего подтверждено навыков: ${confirmed}; закреплено: ${summary.skill_mastery.retained}${xpCopy}.`;
    const credit = byId('completed-help-credit');
    credit.hidden = receipt?.help_token_granted !== true;
    credit.textContent = credit.hidden ? '' : '+1 жетон для раскрытия ответа';
    byId('completed-error').textContent = '';
    haptic('success');
    show('completed');
  }

  function confirmStop() {
    return new Promise((resolve) => {
      if (tg?.showConfirm) tg.showConfirm('Закончить текущую тренировку?', resolve);
      else resolve(window.confirm('Закончить текущую тренировку?'));
    });
  }

  let stopConfirmationPending = false;

  async function stopSession() {
    if (state.busy || stopConfirmationPending || !state.session) return;
    if (isDailySession()) return saveAndGoHome();
    const previous = state.session;
    stopConfirmationPending = true;
    try {
      if (!(await confirmStop())) return;
      // A native confirmation can outlive the screen or the session it refers to.
      if (state.busy || state.session !== previous) return;
      await api('session/stop');
      state.session = null;
      await refreshHome();
    } catch (error) {
      if (tg?.showAlert) tg.showAlert(error.message);
      else window.alert(error.message);
    } finally {
      stopConfirmationPending = false;
    }
  }

  async function refreshHome() {
    await reloadCardHome();
    void loadDaily();
    renderProfileAppearance();
    renderHome();
    forgetNext();
  }

  async function saveAndGoHome() {
    try { await refreshHome(); }
    catch (error) {
      if (tg?.showAlert) tg.showAlert(error.message);
      else window.alert(error.message);
    }
  }

  async function boot() {
    if (!tg?.initData) {
      byId('connection').textContent = 'Нет авторизации';
      show('auth-error');
      return;
    }
    try {
      cppBootstrap = await api('bootstrap');
      state.bootstrap = cppBootstrap;
      state.session = cppBootstrap.session;
      await loadSubjectCatalog();
      setupDirections();
      void loadDaily();
      byId('connection').textContent = 'Защищённый вход';
      renderProfileAppearance();
      const interrupted = pendingNext();
      if (interrupted) {
        try {
          const result = await loadCompletionReceipt(interrupted);
          if (result) {
            if (result.subject_id === 'linux' && cardSubjects.some(item => item.id === 'linux')) await selectCardSubject('linux');
            renderCompleted(result.summary, result.xp_gained, result.learning, result);
            return;
          }
          forgetNext();
          if (state.session?.session_id === interrupted) {
            await alignSessionSubject();
            renderSession();
            return;
          }
        } catch {
          renderHome();
          byId('home-notice').textContent =
            'Не удалось загрузить итог предыдущей тренировки. Открой приложение снова, чтобы повторить. Прогресс сохранён на сервере.';
          byId('home-notice').hidden = false;
          return;
        }
      }
      if (state.bootstrap.friend_invite && state.bootstrap.friends_available === true) {
        profileTab = 'friends';
        renderAchievements();
      }
      else if (state.bootstrap.shared_challenge) renderSharedChallenge(state.bootstrap.shared_challenge);
      else {
        renderHome();
        let preferred = new URL(window.location.href).searchParams.get('direction');
        try { preferred ||= localStorage.getItem(`cpp-recall-direction-v1:${state.bootstrap.user.id}`); } catch { /* Optional. */ }
        if (['linux', 'system_design'].includes(preferred) && directions().some(entry => entry.id === preferred)) await switchDirection(preferred);
      }
    } catch (error) {
      byId('auth-error-text').textContent = error.message;
      byId('connection').textContent = 'Ошибка входа';
      show('auth-error');
    }
  }

  function renderSharedChallenge(challenge) {
    byId('challenge-title').textContent = challenge.status === 'unavailable' ? 'Задание недоступно' : 'Мини-ревью C++';
    byId('challenge-meta').textContent = challenge.public_id
      ? `${challenge.topic_title} · ${challenge.public_id} · L${challenge.level}` : '';
    byId('challenge-copy').textContent = challenge.message;
    byId('challenge-error').textContent = '';
    byId('challenge-preserved').hidden = !state.session || state.session.shared_challenge_id === challenge.id;
    const button = byId('start-challenge');
    button.hidden = challenge.status === 'unavailable';
    button.textContent = challenge.status === 'locked' ? 'Подобрать практику'
      : state.session?.shared_challenge_id === challenge.id ? 'Продолжить задание' : 'Решить задание';
    show('shared-challenge');
  }

  async function startSharedChallenge() {
    const challenge = state.bootstrap.shared_challenge;
    if (state.busy || !challenge || challenge.status === 'unavailable') return;
    const button = byId('start-challenge');
    const label = button.textContent;
    button.textContent = 'Открываем…';
    byId('challenge-error').textContent = '';
    try {
      state.session = await requestSession(challenge.status === 'ready'
        ? { challenge_id: challenge.id } : { recommended: true });
      renderSession();
    } catch (error) { byId('challenge-error').textContent = error.message; }
    finally { button.textContent = label; }
  }

  async function shareCurrentChallenge() {
    if (state.busy || !state.session) return;
    const operation = ++shareOperation;
    const sessionId = state.session.session_id;
    const phase = state.session.phase;
    const card = phase === 'feedback' ? state.session.feedback : state.session.question;
    const status = byId(phase === 'feedback' ? 'share-feedback-status' : 'share-question-status');
    const sourceButton = byId(phase === 'feedback' ? 'share-feedback' : 'share-question');
    const current = () => operation === shareOperation && state.session?.session_id === sessionId
      && currentScreen === (phase === 'feedback' ? 'feedback' : 'training');
    const nativeSupported = typeof tg?.shareMessage === 'function' && tg?.isVersionAtLeast?.('8.0') === true;
    status.hidden = false;
    status.classList.remove('error-text');
    status.textContent = 'Готовим задание для отправки…';
    try {
      const share = await api('session/share', {
        question_id: card.question_id || card.id, content_revision: card.content_revision, native: nativeSupported,
      });
      if (!current()) return;
      const url = new URL('https://t.me/share/url');
      url.searchParams.set('url', share.url);
      url.searchParams.set('text', share.text);
      const message = element('span', 'share-message');
      const actions = element('span', 'share-tools');
      const open = element('a', 'text-button', 'Выбрать получателя в Telegram');
      open.href = url.href;
      open.target = '_blank';
      open.rel = 'noopener noreferrer';
      const copy = element('button', 'text-button', 'Скопировать ссылку');
      copy.type = 'button';
      const manual = element('input', 'share-link');
      manual.type = 'url';
      manual.value = share.url;
      manual.readOnly = true;
      manual.hidden = true;
      manual.setAttribute('aria-label', 'Ссылка на задание для копирования');
      const explainFallback = () => {
        message.textContent = 'Выбор получателя — в основном окне Telegram. Если список скрыт за приложением, переключись на Telegram. Тренировка останется открытой.';
      };
      open.addEventListener('click', event => {
        if (!current()) { event.preventDefault(); return; }
        explainFallback();
        if (typeof tg?.openTelegramLink === 'function') {
          event.preventDefault();
          try { tg.openTelegramLink(url.href); }
          catch {
            manual.hidden = false;
            message.textContent = 'Не удалось открыть Telegram. Можно скопировать ссылку и отправить её вручную.';
          }
        }
      });
      copy.addEventListener('click', async () => {
        if (!current() || copy.disabled) return;
        setShareActionDisabled(copy, true);
        try {
          if (!navigator.clipboard?.writeText) throw new Error('clipboard unavailable');
          await navigator.clipboard.writeText(share.url);
          if (current()) message.textContent = 'Ссылка скопирована. Отправь её в нужный чат Telegram.';
        } catch {
          if (current()) {
            manual.hidden = false;
            manual.focus();
            manual.select();
            message.textContent = 'Буфер обмена недоступен. Скопируй выделенную ссылку через меню или Ctrl+C.';
          }
        } finally { setShareActionDisabled(copy, false); }
      });
      actions.append(open, copy);
      status.replaceChildren(message, actions, manual);
      explainFallback();
      const prepared = share.prepared_message;
      if (!nativeSupported || typeof prepared?.id !== 'string' || !prepared.id
          || !Number.isSafeInteger(prepared.expiration_date) || prepared.expiration_date * 1000 <= Date.now()) return;
      const native = element('button', 'text-button', 'Отправить из приложения');
      native.type = 'button';
      actions.prepend(native);
      const openNative = () => {
        if (!current() || native.disabled) return;
        if (prepared.expiration_date * 1000 <= Date.now()) {
          message.textContent = 'Срок отправки истёк. Нажми «Поделиться» ещё раз или скопируй ссылку.';
          return;
        }
        setShareActionDisabled(native, true);
        setShareActionDisabled(sourceButton, true);
        message.textContent = 'Выбери получателя в окне отправки Telegram поверх приложения. Тренировка останется открытой.';
        let settled = false;
        const finish = text => {
          if (settled) return;
          settled = true;
          window.clearTimeout(timer);
          if (!current()) return;
          setShareActionDisabled(native, false);
          setShareActionDisabled(sourceButton, false);
          message.textContent = text;
        };
        // A missing native callback must not make the page look stuck or imply delivery.
        const timer = window.setTimeout(() => finish('Нет подтверждения отправки. Можно повторить её или скопировать ссылку.'), 20000);
        try {
          tg.shareMessage(prepared.id, sent => finish(sent === true
            ? 'Задание отправлено.' : 'Отправка не подтверждена. Можно повторить её или скопировать ссылку.'));
        } catch { finish('Не удалось открыть окно отправки. Можно выбрать получателя в основном окне Telegram или скопировать ссылку.'); }
      };
      native.addEventListener('click', openNative);
      openNative();
    } catch (error) {
      if (!current()) return;
      status.classList.add('error-text');
      status.textContent = error.message;
    }
  }

  byId('share-question').addEventListener('click', shareCurrentChallenge);
  byId('share-feedback').addEventListener('click', shareCurrentChallenge);
  byId('start-challenge').addEventListener('click', startSharedChallenge);
  byId('challenge-home').addEventListener('click', saveAndGoHome);
  byId('related-practice').addEventListener('click', async () => {
    if (state.busy || !completedChallengeSessionId) return;
    byId('completed-error').textContent = '';
    try {
      state.session = await requestSession({ after_challenge_session_id: completedChallengeSessionId });
      renderSession();
    } catch (error) { byId('completed-error').textContent = error.message; }
  });

  byId('refresh-statistics').addEventListener('click', loadStatistics);
  byId('statistics-period').addEventListener('change', loadStatistics);
  document.addEventListener('visibilitychange', recordActivity);
  window.addEventListener('pagehide', recordActivity);
  window.addEventListener('pageshow', recordActivity);
  byId('card-report-dialog').addEventListener('close', recordActivity);
  byId('report-question').addEventListener('click', () => queueMicrotask(recordActivity));
  byId('report-feedback').addEventListener('click', () => queueMicrotask(recordActivity));
  window.setInterval(recordActivity, 5000);
  byId('quick-start').addEventListener('click', () => {
    if (state.session && sessionSubject() === state.direction && !trainingSelectionChanged) renderSession();
    else if (trainingSelectionChanged || byId('training-settings').open || selectedValues('topic').length) startSession('home-error');
    else startRecommendedSession();
  });
  byId('report-question').addEventListener('click', openCardReport);
  byId('report-feedback').addEventListener('click', openCardReport);
  byId('card-report-form').addEventListener('submit', sendCardReport);
  byId('close-report').addEventListener('click', () => byId('card-report-dialog').close());
  byId('refresh-reviews').addEventListener('click', () => loadReviews());
  byId('catalog-controls').addEventListener('submit', event => {
    event.preventDefault();
    void loadCardCatalog(1);
  });
  for (const id of ['catalog-topic', 'catalog-filter', 'catalog-page-size'])
    byId(id).addEventListener('change', () => void loadCardCatalog(1));
  byId('catalog-page-prev').addEventListener('click', () => void loadCardCatalog(catalog.page - 1, catalog.query));
  byId('catalog-page-next').addEventListener('click', () => void loadCardCatalog(catalog.page + 1, catalog.query));
  byId('catalog-back').addEventListener('click', () => void loadCardCatalog(catalog.page, catalog.query,
    { anchor_id: catalog.selected }));
  byId('catalog-prev').addEventListener('click', () => moveCatalogCard(-1));
  byId('catalog-next').addEventListener('click', () => moveCatalogCard(1));
  byId('catalog-note').addEventListener('input', () => { const draft = currentCatalogDraft(); if (draft) draft.comment = byId('catalog-note').value; });
  byId('catalog-note-category').addEventListener('change', () => { const draft = currentCatalogDraft(); if (draft) draft.category = byId('catalog-note-category').value; });
  byId('catalog-note-form').addEventListener('submit', submitCatalogNote);
  byId('catalog-reviewed').addEventListener('click', markCatalogReviewed);
  byId('export-reviews').addEventListener('click', exportOpenReviews);
  byId('copy-review-export').addEventListener('click', async () => {
    try { await navigator.clipboard.writeText(byId('review-export-text').value); }
    catch { byId('review-export-text').focus(); byId('review-export-text').select(); }
  });
  byId('review-filter').addEventListener('change', () => loadReviews());
  byId('more-reviews').addEventListener('click', () => loadReviews(true));
  byId('open-rewards').addEventListener('click', () => openTab('achievements'));
  byId('notice-open-rewards').addEventListener('click', () => openTab('achievements'));
  syncUserPreferences();
  byId('open-user-settings').addEventListener('click', openUserSettings);
  byId('close-user-settings').addEventListener('click', () => byId('user-settings-dialog').close());
  byId('user-settings-dialog').addEventListener('close', () => {
    ++audioGeneration;
    if (settingsBackWasVisible) tg?.BackButton?.show();
    else tg?.BackButton?.hide();
  });
  byId('feedback-sound').addEventListener('change', changeFeedbackSound);
  byId('test-feedback-sound').addEventListener('click', previewFeedbackSound);
  byId('feedback-vibration').addEventListener('change', () => {
    feedbackVibrationEnabled = byId('feedback-vibration').checked;
    savePreference(feedbackVibrationKey, feedbackVibrationEnabled);
  });
  byId('feedback-animation').addEventListener('change', () => {
    feedbackAnimationEnabled = byId('feedback-animation').checked;
    savePreference(feedbackAnimationKey, feedbackAnimationEnabled);
    syncUserPreferences();
  });
  if (tg?.isVersionAtLeast?.('7.0')) tg.SettingsButton?.onClick(openUserSettings);
  byId('open-profile').addEventListener('click', () => openTab('achievements'));
  byId('start-session').addEventListener('click', () => startSession('setup-error'));
  byId('training-settings').addEventListener('change', (event) => {
    if (event.target.matches('input[name="topic"], input[name="mode"], input[name="level"]')) {
      trainingSelectionChanged = true;
      updateQuickStart();
    }
  });
  byId('open-settings').addEventListener('click', () => {
    const settings = byId('training-settings');
    settings.open = true;
    settings.scrollIntoView({ behavior: 'smooth', block: 'start' });
    settings.querySelector('summary').focus({ preventScroll: true });
  });
  function curriculumText(parent, tag, text, className) {
    const node = document.createElement(tag);
    node.textContent = text;
    if (className) node.className = className;
    parent.append(node);
    return node;
  }

  async function loadCurriculum() {
    if (state.busy) return;
    const operation = ++curriculumOperation;
    const topic = byId('curriculum-topic').value;
    renderCurriculumCodingEntry();
    const list = byId('curriculum-levels');
    list.replaceChildren();
    byId('curriculum-error').textContent = '';
    byId('curriculum-retry').hidden = true;
    byId('curriculum-status').textContent = 'Загружаем разделы…';
    byId('curriculum-topic').disabled = true;
    list.setAttribute('aria-busy', 'true');
    try {
      const data = await api('curriculum', { topic });
      if (operation !== curriculumOperation) return;
      byId('curriculum-topic').replaceChildren(...data.topics.map(item => {
        const option = document.createElement('option'); option.value = item.id; option.textContent = item.title; return option;
      }));
      byId('curriculum-topic').value = data.topic;
      byId('curriculum-status').textContent = `Рабочая сложность темы: L${data.working_level} · открытый максимум: L${data.unlocked_level}`;
      byId('curriculum-rule').textContent = data.passing_rule;
      if (!data.pilot) curriculumText(list, 'p', 'Здесь пока каталог практики. Подробная учебная последовательность готовится.', 'muted');
      for (const level of data.levels) {
        const details = document.createElement('details'); details.className = 'panel curriculum-level';
        details.open = level.level === data.working_level;
        const summary = curriculumText(details, 'summary', `L${level.level} · ${level.title}`);
        curriculumText(summary, 'small', `${level.unlocked ? 'Доступная сложность' : 'Пока закрыт'} · ${level.count} упражнений · решено ${level.completed} · повторить ${level.due}`, 'muted');
        curriculumText(details, 'p', level.goal);
        if (!level.content_ready) curriculumText(details, 'p', level.count
          ? 'Задания есть, но пока недостаточно разных проверок для полноценного продвижения.'
          : 'Упражнения этой сложности ещё готовятся.', 'muted');
        for (const unit of level.units) {
          const block = document.createElement('article'); block.className = 'curriculum-unit';
          curriculumText(block, 'h2', unit.title);
          const mastery = {unassessed:'ещё не проверен', encountered:'изучается', applying:'применяется', demonstrated:'подтверждён', retained:'закреплён', needs_recovery:'нужно восстановить'};
          curriculumText(block, 'p', `Навык: ${mastery[unit.mastery] || 'ещё не проверен'}`, 'muted');
          if (unit.prerequisites.length) curriculumText(block, 'p', `Предварительно: ${unit.prerequisites.map(item => item.title).join(', ')}`, 'muted');
          curriculumText(block, 'p', unit.questions.map(item => `${item.public_id}${item.due ? ' ↻' : item.completed ? ' ✓' : ''}`).join(' · '), 'curriculum-cards');
          const actions = document.createElement('div'); actions.className = 'curriculum-actions';
          const material = curriculumText(actions, 'button', 'Материалы', 'secondary'); material.type = 'button';
          material.disabled = !level.unlocked || !(unit.theory_ids.length || unit.reference_ids.length);
          if (!(unit.theory_ids.length || unit.reference_ids.length)) curriculumText(block, 'p', 'Материалы этого раздела ещё готовятся.', 'muted');
          const start = curriculumText(actions, 'button', 'Практиковаться', 'primary'); start.type = 'button'; start.disabled = !unit.can_practice;
          if (!unit.can_practice && level.unlocked) curriculumText(block, 'p', 'Практика откроется после предварительных навыков и достижения рабочей сложности.', 'muted');
          const articles = document.createElement('div'); articles.className = 'curriculum-materials'; articles.hidden = true;
          material.setAttribute('aria-expanded', 'false');
          material.addEventListener('click', async () => {
            if (state.busy) return;
            if (!articles.hidden) { articles.hidden = true; material.setAttribute('aria-expanded', 'false'); return; }
            byId('curriculum-error').textContent = '';
            try {
              const result = await api('curriculum', { topic, unit_id: unit.id });
              if (operation !== curriculumOperation) return;
              articles.replaceChildren(); articles.hidden = false; material.setAttribute('aria-expanded', 'true');
              if (result.blocked_session_id) {
                curriculumText(articles, 'p', result.message);
                const resume = curriculumText(articles, 'button', 'Продолжить тренировку', 'secondary'); resume.type = 'button';
                resume.addEventListener('click', async () => {
                  if (state.busy) return;
                  try { state.session = await api('session/resume', { session_id: result.blocked_session_id }); renderSession(); }
                  catch (error) { byId('curriculum-error').textContent = error.message; }
                });
              } else {
                const seen = new Set();
                for (const entry of [...result.theories, ...result.references]) {
                  // The same explanation can serve as both lesson and card
                  // reference. Keep both server identities, show its text once.
                  const presentation = JSON.stringify([entry.title, entry.principle, entry.mechanism, entry.example, entry.common_mistake, entry.sources]);
                  if (seen.has(presentation)) continue; seen.add(presentation);
                  const article = document.createElement('details');
                  curriculumText(article, 'summary', entry.title);
                  curriculumText(article, 'p', entry.principle);
                  curriculumText(article, 'p', entry.mechanism);
                  curriculumText(article, 'pre', entry.example);
                  curriculumText(article, 'p', `Частая ошибка: ${entry.common_mistake}`);
                  for (const url of entry.sources) {
                    if (!url.startsWith('https://')) continue;
                    const link = curriculumText(article, 'a', 'Первичный источник ↗');
                    link.href = url; link.target = '_blank'; link.rel = 'noopener noreferrer';
                  }
                  articles.append(article);
                }
                curriculumText(articles, 'p', 'Чтение не начисляет XP и не подтверждает навык. Проверь себя самостоятельно в практике.', 'muted');
              }
            } catch (error) { byId('curriculum-error').textContent = error.message; }
          });
          start.addEventListener('click', async () => {
            if (state.busy) return;
            try { state.session = await requestSession({ learning_unit_id: unit.id }); renderSession(); }
            catch (error) { byId('curriculum-error').textContent = error.message; }
          });
          block.append(actions, articles); details.append(block);
        }
        list.append(details);
      }
    } catch (error) {
      if (operation === curriculumOperation) {
        byId('curriculum-status').textContent = 'Не удалось загрузить разделы.';
        byId('curriculum-error').textContent = error.message; byId('curriculum-retry').hidden = false;
      }
    } finally {
      if (operation === curriculumOperation) { byId('curriculum-topic').disabled = false; list.setAttribute('aria-busy', 'false'); }
    }
  }
  byId('open-curriculum').addEventListener('click', () => openTab('curriculum'));
  byId('curriculum-back').addEventListener('click', () => { openTab('home'); byId('open-curriculum').focus(); });
  byId('curriculum-topic').addEventListener('change', loadCurriculum);
  byId('curriculum-retry').addEventListener('click', loadCurriculum);
  byId('submit-answer').addEventListener('click', submitAnswer);
  byId('open-theory').addEventListener('click', openTheory);
  byId('reveal-answer').addEventListener('click', revealAnswer);
  byId('close-theory').addEventListener('click', closeTheory);
  byId('close-theory-bottom').addEventListener('click', closeTheory);
  byId('theory-dialog').addEventListener('click', (event) => {
    if (event.target === byId('theory-dialog')) closeTheory();
  });
  byId('next-question').addEventListener('click', nextQuestion);
  byId('stop-session').addEventListener('click', saveAndGoHome);
  byId('finish-session').addEventListener('click', stopSession);
  byId('start-daily').addEventListener('click', startDaily);
  byId('retry-daily').addEventListener('click', () => { void loadDaily(); });
  byId('back-home').addEventListener('click', async () => {
    try {
      await refreshHome();
    } catch (error) {
      byId('completed-error').textContent = error.message;
    }
  });
  byId('clear-topics').addEventListener('click', () => {
    trainingSelectionChanged = true;
    updateQuickStart();
    for (const input of document.querySelectorAll('input[name="topic"]')) input.checked = false;
  });
  byId('frame-list').addEventListener('change', (event) => {
    if (event.target.name === 'profile-frame') selectProfileFrame(event.target.value);
  });
  for (const button of document.querySelectorAll('.tab-button')) {
    button.addEventListener('click', () => openTab(button.dataset.tab));
  }
  tg?.BackButton?.onClick?.(() => {
    if (byId('user-settings-dialog').open) byId('user-settings-dialog').close();
    else if (byId('card-report-dialog').open) byId('card-report-dialog').close();
    else if (!byId('theory-dialog').hidden) closeTheory();
    else if (currentScreen === 'coding') leaveCoding();
    else saveAndGoHome();
  });
  boot();
})();
