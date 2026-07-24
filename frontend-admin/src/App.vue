<script setup>
import './style.css'
import { ref, reactive } from 'vue'

// ========== 全局常量（与后端 C++ 保持一致） ==========
const DEFAULT_WINDOW_SIZE = 100
const MIN_WINDOW_SIZE = 1
const MAX_WINDOW_SIZE = 1000
const HASH_BASE = 31
const HASH_MOD = 1000000007
const SOURCE_SEPARATOR = ', '

const activeNav = ref('任务管理')
const activeMenu = ref('检测任务列表')
const navItems = ['任务管理', '报告查看', '系统设置']

const menuSections = {
  '任务管理': { title: '检测管理', items: ['检测任务列表', '新建检测任务', '历史记录'] },
  '报告查看': { title: '报告中心', items: ['查重报告', '统计分析', '导出管理'] },
  '系统设置': { title: '系统管理', items: ['参数配置', '用户管理', '操作日志'] }
}

// 任务数据
const tasks = ref([])
const taskIdCounter = ref(1)

// 新建任务表单
const newTask = reactive({ name: '', windowSize: DEFAULT_WINDOW_SIZE, files: [], status: 'idle' })

// 当前查看的报告
const currentReport = ref(null)
const allReports = ref([])

// 上传的文件内容
const uploadedRecords = ref([])

function setNav(nav) { activeNav.value = nav; activeMenu.value = menuSections[nav].items[0] }
function setMenu(menu) { activeMenu.value = menu }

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

// 获取码点总数
function codePointLength(str) {
  return Array.from(str).length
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

// 处理文件上传
function handleFileUpload(event) {
  const files = event.target.files
  newTask.files = []
  uploadedRecords.value = []
  
  Array.from(files).forEach(file => {
    const reader = new FileReader()
    reader.onload = (e) => {
      const content = e.target.result
      newTask.files.push({ name: file.name, content })
      const record = parseRecord(content)
      if (record.id && record.content) {
        uploadedRecords.value.push(record)
      }
    }
    reader.readAsText(file)
  })
}

// 解析病历内容（与后端 RecordParser 模式对齐）
function parseRecord(content) {
  const record = { id: '', content: '', rawContent: content }
  // 提取病历ID（支持与后端相同的所有模式）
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
  // 提取正文（从"主诉："开始）
  const mainPatterns = ['主诉：', '主诉:']
  for (const pattern of mainPatterns) {
    const pos = content.indexOf(pattern)
    if (pos !== -1) {
      const mainContent = content.substring(pos)
      record.content = mainContent.trim()
      break
    }
  }
  return record
}

// ========== Rabin-Karp 滚动哈希（码点版） ==========

function computeHashFromCodePoints(cps, start, windowSize) {
  let hash = 0
  for (let i = 0; i < windowSize; i++) {
    hash = (hash * HASH_BASE + cps[start + i]) % HASH_MOD
  }
  return hash
}

function powerMod(base, exp, mod) {
  let result = 1
  base = base % mod
  while (exp > 0) {
    if (exp % 2 === 1) result = (result * base) % mod
    exp = Math.floor(exp / 2)
    base = (base * base) % mod
  }
  return result
}

function rollHash(prevHash, oldCp, newCp, basePow) {
  const oldVal = (oldCp * basePow) % HASH_MOD
  let hash = (prevHash - oldVal + HASH_MOD) % HASH_MOD
  hash = (hash * HASH_BASE + newCp) % HASH_MOD
  return hash
}

// 执行重复检测（windowSize 需由调用方预先校验通过）
function detectDuplicates(records, windowSize) {
  const ws = clampWindowSize(windowSize)
  const reports = []
  const hashTable = new Map()
  const basePow = powerMod(HASH_BASE, ws - 1, HASH_MOD)
  
  // 为所有病历生成子串哈希（基于码点）
  records.forEach(record => {
    const cps = toCodePoints(record.content)
    if (cps.length < ws) return
    
    let hash = computeHashFromCodePoints(cps, 0, ws)
    const substrings = [{ recordId: record.id, startPos: 0, text: codePointSubstring(record.content, 0, ws), hash }]
    
    for (let i = 1; i <= cps.length - ws; i++) {
      hash = rollHash(hash, cps[i - 1], cps[i + ws - 1], basePow)
      substrings.push({ recordId: record.id, startPos: i, text: codePointSubstring(record.content, i, ws), hash })
    }
    
    substrings.forEach(sub => {
      if (!hashTable.has(sub.hash)) hashTable.set(sub.hash, [])
      hashTable.get(sub.hash).push(sub)
    })
  })
  
  // 检测每个病历的重复
  records.forEach(record => {
    const cps = toCodePoints(record.content)
    const totalChars = cps.length
    const report = { recordId: record.id, totalChars, duplicateRate: 0, fragments: [] }
    
    if (totalChars < ws) { reports.push(report); return }
    
    let hash = computeHashFromCodePoints(cps, 0, ws)
    const fragments = []
    
    for (let i = 0; i <= cps.length - ws; i++) {
      if (i > 0) hash = rollHash(hash, cps[i - 1], cps[i + ws - 1], basePow)
      
      const matches = hashTable.get(hash) || []
      const sourceSet = new Set()
      for (const match of matches) {
        if (match.recordId === record.id) continue
        const currentText = codePointSubstring(record.content, i, ws)
        if (currentText === match.text) {
          sourceSet.add(match.recordId)
        }
      }
      if (sourceSet.size > 0) {
        fragments.push({
          startPos: i,
          length: ws,
          sourceRecordId: joinSourceIds(sourceSet),
          content: codePointSubstring(record.content, i, ws)
        })
      }
    }
    
    report.fragments = mergeFragments(fragments, record.content)
    const dupChars = report.fragments.reduce((sum, f) => sum + f.length, 0)
    report.duplicateRate = totalChars > 0 ? dupChars / totalChars : 0
    reports.push(report)
  })
  
  return reports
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

// 开始检测任务
function startDetection() {
  if (!newTask.name.trim()) { alert('请输入任务名称'); return }
  if (uploadedRecords.value.length === 0) { alert('请上传病历文件'); return }
  
  // 校验窗口大小，非法输入明确拒绝，不静默修正
  const wsCheck = checkWindowSize(newTask.windowSize)
  if (!wsCheck.ok) {
    alert('窗口参数错误：' + wsCheck.error)
    return
  }
  newTask.windowSize = wsCheck.value
  newTask.status = 'running'
  
  setTimeout(() => {
    const reports = detectDuplicates(uploadedRecords.value, newTask.windowSize)
    const avgRate = reports.length > 0 ? reports.reduce((s, r) => s + r.duplicateRate, 0) / reports.length : 0
    
    const task = {
      id: 'TASK' + String(taskIdCounter.value++).padStart(3, '0'),
      name: newTask.name,
      recordCount: uploadedRecords.value.length,
      windowSize: newTask.windowSize,
      avgRate: (avgRate * 100).toFixed(1) + '%',
      status: 'completed',
      createTime: new Date().toLocaleString('zh-CN'),
      reports: reports
    }
    
    tasks.value.unshift(task)
    allReports.value = [...allReports.value, ...reports]
    
    newTask.name = ''
    newTask.files = []
    newTask.status = 'idle'
    newTask.windowSize = DEFAULT_WINDOW_SIZE
    uploadedRecords.value = []
    
    alert('检测完成！')
    activeMenu.value = '检测任务列表'
  }, 500)
}

// 查看任务报告
function viewTaskReport(task) {
  currentReport.value = task
  activeNav.value = '报告查看'
  activeMenu.value = '查重报告'
}

// 导出报告
function exportReport(task) {
  let content = `病历查重报告\n任务: ${task.name}\n窗口大小: ${task.windowSize}\n时间: ${task.createTime}\n\n`
  task.reports.forEach(r => {
    content += `病历ID: ${r.recordId}\n总字符数: ${r.totalChars}\n重复率: ${(r.duplicateRate * 100).toFixed(2)}%\n`
    content += `重复片段数: ${r.fragments.length}\n`
    const sources = collectAllSources(r.fragments)
    if (sources.size > 0) {
      content += `重复来源: ${[...sources].sort().join(', ')}\n`
    }
    r.fragments.forEach((f, i) => {
      content += `  片段${i+1}: 位置${f.startPos}, 长度${f.length}, 来源${f.sourceRecordId}\n`
    })
    content += '\n'
  })
  
  const blob = new Blob([content], { type: 'text/plain;charset=utf-8' })
  const url = URL.createObjectURL(blob)
  const a = document.createElement('a')
  a.href = url
  a.download = `report_${task.id}.txt`
  a.click()
  URL.revokeObjectURL(url)
}

// 统计数据
function getStats() {
  const total = tasks.value.length
  const records = tasks.value.reduce((s, t) => s + t.recordCount, 0)
  const avgRate = tasks.value.length > 0 
    ? (tasks.value.reduce((s, t) => s + parseFloat(t.avgRate), 0) / tasks.value.length).toFixed(1) + '%' 
    : '0%'
  const running = tasks.value.filter(t => t.status === 'running').length
  return { total, records, avgRate, running }
}
</script>

<template>
  <div class="admin-container">
    <header class="header">
      <div class="logo">
        <span class="logo-icon">🏥</span>
        <h1>中医病历查重系统</h1>
        <span class="badge">管理后台</span>
      </div>
      <nav class="nav">
        <a v-for="nav in navItems" :key="nav" href="#" :class="['nav-item', { active: activeNav === nav }]" @click.prevent="setNav(nav)">{{ nav }}</a>
      </nav>
    </header>

    <main class="main">
      <aside class="sidebar">
        <div class="menu-section">
          <h3>{{ menuSections[activeNav].title }}</h3>
          <ul>
            <li v-for="item in menuSections[activeNav].items" :key="item" :class="{ active: activeMenu === item }" @click="setMenu(item)">{{ item }}</li>
          </ul>
        </div>
      </aside>

      <section class="content">
        <div class="content-header">
          <h2>{{ activeMenu }}</h2>
          <button v-if="activeMenu === '检测任务列表'" class="btn btn-primary" @click="setMenu('新建检测任务')">+ 新建任务</button>
        </div>

        <!-- 检测任务列表 -->
        <template v-if="activeMenu === '检测任务列表'">
          <div class="stats-cards">
            <div class="stat-card"><div class="stat-value">{{ getStats().total }}</div><div class="stat-label">总检测任务</div></div>
            <div class="stat-card"><div class="stat-value">{{ getStats().records }}</div><div class="stat-label">已检测病历</div></div>
            <div class="stat-card"><div class="stat-value">{{ getStats().avgRate }}</div><div class="stat-label">平均重复率</div></div>
            <div class="stat-card"><div class="stat-value">{{ getStats().running }}</div><div class="stat-label">进行中任务</div></div>
          </div>
          <div v-if="tasks.length === 0" class="empty-state">
            <div class="empty-icon">📋</div>
            <p>暂无检测任务</p>
            <button class="btn btn-primary" @click="setMenu('新建检测任务')">创建第一个任务</button>
          </div>
          <div v-else class="table-container">
            <table class="data-table">
              <thead><tr><th>任务ID</th><th>任务名称</th><th>病历数量</th><th>平均重复率</th><th>状态</th><th>创建时间</th><th>操作</th></tr></thead>
              <tbody>
                <tr v-for="task in tasks" :key="task.id">
                  <td>{{ task.id }}</td>
                  <td>{{ task.name }}</td>
                  <td>{{ task.recordCount }}</td>
                  <td>{{ task.avgRate }}</td>
                  <td><span :class="['status', task.status]">{{ task.status === 'completed' ? '已完成' : '进行中' }}</span></td>
                  <td>{{ task.createTime }}</td>
                  <td>
                    <button class="btn btn-sm" @click="viewTaskReport(task)">查看</button>
                    <button class="btn btn-sm" @click="exportReport(task)">导出</button>
                  </td>
                </tr>
              </tbody>
            </table>
          </div>
        </template>

        <!-- 新建检测任务 -->
        <template v-else-if="activeMenu === '新建检测任务'">
          <div class="form-card">
            <div class="form-group">
              <label>任务名称 *</label>
              <input type="text" v-model="newTask.name" placeholder="请输入任务名称，如：2024年1月门诊病历查重">
            </div>
            <div class="form-group">
              <label>检测窗口大小（字符）</label>
              <input type="number" v-model.number="newTask.windowSize" :min="MIN_WINDOW_SIZE" :max="MAX_WINDOW_SIZE" step="1">
              <span class="hint">范围{{ MIN_WINDOW_SIZE }}-{{ MAX_WINDOW_SIZE }}，默认{{ DEFAULT_WINDOW_SIZE }}字符，值越小检测越严格</span>
            </div>
            <div class="form-group">
              <label>上传病历文件 *</label>
              <div class="upload-area" @click="$refs.fileInput.click()">
                <input type="file" ref="fileInput" multiple accept=".txt" @change="handleFileUpload" style="display:none">
                <div v-if="uploadedRecords.length === 0">
                  <span class="upload-icon">📁</span>
                  <p>点击选择或拖拽 .txt 病历文件</p>
                </div>
                <div v-else class="uploaded-files">
                  <p>已上传 {{ uploadedRecords.length }} 份病历：</p>
                  <ul>
                    <li v-for="r in uploadedRecords" :key="r.id">{{ r.id }} ({{ r.content.length }}字符)</li>
                  </ul>
                </div>
              </div>
            </div>
            <div class="form-actions">
              <button class="btn btn-secondary" @click="setMenu('检测任务列表')">取消</button>
              <button class="btn btn-primary" @click="startDetection" :disabled="newTask.status === 'running'">
                {{ newTask.status === 'running' ? '检测中...' : '开始检测' }}
              </button>
            </div>
          </div>
        </template>

        <!-- 查重报告 -->
        <template v-else-if="activeMenu === '查重报告'">
          <div v-if="currentReport" class="report-detail">
            <div class="report-title">
              <h3>{{ currentReport.name }}</h3>
              <button class="btn btn-sm" @click="exportReport(currentReport)">导出报告</button>
            </div>
            <div class="report-list">
              <div v-for="r in currentReport.reports" :key="r.recordId" class="report-item">
                <div class="report-header">
                  <span class="record-id">{{ r.recordId }}</span>
                  <span :class="['rate', r.duplicateRate > 0.2 ? 'high' : 'low']">{{ (r.duplicateRate * 100).toFixed(2) }}%</span>
                </div>
                <div class="report-body">
                  <p>总字符数: {{ r.totalChars }} | 重复片段: {{ r.fragments.length }}</p>
                  <div v-if="r.fragments.length > 0" class="fragments">
                    <div v-for="(f, i) in r.fragments" :key="i" class="fragment">
                      <span class="frag-pos">位置 {{ f.startPos }}</span>
                      <span class="frag-len">{{ f.length }}字符</span>
                      <span class="frag-src">来源: {{ f.sourceRecordId }}</span>
                    </div>
                  </div>
                </div>
              </div>
            </div>
          </div>
          <div v-else class="empty-state">
            <div class="empty-icon">📊</div>
            <p>请先选择一个任务查看报告</p>
            <button class="btn btn-primary" @click="activeNav='任务管理';activeMenu='检测任务列表'">查看任务列表</button>
          </div>
        </template>

        <!-- 其他页面 -->
        <template v-else>
          <div class="placeholder-page"><div class="placeholder-icon">🚧</div><p>{{ activeMenu }} 功能开发中...</p></div>
        </template>
      </section>
    </main>
    <footer class="footer"><p>© 2024 中医病历查重系统 v1.0.0</p></footer>
  </div>
</template>
