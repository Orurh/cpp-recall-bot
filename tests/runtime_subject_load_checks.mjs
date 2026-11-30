// Bounded mixed-subject load against the real HTTP server and disposable PostgreSQL.
import assert from 'node:assert/strict';
import { randomUUID } from 'node:crypto';
import { readdirSync, readFileSync } from 'node:fs';
import path from 'node:path';
import { performance } from 'node:perf_hooks';

function loadBank(directory, bank = new Map()) {
  for (const entry of readdirSync(directory, { withFileTypes: true })) {
    const file = path.join(directory, entry.name);
    if (entry.isDirectory()) loadBank(file, bank);
    else if (entry.name.endsWith('.json')) {
      const card = JSON.parse(readFileSync(file, 'utf8'));
      bank.set(card.id, card);
    }
  }
  return bank;
}

export async function checkSubjectLoad({ api, sql, firstUser, users = 8, concurrency = 4 }) {
  assert(Number.isInteger(users) && users >= 2 && users <= 128);
  assert(Number.isInteger(concurrency) && concurrency >= 1 && concurrency <= 8);
  const bank = loadBank('content/linux/questions', loadBank('content/questions'));
  const samples = new Map();
  let requests = 0;
  let failures = 0;
  const started = performance.now();
  async function request(route, user, body = {}, expected = 200) {
    const begin = performance.now();
    try {
      const response = await api(route, user, body, 0, 10000);
      assert.equal(response.status, expected, route + ' unexpected HTTP status');
      return await response.json();
    } catch (error) {
      ++failures;
      throw error;
    } finally {
      ++requests;
      const values = samples.get(route) || [];
      values.push(performance.now() - begin);
      samples.set(route, values);
    }
  }
  async function subject(user, sid) {
    const data = await request('subjects', user, { subject_id: sid });
    assert.equal(data.subject_id, sid);
    assert(data.subjects.some(item => item.id === 'linux'));
    return data.summary;
  }
  async function start(user, sid) {
    const body = { subject_id: sid, request_id: randomUUID(), modes: sid === 'linux' ? ['theory', 'api', 'code'] : ['theory'], topics: sid === 'cpp' ? ['language_core'] : [], level: 1 };
    const session = await request('sessions', user, body);
    assert.equal(session.subject_id, sid);
    assert.equal(session.phase, 'question');
    assert.equal(bank.get(session.question.id)?.subject_id || 'cpp', sid);
    return { session, body };
  }
  async function runUser(user, index) {
    const sid = index % 2 === 0 ? 'cpp' : 'linux';
    const other = sid === 'cpp' ? 'linux' : 'cpp';
    const before = await subject(user, sid);
    const otherBefore = await subject(user, other);
    assert.equal(before.attempt_count, 0);
    assert.equal(otherBefore.attempt_count, 0);
    const { session, body } = await start(user, sid);
    const replay = await request('sessions', user, body);
    assert.deepEqual(replay, session, 'start replay changed presentation');
    const card = bank.get(session.question.id);
    assert(['single_choice', 'short_answer'].includes(card.task.type), 'unexpected load fixture task');
    const key = card.task.type === 'short_answer' ? card.task.accepted_answers[0] : card.task.correct_option_id;
    assert.equal(typeof key, 'string');
    const answer = { session_id: session.session_id, question_id: card.id,
      expected_attempt: session.progress.attempt, content_revision: session.question.content_revision,
      answer: key };
    assert.equal((await request('session/answer', user, answer)).session.feedback.correct, true);
    const parked = await start(user, other);
    assert.notEqual(parked.session.session_id, session.session_id);
    await request('session/answer', user, answer, 409);
    const restored = await request('session/resume', user, { session_id: session.session_id });
    assert.equal(restored.subject_id, sid);
    assert.equal(restored.phase, 'feedback');
    assert.equal(restored.progress.total_attempts, 1);
    const duplicate = await request('session/answer', user, answer);
    assert.equal(duplicate.session.feedback.correct, true);
    const after = await subject(user, sid);
    const otherAfter = await subject(user, other);
    assert.equal(after.attempt_count, 1);
    assert.equal(otherAfter.attempt_count, 0);
    assert.equal(after.xp.total, otherAfter.xp.total, 'account XP must be shared');
    assert.equal(sql(`SELECT count(*) FROM attempts WHERE user_id = ${user}`), '1');
    assert.equal(sql(`SELECT count(*) FROM sessions WHERE user_id = ${user}`), '2');
    assert.equal(sql(`SELECT count(*) FROM active_training_sessions WHERE user_id = ${user}`), '1');
  }
  let next = 0;
  const outcomes = await Promise.allSettled(Array.from({ length: concurrency }, async () => {
    while (next < users) {
      const index = next++;
      await runUser(firstUser + index, index);
    }
  }));
  const elapsed = performance.now() - started;
  const percentile = (sorted, p) => Number(sorted[Math.max(0, Math.ceil(sorted.length * p) - 1)].toFixed(2));
  const routes = Object.fromEntries([...samples].map(([route, values]) => {
    values.sort((a, b) => a - b);
    return [route, { count: values.length, p50_ms: percentile(values, .5),
      p95_ms: percentile(values, .95), p99_ms: percentile(values, .99), max_ms: percentile(values, 1) }];
  }));
  const snapshotBytes = Number(sql(`SELECT COALESCE(max(octet_length(state_json::text)), 0)
    FROM saved_training_sessions WHERE user_id BETWEEN ${firstUser} AND ${firstUser + users - 1}`));
  console.log('SUBJECT_LOAD ' + JSON.stringify({ users, concurrency, requests, failures,
    elapsed_ms: Math.round(elapsed), requests_per_second: Number((requests * 1000 / elapsed).toFixed(2)),
    snapshot_max_bytes: snapshotBytes, routes }));
  for (const result of outcomes) if (result.status === 'rejected') throw result.reason;
  assert.equal(next, users);
  assert.equal(failures, 0);
  assert(snapshotBytes > 0 && snapshotBytes < 1024 * 1024, 'snapshot size exceeds storage contract');
}
