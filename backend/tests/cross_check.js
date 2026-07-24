// Cross-check: run the frontend's JS detection logic against the same fixtures
// and compare with the backend's JSON output. This verifies frontend/backend align.
const fs = require('fs');
const path = require('path');
const { execFileSync } = require('child_process');

const FIXTURES = process.argv[2] || './tests/fixtures';
const WS = parseInt(process.argv[3] || '20', 10);

// ---- Frontend detection logic (copied verbatim from App.vue) ----
function parseRecord(content) {
  const record = { id: '', content: '', rawContent: content };
  const idPatterns = ['病历ID：','病历ID:','病历号：','病历号:','ID：','ID:','编号：','编号:'];
  for (const pattern of idPatterns) {
    const pos = content.indexOf(pattern);
    if (pos !== -1) {
      const start = pos + pattern.length;
      let end = start;
      while (end < content.length && !'\n\r \t'.includes(content[end])) end++;
      record.id = content.substring(start, end).trim();
      break;
    }
  }
  const mainPatterns = ['主诉：','主诉:'];
  for (const pattern of mainPatterns) {
    const pos = content.indexOf(pattern);
    if (pos !== -1) { record.content = content.substring(pos).trim(); break; }
  }
  return record;
}
const BASE = 31n, MOD = 1000000007n;
const toCodePoints = (str) => Array.from(str);
const cp = (chars, i) => BigInt(chars[i].codePointAt(0));
function powerMod(base, exp, mod) {
  let r = 1n; base = base % mod;
  while (exp > 0n) { if (exp & 1n) r = (r*base)%mod; exp >>= 1n; base = (base*base)%mod; }
  return r;
}
function computeHashAt(chars, start, ws) {
  let h = 0n;
  for (let i = 0; i < ws; i++) h = (h*BASE + cp(chars,start+i)) % MOD;
  return h;
}
function rollHash(prev, oldCp, newCp, basePow) {
  let h = (prev - (oldCp*basePow) % MOD + MOD) % MOD;
  return (h*BASE + newCp) % MOD;
}
function splitSourceIds(joined) { return new Set(joined.split(',').map(s=>s.trim()).filter(Boolean)); }
function joinSourceIds(set) { return [...set].join(', '); }
function mergeFragments(fragments, chars) {
  if (fragments.length === 0) return [];
  fragments.sort((a,b) => a.startPos-b.startPos || a.length-b.length);
  const merged = [{...fragments[0]}];
  for (let i = 1; i < fragments.length; i++) {
    const last = merged[merged.length-1], curr = fragments[i];
    const lastEnd = last.startPos + last.length;
    if (curr.startPos < lastEnd) {
      last.length = Math.max(lastEnd, curr.startPos+curr.length) - last.startPos;
      const srcs = splitSourceIds(last.sourceRecordId);
      splitSourceIds(curr.sourceRecordId).forEach(s=>srcs.add(s));
      last.sourceRecordId = joinSourceIds(srcs);
    } else merged.push({...curr});
  }
  merged.forEach(f => {
    const end = Math.min(f.startPos+f.length, chars.length);
    f.content = chars.slice(f.startPos, end).join('');
  });
  return merged;
}
function detectDuplicates(records, windowSize) {
  const ws = Math.max(1, Math.floor(Number(windowSize)) || 1);
  const basePow = powerMod(BASE, BigInt(ws - 1), MOD);
  const reports = [];
  const hashTable = new Map();
  records.forEach(record => {
    const chars = toCodePoints(record.content);
    if (chars.length < ws) return;
    let hash = computeHashAt(chars, 0, ws);
    for (let i = 0; i <= chars.length-ws; i++) {
      if (i > 0) hash = rollHash(hash, cp(chars,i-1), cp(chars,i+ws-1), basePow);
      const text = chars.slice(i,i+ws).join('');
      if (!hashTable.has(hash)) hashTable.set(hash, []);
      hashTable.get(hash).push({ recordId: record.id, startPos: i, text });
    }
  });
  records.forEach(record => {
    const chars = toCodePoints(record.content);
    const report = { recordId: record.id, totalChars: chars.length, duplicateRate: 0, fragments: [] };
    if (chars.length < ws) { reports.push(report); return; }
    let hash = computeHashAt(chars, 0, ws);
    const frags = [];
    for (let i = 0; i <= chars.length-ws; i++) {
      if (i > 0) hash = rollHash(hash, cp(chars,i-1), cp(chars,i+ws-1), basePow);
      const winText = chars.slice(i,i+ws).join('');
      const matches = hashTable.get(hash) || [];
      for (const m of matches) {
        if (m.recordId === record.id) continue;
        if (winText === m.text) frags.push({ startPos: i, length: ws, sourceRecordId: m.recordId });
      }
    }
    report.fragments = mergeFragments(frags, chars);
    const dupChars = report.fragments.reduce((s,f)=>s+f.length, 0);
    report.duplicateRate = chars.length > 0 ? dupChars/chars.length : 0;
    reports.push(report);
  });
  return reports;
}

// ---- Load fixtures ----
function loadRecords(dir) {
  const files = fs.readdirSync(dir).filter(f => f.endsWith('.txt'));
  const records = [];
  for (const f of files) {
    const raw = fs.readFileSync(path.join(dir, f), 'utf8');
    const r = parseRecord(raw);
    if (r.id && r.content) records.push(r);
  }
  return records;
}

// ---- Run backend ----
function runBackend(dir, ws) {
  const out = execFileSync('./tcm_detector', [dir, '-j', '-w', String(ws)], {
    encoding: 'utf8', stdio: ['ignore','pipe','ignore']
  });
  return JSON.parse(out);
}

// ---- Compare ----
const records = loadRecords(FIXTURES);
const jsReports = detectDuplicates(records, WS);
const backend = runBackend(FIXTURES, WS);

let mismatches = 0;
function cmp(cond, msg) {
  if (!cond) { mismatches++; console.error('  MISMATCH:', msg); }
}

const byId = (arr) => Object.fromEntries(arr.map(r => [r.recordId, r]));
const jsMap = byId(jsReports), beMap = byId(backend.reports);

console.log('Records compared:', jsReports.length, '(JS) vs', backend.reports.length, '(backend)');
for (const id of Object.keys(beMap)) {
  const js = jsMap[id], be = beMap[id];
  console.log('\n[' + id + ']');
  cmp(!!js, 'JS missing record ' + id);
  if (!js) continue;
  cmp(js.totalChars === be.totalChars, `totalChars JS=${js.totalChars} BE=${be.totalChars}`);
  cmp(Math.abs(js.duplicateRate - be.duplicateRate) < 0.0001,
      `duplicateRate JS=${js.duplicateRate} BE=${be.duplicateRate} (note: backend JSON rounds to 4 decimals)`);
  cmp(js.fragments.length === be.fragments.length,
      `fragCount JS=${js.fragments.length} BE=${be.fragments.length}`);
  const n = Math.min(js.fragments.length, be.fragments.length);
  for (let i = 0; i < n; i++) {
    const a = js.fragments[i], b = be.fragments[i];
    cmp(a.startPos === b.startPos, `frag[${i}].startPos JS=${a.startPos} BE=${b.startPos}`);
    cmp(a.length === b.length, `frag[${i}].length JS=${a.length} BE=${b.length}`);
    const aSrc = [...splitSourceIds(a.sourceRecordId)].sort().join(',');
    const bSrc = [...splitSourceIds(b.sourceRecordId)].sort().join(',');
    cmp(aSrc === bSrc, `frag[${i}].sources JS={${aSrc}} BE={${bSrc}}`);
  }
}

console.log('\n====', mismatches === 0 ? 'ALIGNED ✓' : mismatches + ' MISMATCHES', '====');
process.exit(mismatches === 0 ? 0 : 1);
