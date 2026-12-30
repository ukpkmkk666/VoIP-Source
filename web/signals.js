// 先按会话归组，再区分同一 Call-ID 内不同 CSeq 的响应。
function parseSignal(raw) {
  raw = raw.trim().split("--end msg--")[0].trim();
  const [head, ...body] = raw.split(/\r?\n\r?\n/);
  const id = head.match(/^(?:Call-ID|i):\s*(\S+)/im)?.[1] || "未识别";
  const method = head.match(/^CSeq:\s*\d+\s+(\S+)/im)?.[1] || "";
  const first = head.split(/\r?\n/)[0],
    code = first.match(/^SIP\/2.0 (\d+)/)?.[1];
  const name = code ? code + " " + method : first.split(" ")[0];
  let desc;
  if (
    method === "INVITE" &&
    (!code || code === "200") &&
    body.join("").includes("m=")
  ) {
    const streams = [];
    let addr = "",
      direction = "sendrecv",
      m;
    for (const line of body.join("\n").split(/\r?\n/)) {
      const [key, ...rest] = line.slice(2).trim().split(/\s+/);
      if (line.startsWith("m=")) {
        m = {
          type: key,
          port: rest[0],
          pts: rest.slice(2),
          map: {},
          addr,
          direction,
        };
        streams.push(m);
      }
      if (line.startsWith("c=")) {
        if (m) m.addr = rest[1];
        else addr = rest[1];
      }
      if (/^a=(sendrecv|recvonly|sendonly|inactive)$/.test(line)) {
        if (m) m.direction = key;
        else direction = key;
      }
      if (m && key.startsWith("rtpmap:")) m.map[key.slice(7)] = rest[0];
    }
    for (const s of streams)
      s.codecs = s.pts.map(
        (pt) =>
          pt +
          " " +
          (s.map[pt] || { 0: "PCMU", 8: "PCMA", 9: "G722" }[pt] || "未映射"),
      );
    desc = { label: code ? "200 OK 参数" : "INVITE 候选", streams };
  }
  return { id, name, raw, desc };
}
function appendSignal(vm, dir, raw, seq) {
  const l = parseSignal(raw);
  if (l.desc) l.desc.side = dir === "TX" ? "本机" : "对端";
  vm.logs.push({
    ...l,
    dir,
    group: l.id,
    id: seq,
    time: new Date().toTimeString().slice(0, 8),
  });
  if (l.desc) vm.lastMedia = l.id;
  if (vm.logs.length > 180) vm.logs.shift();
  Vue.nextTick(() => {
    const el = document.querySelector("#logs");
    if (vm.tab !== "SDP" && !vm.selected) el.scrollTop = el.scrollHeight;
  });
}
const signalState = () => ({
  tab: "时序图",
  selected: "",
  actual: [],
  actualId: "",
  lastMedia: "",
});
const signalViews = {
  groups() {
    return [...new Set(this.logs.map((x) => x.group).reverse())];
  },
  activeId() {
    return this.selected || this.groups[0];
  },
  items() {
    return this.logs.filter((x) => x.group === this.activeId);
  },
  descriptions() {
    return this.items.filter((x) => x.desc).map((x) => x.desc);
  },
};
// 复制共享内存后再绘图，WebView2 只读访问两块 RGBA 数据。
function paint(id, bytes) {
  document
    .getElementById(id)
    .getContext("2d")
    .putImageData(new ImageData(new Uint8ClampedArray(bytes), 320, 240), 0, 0);
}
if (typeof module !== "undefined") module.exports = { parseSignal };
