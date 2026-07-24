<script setup>
import './style.css'
import { ref, reactive } from 'vue'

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
const newTask = reactive({ name: '', windowSize: 100, files: [], status: 'idle' })

// 当前查看的报告
const currentReport = ref(null)
const allReports = ref([])

// 上传的文件内容
const uploadedRecords = ref([])

function setNav(nav) { activeNav.value = nav; activeMenu.value = menuSections[nav].items[0] }
function setMenu(menu) { activeMenu.value = menu }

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
      // 解析病历
      const record = parseRecord(content)
      if (record.id && record.content) {
        uploadedRecords.value.push(record)
      }
    }
    reader.readAsText(file)
  })
}

// 解析病历内容（与后端 RecordParser 保持一致的 ID 模式集合）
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
    if (pos !== -1) {
      record.content = content.substring(pos).trim()
      break
    }
  }
  return record
}

// Rabin-Karp 滚动哈希（参数与后端一致：base=31, mod=1e9+7）
// 使用 BigInt 进行模运算，避免 JS Number 在 ~1e18 处丢精度导致跨位置匹配失败
// （后端使用 uint64_t 精确计算，前端必须对齐）
const BASE = 31n, MOD = 1000000007n
const toCodePoints = (str) => Array.from(str)
const cp = (chars, i) => BigInt(chars[i].codePointAt(0))

function powerMod(base, exp, mod) {
  let result = 1n
  base = base % mod
  while (exp > 0n) {
    if (exp & 1n) result = (result * base) % mod
    exp >>= 1n
    base = (base * base) % mod
  }
  return result
}

function computeHashAt(chars, start, ws) {
  let hash = 0n
  for (let i = 0; i < ws; i++) hash = (hash * BASE + cp(chars, start + i)) % MOD
  return hash
}

function rollHash(prevHash, oldCp, newCp, basePow) {
  let h = (prevHash - (oldCp * basePow) % MOD + MOD) % MOD
  return (h * BASE + newCp) % MOD
}

function splitSourceIds(joined) {
  return new Set(joined.split(',').map(s => s.trim()).filter(Boolean))
}
function joinSourceIds(set) { return [...set].join(', ') }

// 严格校验窗口大小：必须是 >=1 的整数，拒绝脏输入（空、非数字、小数、负数、NaN、Infinity）
// 返回 { ok: true, value } 或 { ok: false, error }
function validateWindowSize(ws) {
  if (ws === null || ws === undefined || ws === '') return { ok: false, error: '窗口大小不能为空' }
  const n = Number(ws)
  if (!Number.isFinite(n)) return { ok: false, error: '窗口大小必须是数字' }
  if (!Number.isInteger(n)) return { ok: false, error: '窗口大小必须是整数（得到: ' + ws + '）' }
  if (n < 1) return { ok: false, error: '窗口大小必须 >= 1（得到: ' + ws + '）' }
  return { ok: true, value: n }
}

// 执行重复检测（与后端 DuplicateDetector 逻辑对齐）
function detectDuplicates(records, windowSize) {
  // 防御性兜底：正常流程已在 UI 层校验，这里再保证无效值不会被悄悄当作 1
  const v = validateWindowSize(windowSize)
  const ws = v.ok ? v.value : 1
  if (!v.ok) console.warn('detectDuplicates: invalid window size, fallback to 1:', v.error)
  const basePow = powerMod(BASE, BigInt(ws - 1), MOD)
  const reports = []
  const hashTable = new Map()

  records.forEach(record => {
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

  records.forEach(record => {
    const chars = toCodePoints(record.content)
    const report = { recordId: record.id, totalChars: chars.length, duplicateRate: 0, fragments: [] }
    if (chars.length < ws) { reports.push(report); return }

    let hash = computeHashAt(chars, 0, ws)
    const rawFragments = []
    for (let i = 0; i <= chars.length - ws; i++) {
      if (i > 0) hash = rollHash(hash, cp(chars, i - 1), cp(chars, i + ws - 1), basePow)
      const winText = chars.slice(i, i + ws).join('')
      const matches = hashTable.get(hash) || []
      for (const match of matches) {
        if (match.recordId === record.id) continue
        if (winText === match.text) {
          rawFragments.push({ startPos: i, length: ws, sourceRecordId: match.recordId })
        }
      }
    }

    report.fragments = mergeFragments(rawFragments, chars)
    const dupChars = report.fragments.reduce((sum, f) => sum + f.length, 0)
    report.duplicateRate = chars.length > 0 ? dupChars / chars.length : 0
    reports.push(report)
  })

  return reports
}

// 合并重叠片段（与后端 mergeOverlappingFragments 对齐：严格重叠、Set 合并来源、重建内容）
function mergeFragments(fragments, chars) {
  if (fragments.length === 0) return []
  fragments.sort((a, b) => a.startPos - b.startPos || a.length - b.length)
  const merged = [{ ...fragments[0] }]
  for (let i = 1; i < fragments.length; i++) {
    const last = merged[merged.length - 1]
    const curr = fragments[i]
    const lastEnd = last.startPos + last.length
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

// 统计一份病历的去重来源集合（拆分逗号字符串，与后端汇总一致）
function sourcesOf(report) {
  const set = new Set()
  report.fragments.forEach(f => splitSourceIds(f.sourceRecordId).forEach(s => set.add(s)))
  return [...set].join(', ') || '无'
}

// 按字符数安全截断片段内容用于预览（与后端 truncateUtf8 一致）
function previewContent(content) {
  if (!content) return ''
  const chars = Array.from(content)
  return chars.length > 80 ? chars.slice(0, 80).join('') + '...' : content
}

// 开始检测任务
function startDetection() {
  if (!newTask.name.trim()) { alert('请输入任务名称'); return }
  if (uploadedRecords.value.length === 0) { alert('请上传病历文件'); return }

  const wsCheck = validateWindowSize(newTask.windowSize)
  if (!wsCheck.ok) { alert('检测窗口参数无效：' + wsCheck.error); return }

  newTask.status = 'running'

  setTimeout(() => {
    const reports = detectDuplicates(uploadedRecords.value, newTask.windowSize)
    const avgRate = reports.length > 0 ? reports.reduce((s, r) => s + r.duplicateRate, 0) / reports.length : 0

    const task = {
      id: 'TASK' + String(taskIdCounter.value++).padStart(3, '0'),
      name: newTask.name,
      recordCount: uploadedRecords.value.length,
      avgRate: (avgRate * 100).toFixed(1) + '%',
      status: 'completed',
      createTime: new Date().toLocaleString('zh-CN'),
      reports: reports
    }

    tasks.value.unshift(task)
    allReports.value = [...allReports.value, ...reports]

    // 重置表单
    newTask.name = ''
    newTask.files = []
    newTask.status = 'idle'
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
  let content = `病历查重报告\n任务: ${task.name}\n时间: ${task.createTime}\n\n`
  task.reports.forEach(r => {
    content += `病历ID: ${r.recordId}\n总字符数: ${r.totalChars}\n重复率: ${(r.duplicateRate * 100).toFixed(2)}%\n`
    content += `重复片段数: ${r.fragments.length}\n重复来源: ${sourcesOf(r)}\n`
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
              <input type="number" v-model.number="newTask.windowSize" min="1" max="500">
              <span class="hint">建议100字符，值越小检测越严格（最小1）</span>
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
                  <p>总字符数: {{ r.totalChars }} | 重复片段: {{ r.fragments.length }} | 重复率: {{ (r.duplicateRate * 100).toFixed(2) }}%</p>
                  <p v-if="r.fragments.length > 0" class="agg-sources">重复来源: {{ sourcesOf(r) }}</p>
                  <div v-if="r.fragments.length > 0" class="fragments">
                    <div v-for="(f, i) in r.fragments" :key="i" class="fragment">
                      <div class="frag-meta">
                        <span class="frag-pos">位置 {{ f.startPos }}</span>
                        <span class="frag-len">{{ f.length }}字符</span>
                        <span class="frag-src">来源: {{ f.sourceRecordId }}</span>
                      </div>
                      <div class="frag-content">{{ previewContent(f.content) }}</div>
                    </div>
                  </div>
                  <p v-else class="no-dup">未发现重复片段</p>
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
