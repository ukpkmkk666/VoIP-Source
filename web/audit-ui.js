// 导出历史独立于右侧的 180 条可视窗口。滚动淘汰时在报告中提示。
window.commAudit = (() => {
  const el = (id) => document.getElementById("audit" + id);
  const dialog = el("Dialog"),
    scope = el("Scope"),
    source = el("Source"),
    result = el("Result");
  const history = [],
    media = new Map();
  let dropped = 0,
    summary = "",
    busy = false;
  function show(text, error = false) {
    result.textContent = text;
    if (dialog.open)
      requestAnimationFrame(() => result.scrollIntoView({ block: "nearest" }));
    result.classList.toggle("problem", error);
  }
  function remember(l) {
    const row = JSON.parse(JSON.stringify(Audit.event(l)));
    history.push(row);
    if (history.length > Audit.limit) {
      const old = history.shift();
      dropped++;
      if (!history.some((x) => x.callId === old.callId))
        media.delete(old.callId);
    }
    if (dialog.open) refresh();
  }
  function tick(id, actual, counts) {
    if (id && history.some((x) => x.callId === id))
      media.set(id, {
        callId: id,
        actual: [...actual],
        counts: counts.slice(0, 4),
        time: new Date().toISOString(),
      });
  }
  function clear() {
    history.length = 0;
    media.clear();
    dropped = 0;
    summary = "";
    vm.logs = [];
    vm.selected = vm.actualId = vm.lastMedia = "";
    vm.actual = [];
    show("记录已清空，已保存的文件不受影响。");
  }
  function refresh() {
    const prev = scope.value;
    const ids = [...new Set(history.map((m) => m.callId))].reverse();
    scope.replaceChildren(
      new Option("全部会话（含注册）", ""),
      ...ids.map((id) => new Option(id, id)),
    );
    if (ids.includes(prev)) scope.value = prev;
    el("Count").textContent =
      history.length +
      " 条信令 · " +
      ids.length +
      " 个 Call-ID" +
      (dropped ? " · 已淘汰 " + dropped + " 条" : "");
    el("Export").disabled = !history.length || busy || source.value === "file";
  }
  function snapshot() {
    const id = scope.value;
    const messages = history.filter((x) => !id || x.callId === id);
    if (!messages.length)
      throw Error("没有通信记录，请先呼叫，或选择导入 JSON。");
    return Audit.validate({
      format: Audit.version,
      uri: vm.uri,
      exported: new Date().toISOString(),
      scope: id || "全部会话",
      dropped,
      messages,
      media: [...media.values()].filter((x) => !id || x.callId === id),
    });
  }
  function lock(value) {
    busy = value;
    for (let k of ["Run", "Scope", "Capture", "Source", "Import"])
      el(k).disabled = value;
    refresh();
  }
  function save(kind, data) {
    if (data.length > 24 * 1024 * 1024)
      throw Error("内容过大，请选择单个 Call-ID。");
    send("records " + kind + " " + data);
  }
  function response(kind, body) {
    if (kind === "saved" || kind === "savefail") {
      lock(false);
      show(
        summary + (kind === "saved" ? "已保存至 通信记录\\" + body : body),
        kind === "savefail",
      );
    }
  }
  // 大文件放在工作线程。WebView2 不提供 Worker 时在本地页面按同样规则读取。
  async function run(input) {
    if (typeof Worker === "undefined") return fallback(input);
    return new Promise((resolve, reject) => {
      let worker;
      try {
        worker = new Worker("audit.js");
      } catch {
        return resolve(fallback(input));
      }
      worker.onmessage = (e) => {
        worker.terminate();
        resolve(e.data);
      };
      worker.onerror = (e) => {
        worker.terminate();
        reject(Error("无法启动本地核验线程，请检查 web/audit.js 是否完整。"));
      };
      worker.postMessage(input, [input[1]]);
    });
  }
  function fallback(input) {
    const out = Audit.compare(...input);
    return { out, html: Audit.html(out) };
  }
  el("Launch").onclick = () => {
    refresh();
    dialog.showModal();
  };
  el("Close").onclick = () => dialog.close();
  el("Open").onclick = () => send("records open");
  el("Reset").onclick = clear;
  source.onchange = () => {
    el("ImportRow").hidden = source.value !== "file";
    refresh();
  };
  el("Export").onclick = () => {
    try {
      summary = "";
      lock(true);
      const data = snapshot();
      show("正在导出…");
      save("json", JSON.stringify(data, null, 2));
    } catch (e) {
      lock(false);
      show(e.message, true);
    }
  };
  el("Run").onclick = async () => {
    try {
      lock(true);
      summary = "";
      const cap = el("Capture").files[0],
        json = el("Import").files[0];
      if (!cap || !cap.size || cap.size > 256 * 1024 * 1024)
        throw Error("请选择非空且不超过 256 MiB 的 .pcapng 文件。");
      let record;
      if (source.value === "file") {
        if (!json || json.size > 32 * 1024 * 1024)
          throw Error("请选择已导出的 JSON，最大 32 MiB。");
        try {
          record = JSON.parse((await json.text()).replace(/^\uFEFF/, ""));
        } catch {
          throw Error("无法读取 JSON，请选原始通信记录文件。");
        }
      } else record = snapshot();
      show("正在读取抓包并逐条比对…");
      const { out, html, error } = await run([
        record,
        await cap.arrayBuffer(),
        cap.name,
      ]);
      if (error) throw Error(error);
      summary =
        out.verdict +
        "　SIP 一致 " +
        out.ok +
        " · SDP 一致 " +
        out.sdp +
        " · 差异项 " +
        out.bad +
        " · 仅记录 " +
        out.onlyApp +
        " · 仅抓包 " +
        out.onlyWire +
        "\n";
      save("report", html);
    } catch (e) {
      lock(false);
      show(e.message, true);
    }
  };
  return { remember, tick, response, snapshot };
})();
