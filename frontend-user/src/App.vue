<script setup>
import './style.css'
import { ref } from 'vue'

// ========== 全局常量（与后端 C++ 保持一致） ==========
const DEFAULT_WINDOW_SIZE = 100
const MIN_WINDOW_SIZE = 1
const MAX_WINDOW_SIZE = 1000
const HASH_BASE = 31
const HASH_MOD = 1000000007
const SOURCE_SEPARATOR = ', '

const activeTab = ref('upload')
const uploadedRecords = ref([])
const reports = ref([])
const isDetecting = ref(false)
const windowSize = ref(DEFAULT_WINDOW_SIZE)

// ========== 工具函数 ==========

// 将字符串转换为 Unicode 码点数组（对齐后端 UTF-32 语义）
function toCodePoints(str) {
  const cps = []
  let i = 0
  while (i < str.length) {
    const cp = str.codePointAt(i)
    cps.push(cp)
    i += cp > 0xFFFF ? 2 : 1
  }
  return cps
}

// 按码点位置提取子串
function codePointSubstring(str, start, length) {
  const cps = Array.from(str)
  return cps.slice(start, start + length).join('')
}

// 窗口大小校验：返回 { ok, value?, error? }
// 用户输入场景使用此函数，非法输入会拒绝并返回错误信息，不做静默clamp
function checkWindowSize(ws) {
  if (ws === null || ws === undefined || ws === '') {
    return { ok: false, error: `窗口大小不能为空，有效范围为 ${MIN_WINDOW_SIZE}-${MAX_WINDOW_SIZE}` }
  }
  const n = Number(ws)
  if (!Number.isFinite(n)) {
    return { ok: false, error: `窗口大小必须是数字，当前输入: "${ws}"` }
  }
  if (!Number.isInteger(n)) {
    return { ok: false, error: `窗口大小必须是整数，当前值: ${n}` }
  }
  if (n < MIN_WINDOW_SIZE) {
    return { ok: false, error: `窗口大小不能小于 ${MIN_WINDOW_SIZE}，当前值: ${n}` }
  }
  if (n > MAX_WINDOW_SIZE) {
    return { ok: false, error: `窗口大小不能大于 ${MAX_WINDOW_SIZE}，当前值: ${n}` }
  }
  return { ok: true, value: n }
}

// 内部安全clamp（仅用于代码中需要兜底的场景，不对用户输入使用）
function clampWindowSize(ws) {
  const n = Number(ws)
  if (!Number.isFinite(n) || !Number.isInteger(n) || n < MIN_WINDOW_SIZE) return DEFAULT_WINDOW_SIZE
  if (n > MAX_WINDOW_SIZE) return MAX_WINDOW_SIZE
  return n
}

// 来源ID拆分
function splitSourceIds(s) {
  if (!s) return new Set()
  return new Set(s.split(',').map(t => t.trim()).filter(t => t.length > 0))
}

// 来源ID合并（排序保证与后端一致）
function joinSourceIds(set) {
  return [...set].sort().join(SOURCE_SEPARATOR)
}

// 从片段列表中收集所有去重来源
function collectAllSources(fragments) {
  const all = new Set()
  fragments.forEach(f => {
    splitSourceIds(f.sourceRecordId).forEach(id => all.add(id))
  })
  return all
}

// 解析病历（与后端 RecordParser 模式对齐）
function parseRecord(content) {
  const record = { id: '', content: '', rawContent: content }
  const idPatterns = [
    '病历ID：', '病历ID:', '病历号：', '病历号:',
    'ID：', 'ID:', '编号：', '编号:'
  ]
  for (const pattern of idPatterns) {
    const pos = content.indexOf(pattern)
    if (pos !== -1) {
      const start = pos + pattern.length
      let end = start
      while (end < content.length && content[end] !== '\n' && content[end] !== '\r' && content[end] !== ' ' && content[end] !== '\t') end++
      record.id = content.substring(start, end).trim()
      break
    }
  }
  const mainPatterns = ['主诉：', '主诉:']
  for (const pattern of mainPatterns) {
    const pos = content.indexOf(pattern)
    if (pos !== -1) {
      record.content = content.substring(pos).trim()
      break
    }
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

// ========== Rabin-Karp 滚动哈希（码点版） ==========

function computeHashFromCodePoints(cps, start, ws) {
  let hash = 0
  for (let i = 0; i < ws; i++) hash = (hash * HASH_BASE + cps[start + i]) % HASH_MOD
  return hash
}
function powerMod(base, exp, mod) {
  let r = 1; base = base % mod
  while (exp > 0) { if (exp % 2 === 1) r = (r * base) % mod; exp = Math.floor(exp / 2); base = (base * base) % mod }
  return r
}
function rollHash(prev, oldCp, newCp, basePow) {
  const oldVal = (oldCp * basePow) % HASH_MOD
  let h = (prev - oldVal + HASH_MOD) % HASH_MOD
  return (h * HASH_BASE + newCp) % HASH_MOD
}

function detectDuplicates() {
  if (uploadedRecords.value.length === 0) { alert('请先上传病历文件'); return }
  
  // 校验窗口大小，非法输入明确拒绝，不静默修正
  const wsCheck = checkWindowSize(windowSize.value)
  if (!wsCheck.ok) {
    alert('窗口参数错误：' + wsCheck.error)
    return
  }
  const validWs = wsCheck.value
  windowSize.value = validWs
  isDetecting.value = true
  
  setTimeout(() => {
    const ws = clampWindowSize(validWs)
    const hashTable = new Map()
    const basePow = powerMod(HASH_BASE, ws - 1, HASH_MOD)
    const results = []
    
    // 为所有病历生成子串哈希（基于码点）
    uploadedRecords.value.forEach(record => {
      const cps = toCodePoints(record.content)
      if (cps.length < ws) return
      let hash = computeHashFromCodePoints(cps, 0, ws)
      for (let i = 0; i <= cps.length - ws; i++) {
        if (i > 0) hash = rollHash(hash, cps[i-1], cps[i+ws-1], basePow)
        const text = codePointSubstring(record.content, i, ws)
        if (!hashTable.has(hash)) hashTable.set(hash, [])
        hashTable.get(hash).push({ recordId: record.id, startPos: i, text })
      }
    })
    
    // 检测每个病历的重复
    uploadedRecords.value.forEach(record => {
      const cps = toCodePoints(record.content)
      const totalChars = cps.length
      const report = { recordId: record.id, totalChars, duplicateRate: 0, fragments: [] }
      if (totalChars < ws) { results.push(report); return }
      
      let hash = computeHashFromCodePoints(cps, 0, ws)
      const frags = []
      for (let i = 0; i <= cps.length - ws; i++) {
        if (i > 0) hash = rollHash(hash, cps[i-1], cps[i+ws-1], basePow)
        const matches = hashTable.get(hash) || []
        const sourceSet = new Set()
        for (const m of matches) {
          if (m.recordId === record.id) continue
          if (codePointSubstring(record.content, i, ws) === m.text) {
            sourceSet.add(m.recordId)
          }
        }
        if (sourceSet.size > 0) {
          frags.push({
            startPos: i,
            length: ws,
            sourceRecordId: joinSourceIds(sourceSet),
            content: codePointSubstring(record.content, i, ws)
          })
        }
      }
      report.fragments = mergeFragments(frags, record.content)
      const dupChars = report.fragments.reduce((s,f) => s + f.length, 0)
      report.duplicateRate = totalChars > 0 ? dupChars / totalChars : 0
      results.push(report)
    })
    
    reports.value = results
    isDetecting.value = false
    activeTab.value = 'report'
  }, 300)
}

function mergeFragments(fragments, fullContent) {
  if (fragments.length === 0) return []
  fragments.sort((a, b) => a.startPos - b.startPos)
  
  const merged = []
  let currentSources = splitSourceIds(fragments[0].sourceRecordId)
  let currentStart = fragments[0].startPos
  let currentEnd = fragments[0].startPos + fragments[0].length
  
  for (let i = 1; i < fragments.length; i++) {
    const curr = fragments[i]
    const currEnd = curr.startPos + curr.length
    if (curr.startPos <= currentEnd) {
      currentEnd = Math.max(currentEnd, currEnd)
      const currSources = splitSourceIds(curr.sourceRecordId)
      currSources.forEach(s => currentSources.add(s))
    } else {
      const len = currentEnd - currentStart
      merged.push({
        startPos: currentStart,
        length: len,
        sourceRecordId: joinSourceIds(currentSources),
        content: codePointSubstring(fullContent, currentStart, len)
      })
      currentSources = splitSourceIds(curr.sourceRecordId)
      currentStart = curr.startPos
      currentEnd = currEnd
    }
  }
  
  const len = currentEnd - currentStart
  merged.push({
    startPos: currentStart,
    length: len,
    sourceRecordId: joinSourceIds(currentSources),
    content: codePointSubstring(fullContent, currentStart, len)
  })
  
  return merged
}

function exportAllReports() {
  let content = '病历查重报告\n生成时间: ' + new Date().toLocaleString('zh-CN') + '\n\n'
  reports.value.forEach(r => {
    content += `病历ID: ${r.recordId}\n总字符数: ${r.totalChars}\n重复率: ${(r.duplicateRate*100).toFixed(2)}%\n重复片段: ${r.fragments.length}\n`
    const sources = collectAllSources(r.fragments)
    if (sources.size > 0) {
      content += `重复来源: ${[...sources].sort().join(', ')}\n`
    }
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
              <ul><li v-for="r in uploadedRecords" :key="r.id">{{ r.id }} ({{ r.content.length }}字符)</li></ul>
            </div>
          </div>
          <div class="config-row">
            <label>检测窗口：</label>
            <input type="number" v-model.number="windowSize" :min="MIN_WINDOW_SIZE" :max="MAX_WINDOW_SIZE" step="1">
            <span>字符（{{ MIN_WINDOW_SIZE }}-{{ MAX_WINDOW_SIZE }}）</span>
          </div>
          <button class="btn btn-primary btn-lg" @click="detectDuplicates" :disabled="isDetecting || uploadedRecords.length === 0">
            {{ isDetecting ? '检测中...' : '开始检测' }}
          </button>
        </div>

        <div class="info-card">
          <h3>📋 检测说明</h3>
          <ul>
            <li>病历文件需包含"病历ID："和"主诉："字段</li>
            <li>系统从"主诉："开始提取正文进行检测</li>
            <li>默认{{ DEFAULT_WINDOW_SIZE }}字符窗口，范围{{ MIN_WINDOW_SIZE }}-{{ MAX_WINDOW_SIZE }}，值越小检测越严格</li>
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
              </div>
              <div v-if="r.fragments.length > 0" class="card-fragments">
                <div v-for="(f, i) in r.fragments" :key="i" class="frag-item">
                  <span class="frag-pos">位置 {{ f.startPos }}</span>
                  <span class="frag-len">{{ f.length }}字符</span>
                  <span class="frag-src">← {{ f.sourceRecordId }}</span>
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
          <ol><li>上传多份.txt病历文件</li><li>设置检测窗口大小（默认{{ DEFAULT_WINDOW_SIZE }}字符）</li><li>点击"开始检测"</li><li>查看报告并导出</li></ol>
          <h3>3. 重复率说明</h3>
          <p>重复率 = 重复字符数 / 总字符数。系统会自动合并重叠片段避免重复计算。</p>
        </div>
      </div>
    </main>
    <footer class="footer"><p>© 2024 中医病历查重系统 v1.0.0</p></footer>
  </div>
</template>
