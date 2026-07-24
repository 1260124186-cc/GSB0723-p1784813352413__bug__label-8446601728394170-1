<script setup>
import './style.css'
import { ref, reactive } from 'vue'

const activeTab = ref('upload')
const uploadedRecords = ref([])
const reports = ref([])
const isDetecting = ref(false)
const windowSize = ref(100)

// 解析病历
function parseRecord(content) {
  const record = { id: '', content: '', rawContent: content }
  const idPatterns = ['病历ID：', '病历ID:', '病历号：', '病历号:']
  for (const pattern of idPatterns) {
    const pos = content.indexOf(pattern)
    if (pos !== -1) {
      const start = pos + pattern.length
      let end = start
      while (end < content.length && content[end] !== '\n' && content[end] !== '\r') end++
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

// Rabin-Karp
const BASE = 31, MOD = 1000000007
function computeHash(text, ws) {
  let hash = 0
  for (let i = 0; i < ws; i++) hash = (hash * BASE + text.charCodeAt(i)) % MOD
  return hash
}
function powerMod(base, exp, mod) {
  let r = 1; base = base % mod
  while (exp > 0) { if (exp % 2 === 1) r = (r * base) % mod; exp = Math.floor(exp / 2); base = (base * base) % mod }
  return r
}
function rollHash(prev, oldC, newC, basePow) {
  let h = (prev - (oldC * basePow) % MOD + MOD) % MOD
  return (h * BASE + newC) % MOD
}

function detectDuplicates() {
  if (uploadedRecords.value.length === 0) { alert('请先上传病历文件'); return }
  // 校验窗口大小：必须为正整数，避免 0/负值/非法值导致结果失真
  if (!Number.isInteger(windowSize.value) || windowSize.value <= 0) {
    alert('检测窗口必须为正整数'); return
  }
  isDetecting.value = true

  setTimeout(() => {
    const ws = windowSize.value
    const hashTable = new Map()
    const basePow = powerMod(BASE, ws - 1, MOD)
    const results = []

    uploadedRecords.value.forEach(record => {
      const content = record.content
      if (content.length < ws) return
      let hash = computeHash(content, ws)
      for (let i = 0; i <= content.length - ws; i++) {
        if (i > 0) hash = rollHash(hash, content.charCodeAt(i-1), content.charCodeAt(i+ws-1), basePow)
        const text = content.substring(i, i + ws)
        if (!hashTable.has(hash)) hashTable.set(hash, [])
        hashTable.get(hash).push({ recordId: record.id, startPos: i, text })
      }
    })

    uploadedRecords.value.forEach(record => {
      const content = record.content
      const report = { recordId: record.id, totalChars: content.length, duplicateRate: 0, fragments: [] }
      if (content.length < ws) { results.push(report); return }

      let hash = computeHash(content, ws)
      const frags = []
      for (let i = 0; i <= content.length - ws; i++) {
        if (i > 0) hash = rollHash(hash, content.charCodeAt(i-1), content.charCodeAt(i+ws-1), basePow)
        const matches = hashTable.get(hash) || []
        const text = content.substring(i, i+ws)
        // 收集该位置命中的所有来源病历（不能在首个命中后 break，避免丢来源）
        const posSources = []
        for (const m of matches) {
          if (m.recordId === record.id) continue
          if (text === m.text && !posSources.includes(m.recordId)) posSources.push(m.recordId)
        }
        if (posSources.length > 0) {
          frags.push({ startPos: i, length: ws, sourceRecordIds: posSources, content: text.substring(0,30)+'...' })
        }
      }
      // 合并重叠片段：来源ID取并集精确去重（与后端一致，避免丢来源）
      if (frags.length > 0) {
        frags.sort((a,b) => a.startPos - b.startPos)
        const merged = [{ ...frags[0], sourceRecordIds: [...frags[0].sourceRecordIds] }]
        for (let i = 1; i < frags.length; i++) {
          const last = merged[merged.length-1], curr = frags[i]
          if (curr.startPos <= last.startPos + last.length) {
            last.length = Math.max(last.startPos + last.length, curr.startPos + curr.length) - last.startPos
            for (const id of curr.sourceRecordIds) {
              if (!last.sourceRecordIds.includes(id)) last.sourceRecordIds.push(id)
            }
          } else merged.push({ ...curr, sourceRecordIds: [...curr.sourceRecordIds] })
        }
        report.fragments = merged
      }
      const dupChars = report.fragments.reduce((s,f) => s + f.length, 0)
      report.duplicateRate = content.length > 0 ? dupChars / content.length : 0
      results.push(report)
    })

    reports.value = results
    isDetecting.value = false
    activeTab.value = 'report'
  }, 300)
}

function exportAllReports() {
  let content = '病历查重报告\n生成时间: ' + new Date().toLocaleString('zh-CN') + '\n\n'
  reports.value.forEach(r => {
    content += `病历ID: ${r.recordId}\n总字符数: ${r.totalChars}\n重复率: ${(r.duplicateRate*100).toFixed(2)}%\n重复片段: ${r.fragments.length}\n`
    r.fragments.forEach((f,i) => content += `  ${i+1}. 位置${f.startPos}, ${f.length}字符, 来源${[...f.sourceRecordIds].sort().join(', ')}\n`)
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
            <input type="number" v-model.number="windowSize" min="10" max="500">
            <span>字符</span>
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
              </div>
              <div v-if="r.fragments.length > 0" class="card-fragments">
                <div v-for="(f, i) in r.fragments" :key="i" class="frag-item">
                  <span class="frag-pos">位置 {{ f.startPos }}</span>
                  <span class="frag-len">{{ f.length }}字符</span>
                  <span class="frag-src">← {{ [...f.sourceRecordIds].sort().join(', ') }}</span>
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
          <ol><li>上传多份.txt病历文件</li><li>设置检测窗口大小（默认100字符）</li><li>点击"开始检测"</li><li>查看报告并导出</li></ol>
          <h3>3. 重复率说明</h3>
          <p>重复率 = 重复字符数 / 总字符数。系统会自动合并重叠片段避免重复计算。</p>
        </div>
      </div>
    </main>
    <footer class="footer"><p>© 2024 中医病历查重系统 v1.0.0</p></footer>
  </div>
</template>
