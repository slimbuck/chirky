// make pi's compiler and Pi libraries are the ones this checkout names.
//   node tools/pi-toolchain.cjs <zig> <pi-libs>                      check
//   node tools/pi-toolchain.cjs fetch-libraries <pi-libs> [device]   copy them from a Pi
'use strict';
const fs = require('node:fs');
const path = require('node:path');
const { execFileSync } = require('node:child_process');

const LIBRARIES = ['libdrm.so.2', 'libgbm.so.1', 'libEGL.so.1', 'libGLESv2.so.2'];
const HEADER_FOLDERS = ['EGL', 'GLES2', 'GLES3', 'KHR'];
const HEADERS = ['EGL/egl.h', 'EGL/eglext.h', 'GLES2/gl2.h', 'GLES2/gl2ext.h', 'GLES3/gl3.h', 'KHR/khrplatform.h'];

// Problems, as lines a person or an agent can act on; none when ready.
function problems(zig, libraries, root = path.join(__dirname, '..')) {
  const wanted = fs.readFileSync(path.join(root, '.zig-version'), 'utf8').trim(), found = [];
  let version = null;
  try { version = execFileSync(zig, ['version'], { encoding: 'utf8', stdio: ['ignore', 'pipe', 'ignore'] }).trim(); } catch { /* not installed */ }
  if (version === null) found.push(`zig ${wanted} is not at ${zig}.`);
  else if (version !== wanted) found.push(`${zig} is zig ${version}; .zig-version names ${wanted}.`);
  const missing = [...LIBRARIES.map(name => 'lib/' + name), ...HEADERS.map(name => 'include/' + name)]
    .filter(name => !fs.existsSync(path.join(libraries, name)));
  if (missing.length) found.push(`The Pi's display libraries and headers are incomplete in ${libraries}: ${missing.join(', ')}.`);
  return found;
}

// Copy the four libraries and the GLES headers from a Pi the workshop's
// configuration lists into `libraries`, with the packages they came from.
// The Pi needs libgles-dev, which provisioning installs.
async function fetchLibraries(deviceName, libraries) {
  const { readConfig, findDevice, command, ssh } = require('../workshop/devices');
  const device = findDevice(readConfig(path.join(__dirname, '..', 'workshop')), deviceName);
  const remote = `{ cd /usr/lib/aarch64-linux-gnu && tar -chf - ${LIBRARIES.join(' ')}; } | base64 -w0; echo; ` +
    `tar -chf - -C /usr/include ${HEADER_FOLDERS.join(' ')} | base64 -w0; echo; ` +
    `dpkg-query -W -f='\${Package} \${Version}\\n' libdrm2 libgbm1 libegl1 libgles2 libegl-dev libgles-dev libc6`;
  const [lib, include, ...packages] = (await ssh(device, remote, 120000)).stdout.split('\n');
  for (const [folder, archive] of [['lib', lib], ['include', include]]) {
    fs.mkdirSync(path.join(libraries, folder), { recursive: true });
    await command('tar', ['-xf', '-', '-C', path.join(libraries, folder)], 60000, { input: Buffer.from(archive, 'base64') });
  }
  fs.writeFileSync(path.join(libraries, 'packages.txt'), `From ${device.name} (${device.host}):\n${packages.join('\n')}\n`);
  return device;
}

module.exports = { LIBRARIES, HEADER_FOLDERS, HEADERS, problems, fetchLibraries };
if (require.main === module) {
  if (process.argv[2] === 'fetch-libraries') {
    fetchLibraries(process.argv[4], process.argv[3])
      .then(device => console.log(`Copied the Pi's display libraries and GLES headers from ${device.name} to ${process.argv[3]}`),
        error => { console.error(`Could not copy the Pi's libraries: ${error.message}`); process.exitCode = 1; });
    return;
  }
  const found = problems(process.argv[2], process.argv[3]);
  if (found.length) {
    console.error(['make pi cannot build:', ...found.map(line => '  ' + line),
      'Run: sh tools/setup.sh   (sh tools/setup.sh --check only reports)'].join('\n'));
    process.exitCode = 1;
  }
}
