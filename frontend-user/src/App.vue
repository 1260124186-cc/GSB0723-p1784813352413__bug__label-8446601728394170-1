<script setup>
import './style.css'
import { ref, reactive } from 'vue'

const activeTab = ref('upload')
const uploadedRecords = ref([])
const reports = ref([])
const isDetecting = ref(false)
const windowSize = ref(100)

// 解析病历（与后端 RecordParser 一致：支持全部 ID 模式）
function parseRecord(content) {
  const record = { id: '', content: '', rawContent: content }
  const idPatterns = ['病历ID：', '病历ID:', '病历号：', '病历号:', 'ID：', 'ID:', '编号：', '编号:']
  for (const pattern of idPatterns) {
    const pos = content.indexOf(pattern)
    if (pos !== -1) {
      const start = pos + pattern.length
      let end = start
      while (end < content.length && !'\n\r \t'.includes(content[end])) end++
      record.id = content.substring(start, end).trim()
      break
    }
  }
  const mainPatterns = ['主诉：', '主诉:']
  for (const pattern of mainPatterns) {
    const pos = content.indexOf(pattern)
    if (pos !== -1) { record.content = content.substring(pos).trim(); break }
  }
  return record
}

// 文件上传
function handleFileUpload(event) {
  const files = event.target.files
  uploadedRecords.value = []
  Array.from(files).forEach(file => {
    const reader = new FileReader()
    reader.onload = (e) => {
      const record = parseRecord(e.target.result)
      if (record.id && record.content) uploadedRecords.value.push(record)
    }
    reader.readAsText(file)
  })
}

// Rabin-Karp：按 Unicode 码点迭代，与后端 UTF-32 对齐
// 使用 BigInt 进行模运算，避免 JS Number 在 ~1e18 处丢精度导致跨位置匹配失败
// （后端使用 uint64_t 精确计算，前端必须对齐）
const BASE = 31n, MOD = 1000000007n
const toCodePoints = (str) => Array.from(str)
const cp = (chars, i) => BigInt(chars[i].codePointAt(0))

function powerMod(base, exp, mod) {
  let r = 1n; base = base % mod
  while (exp > 0n) { if (exp & 1n) r = (r * base) % mod; exp >>= 1n; base = (base * base) % mod }
  return r
}
function computeHashAt(chars, start, ws) {
  let h = 0n
  for (let i = 0; i < ws; i++) h = (h * BASE + cp(chars, start + i)) % MOD
  return h
}
function rollHash(prev, oldCp, newCp, basePow) {
  let h = (prev - (oldCp * basePow) % MOD + MOD) % MOD
  return (h * BASE + newCp) % MOD
}
function splitSourceIds(joined) { return new Set(joined.split(',').map(s => s.trim()).filter(Boolean)) }
function joinSourceIds(set) { return [...set].join(', ') }

// 合并重叠片段（与后端 mergeOverlappingFragments 对齐：严格重叠、Set 合并来源、重建内容）
function mergeFragments(fragments, chars) {
  if (fragments.length === 0) return []
  fragments.sort((a, b) => a.startPos - b.startPos || a.length - b.length)
  const merged = [{ ...fragments[0] }]
  for (let i = 1; i < fragments.length; i++) {
    const last = merged[merged.length - 1], curr = fragments[i]
    const lastEnd = last.startPos + last.length
    // 仅合并真正重叠（<）的片段，相邻但来源不同的片段不串台合并
    if (curr.startPos < lastEnd) {
      last.length = Math.max(lastEnd, curr.startPos + curr.length) - last.startPos
      const srcs = splitSourceIds(last.sourceRecordId)
      splitSourceIds(curr.sourceRecordId).forEach(s => srcs.add(s))
      last.sourceRecordId = joinSourceIds(srcs)
    } else {
      merged.push({ ...curr })
    }
  }
  merged.forEach(f => {
    const end = Math.min(f.startPos + f.length, chars.length)
    f.content = chars.slice(f.startPos, end).join('')
  })
  return merged
}

// 严格校验窗口大小：必须是 >=1 的整数，拒绝脏输入
function validateWindowSize(ws) {
  if (ws === null || ws === undefined || ws === '') return { ok: false, error: '窗口大小不能为空' }
  const n = Number(ws)
  if (!Number.isFinite(n)) return { ok: false, error: '窗口大小必须是数字' }
  if (!Number.isInteger(n)) return { ok: false, error: '窗口大小必须是整数（得到: ' + ws + '）' }
  if (n < 1) return { ok: false, error: '窗口大小必须 >= 1（得到: ' + ws + '）' }
  return { ok: true, value: n }
}

function detectDuplicates() {
  if (uploadedRecords.value.length === 0) { alert('请先上传病历文件'); return }

  const wsCheck = validateWindowSize(windowSize.value)
  if (!wsCheck.ok) { alert('检测窗口参数无效：' + wsCheck.error); return }

  isDetecting.value = true

  setTimeout(() => {
    const ws = wsCheck.value
    const basePow = powerMod(BASE, BigInt(ws - 1), MOD)
    const hashTable = new Map()
    const results = []

    uploadedRecords.value.forEach(record => {
      const chars = toCodePoints(record.content)
      if (chars.length < ws) return
      let hash = computeHashAt(chars, 0, ws)
      for (let i = 0; i <= chars.length - ws; i++) {
        if (i > 0) hash = rollHash(hash, cp(chars, i - 1), cp(chars, i + ws - 1), basePow)
        const text = chars.slice(i, i + ws).join('')
        if (!hashTable.has(hash)) hashTable.set(hash, [])
        hashTable.get(hash).push({ recordId: record.id, startPos: i, text })
      }
    })

    uploadedRecords.value.forEach(record => {
      const chars = toCodePoints(record.content)
      const report = { recordId: record.id, totalChars: chars.length, duplicateRate: 0, fragments: [] }
      if (chars.length < ws) { results.push(report); return }

      let hash = computeHashAt(chars, 0, ws)
      const frags = []
      for (let i = 0; i <= chars.length - ws; i++) {
        if (i > 0) hash = rollHash(hash, cp(chars, i - 1), cp(chars, i + ws - 1), basePow)
        const winText = chars.slice(i, i + ws).join('')
        const matches = hashTable.get(hash) || []
        // 不 break：同一窗口命中多个来源要全部记录，避免"丢来源"
        for (const m of matches) {
          if (m.recordId === record.id) continue
          if (winText === m.text) {
            frags.push({ startPos: i, length: ws, sourceRecordId: m.recordId })
          }
        }
      }
      report.fragments = mergeFragments(frags, chars)
      const dupChars = report.fragments.reduce((s, f) => s + f.length, 0)
      report.duplicateRate = chars.length > 0 ? dupChars / chars.length : 0
      results.push(report)
    })

    reports.value = results
    isDetecting.value = false
    activeTab.value = 'report'
  }, 300)
}

// 统计一份病历的去重来源集合（与后端汇总报告一致：拆分逗号字符串）
function sourcesOf(report) {
  const set = new Set()
  report.fragments.forEach(f => splitSourceIds(f.sourceRecordId).forEach(s => set.add(s)))
  return [...set].join(', ') || '无'
}

// 按字符数安全截断片段内容用于预览
function previewContent(content) {
  if (!content) return ''
  const chars = Array.from(content)
  return chars.length > 60 ? chars.slice(0, 60).join('') + '...' : content
}

function exportAllReports() {
  let content = '病历查重报告\n生成时间: ' + new Date().toLocaleString('zh-CN') + '\n\n'
  reports.value.forEach(r => {
    content += `病历ID: ${r.recordId}\n总字符数: ${r.totalChars}\n重复率: ${(r.duplicateRate*100).toFixed(2)}%\n重复片段: ${r.fragments.length}\n`
    content += `重复来源: ${sourcesOf(r)}\n`
    r.fragments.forEach((f,i) => content += `  ${i+1}. 位置${f.startPos}, ${f.length}字符, 来源${f.sourceRecordId}\n`)
    content += '\n'
  })
  const blob = new Blob([content], { type: 'text/plain;charset=utf-8' })
  const a = document.createElement('a'); a.href = URL.createObjectURL(blob); a.download = 'report.txt'; a.click()
}
</script>

<template>
  <div class="user-container">
    <header class="header">
      <div class="logo"><span class="logo-icon">🏥</span><h1>中医病历查重系统</h1></div>
      <nav class="nav">
        <a href="#" :class="['nav-item', { active: activeTab === 'upload' }]" @click.prevent="activeTab='upload'">病历上传</a>
        <a href="#" :class="['nav-item', { active: activeTab === 'report' }]" @click.prevent="activeTab='report'">查重报告</a>
        <a href="#" :class="['nav-item', { active: activeTab === 'help' }]" @click.prevent="activeTab='help'">使用帮助</a>
      </nav>
    </header>

    <main class="main">
      <!-- 上传页面 -->
      <div v-if="activeTab === 'upload'" class="upload-section">
        <div class="upload-card">
          <h2>📄 上传病历文件</h2>
          <p class="desc">支持 .txt 格式病历文件，可批量上传进行查重检测</p>
          <div class="upload-area" @click="$refs.fileInput.click()">
            <input type="file" ref="fileInput" multiple accept=".txt" @change="handleFileUpload" style="display:none">
            <div v-if="uploadedRecords.length === 0">
              <div class="upload-icon">📁</div>
              <p>点击选择或拖拽病历文件</p>
            </div>
            <div v-else class="uploaded-list">
              <p>✅ 已上传 {{ uploadedRecords.length }} 份病历</p>
              <ul><li v-for="r in uploadedRecords" :key="r.id">{{ r.id }} ({{ Array.from(r.content).length }}字符)</li></ul>
            </div>
          </div>
          <div class="config-row">
            <label>检测窗口：</label>
            <input type="number" v-model.number="windowSize" min="1" max="500">
            <span>字符</span>
          </div>
          <button class="btn btn-primary btn-lg" @click="detectDuplicates" :disabled="isDetecting || uploadedRecords.length === 0">
            {{ isDetecting ? '检测中...' : '开始检测' }}
          </button>
        </div>

        <div class="info-card">
          <h3>📋 检测说明</h3>
          <ul>
            <li>病历文件需包含"病历ID："（或"编号："等）和"主诉："字段</li>
            <li>系统从"主诉："开始提取正文进行检测</li>
            <li>默认100字符窗口，值越小检测越严格</li>
            <li>使用Rabin-Karp算法快速匹配重复片段</li>
          </ul>
        </div>
      </div>

      <!-- 报告页面 -->
      <div v-else-if="activeTab === 'report'" class="report-section">
        <div v-if="reports.length === 0" class="empty-state">
          <div class="empty-icon">📊</div>
          <p>暂无检测结果</p>
          <button class="btn btn-primary" @click="activeTab='upload'">上传病历</button>
        </div>
        <div v-else>
          <div class="report-header">
            <h2>查重报告 ({{ reports.length }}份病历)</h2>
            <button class="btn btn-primary" @click="exportAllReports">导出报告</button>
          </div>
          <div class="report-grid">
            <div v-for="r in reports" :key="r.recordId" class="report-card">
              <div class="card-header">
                <span class="record-id">{{ r.recordId }}</span>
                <span :class="['rate-badge', r.duplicateRate > 0.2 ? 'high' : r.duplicateRate > 0 ? 'medium' : 'low']">
                  {{ (r.duplicateRate * 100).toFixed(1) }}%
                </span>
              </div>
              <div class="card-body">
                <div class="stat-row"><span>总字符数</span><strong>{{ r.totalChars }}</strong></div>
                <div class="stat-row"><span>重复片段</span><strong>{{ r.fragments.length }}</strong></div>
                <div class="stat-row"><span>重复来源</span><strong>{{ sourcesOf(r) }}</strong></div>
              </div>
              <div v-if="r.fragments.length > 0" class="card-fragments">
                <div v-for="(f, i) in r.fragments" :key="i" class="frag-item">
                  <div class="frag-meta">
                    <span class="frag-pos">位置 {{ f.startPos }}</span>
                    <span class="frag-len">{{ f.length }}字符</span>
                    <span class="frag-src">← {{ f.sourceRecordId }}</span>
                  </div>
                  <div class="frag-preview">{{ previewContent(f.content) }}</div>
                </div>
              </div>
              <div v-else class="no-dup">✅ 无重复内容</div>
            </div>
          </div>
        </div>
      </div>

      <!-- 帮助页面 -->
      <div v-else-if="activeTab === 'help'" class="help-section">
        <h2>使用帮助</h2>
        <div class="help-content">
          <h3>1. 病历文件格式</h3>
          <pre>病历ID：TCM20240001
患者姓名：张三
...
主诉：反复头晕头痛伴失眠多梦三月余...</pre>
          <h3>2. 检测流程</h3>
          <ol><li>上传多份.txt病历文件</li><li>设置检测窗口大小（默认100字符，最小1）</li><li>点击"开始检测"</li><li>查看报告并导出</li></ol>
          <h3>3. 重复率说明</h3>
          <p>重复率 = 重复字符数 / 总字符数。系统会自动合并重叠片段避免重复计算；相邻但来源不同的片段会分别列出，避免串台。</p>
        </div>
      </div>
    </main>
    <footer class="footer"><p>© 2024 中医病历查重系统 v1.0.0</p></footer>
  </div>
</template>
