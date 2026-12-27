// node --test server/report/
import assert from 'node:assert/strict';
import { test } from 'node:test';
import worker, { HourlyCount, MAX_BYTES, PER_HOUR } from './worker.js';

// A real HourlyCount over a Map standing in for Cloudflare's storage.
function hourlyCounter() {
  const data = new Map();
  const object = new HourlyCount({ storage: { get: async (k) => data.get(k), put: async (k, v) => data.set(k, v) } });
  return { data, binding: { idFromName: (n) => n, get: () => object } };
}

function setup({ allow = true, fail = false } = {}) {
  const sent = [];
  const limiter = { limit: async () => ({ success: allow }) };
  const hourly = hourlyCounter();
  const env = {
    HOURLY: hourly.binding,
    REPORT_TO: 'owner@example.com',
    PER_SENDER: limiter,
    OVERALL: limiter,
    EMAIL: {
      send: async (m) => {
        if (fail) throw Object.assign(new Error('no'), { code: 'E_TEST' });
        sent.push(m);
      },
    },
  };
  return { env, sent, hourly };
}

const post = (env, { query = 'kind=crash&version=1.0.1', body = 'It closed.', path = '/v1/report', ...init } = {}) =>
  worker.fetch(new Request(`https://report.readmd.org${path}?${query}`, { method: 'POST', body, ...init }), env);

test('a report is emailed with its subject and text', async () => {
  const { env, sent } = setup();
  assert.equal((await post(env, { body: 'Café\r\nline two' })).status, 200);
  assert.deepEqual(sent, [
    { to: 'owner@example.com', from: 'reports@readmd.org', subject: 'ReadMD 1.0.1 crash report', text: 'Café\r\nline two' },
  ]);
});

test('anything else is refused and nothing is sent', async () => {
  const { env, sent } = setup();
  const cases = [
    [{ path: '/other' }, 404],
    [{ method: 'GET', body: null }, 405],
    [{ headers: { origin: 'https://example.com' } }, 403],
    [{ query: 'kind=spam&version=1.0.1' }, 400],
    [{ query: 'kind=toString&version=1.0.1' }, 400],
    [{ query: 'kind=crash&version=1.0.1%0d%0aBcc:x' }, 400],
    [{ body: '  ' }, 400],
    [{ body: 'x'.repeat(MAX_BYTES + 1) }, 413],
  ];
  for (const [options, status] of cases) assert.equal((await post(env, options)).status, status, JSON.stringify(status));
  assert.equal(sent.length, 0);
});

test('too many reports are turned away', async () => {
  const { env, sent } = setup({ allow: false });
  assert.equal((await post(env)).status, 429);
  assert.equal(sent.length, 0);
});

test('a failed email is reported to the app, so it can offer email instead', async () => {
  assert.equal((await post(setup({ fail: true }).env)).status, 502);
});

test('no more than the hourly cap is emailed, and the next hour starts again', async () => {
  const { env, sent, hourly } = setup();
  for (let i = 0; i < PER_HOUR; i++) assert.equal((await post(env)).status, 200);
  assert.equal((await post(env)).status, 429);
  assert.equal(sent.length, PER_HOUR);
  hourly.data.set('count', { hour: '2000-01-01T00', used: PER_HOUR });
  assert.equal((await post(env)).status, 200);
});

test('refused requests do not use up the hour', async () => {
  const { env, hourly } = setup();
  await post(env, { body: ' ' });
  assert.equal(hourly.data.size, 0);
});
