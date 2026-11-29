// Retry only Chromium startup, never a failed UI assertion.
import { spawn } from 'node:child_process';
import { mkdtemp, readFile, writeFile } from 'node:fs/promises';
import path from 'node:path';

const pause = ms => new Promise(resolve => setTimeout(resolve, ms));

async function stopFailedBrowser(browser, closed) {
  browser.kill('SIGTERM');
  await Promise.race([closed, pause(2000)]);
  if (browser.exitCode === null && browser.signalCode === null) {
    browser.kill('SIGKILL');
    await Promise.race([closed, pause(2000)]);
  }
}

export async function launchChromium(artifacts, { executable = process.env.CHROMIUM || 'chromium',
  startupTimeoutMs = 30000, attempts = 2 } = {}) {
  const failures = [];
  for (let attempt = 1; attempt <= attempts; attempt++) {
    const profile = await mkdtemp(path.join(artifacts, 'chromium-'));
    const browser = spawn(executable, ['--headless', '--no-sandbox', '--disable-dev-shm-usage',
      '--disable-background-networking', '--no-first-run', '--no-default-browser-check',
      '--host-resolver-rules=MAP * ~NOTFOUND, EXCLUDE 127.0.0.1, EXCLUDE localhost',
      '--remote-debugging-port=0', '--user-data-dir=' + profile, 'about:blank'],
    { stdio: ['ignore', 'ignore', 'pipe'] });
    let stderr = '', spawnError;
    browser.stderr.setEncoding('utf8');
    browser.stderr.on('data', chunk => { stderr = (stderr + chunk).slice(-32768); });
    browser.on('error', error => { spawnError = error; });
    const closed = new Promise(resolve => browser.once('close', resolve));
    let reason = 'DevTools readiness timeout';
    const deadline = Date.now() + startupTimeoutMs;
    while (Date.now() < deadline) {
      if (spawnError || browser.exitCode !== null || browser.signalCode !== null) {
        reason = spawnError?.message || 'Chromium exited: ' + (browser.exitCode ?? browser.signalCode);
        break;
      }
      try {
        const port = Number((await readFile(path.join(profile, 'DevToolsActivePort'), 'utf8')).split('\n')[0]);
        if (Number.isInteger(port) && port > 0 && port <= 65535) {
          const response = await fetch('http://127.0.0.1:' + port + '/json/version',
            { signal: AbortSignal.timeout(1000) });
          if (response.ok && (await response.json()).webSocketDebuggerUrl) {
            return { browser, port };
          }
        }
      } catch {
        // The port file may be incomplete or DevTools not yet listening.
      }
      await pause(100);
    }
    await stopFailedBrowser(browser, closed);
    const log = 'Chromium startup attempt ' + attempt + ': ' + reason + '\n' + stderr;
    await writeFile(path.join(artifacts, 'chromium-startup-' + attempt + '.log'), log);
    console.error(log);
    failures.push(reason);
  }
  throw new Error('Chromium failed to start: ' + failures.join('; '));
}
