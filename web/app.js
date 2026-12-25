"use strict";

const $ = (sel, root) => (root || document).querySelector(sel);
const $$ = (sel, root) => Array.from((root || document).querySelectorAll(sel));
const clone = (x) => JSON.parse(JSON.stringify(x));

let bootstrap = null;
let state = null;
let lastReport = null;
let lastRunConfig = null;
let running = false;
let runTimer = null;
let runStart = 0;

const STOP_COLORS = {
  goal_complete: "#4ade80",
  budget_exhausted: "#f87171",
  depth_limit: "#a78bfa",
  backfill_limit: "#fbbf24",
  no_feasible_relic: "#94a3b8"
};

function esc(v) {
  return String(v == null ? "" : v)
    .replaceAll("&", "&amp;")
    .replaceAll("<", "&lt;")
    .replaceAll(">", "&gt;")
    .replaceAll(String.fromCharCode(34), "&quot;");
}
function pct(x, d) {
  if (x == null) return "—";
  return (Number(x) * 100).toFixed(d == null ? 1 : d) + "%";
}
function num(x, d) {
  if (x == null) return "—";
  if (Number.isInteger(x)) return String(x);
  return Number(x).toFixed(d == null ? 1 : d);
}
function fmtInt(n) { return Number(n || 0).toLocaleString("en-US"); }
function qval(v) { return v == null ? "—" : String(v); }

let toastTimer = null;
function toast(msg, ms) {
  const el = $("#toast");
  if (!el) return;
  el.textContent = msg;
  el.hidden = false;
  if (toastTimer) clearTimeout(toastTimer);
  toastTimer = setTimeout(() => { el.hidden = true; }, ms || 2400);
}

/* ---------- boot ---------- */
async function init() {
  bindStaticEvents();
  try {
    const res = await fetch("/api/bootstrap", { cache: "no-store" });
    if (!res.ok) throw new Error("HTTP " + res.status);
    bootstrap = await res.json();
    if (!bootstrap || bootstrap.ok !== true) throw new Error("bootstrap 数据无效");
  } catch (err) {
    document.body.insertAdjacentHTML("afterbegin", `<div class="banner banner-error" style="margin:20px">无法连接本地服务：${esc(err.message)}。请确认已通过 python run.py serve 启动。</div>`);
    return;
  }
  populateScenarioSelect();
  renderResurgenceCard();
  state = clone(bootstrap.default_config);
  renderForm();
  runSimulation();
}

function populateScenarioSelect() {
  const sel = $("#scenarioSelect");
  if (!sel) return;
  const r = bootstrap.resurgence || {};
  const periods = r.periods || [];
  sel.innerHTML = periods.map((pd) => `<option value="${esc(pd.id)}">${pd.id === "current" ? "当期" : "下一期"}</option>`).join("");
  const defSc = (r.scenarios || []).find((sc) => sc.id === r.default_scenario);
  sel.value = defSc ? defSc.period : "current";
}

function renderResurgenceCard() {
  const periods = (bootstrap.resurgence || {}).periods || [];
  const box = $("#resurgencePeriods");
  if (!box) return;
  box.innerHTML = periods.map((pd) => {
    const chips = (pd.featured_frames || []).map((f) => `<span class="chip">${esc(f.zh)}</span>`).join("");
    const titleHtml = pd.id === "next" ? `<b>${esc(pd.title)}</b>` : "";
    return `<div class="res-period ${pd.id === "next" ? "is-next" : ""}">
      <div class="res-period-head"><span class="badge ${pd.id === "current" ? "main" : "side"}">${esc(pd.badge)}</span>${titleHtml}</div>
      <div class="chip-list">${chips}</div>
      <div class="res-date">${esc(pd.start_local)} 至 ${esc(pd.end_local)}</div>
    </div>`;
  }).join("");
}

function currentPeriodId() {
  const sel = $("#scenarioSelect");
  return sel && sel.value ? sel.value : "current";
}

function renderRelicList(periodId) {
  const pid = periodId || currentPeriodId();
  const periods = (bootstrap.resurgence || {}).periods || [];
  const pd = periods.find((x) => x.id === pid) || periods[0];
  if (!pd) return;
  const box = $("#relicList");
  if (!box) return;
  box.innerHTML = (pd.relics || []).map((r) => {
    const drops = (r.drops || []).map((d) => `<div class="relic-drop-row"><span class="rarity-tag rarity-${esc(d.rarity)}">${esc(d.label)}</span>${(d.items || []).map((it) => `<span class="chip">${esc(it.name)}</span>`).join("")}</div>`).join("");
    return `<div class="relic-item"><div class="relic-item-name">${esc(r.name)}</div>${drops}</div>`;
  }).join("") || `<p class="note">暂无遗物数据</p>`;
}

async function loadScenario() {
  if (running) return;
  const sel = $("#scenarioSelect");
  const pid = sel ? sel.value : "current";
  const pd = periodById(pid);
  const sid = pd && pd.default_scenario ? pd.default_scenario : "";
  if (!sid) { toast("缺少该期重生方案配置"); return; }
  renderRelicList(pid);
  try {
    const res = await fetch("/api/resurgence/config?scenario=" + encodeURIComponent(sid), { cache: "no-store" });
    const data = await res.json();
    if (!res.ok || data.schema_version !== "1.0") throw new Error(data.error || ("HTTP " + res.status));
    state = data;
    renderForm();
    markDirty();
    await runSimulation();
  } catch (err) {
    toast("载入重生方案失败：" + err.message);
  }
}

async function verifySources() {
  const box = $("#verifyResult");
  const btn = $("#btnVerifySources");
  if (box) box.innerHTML = `<div class="verify-item"><span class="dot"></span><span class="v-msg">正在核对官方来源（worldState / 新闻页 / 掉落表）…</span></div>`;
  if (btn) btn.disabled = true;
  try {
    const res = await fetch("/api/resurgence/verify", { method: "POST", headers: { "Content-Type": "application/json" }, body: "{}" });
    const data = await res.json();
    const rows = [];
    const add = (key, label) => {
      const v = data[key] || {};
      const ok = !!v.ok;
      const msg = v.message || v.error || (ok ? "核对通过" : "核对失败");
      rows.push(`<div class="verify-item ${ok ? "ok" : "fail"}"><span class="dot"></span><span class="v-msg">${esc(label)}：${esc(msg)}</span></div>`);
    };
    add("world_state", "worldState.php");
    add("news", "官方新闻页");
    add("drop_tables", "官方掉落表");
    if (box) box.innerHTML = rows.join("") + `<div class="res-date" style="margin-top:4px">核对时间 ${esc(data.checked_at || "")}</div>`;
    toast(data.ok ? "官方来源核对通过" : "部分来源核对未通过");
  } catch (err) {
    if (box) box.innerHTML = `<div class="verify-item fail"><span class="dot"></span><span class="v-msg">核对失败：${esc(err.message)}</span></div>`;
  } finally {
    if (btn) btn.disabled = false;
  }
}
const TEAM_RARITY_FIELDS = [["common", "#teamCommon"], ["uncommon", "#teamUncommon"], ["rare", "#teamRare"]];

function teamOptionsHtml(selected) {
  return (bootstrap.presets || []).map((p) => `<option value="${esc(p.id)}" ${p.id === selected ? "selected" : ""}>${esc(p.name)}</option>`).join("");
}

function renderTeamSelects() {
  if (!state) return;
  const team = state.team || {};
  for (const [rarity, sel] of TEAM_RARITY_FIELDS) {
    const el = $(sel);
    if (!el) continue;
    el.innerHTML = teamOptionsHtml(team[rarity]);
    if (team[rarity]) el.value = team[rarity];
  }
}

/* ---------- static bindings ---------- */
function bindStaticEvents() {
  const bindNum = (sel, apply) => {
    const el = $(sel);
    el.addEventListener("input", () => {
      if (!state || el.value === "") return;
      const v = Number(el.value);
      if (!Number.isFinite(v)) return;
      apply(v);
      markDirty();
    });
  };
  bindNum("#inTrials", (v) => { state.simulation.trials = Math.round(v); });
  bindNum("#inBudget", (v) => { state.budget.value = Math.round(v); });
  bindNum("#inMaxDepth", (v) => { state.backfill.max_depth = Math.round(v); updateBackfillHint(); });
  bindNum("#inMaxSets", (v) => { state.backfill.max_sets_per_set = Math.round(v); updateBackfillHint(); });
  bindNum("#inMinExisting", (v) => { state.backfill.min_existing_parts = Math.round(v); });
  bindNum("#inMaxMissing", (v) => { state.backfill.max_missing_parts = Math.round(v); });
  bindNum("#inRatio", (v) => { state.backfill.max_budget_ratio = v; });
  $("#inBackfill").addEventListener("change", (e) => { state.backfill.enabled = e.target.checked; updateBackfillHint(); markDirty(); });
  $("#inAllowNew").addEventListener("change", (e) => { state.backfill.allow_new_candidates = e.target.checked; markDirty(); });
  $("#btnRun").addEventListener("click", () => runSimulation());
  $("#scenarioSelect").addEventListener("change", () => {
    renderRelicList(currentPeriodId());
    loadScenario();
  });
  $("#btnVerifySources").addEventListener("click", verifySources);
  $("#btnAddGoal").addEventListener("click", addGoalFromSelect);
  $("#btnAddSideGoal").addEventListener("click", addSideGoalFromSelect);
  $("#sideGoalRows").addEventListener("click", (e) => {
    const btn = e.target.closest("[data-side-goal-remove]");
    if (!btn || !state) return;
    const id = btn.dataset.sideGoalRemove;
    state.side_goals = (state.side_goals || []).filter((x) => x !== id);
    renderSideGoalRows();
    renderGoalRows();
    updateBackfillHint();
    markDirty();
  });
  for (const [rarity, sel] of TEAM_RARITY_FIELDS) {
    $(sel).addEventListener("change", (e) => {
      if (!state) return;
      state.team = state.team || {};
      state.team[rarity] = e.target.value;
      markDirty();
    });
  }
  $("#btnWarnClose").addEventListener("click", closeWarnModal);
  $("#btnWarnChange").addEventListener("click", () => {
    closeWarnModal();
    const el = $("#teamCommon");
    if (el) { el.focus(); el.scrollIntoView({ block: "center", behavior: "smooth" }); }
  });
  $("#btnWarnContinue").addEventListener("click", () => { closeWarnModal(); runSimulation(true); });
  $("#warnModal").addEventListener("click", (e) => { if (e.target === e.currentTarget) closeWarnModal(); });
  $("#goalRows").addEventListener("change", (e) => {
    const t = e.target;
    if (!state || t.dataset.goal === undefined) return;
    const id = t.dataset.goal;
    let v = Math.round(Number(t.value));
    if (!Number.isFinite(v) || v < 0) v = 0;
    if (v > 0) state.goals[id] = v; else delete state.goals[id];
    t.value = v;
    markDirty();
  });
  $("#goalRows").addEventListener("click", (e) => {
    const btn = e.target.closest("[data-goal-remove]");
    if (!btn || !state) return;
    const id = btn.dataset.goalRemove;
    if (state.goals && state.goals[id] !== undefined) {
      delete state.goals[id];
      renderGoalRows();
      renderSideGoalRows();
      markDirty();
    }
  });

}

function openWarnModal() { const el = $("#warnModal"); if (el) el.hidden = false; }
function closeWarnModal() { const el = $("#warnModal"); if (el) el.hidden = true; }

/* ---------- form rendering ---------- */
function setVal(sel, v) { const el = $(sel); if (el) el.value = v == null ? "" : v; }
function setChk(sel, v) { const el = $(sel); if (el) el.checked = !!v; }

function scenarioForState() {
  if (!bootstrap || !bootstrap.resurgence || !state) return null;
  const name = (state.meta && state.meta.name) || "";
  return (bootstrap.resurgence.scenarios || []).find((sc) => sc.label === name) || null;
}
function syncScenarioSelectFromMeta() {
  const sel = $("#scenarioSelect");
  if (!sel) return;
  const sc = scenarioForState();
  if (sc) sel.value = sc.period;
  renderRelicList(currentPeriodId());
}

function renderForm() {
  const sim = state.simulation || {};
  const bf = state.backfill || {};
  const budget = state.budget || {};
  setVal("#inTrials", sim.trials);
  setVal("#inBudget", budget.value);
  setChk("#inBackfill", bf.enabled);
  setVal("#inMaxDepth", bf.max_depth);
  setVal("#inMaxSets", bf.max_sets_per_set);
  setVal("#inMinExisting", bf.min_existing_parts);
  setVal("#inMaxMissing", bf.max_missing_parts);
  setVal("#inRatio", bf.max_budget_ratio);
  setChk("#inAllowNew", bf.allow_new_candidates);
  updateBackfillHint();
  renderTeamSelects();
  renderGoalRows();
  renderSideGoalRows();
  syncScenarioSelectFromMeta();
  updateStaleState();
}
function renderGoalRows() {
  const el = $("#goalRows");
  if (!el || !state) return;
  const goals = state.goals || {};
  const entries = Object.keys(goals).filter((id) => Number(goals[id]) > 0);
  const rows = entries.map((id) => {
    const st = (state.sets || []).find((x) => x.id === id);
    const name = st ? (st.name || st.id) : id;
    const partCount = st ? (st.parts || []).length : 0;
    return `<div class="goal-row is-main" data-goal-row="${esc(id)}">
      <div class="goal-name"><strong>${esc(name)}</strong><span>${partCount} 部件</span></div>
      <input type="number" min="1" step="1" value="${Number(goals[id])}" data-goal="${esc(id)}" aria-label="${esc(id)} 目标套数">
      <button type="button" class="goal-remove" data-goal-remove="${esc(id)}" title="移出主目标">✕</button>
    </div>`;
  }).join("");
  el.innerHTML = rows || `<p class="note">尚未设置主目标：在下方选择一个套装添加为主目标。</p>`;
  const sel = $("#goalAddSelect");
  if (sel) {
    const sideIds = new Set(state.side_goals || []);
    const rest = (state.sets || []).filter((st) => !(Number(goals[st.id]) > 0) && !sideIds.has(st.id));
    sel.innerHTML = rest.map((st) => `<option value="${esc(st.id)}">${esc(st.name || st.id)}（${(st.parts || []).length} 部件）</option>`).join("") || `<option value="">— 没有可添加为主目标的套装 —</option>`;
  }
}

function renderSideGoalRows() {
  const el = $("#sideGoalRows");
  if (!el || !state) return;
  const ids = (state.side_goals || []).filter((id) => (state.sets || []).some((st) => st.id === id));
  const rows = ids.map((id) => {
    const st = (state.sets || []).find((x) => x.id === id);
    const name = st ? (st.name || st.id) : id;
    return `<div class="goal-row is-side-goal" data-side-goal-row="${esc(id)}">
      <div class="goal-name"><strong>${esc(name)}</strong><span>副目标 · 无数量限制 · 缺口/瓶颈优先</span></div>
      <button type="button" class="goal-remove" data-side-goal-remove="${esc(id)}" title="移出副目标">✕</button>
    </div>`;
  }).join("");
  el.innerHTML = rows || `<p class="note">尚未设置副目标：在下方选择套装添加。</p>`;
  const sel = $("#sideGoalAddSelect");
  if (sel) {
    const goals = state.goals || {};
    const rest = (state.sets || []).filter((st) => !(Number(goals[st.id]) > 0) && !ids.includes(st.id));
    sel.innerHTML = rest.map((st) => `<option value="${esc(st.id)}">${esc(st.name || st.id)}（${(st.parts || []).length} 部件）</option>`).join("") || `<option value="">— 没有可添加为副目标的套装 —</option>`;
  }
}

function updateBackfillHint() {
  const el = $("#backfillHint");
  if (!el || !state) return;
  const bf = state.backfill || {};
  if (!bf.enabled) { el.textContent = "副产物补齐已关闭：只记录主目标过程中顺手获得的副产物。"; return; }
  const n = (state.side_goals || []).length;
  const sets = Math.max(1, Number(bf.max_sets_per_set || 0));
  if (!n) { el.textContent = "未设置副目标：补齐候选只来自满足条件的普通副产物套装。"; return; }
  const need = n * sets;
  const depth = Number(bf.max_depth || 0);
  if (depth < need) {
    el.innerHTML = `当前副目标 <b>${n}</b> 个 × 每套装上限 <b>${sets}</b>：至少约 <b>${need}</b> 层；普通副产物候选还会额外占用层数。当前 max_depth=<b>${depth}</b>，很可能在清空队列前触发 depth_limit，主目标+补齐成功率会是 0（提高预算也无法解决）。`;
  } else {
    el.textContent = `当前副目标 ${n} 个 × 每套装上限 ${sets}：至少约 ${need} 层（普通副产物候选还会额外占用层数）；当前 max_depth=${depth}。`;
  }
}
function addSideGoalFromSelect() {
  if (!state) return;
  const sel = $("#sideGoalAddSelect");
  const id = sel ? sel.value : "";
  if (!id) return;
  state.side_goals = state.side_goals || [];
  if (!state.side_goals.includes(id)) state.side_goals.push(id);
  renderSideGoalRows();
  renderGoalRows();
  updateBackfillHint();
  markDirty();
}
function addGoalFromSelect() {
  if (!state) return;
  const sel = $("#goalAddSelect");
  const id = sel ? sel.value : "";
  if (!id) return;
  state.goals = state.goals || {};
  state.goals[id] = 1;
  renderGoalRows();
  renderSideGoalRows();
  markDirty();
}
function renderDataSummary() {
  const el = $("#dataSummary");
  if (!el || !state) return;
  const itemsById = {};
  (state.items || []).forEach((it) => { itemsById[it.id] = it; });
  const goals = state.goals || {};
  const sc = scenarioForState();
  const period = sc ? periodById(sc.period) : null;
  const featuredIds = period && period.featured_set_ids ? period.featured_set_ids : [];
  const sets = state.sets || [];
  const isGoal = (st) => Number(goals[st.id]) > 0;
  const mainSets = sets.filter(isGoal);
  const featuredSets = sets.filter((st) => featuredIds.includes(st.id) && !isGoal(st));
  const otherSets = sets.filter((st) => !isGoal(st) && !featuredIds.includes(st.id));
  const renderSet = (st) => {
    const parts = (st.parts || []).map((p) => {
      const nm = (itemsById[p.item] && itemsById[p.item].name) || p.item;
      return `<span class="chip">${esc(nm)}${(p.need || 1) > 1 ? ` ×${p.need}` : ""}</span>`;
    }).join("");
    const goalTag = goals[st.id] ? ` <span style="color:var(--gold)">主目标 ×${goals[st.id]}</span>` : "";
    return `<div class="summary-set"><div class="summary-set-title">${esc(st.name || st.id)}${goalTag}</div><div class="chip-list">${parts}</div></div>`;
  };
  let html = `<div class="summary-stat-line">
    <span class="mini-stat">遗物 <b>${(state.relics || []).length}</b></span>
    <span class="mini-stat">套装 <b>${sets.length}</b></span>
    <span class="mini-stat">部件 <b>${(state.items || []).length}</b></span>
    <span class="mini-stat">槽位 <b>4</b></span>
  </div>`;
  if (mainSets.length) html += `<div class="summary-highlight"><div class="summary-set-title" style="color:var(--gold);margin-bottom:6px">主目标套装（重点核对）</div>${mainSets.map(renderSet).join("")}</div>`;
  if (featuredSets.length) html += `<div class="summary-highlight" style="border-color:rgba(99,215,255,.22);background:rgba(99,215,255,.03)"><div class="summary-set-title" style="color:var(--cyan);margin-bottom:6px">本期主打的其它套装</div><div class="summary-scroll">${featuredSets.map(renderSet).join("")}</div></div>`;
  if (otherSets.length) html += `<div class="summary-highlight" style="border-color:var(--border);background:rgba(6,11,22,.35)"><div class="summary-set-title" style="margin-bottom:6px">遗物池中的其它套装（${otherSets.length}）</div><div class="summary-scroll">${otherSets.map(renderSet).join("")}</div></div>`;
  const relicChips = (state.relics || []).map((r) => `<span class="chip">${esc(r.name || r.id)}</span>`).join("");
  html += `<div class="summary-highlight" style="border-color:var(--border);background:rgba(6,11,22,.35)"><div class="summary-set-title" style="margin-bottom:6px">遗物池（${(state.relics || []).length}）</div><div class="summary-scroll"><div class="chip-list">${relicChips}</div></div></div>`;
  el.innerHTML = html;
}

function periodById(id) {
  return ((bootstrap.resurgence && bootstrap.resurgence.periods) || []).find((pd) => pd.id === id) || null;
}
function markDirty() { updateStaleState(); }
function updateStaleState() {
  const el = $("#staleBanner");
  if (!el) return;
  const dirty = !!lastReport && JSON.stringify(state) !== lastRunConfig;
  el.hidden = !dirty;
}

/* ---------- running simulation ---------- */
function showLoading() {
  const results = $("#results");
  const empty = $("#emptyState");
  if (empty) empty.hidden = true;
  results.hidden = false;
  results.innerHTML = `<div class="loading-panel"><div class="orbit"></div><div class="loading-title">正在运行蒙特卡洛模拟</div><div class="loading-sub">${fmtInt(state.simulation.trials)} 次 trial · 已用 <span id="loadElapsed">0.0s</span></div></div>`;
}

function setRunningUI(on) {
  const btn = $("#btnRun");
  const txt = $("#btnRunText");
  const st = $("#runStatus");
  if (!btn) return;
  btn.disabled = on;
  if (txt) txt.textContent = on ? "模拟运行中…" : "运行模拟";
  if (on) {
    runStart = performance.now();
    if (st) st.textContent = "正在运行 " + fmtInt(state.simulation.trials) + " 次 trial…";
    if (runTimer) clearInterval(runTimer);
    runTimer = setInterval(() => {
      const el = $("#loadElapsed");
      if (el) el.textContent = ((performance.now() - runStart) / 1000).toFixed(1) + "s";
    }, 100);
  } else {
    if (runTimer) { clearInterval(runTimer); runTimer = null; }
    if (st) st.textContent = lastReport ? "已完成 · 用时 " + Number(lastReport.meta.elapsed_seconds).toFixed(2) + "s" : "";
  }
}

function showErrors(errors, warnings) {
  lastReport = null;
  lastRunConfig = null;
  const results = $("#results");
  const empty = $("#emptyState");
  if (empty) empty.hidden = true;
  results.hidden = false;
  const errItems = (errors || []).map((e) => `<li><b>${esc(e.path || "$")}</b>：${esc(e.message || "")}</li>`).join("");
  const warnHtml = (warnings && warnings.length) ? `<div class="banner banner-warn"><b>提示：</b>${warnings.map((w) => `<div>· ${esc(w)}</div>`).join("")}</div>` : "";
  results.innerHTML = `<div class="result-head"><div><div class="eyebrow">VALIDATION</div><h2>无法运行</h2><div class="meta-line">请修正配置后再次运行，或点击右上角“配置 JSON”编辑。</div></div></div><div class="banner banner-error"><b>配置校验未通过：</b><ul>${errItems || "<li>未知错误</li>"}</ul></div>${warnHtml}`;
}

async function runSimulation(force) {
  if (running || !state) return;
  if (!force && state.team && state.team.common === "4_radiant") {
    openWarnModal();
    return;
  }
  const snapshot = clone(state);
  const snapshotJson = JSON.stringify(snapshot);
  running = true;
  setRunningUI(true);
  showLoading();
  try {
    const res = await fetch("/api/simulate", {
      method: "POST",
      headers: { "Content-Type": "application/json" },
      body: JSON.stringify({ config: snapshot })
    });
    let data = null;
    try { data = await res.json(); } catch (e) { data = null; }
    if (!res.ok || !data || data.ok !== true) {
      const errors = (data && data.errors) ? data.errors : [{ path: "$", message: "HTTP " + res.status }];
      const warnings = (data && data.warnings) ? data.warnings : [];
      showErrors(errors, warnings);
      return;
    }
    lastReport = data;
    lastRunConfig = snapshotJson;
    renderReport(data);
    updateStaleState();
  } catch (err) {
    showErrors([{ path: "$", message: "请求失败：" + err.message }], []);
  } finally {
    running = false;
    setRunningUI(false);
  }
}

/* ---------- report rendering helpers ---------- */
function qCell(v, censored) {
  if (v == null) return `<span class="cell-muted">—</span>`;
  if (censored != null && v >= censored) return `<span class="q-censored" title="预算内未完成，按预算 + 1 轮计">&gt;${censored - 1}</span>`;
  return String(v);
}

function statCard(label, valueHtml, subHtml, accent, qkey) {
  const clickable = qkey ? " is-clickable" : "";
  const attrs = qkey ? ` data-quantile="${qkey}" role="button" tabindex="0"` : "";
  const jump = qkey ? `<span class="stat-jump">查看 ${qkey.toUpperCase()} 分位统计 →</span>` : "";
  return `<div class="stat-card ${accent || ""}${clickable}"${attrs}><div class="stat-label">${label}</div><div class="stat-value">${valueHtml}</div><div class="stat-sub">${subHtml}</div>${jump}</div>`;
}

function completionSection(report) {
  const s = report.summary;
  const comp = report.completion;
  const B = s.budget_rounds;
  const cv = B + 1;
  const n = s.trials;
  const qrow = (label, block, censored, sample) => `<tr>
    <td>${label}</td>
    <td class="num">${qCell(block.p50, censored)}</td>
    <td class="num">${qCell(block.p90, censored)}</td>
    <td class="num">${qCell(block.p95, censored)}</td>
    <td class="num">${qCell(block.p99, censored)}</td>
    <td class="num">${fmtInt(sample)}</td>
  </tr>`;
  const mc = comp.main.conditional;
  const mu = comp.main.unconditional;
  const fc = comp.full.conditional;
  const fu = comp.full.unconditional;
  const rows = [
    qrow(`<span class="badge uncond">无条件</span> 主目标`, mu, cv, n),
    qrow(`<span class="badge cond">条件</span> 主目标`, mc, null, mc.sample_size),
    qrow(`<span class="badge uncond">无条件</span> 主目标 + 补齐`, fu, cv, n),
    qrow(`<span class="badge cond">条件</span> 主目标 + 补齐`, fc, null, fc.sample_size),
    qrow(`<span class="badge">实际</span> 总轮数（全部 trial）`, s.rounds_stats, null, n)
  ].join("");
  return `<div class="r-card">
    <div class="r-card-head"><h3>完成轮数：P50 / P90 / P95 / P99</h3><span class="r-sub">P 分位为最近秩法：最小的 x，使至少 q 比例的 trial 不超过 x</span></div>
    <div class="table-wrap"><table class="data">
      <thead><tr><th>口径</th><th class="num">P50</th><th class="num">P90</th><th class="num">P95</th><th class="num">P99</th><th class="num">样本数</th></tr></thead>
      <tbody>${rows}</tbody>
    </table></div>
    <p class="block-note"><b>未完成 trial 不会被丢弃：</b>无条件口径把未完成的 ${fmtInt(mu.censored_count)} 次主目标 trial 记为 <b>${cv} 轮</b>（预算上限（最大轮数）+ 1，视为无穷大 / 删失）；条件口径只统计成功 trial，会更乐观。看条件分位时请同时看成功率：当前主目标成功率 <b>${pct(s.main_success_rate)}</b>。</p>
    <p class="block-note"><b>P50</b> 约 50% 情况够用；<b>P90</b> 约 90% 情况够用；<b>P95</b> 约 95% 情况够用；<b>P99</b> 为高置信档位，约 99% 情况够用（仍有约 1% 长尾）。</p>
  </div>`;
}
function buildKeyPoints(report) {
  const s = report.summary;
  const mc = report.completion.main.conditional;
  const tagFor = (b) => {
    const tags = [];
    if (b === s.budget_rounds) tags.push("预算上限");
    if (b === mc.p50) tags.push("P50");
    if (b === mc.p90) tags.push("P90");
    if (b === mc.p95) tags.push("P95");
    if (b === mc.p99) tags.push("P99");
    return tags.join(" / ");
  };
  return (report.budget_curve.key_points || []).map((kp) => {
    const tags = tagFor(kp.budget);
    const label = tags ? `<b>${esc(tags)}</b> ` : "";
    return `<span class="kp ${tags ? "is-important" : ""}">${label}${kp.budget} 轮 → 主目标 <b>${pct(kp.main_success_rate)}</b> / 补齐 <b>${pct(kp.full_success_rate)}</b></span>`;
  }).join("");
}
function chartSection(report) {
  return `<div class="r-card">
    <div class="r-card-head"><h3>开箱轮数—成功率曲线</h3><span class="r-sub">把开箱轮数从 0 拉到上限时，成功比例如何上升</span></div>
    <div class="chart-legend">
      <span><i class="legend-swatch swatch-main"></i>主目标</span>
      <span><i class="legend-swatch swatch-full"></i>主目标 + 已触发补齐</span>
    </div>
    <div class="chart-wrap" id="chartWrap">
      <div id="curveChart"></div>
      <div class="chart-tip" id="chartTip"></div>
    </div>
    <div class="kp-row">${buildKeyPoints(report)}</div>
    <p class="block-note">曲线是在当前触发规则与策略下，按“在 b 轮内完成”的累计比例计算。曲线回答“给定预算上限够不够稳”，P50 / P90 / P95 / P99 回答“不同把握下需要多少轮”。</p>
  </div>`;
}

function stopSection(report) {
  const segs = report.stop_reasons.filter((sr) => sr.count > 0).map((sr) => `<div class="stack-seg" style="width:${(sr.share * 100).toFixed(2)}%;background:${STOP_COLORS[sr.code] || "#94a3b8"}" title="${esc(sr.label)} ${pct(sr.share)}"></div>`).join("");
  const items = report.stop_reasons.map((sr) => `<div class="stop-item ${sr.count ? "" : "is-zero"}"><span class="dot" style="background:${STOP_COLORS[sr.code] || "#94a3b8"}"></span><span>${esc(sr.label)}</span><span class="val">${fmtInt(sr.count)} · ${pct(sr.share)}</span></div>`).join("");
  return `<div class="r-card">
    <div class="r-card-head"><h3>停止原因</h3><span class="r-sub">每次 trial 恰好有一个停止原因</span></div>
    <div class="stack-bar">${segs}</div>
    <div class="stop-list">${items}</div>
  </div>`;
}

function relicUsageSection(report) {
  const rows = report.relic_usage.rows.map((row) => {
    const pt = row.per_trial;
    return `<tr>
      <td><span class="cell-strong">${esc(row.relic_name)}</span></td>
      <td class="cell-muted">${esc(row.mix_label || "—")}</td>
      <td class="num">${qval(pt.p50)}</td>
      <td class="num">${qval(pt.p90)}</td>
      <td class="num">${qval(pt.p95)}</td>
      <td class="num">${qval(pt.p99)}</td>
    </tr>`;
  }).join("");
  const total = report.relic_usage.total.per_trial;
  const mix = report.relic_usage.mix_label || "—";
  return `<div class="r-card">
    <div class="r-card-head"><h3>各遗物使用量（每 trial）</h3><span class="r-sub">被选择开箱轮数 × 4（每轮 4 人各消耗 1 个）</span></div>
    <div class="table-wrap"><table class="data">
      <thead><tr><th>遗物</th><th>队伍精炼构成</th><th class="num">P50</th><th class="num">P90</th><th class="num">P95</th><th class="num">P99</th></tr></thead>
      <tbody>${rows}
        <tr><td class="cell-strong">合计（每轮 4 个）</td><td class="cell-muted">${esc(mix)}</td><td class="num">${qval(total.p50)}</td><td class="num">${qval(total.p90)}</td><td class="num">${qval(total.p95)}</td><td class="num">${qval(total.p99)}</td></tr>
      </tbody>
    </table></div>
    <p class="block-note">${esc(report.relic_usage.note)}</p>
  </div>`;
}
function setsSection(report) {
  const sideById = {};
  (report.backfill.side_sets || []).forEach((sd) => { sideById[sd.set_id] = sd; });
  const cards = report.sets.map((row) => {
    const fs = row.final_sets;
    const kind = row.is_main ? `<span class="badge main">主目标</span>` : (row.is_side_goal ? `<span class="badge side">指定副目标</span>` : `<span class="badge side">副产物</span>`);
    const dist = (row.distribution || []).slice(0, 9);
    const maxShare = Math.max(0.0001, ...dist.map((d) => d.share));
    const bars = dist.map((d) => `<div class="mini-bar"><div class="label">×${d.count}</div><div class="track"><div class="fill" style="width:${Math.max(2, (d.share / maxShare) * 100).toFixed(1)}%"></div></div><div class="pct">${pct(d.share)}</div></div>`).join("");
    let extra = "";
    if (row.is_main) {
      extra = `目标 ≥ <b>${row.target}</b> 套 · 达标率 <b>${pct(row.target_reached_rate)}</b>`;
    } else {
      const sd = sideById[row.id];
      if (sd) extra = `触发率 <b>${pct(sd.trigger_rate)}</b> · 触发后层完成率 <b>${sd.layer_completion_rate == null ? "—" : pct(sd.layer_completion_rate)}</b><br>主目标 + 该套装成功率 <b>${pct(sd.main_plus_set_success_rate)}</b>`;
    }
    return `<div class="set-card">
      <div class="set-top"><span class="set-name">${esc(row.name)}</span>${kind}</div>
      <div class="set-stats">
        <div class="set-stat"><span>P50</span><b>${qval(fs.p50)}</b></div>
        <div class="set-stat"><span>P90</span><b>${qval(fs.p90)}</b></div>
        <div class="set-stat"><span>P95</span><b>${qval(fs.p95)}</b></div>
        <div class="set-stat"><span>P99</span><b>${qval(fs.p99)}</b></div>
      </div>
      ${extra ? `<div class="set-extra">${extra}</div>` : ""}
      <div class="mini-bars">${bars}</div>
    </div>`;
  }).join("");
  return `<div class="r-card">
    <div class="r-card-head"><h3>各套装最终完成套数</h3><span class="r-sub">套数 = min(floor(库存 / 需求))；条形为最终套数的 trial 占比</span></div>
    <div class="sets-grid">${cards}</div>
  </div>`;
}

function backfillSection(report) {
  const bf = report.backfill;
  const ts = bf.trigger_stats || {};
  const chips = [
    ["触发补齐的 trial", pct(bf.triggered_trials_rate)],
    ["触发次数 P50", qval(ts.p50)],
    ["触发次数 P99", qval(ts.p99)],
    ["最大递归深度", String(bf.max_depth)],
    ["每套装补齐上限", String(bf.max_sets_per_set)],
    ["允许新候选", bf.allow_new_candidates ? "是" : "否"]
  ].map(([k, v]) => `<div class="metric-chip">${esc(k)}<b>${esc(v)}</b></div>`).join("");
  const dist = bf.depth_distribution || [];
  const maxShare = Math.max(0.0001, ...dist.map((d) => d.share));
  const depth = dist.map((d) => `<div class="depth-row"><div class="label">深度 ${d.depth}</div><div class="track"><div class="fill" style="width:${Math.max(2, (d.share / maxShare) * 100).toFixed(1)}%"></div></div><div class="val">${fmtInt(d.trials)} · ${pct(d.share)}</div></div>`).join("");
  let sideTable = "";
  if ((bf.side_sets || []).length) {
    const rows = bf.side_sets.map((sd) => `<tr>
      <td><span class="cell-strong">${esc(sd.set_name)}</span></td>
      <td class="num">${pct(sd.trigger_rate)}</td>
      <td class="num">${fmtInt(sd.triggered_layers_total)}</td>
      <td class="num">${fmtInt(sd.completed_layers_total)}</td>
      <td class="num">${sd.layer_completion_rate == null ? "—" : pct(sd.layer_completion_rate)}</td>
      <td class="num">${pct(sd.main_plus_set_success_rate)}</td>
    </tr>`).join("");
    sideTable = `<div class="table-wrap"><table class="data">
      <thead><tr><th>副产物套装</th><th class="num">触发率</th><th class="num">触发层数</th><th class="num">完成层数</th><th class="num">触发后层完成率</th><th class="num">主目标 + 该套装成功率</th></tr></thead>
      <tbody>${rows}</tbody>
    </table></div>`;
  }
  return `<div class="r-card">
    <div class="r-card-head"><h3>副产物补齐 · 有界递归</h3><span class="r-sub">只有满足触发规则才进入候选队列；深度 / 预算 / 每套装上限共同约束递归</span></div>
    <div class="metric-chips">${chips}</div>
    <div class="depth-bars">${depth}</div>
    ${sideTable}
    <p class="block-note">${esc(report.explanations.backfill)}</p>
  </div>`;
}

function leftoverSection(report) {
  const lo = report.leftover;
  const rows = lo.items.map((it) => `<tr>
    <td><span class="cell-strong">${esc(it.name)}</span></td>
    <td class="num">${qval(it.p50)}</td>
    <td class="num">${qval(it.p90)}</td>
    <td class="num">${qval(it.p95)}</td>
    <td class="num">${qval(it.p99)}</td>
  </tr>`).join("");
  const t = lo.total || {};
  const chips = [
    ["剩余零碎 P50", qval(t.p50)],
    ["剩余零碎 P90", qval(t.p90)],
    ["剩余零碎 P95", qval(t.p95)],
    ["剩余零碎 P99", qval(t.p99)]
  ].map(([k, v]) => `<div class="metric-chip">${esc(k)}<b>${esc(v)}</b></div>`).join("");
  return `<div class="r-card">
    <div class="r-card-head"><h3>剩余零碎 / 浪费</h3><span class="r-sub">没被任何套装完成占用的部件</span></div>
    <div class="metric-chips">${chips}</div>
    <div class="table-wrap"><table class="data">
      <thead><tr><th>部件</th><th class="num">P50</th><th class="num">P90</th><th class="num">P95</th><th class="num">P99</th></tr></thead>
      <tbody>${rows}</tbody>
    </table></div>
    <p class="block-note">${esc(lo.note)}</p>
  </div>`;
}
function explainSection(report) {
  const items = (report.explanation_order || []).map(([key, label]) => `<div class="explain-item"><b>${esc(label)}</b>${esc(report.explanations[key])}</div>`).join("");
  return `<div class="r-card">
    <div class="r-card-head"><h3>指标解释（怎么读这份报告）</h3><span class="r-sub">P50 / P90 / P95 / P99 / 成功率</span></div>
    <div class="explain-list">${items}</div>
  </div>`;
}

function renderReport(report) {
  const meta = report.meta;
  const s = report.summary;
  const comp = report.completion;
  const mc = comp.main.conditional;
  const warnings = (meta.warnings && meta.warnings.length) ? `<div class="banner banner-warn"><b>配置提示（不影响模拟）：</b>${meta.warnings.map((w) => `<div>· ${esc(w)}</div>`).join("")}</div>` : "";
  const cards = [
    statCard("主目标成功率", pct(s.main_success_rate), `预算上限 ${s.budget_relics} 遗物/人内 · ${fmtInt(s.main_success_count)} / ${fmtInt(s.trials)} 次 trial`, "accent-gold"),
    statCard("主目标 + 补齐成功率", pct(s.full_success_rate), "主目标 + 队列清空（所有触发的补齐层都完成；depth 不够则记 0）", "accent-cyan"),
    statCard("典型情况 P50", `${qval(mc.p50)}<small>轮</small>`, "约 50% 的 trial 不超过该轮数", "accent-green", "p50"),
    statCard("偏保守 P90", `${qval(mc.p90)}<small>轮</small>`, "约 90% 的 trial 不超过该轮数", "accent-violet", "p90"),
    statCard("更保守 P95", `${qval(mc.p95)}<small>轮</small>`, "约 95% 的 trial 不超过该轮数", "accent-orange", "p95"),
    statCard("高置信 P99", `${qval(mc.p99)}<small>轮</small>`, "约 99% 的 trial 不超过该轮数", "accent-cyan", "p99")
  ].join("");
  const metaBits = [
    `<b>${fmtInt(meta.trials)}</b> 次 trial`,
    `预算上限 <b>${s.budget_relics}</b> 遗物/人`,
    `用时 <b>${Number(meta.elapsed_seconds).toFixed(2)}s</b>`,
    `配置哈希 <b>${esc(String(meta.config_hash).slice(0, 12))}</b>`
  ].join(`<span class="meta-sep">·</span>`);
  const html = `
    <div class="result-head">
      <div>
        <div class="eyebrow">SIMULATION REPORT</div>
        <h2>${esc(meta.config_name || "模拟报告")}</h2>
        <div class="meta-line">${metaBits}</div>
      </div>
    </div>
    <div id="staleBanner" class="banner banner-stale" hidden><span>配置已修改，当前显示的是上一次模拟的结果。</span><button class="btn btn-ghost" id="btnRerunStale">重新运行</button></div>
    ${warnings}
    <div class="headline-grid">${cards}</div>
    <div class="insight"><span class="ico">✦</span><div><b>怎么读：</b>P50 约一半情况够用，P90 约九成，P95 约九成五，<b>P99 是高置信档位</b>（约 99% 情况够用）。在预算上限 ${s.budget_relics} 遗物/人内，主目标成功率为 ${pct(s.main_success_rate)}。</div></div>
    ${completionSection(report)}
    ${chartSection(report)}
    ${stopSection(report)}
    <div id="quantileDetail" class="r-card quantile-detail" hidden></div>
  `;
  const results = $("#results");
  const empty = $("#emptyState");
  if (empty) empty.hidden = true;
  results.hidden = false;
  results.innerHTML = html;
  drawCurveChart(report);
  bindReportActions();
  bindQuantileCards(report);
  updateStaleState();
}
function bindQuantileCards(report) {
  $$(".headline-grid [data-quantile]").forEach((el) => {
    const open = () => showQuantileDetail(report, el.dataset.quantile);
    el.addEventListener("click", open);
    el.addEventListener("keydown", (e) => {
      if (e.key === "Enter" || e.key === " ") { e.preventDefault(); open(); }
    });
  });
}

function showQuantileDetail(report, q) {
  const box = $("#quantileDetail");
  if (!box || !q) return;
  const label = q.toUpperCase();
  const s = report.summary;
  const invById = {};
  ((report.inventory && report.inventory.items) || []).forEach((it) => { invById[it.item_id] = it; });
  const getQ = (obj) => (obj && obj[q] != null ? obj[q] : null);
  const totalRounds = getQ(s.rounds_stats);
  const totalRelics = getQ(report.relic_usage && report.relic_usage.total && report.relic_usage.total.per_trial);
  const mainSets = report.sets.filter((x) => x.is_main);
  const sideSets = report.sets.filter((x) => !x.is_main);
  const mainTotal = mainSets.reduce((acc, x) => acc + (getQ(x.final_sets) || 0), 0);
  const sideTotal = sideSets.reduce((acc, x) => acc + (getQ(x.final_sets) || 0), 0);
  const partTotal = Object.keys(invById).reduce((acc, id) => acc + (getQ(invById[id]) || 0), 0);
  const sidePartIds = new Set();
  sideSets.forEach((st) => (st.parts || []).forEach((p) => sidePartIds.add(p.item_id)));
  const sidePartTotal = Array.from(sidePartIds).reduce((acc, id) => acc + (getQ(invById[id]) || 0), 0);
  const mcq = getQ(report.completion.main.conditional);
  const totalCards = [
    ["主目标完成轮数", mcq, "轮"],
    ["总开箱轮数", totalRounds, "轮"],
    ["全队目标遗物消耗", totalRelics, "个"],
    ["主目标套装合计", mainTotal, "套"],
    ["副产物套装合计", sideTotal, "套"],
    ["副产物部件合计", sidePartTotal, "个"],
    ["部件库存合计", partTotal, "个"]
  ].map(([name, value, unit]) => `<div class="qdetail-stat"><span>${esc(name)}</span><b>${value == null ? "—" : fmtInt(value)}</b><span>${esc(unit)}</span></div>`).join("");
  const usageRows = (report.relic_usage.rows || []).filter((row) => (getQ(row.per_trial) || 0) > 0).map((row) => {
    const used = getQ(row.per_trial);
    const opens = getQ(row.opens);
    return `<tr><td><span class="cell-strong">${esc(row.relic_name)}</span></td><td>${esc(row.target_rarity_label || "—")}</td><td class="cell-muted">${esc((row.target_items || []).join(" / ") || "—")}</td><td class="cell-muted">${esc(row.mix_label || "—")}</td><td class="num">${opens == null ? "—" : fmtInt(opens)}</td><td class="num">${used == null ? "—" : fmtInt(used)}</td></tr>`;
  }).join("");
  const hasAnyPart = (st) => (st.parts || []).some((p) => {
    const iv = invById[p.item_id];
    return !!iv && (getQ(iv) || 0) > 0;
  });
  const sets = report.sets.filter((x) => x.is_main || (getQ(x.final_sets) || 0) > 0 || hasAnyPart(x)).sort((x, y) => (y.is_main ? 1 : 0) - (x.is_main ? 1 : 0) || (getQ(y.final_sets) || 0) - (getQ(x.final_sets) || 0));
  const setHtml = sets.map((st) => {
    const parts = (st.parts || []).map((p) => {
      const iv = invById[p.item_id];
      const cnt = iv ? getQ(iv) : null;
      return `<span class="chip">${esc(p.name)} ×${cnt == null ? "—" : fmtInt(cnt)}</span>`;
    }).join("");
    const kind = st.is_main ? `目标 ${st.target} 套` : (st.is_side_goal ? "指定副目标" : "副产物");
    const got = getQ(st.final_sets);
    return `<div class="qdetail-set"><div class="qdetail-set-title"><b>${esc(st.name)}</b><span>${esc(kind)} · ${label} 获得 ${got == null ? "—" : fmtInt(got)} 套</span></div><div class="chip-list">${parts || `<span class="cell-muted">无部件数据</span>`}</div></div>`;
  }).join("") || `<div class="qdetail-empty">该分位下没有套装获取记录。</div>`;
  box.innerHTML = `<div class="qdetail-head"><div><div class="eyebrow">QUANTILE DETAIL</div><h3>${label} 分位统计</h3></div><button class="btn btn-ghost" id="btnCloseQuantile">收起</button></div>
    <p class="block-note">以下数量均取该分布的 <b>${label}</b> 分位（与上方 ${label} 卡片对应）。</p>
    <div class="qdetail-total">${totalCards}</div>
    <div class="qdetail-sub">各遗物使用数量与开启方式（${label}）</div>
    ${usageRows ? `<div class="table-wrap qdetail-table-wrap"><table class="data"><thead><tr><th>遗物</th><th>目标稀有度</th><th>目标产出物</th><th>组队构成（开启方式）</th><th class="num">开箱轮数</th><th class="num">目标遗物数量</th></tr></thead><tbody>${usageRows}<tr class="total-row"><td><span class="cell-strong">合计（按总分布单独计算）</span></td><td>—</td><td>—</td><td>—</td><td class="num">${totalRounds == null ? "—" : fmtInt(totalRounds)}</td><td class="num">${totalRelics == null ? "—" : fmtInt(totalRelics)}</td></tr></tbody></table></div><p class="block-note"><b>注意：</b>各行开箱轮数 / 遗物数量的 ${label} 是该行各自分布的边际分位，<b>不能相加</b>；同一 trial 的各个数字也不一定都达到各自的 P99。合计行按总分布单独计算，所以 ${label}(合计) ≠ Σ ${label}(各行)。2 光辉 2 垃圾 / 2 完整 2 垃圾 的 2 个垃圾位不计入目标遗物消耗。</p>` : `<div class="qdetail-empty">该分位下没有遗物使用记录。</div>`}
    <div class="qdetail-sub">各套装与部件获取（${label}）</div>
    ${setHtml}`;
  box.hidden = false;
  const close = $("#btnCloseQuantile");
  if (close) close.addEventListener("click", () => { box.hidden = true; });
  box.scrollIntoView({ behavior: "smooth", block: "start" });
}
/* ---------- SVG budget curve ---------- */
function drawCurveChart(report) {
  const container = $("#curveChart");
  if (!container) return;
  const curve = report.budget_curve;
  const s = report.summary;
  const B = s.budget_rounds;
  const mainArr = curve.main_success_rate || [];
  const fullArr = curve.full_success_rate || [];
  const W = 900;
  const H = 300;
  const padL = 54;
  const padR = 22;
  const padT = 22;
  const padB = 42;
  const innerW = W - padL - padR;
  const innerH = H - padT - padB;
  const xOf = (b) => padL + (B <= 0 ? 0 : (b / B) * innerW);
  const yOf = (v) => padT + (1 - v) * innerH;
  const pathFor = (arr) => {
    if (!arr.length) return "";
    const step = Math.max(1, Math.ceil((arr.length - 1) / 360));
    let d = "";
    for (let i = 0; i < arr.length; i += step) {
      d += (i === 0 ? "M" : "L") + xOf(i).toFixed(1) + " " + yOf(arr[i]).toFixed(1) + " ";
    }
    const last = arr.length - 1;
    if (last % step !== 0) d += "L" + xOf(last).toFixed(1) + " " + yOf(arr[last]).toFixed(1);
    return d.trim();
  };
  const mainPath = pathFor(mainArr);
  const fullPath = pathFor(fullArr);
  const baseline = yOf(0);
  const areaPath = mainPath + " L" + xOf(B).toFixed(1) + " " + baseline.toFixed(1) + " L" + xOf(0).toFixed(1) + " " + baseline.toFixed(1) + " Z";
  let grid = "";
  const yTicks = [0, 0.25, 0.5, 0.75, 1];
  for (const v of yTicks) {
    const y = yOf(v);
    grid += `<line x1="${padL}" y1="${y.toFixed(1)}" x2="${W - padR}" y2="${y.toFixed(1)}" stroke="rgba(120,145,200,0.14)" stroke-width="1"/>`;
    grid += `<text x="${padL - 10}" y="${(y + 4).toFixed(1)}" text-anchor="end" font-size="11" fill="#7b8aa8" font-family="monospace">${Math.round(v * 100)}%</text>`;
  }
  let xticks = "";
  const seen = new Set();
  for (let i = 0; i <= 6; i++) {
    const b = Math.round((B * i) / 6);
    if (seen.has(b)) continue;
    seen.add(b);
    const x = xOf(b);
    xticks += `<line x1="${x.toFixed(1)}" y1="${padT}" x2="${x.toFixed(1)}" y2="${H - padB}" stroke="rgba(120,145,200,0.08)" stroke-width="1"/>`;
    xticks += `<text x="${x.toFixed(1)}" y="${H - padB + 18}" text-anchor="middle" font-size="11" fill="#7b8aa8" font-family="monospace">${b}</text>`;
  }
  const svg = `<svg id="budgetSvg" viewBox="0 0 ${W} ${H}" role="img" aria-label="预算成功率曲线">
    <defs>
      <linearGradient id="areaMain" x1="0" y1="0" x2="0" y2="1">
        <stop offset="0%" stop-color="#e8b75a" stop-opacity="0.24"/>
        <stop offset="100%" stop-color="#e8b75a" stop-opacity="0"/>
      </linearGradient>
    </defs>
    ${grid}
    ${xticks}
    <path d="${areaPath}" fill="url(#areaMain)" stroke="none"/>
    <path d="${mainPath}" fill="none" stroke="#e8b75a" stroke-width="2.4" stroke-linejoin="round" stroke-linecap="round"/>
    <path d="${fullPath}" fill="none" stroke="#63d7ff" stroke-width="2.2" stroke-linejoin="round" stroke-linecap="round"/>
    <text x="${W - padR}" y="${H - 6}" text-anchor="end" font-size="10.5" fill="#65738f" font-family="monospace">开箱轮数</text>
    <line id="hoverLine" x1="0" y1="${padT}" x2="0" y2="${baseline.toFixed(1)}" stroke="rgba(255,255,255,0.38)" stroke-width="1" stroke-dasharray="3 4" opacity="0"/>
    <circle id="hoverDotMain" r="4" fill="#e8b75a" stroke="#060912" stroke-width="2" opacity="0"/>
    <circle id="hoverDotFull" r="4" fill="#63d7ff" stroke="#060912" stroke-width="2" opacity="0"/>
    <rect id="chartOverlay" x="${padL}" y="${padT}" width="${innerW}" height="${innerH}" fill="transparent" style="cursor:crosshair"/>
  </svg>`;
  container.innerHTML = svg;
  const svgEl = container.querySelector("#budgetSvg");
  const tip = $("#chartTip");
  const wrap = $("#chartWrap");
  if (!svgEl || !tip || !wrap) return;
  const line = svgEl.querySelector("#hoverLine");
  const dotMain = svgEl.querySelector("#hoverDotMain");
  const dotFull = svgEl.querySelector("#hoverDotFull");
  const hide = () => {
    tip.style.display = "none";
    if (line) line.setAttribute("opacity", "0");
    if (dotMain) dotMain.setAttribute("opacity", "0");
    if (dotFull) dotFull.setAttribute("opacity", "0");
  };
  svgEl.addEventListener("pointermove", (ev) => {
    const rect = svgEl.getBoundingClientRect();
    if (!rect.width) return;
    const sx = ((ev.clientX - rect.left) / rect.width) * W;
    let b = Math.round(((sx - padL) / innerW) * B);
    if (!Number.isFinite(b)) b = 0;
    if (b < 0) b = 0;
    if (b > B) b = B;
    const x = xOf(b);
    const mv = mainArr[b] || 0;
    const fv = fullArr[b] || 0;
    if (line) { line.setAttribute("x1", x); line.setAttribute("x2", x); line.setAttribute("opacity", "1"); }
    if (dotMain) { dotMain.setAttribute("cx", x); dotMain.setAttribute("cy", yOf(mv)); dotMain.setAttribute("opacity", "1"); }
    if (dotFull) { dotFull.setAttribute("cx", x); dotFull.setAttribute("cy", yOf(fv)); dotFull.setAttribute("opacity", "1"); }
    tip.innerHTML = `<div>开箱 <b>${b}</b> 轮</div><div><span style="color:#e8b75a">●</span> 主目标 <b>${pct(mv)}</b></div><div><span style="color:#63d7ff">●</span> 主目标 + 补齐 <b>${pct(fv)}</b></div>`;
    tip.style.display = "block";
    const wrapRect = wrap.getBoundingClientRect();
    let left = ev.clientX - wrapRect.left + 16;
    if (left + 186 > wrapRect.width) left = ev.clientX - wrapRect.left - 186;
    let top = ev.clientY - wrapRect.top - 12;
    if (top < 0) top = 0;
    tip.style.left = Math.max(0, left) + "px";
    tip.style.top = top + "px";
  });
  svgEl.addEventListener("pointerleave", hide);
}

/* ---------- report actions ---------- */
function bindReportActions() {
  const rr = $("#btnRerunStale");
  if (rr) rr.addEventListener("click", () => runSimulation());
}

init();
