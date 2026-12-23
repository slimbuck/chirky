// The last step of `make pi-test DEVICE=<name>`: run the C tests, cross-built
// into build/pi-test, on a Pi the workshop's configuration lists.
//
//   node tools/pi-test.cjs <device> <test>:<argument>...
//
// They run in a folder of their own beside the console's (its name with
// "-test" added), which is given the Pi build's files, the test programs and
// the approved images. The console's own folder is not touched, and the
// console keeps running.
'use strict';
const fs = require('node:fs');
const path = require('node:path');
const manifests = require('./build-manifest.cjs');
const { readConfig, findDevice, ssh } = require('../workshop/devices');
const deploy = require('../workshop/deploy');

const ROOT = path.join(__dirname, '..');
const OUT = path.join(ROOT, 'build', 'pi-test');
const MARK = '==chirky-test==';

async function main() {
  const [name, ...listed] = process.argv.slice(2);
  const tests = listed.map(entry => entry.split(':'));
  if (!name || !tests.length || tests.some(([test, argument]) => !/^[a-z0-9-]+$/.test(test) || !/^[a-z0-9/-]*$/.test(argument ?? '')))
    throw Object.assign(new Error('usage: make pi-test DEVICE=<name>'), { usage: true });
  const console_ = findDevice(readConfig(path.join(ROOT, 'workshop')), name);
  const device = { ...console_, remoteRoot: `${console_.remoteRoot}-test` };
  const build = manifests.check(JSON.parse(fs.readFileSync(path.join(ROOT, 'build', 'pi', 'build.json'), 'utf8')));
  const installed = await deploy.install(device, build, { restart: false });
  const references = fs.readdirSync(path.join(ROOT, 'tests', 'references'));
  // Saves kept from earlier builds, which the games' tests load.
  const kept = fs.readdirSync(path.join(ROOT, 'tests', 'saves'), { recursive: true, withFileTypes: true })
    .filter(entry => entry.isFile()).map(entry => path.relative(ROOT, path.join(entry.parentPath, entry.name)).split(path.sep).join('/'));
  const entries = [
    ...tests.map(([test]) => [`bin/${test}`, fs.readFileSync(path.join(OUT, 'bin', test)), 0o755]),
    ['build/tests/frame-module.so', fs.readFileSync(path.join(OUT, 'frame-module.so')), 0o755],
    ...references.map(file => [`tests/references/${file}`, fs.readFileSync(path.join(ROOT, 'tests', 'references', file))]),
    ...kept.map(file => [file, fs.readFileSync(path.join(ROOT, file))])];
  // Each test in turn, its output and then its exit code after a marker. A
  // test that has not finished in five minutes has failed (exit 124).
  const script = [`cd ${device.remoteRoot} && mkdir -p build/tests && tar -xf - || exit 1`,
    ...tests.map(([test, argument]) =>
      `printf '%s %s\\n' '${MARK}' '${test}'; timeout 300 ./bin/${test} ${argument ? `${device.remoteRoot}/${argument}` : ''} 2>&1; printf '\\n%s %s\\n' '${MARK}' $?`)].join('\n');
  let output;
  try { output = (await ssh(device, script, 900_000, deploy.tar(entries))).stdout; }
  catch (error) { output = error.result?.stdout || ''; if (!output.includes(MARK)) throw error; }
  const parts = output.split(new RegExp(`^${MARK} `, 'm')).slice(1);
  let failed = 0;
  for (let i = 0; i < tests.length; i++) {
    const [test] = tests[i], text = parts[2 * i] ?? '', code = (parts[2 * i + 1] ?? '').trim();
    const said = text.slice(text.indexOf('\n') + 1).trim();
    if (code === '0') console.log(`ok      ${test}`);
    else { failed++; console.log(`FAILED  ${test}${code ? ` (exit ${code})` : ' (did not run)'}\n${said.split('\n').map(line => '        ' + line).join('\n')}`); }
  }
  console.log(`\n${tests.length - failed} of ${tests.length} tests passed on ${console_.name} (build ${build.id}, ${installed.copied} files copied to ${device.remoteRoot}).`);
  if (failed) process.exitCode = 1;
}
main().catch(error => { console.error(error.message); process.exitCode = error.usage ? 2 : 1; });
