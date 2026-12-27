// Receives a report that a ReadMD user chose to send, and emails it to the
// project. Nothing is stored or logged here.
//
// POST /v1/report?kind=crash|problem|feedback&version=1.0.0
// The body is the report as the user saw it: plain UTF-8 text.

export const MAX_BYTES = 16 * 1024;
const FROM = 'reports@readmd.org';
const SUBJECTS = { crash: 'crash report', problem: 'problem report', feedback: 'feedback' };
// The most emails in one hour, for everyone together.
export const PER_HOUR = 10;

const reply = (status, text) =>
  new Response(text + '\n', { status, headers: { 'content-type': 'text/plain; charset=utf-8' } });

// Reads at most MAX_BYTES, whatever Content-Length says. null if longer.
async function readBody(request) {
  if (!request.body) return '';
  const parts = [];
  let size = 0;
  for await (const chunk of request.body) {
    size += chunk.byteLength;
    if (size > MAX_BYTES) return null;
    parts.push(chunk);
  }
  return new Blob(parts).text();
}

// One counter for the whole world, so the hourly cap cannot be got round by
// sending from many places. It holds only the current hour and a number.
export class HourlyCount {
  constructor(state) {
    this.storage = state.storage;
  }

  async fetch() {
    const hour = new Date().toISOString().slice(0, 13);
    const saved = await this.storage.get('count');
    const used = saved?.hour === hour ? saved.used : 0;
    if (used >= PER_HOUR) return new Response(null, { status: 429 });
    await this.storage.put('count', { hour, used: used + 1 });
    return new Response(null, { status: 204 });
  }
}

export default {
  async fetch(request, env) {
    const url = new URL(request.url);
    if (url.pathname !== '/v1/report') return reply(404, 'Not found');
    if (request.method !== 'POST') return reply(405, 'Send a POST');

    // Browsers add Origin; ReadMD does not. This keeps web pages from posting here.
    if (request.headers.has('origin')) return reply(403, 'Not from a web page');

    const kind = url.searchParams.get('kind');
    const version = url.searchParams.get('version') ?? '';
    if (!Object.hasOwn(SUBJECTS, kind) || !/^\d{1,3}(\.\d{1,3}){2}$/.test(version)) {
      return reply(400, 'Unknown kind or version');
    }

    // Flood protection: per sender address, and for everyone together.
    const sender = request.headers.get('cf-connecting-ip') ?? 'unknown';
    const one = await env.PER_SENDER.limit({ key: sender });
    if (!one.success || !(await env.OVERALL.limit({ key: 'all' })).success) {
      return reply(429, 'Too many reports, try again later');
    }

    const text = await readBody(request);
    if (text === null) return reply(413, 'Report too long');
    if (!text.trim()) return reply(400, 'Empty report');

    // Counted last, so refused requests do not use up the hour.
    const hourly = await env.HOURLY.get(env.HOURLY.idFromName('all')).fetch('https://hourly/take');
    if (!hourly.ok) return reply(429, 'Too many reports this hour, try again later');

    try {
      await env.EMAIL.send({
        to: env.REPORT_TO,
        from: FROM,
        subject: `ReadMD ${version} ${SUBJECTS[kind]}`,
        text,
      });
    } catch (e) {
      console.error('send failed', e.code ?? e.name);
      return reply(502, 'Could not send');
    }
    return reply(200, 'Sent');
  },
};
