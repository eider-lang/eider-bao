// process.report: what the program and its machine are like at the moment, in the form of Node's.
const { check } = globalThis.__bao_internal, fs = require('fs'), os = require('os'), { join, resolve } = require('path');
const settings = { directory: '', filename: '', compact: false, excludeNetwork: false, excludeEnv: false, signal: 'SIGUSR2', reportOnFatalError: false, reportOnSignal: false, reportOnUncaughtException: false };
const read = (file) => { try { return fs.readFileSync(file, 'utf8'); } catch { return ''; } };
const LIMITS = { // their names in /proc
  core_file_size_blocks: 'Max core file size', data_seg_size_bytes: 'Max data size', file_size_blocks: 'Max file size', max_locked_memory_bytes: 'Max locked memory', max_memory_size_bytes: 'Max resident set',
  open_files: 'Max open files', stack_size_bytes: 'Max stack size', cpu_time_seconds: 'Max cpu time', max_user_processes: 'Max processes', virtual_memory_bytes: 'Max address space',
};
const limits = () => {
  const text = read('/proc/self/limits'), number = (word) => (word === 'unlimited' ? word : Number(word));
  return Object.fromEntries(Object.entries(LIMITS).map(([key, name]) => {
    const [soft = 'unlimited', hard = soft] = text.split('\n').find((line) => line.startsWith(name))?.slice(name.length).trim().split(/\s+/) ?? [];
    return [key, { soft: number(soft), hard: number(hard) }];
  }));
};
const interfaces = () => Object.entries(os.networkInterfaces()).flatMap(([name, all]) => all.map(({ internal, mac, address, netmask, family, scopeid }) => ({ name, internal, mac, address, netmask, family, ...(family === 'IPv6' && { scopeid }) })));
const heap = () => {
  const { heapTotal, heapUsed, external } = process.memoryUsage(), limit = os.totalmem();
  return {
    totalMemory: heapTotal, executableMemory: 0, totalCommittedMemory: heapTotal, availableMemory: Math.max(0, limit - heapUsed), totalGlobalHandlesMemory: 0, usedGlobalHandlesMemory: 0, usedMemory: heapUsed, memoryLimit: limit,
    mallocedMemory: 0, externalMemory: external, peakMallocedMemory: 0, nativeContextCount: 1, detachedContextCount: 0, doesZapGarbage: 0, heapSpaces: {},
  };
};
const usage = () => {
  const { userCPUTime, systemCPUTime, maxRSS, majorPageFault, minorPageFault, fsRead, fsWrite } = process.resourceUsage(), lived = process.uptime() || 1, user = userCPUTime / 1e6, kernel = systemCPUTime / 1e6;
  const constrained = process.constrainedMemory();
  return {
    free_memory: os.freemem(), total_memory: os.totalmem(), rss: process.memoryUsage.rss(), ...(constrained && { constrained_memory: constrained }), available_memory: process.availableMemory(),
    userCpuSeconds: user, kernelCpuSeconds: kernel, cpuConsumptionPercent: 100 * (user + kernel) / lived, userCpuConsumptionPercent: 100 * user / lived, kernelCpuConsumptionPercent: 100 * kernel / lived,
    maxRss: maxRSS * 1024, pageFaults: { IORequired: majorPageFault, IONotRequired: minorPageFault }, fsActivity: { reads: fsRead, writes: fsWrite },
  };
};
const stackOf = (error) => {
  const lines = `${error?.stack ?? ''}`.split('\n').map((line) => line.trim()).filter(Boolean), isError = Error.isError(error);
  const own = isError ? Object.entries(error).map(([key, value]) => [key, typeof value === 'object' ? require('util').inspect(value) : `${value}`]) : [];
  return { message: isError ? `${error}` : `${error?.message ?? ''}`, stack: lines.slice(lines[0] === `${error}`.split('\n')[0].trim() ? 1 : 0), errorProperties: Object.fromEntries(own) };
};
const report = (error, { event = 'JavaScript API', trigger = 'GetReport', filename = null } = {}) => {
  const now = new Date();
  return {
    header: {
      reportVersion: 5, event, trigger, filename, dumpEventTime: now.toISOString().replace(/\.\d+Z$/, 'Z'), dumpEventTimeStamp: `${+now}`, processId: process.pid, threadId: globalThis.__bao_internal.worker?.thread ?? 0, cwd: process.cwd(),
      commandLine: read('/proc/self/cmdline').split('\0').slice(0, -1), nodejsVersion: process.version, ...(__bao_system('libc') && { glibcVersionRuntime: __bao_system('libc') }), wordSize: 64, arch: process.arch, platform: process.platform,
      componentVersions: { ...process.versions }, release: { ...process.release }, osName: os.type(), osRelease: os.release(), osVersion: os.version(), osMachine: os.machine(),
      cpus: os.cpus().map(({ model, speed, times }) => ({ model, speed, user: times.user, nice: times.nice, sys: times.sys, idle: times.idle, irq: times.irq })),
      ...(!settings.excludeNetwork && { networkInterfaces: interfaces() }), host: os.hostname(),
    },
    javascriptStack: stackOf(error), javascriptHeap: heap(), nativeStack: [], resourceUsage: usage(), libuv: [], workers: [],
    ...(!settings.excludeEnv && { environmentVariables: { ...process.env } }), userLimits: limits(),
    sharedObjects: [...new Set(read('/proc/self/maps').split('\n').map((line) => line.slice(73).trim()).filter((file) => /\.so(\.|$)/.test(file)))],
  };
};
let count = 0;
const write = (file, error, how) => {
  const two = (n) => String(n).padStart(2, '0'), now = new Date();
  const name = file || settings.filename || `report.${now.getFullYear()}${two(now.getMonth() + 1)}${two(now.getDate())}.${two(now.getHours())}${two(now.getMinutes())}${two(now.getSeconds())}.${process.pid}.${globalThis.__bao_internal.worker?.thread ?? 0}.${String(++count).padStart(3, '0')}.json`;
  // What is not allowed is thrown, for the place as it was given.
  if (name !== 'stdout' && name !== 'stderr') __bao_permission(3, 1, file || settings.filename ? (settings.directory ? join(settings.directory, name) : name) : settings.directory || process.cwd(), true);
  const text = JSON.stringify(report(error, { trigger: 'API', ...how, filename: name }), null, settings.compact ? 0 : 2);
  if (name === 'stdout' || name === 'stderr') process[name].write(`${text}\n`);
  else {
    process.stderr.write(`\nWriting Node.js report to file: ${name}`);
    try { fs.writeFileSync(settings.directory ? join(settings.directory, name) : resolve(name), `${text}\n`); } catch (wrong) { process.stderr.write(`\nFailed to open Node.js report file: ${name} (${wrong.code})\n`); return ''; }
    process.stderr.write('\nNode.js report completed\n');
  }
  return name;
};
const asked = (error, name) => { check.object(error, name); return error; };
const here = (above) => { const error = new Error('JavaScript Callstack'); Error.captureStackTrace(error, above); return error; };
const processReport = {
  writeReport: function writeReport(file, error) {
    if (typeof file === 'object' && file !== null) [file, error] = [undefined, file];
    else if (file !== undefined) check.string(file, 'file');
    return write(file, error === undefined ? here(writeReport) : asked(error, 'err'));
  },
  getReport: function getReport(error) { return report(error === undefined ? here(getReport) : asked(error, 'err')); },
};
const onSignal = (signal) => write(undefined, here(onSignal), { event: 'Signal', trigger: signal }), onUncaught = (error) => write(undefined, error, { event: 'Exception', trigger: 'Exception' });
const listen = (on, event, listener) => { process.removeListener(event, listener); if (on) process.on(event, listener); };
for (const name of Object.keys(settings)) {
  Object.defineProperty(processReport, name, {
    enumerable: true, configurable: true, get: () => settings[name],
    set(value) {
      const text = typeof settings[name] === 'string';
      if (text) check.string(value, name === 'signal' ? 'signal' : name); else check.boolean(value, name);
      if (name === 'signal') {
        if (!(value in os.constants.signals)) throw check.make(TypeError, 'ERR_UNKNOWN_SIGNAL', `Unknown signal: ${value}${value.toUpperCase() in os.constants.signals ? ' (signals must use all capital letters)' : ''}`);
        listen(false, settings.signal, onSignal);
      }
      settings[name] = value;
      if (name === 'signal' || name === 'reportOnSignal') listen(settings.reportOnSignal, settings.signal, onSignal);
      if (name === 'reportOnUncaughtException') listen(value, 'uncaughtExceptionMonitor', onUncaught);
    },
  });
}
module.exports = processReport;
