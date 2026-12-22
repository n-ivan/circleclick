// Runs a script in a real browser over plain HTTP, as the console serves the page.
import assert from 'node:assert/strict';
import { spawn, spawnSync } from 'node:child_process';
import { mkdtemp, rm } from 'node:fs/promises';
import { createServer } from 'node:http';
import { tmpdir } from 'node:os';
import { join } from 'node:path';
import { build } from 'esbuild';

/**
 * Bundles `script`, whose default export is an async function, and returns what it resolves to.
 * `files` maps URLs to [type, body]. `respond` may answer other requests by returning true.
 * Returns undefined when no browser is installed outside CI.
 */
export async function runInBrowser(script, files, respond = () => false) {
  const names = ['google-chrome', 'google-chrome-stable', 'chromium', 'chromium-browser'];
  const browser = process.env.CHROME || names.find(name => spawnSync(name, ['--version']).status === 0);
  if (!browser) {
    assert.ok(!process.env.CI, 'Chrome is required in CI.');
    return undefined;
  }
  const report = `
import run from 'script';
run().catch(error => ({ error: String(error) }))
  .then(results => fetch('/results', { method: 'POST', body: JSON.stringify(results) }));
`;
  const resolveDir = import.meta.dirname;
  const bundle = await build({
    stdin: { contents: report, resolveDir }, bundle: true, write: false, format: 'esm',
    plugins: [{ name: 'script', setup(context) {
      context.onResolve({ filter: /^script$/ }, () => ({ path: 'script', namespace: 'script' }));
      context.onLoad({ filter: /.*/, namespace: 'script' }, () => ({ contents: script, resolveDir, loader: 'ts' }));
    } }],
  });
  const served = {
    ...files,
    '/test': ['text/html', '<!doctype html><script type="module" src="/test.js"></script>'],
    '/test.js': ['text/javascript', bundle.outputFiles[0].text],
  };
  let finish;
  const received = new Promise(resolve => { finish = resolve; });
  const server = createServer(async (request, response) => {
    if (request.url === '/results') {
      let body = '';
      for await (const chunk of request) body += chunk;
      response.end();
      finish(JSON.parse(body));
      return;
    }
    if (await respond(request, response)) return;
    const file = served[request.url];
    response.writeHead(file ? 200 : 404, file && { 'Content-Type': file[0] });
    response.end(file?.[1]);
  });
  await new Promise(resolve => server.listen(0, '127.0.0.1', resolve));

  const profile = await mkdtemp(join(tmpdir(), 'circleclick-chrome-'));
  // Only local fixtures are opened. CI runners cannot always start the sandbox.
  const chrome = spawn(browser, ['--headless=new', '--no-sandbox', '--disable-gpu', '--no-first-run',
    `--user-data-dir=${profile}`, `--host-resolver-rules=MAP console.test 127.0.0.1`,
    `http://console.test:${server.address().port}/test`], { stdio: 'ignore' });
  const exited = new Promise(resolve => chrome.once('exit', resolve));
  let timer;
  try {
    const results = await Promise.race([
      received,
      exited.then(() => { throw new Error('The browser closed early.'); }),
      new Promise((_, reject) => { timer = setTimeout(() => reject(new Error('The browser test timed out.')), 90000); }),
    ]);
    assert.equal(results.error, undefined);
    return results;
  } finally {
    clearTimeout(timer);
    chrome.kill();
    await exited;
    server.closeAllConnections();
    server.close();
    await rm(profile, { recursive: true, force: true, maxRetries: 5 });
  }
}
