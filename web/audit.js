// 离线核验核心。前端记录来自运行中的 Vue，抓包侧独立解读 pcapng、UDP 和 SIP。
// 仅取授权实验端点的 SIP 和 RTP 头信息，媒体字节不进入 JSON 或报告。
const Audit = (() => {
  const version = "voip-record/1";
  const limit = 2000;
  function requireOk(v, msg) {
    if (!v) throw Error(msg);
  }
  function clean(raw) {
    return raw
      .replace(/\r\n?/g, "\n")
      .trim()
      .replace(
        /^((?:(?:Proxy-)?(?:Authorization|Authenticate)|WWW-Authenticate|(?:Proxy-)?Authentication-Info)\s*:)[^\n]*(?:\n[ \t][^\n]*)*/gim,
        "$1 [已隐藏]",
      )
      .replace(/^a=(ice-pwd|crypto|key-mgmt):.*$/gim, "a=$1:[已隐藏]");
  }
  function header(s, field) {
    return (
      s
        .match(new RegExp("^(?:" + field + ")\\s*:[ \\t]*([^\\n]+)", "im"))?.[1]
        .trim() || ""
    );
  }
  function event(l) {
    const raw = clean(l.raw);
    return {
      id: l.id,
      time: new Date().toISOString(),
      dir: l.dir,
      callId: l.group,
      cseq: header(raw, "CSeq"),
      name: l.name,
      raw,
      sdp: l.desc || null,
    };
  }
  function endpoint(uri) {
    const m = /^sip:([^@]+)@(\d+\.\d+\.\d+\.\d+):(\d+)$/i.exec(uri);
    requireOk(m, "未识别本机 SIP 地址，请等待初始化。");
    return { role: m[1], ip: m[2], port: +m[3] };
  }
  // 相同的 Call-ID 可能在代理两跳同时出现。必须先锁定本机 IP 与端口。
  function packets(buffer, local) {
    const b = new Uint8Array(buffer),
      v = new DataView(b.buffer, b.byteOffset, b.byteLength);
    const u16 = (p, le = false) => v.getUint16(p, le),
      u32 = (p, le = false) => v.getUint32(p, le);
    const ip = (p) => b.subarray(p, p + 4).join(".");
    const sip = [],
      rtp = [],
      frags = new Map(),
      decoder = new TextDecoder();
    let frames = 0,
      skipped = 0,
      le,
      links = [],
      seen = 0,
      bytes = 0;
    function udp(d, src, dst) {
      if (d.length < 8) return;
      const word = (p) => d[p] * 256 + d[p + 1],
        sp = word(0),
        dp = word(2),
        n = word(4);
      if (n < 8 || n > d.length) {
        skipped++;
        return;
      }
      const send = src === local.ip && sp === local.port,
        recv = dst === local.ip && dp === local.port;
      if (send || recv) {
        const text = decoder.decode(d.subarray(8, n));
        if (!/^(?:[A-Z]+ \S+ SIP\/2\.0|SIP\/2\.0 \d{3}\b)/.test(text)) return;
        const raw = clean(text),
          head = raw.split("\n\n")[0],
          callId = header(head, "Call-ID|i"),
          cseq = header(head, "CSeq");
        if (!callId || !cseq) {
          skipped++;
          return;
        }
        const code = head.match(/^SIP\/2\.0 (\d+)/)?.[1],
          name = code ? code + " " + cseq.split(/\s+/)[1] : head.split(" ")[0];
        bytes += n;
        requireOk(
          bytes < 24 * 1024 * 1024 && sip.length < 12000,
          "信令量过大，请裁剪到本次实验。",
        );
        sip.push({
          no: frames,
          dir: send ? "TX" : "RX",
          callId,
          cseq,
          name,
          raw,
          summary: decodeSDP(raw),
        });
      } else if (n >= 20 && d[8] >> 6 === 2 && !(d[9] >= 192 && d[9] <= 223)) {
        requireOk(rtp.length < 600000, "媒体包过多，请分段核验。");
        rtp.push({ no: frames, src, dst, sp, dp, pt: d[9] & 127 });
      }
    }
    function packet(kind, start, len) {
      const end = start + len;
      let p = start;
      if (kind === 1) {
        if (len < 14) {
          skipped++;
          return;
        }
        p += 14;
        while (p + 4 <= end && [0x8100, 0x88a8].includes(u16(p - 2))) p += 4;
        if (u16(p - 2) !== 0x0800) return;
      } else if (kind === 0 || kind === 108) p += 4;
      else if (kind === 113) p += 16;
      else if (kind === 276) p += 20;
      else if (kind !== 101 && kind !== 228) {
        skipped++;
        return;
      }
      if (p + 20 > end || b[p] >> 4 !== 4 || b[p + 9] !== 17) return;
      const src = ip(p + 12),
        dst = ip(p + 16);
      if (src !== local.ip && dst !== local.ip) return;
      seen++;
      const head = (b[p] & 15) * 4,
        last = p + u16(p + 2);
      if (head < 20 || last > end || last <= p + head) {
        skipped++;
        return;
      }
      const d = b.subarray(p + head, last),
        flags = u16(p + 6);
      if (!(flags & 0x3fff)) return udp(d, src, dst);
      // IPv4 分片按源、目的与标识组合。帧号取完成重组的最后一包。
      const key = src + "/" + dst + "/" + u16(p + 4),
        off = (flags & 8191) * 8;
      let parts = frags.get(key) || { chunks: new Map(), size: 0 };
      if (
        frags.size > 256 ||
        off + d.length > 65535 ||
        parts.chunks.size > 128
      ) {
        skipped++;
        return;
      }
      parts.chunks.set(off, d);
      if (!(flags & 8192)) parts.size = off + d.length;
      frags.set(key, parts);
      if (!parts.size) return;
      let at = 0;
      while (parts.chunks.has(at)) at += parts.chunks.get(at).length;
      if (at !== parts.size) return;
      const full = new Uint8Array(at);
      for (let [k, x] of parts.chunks) if (k + x.length <= at) full.set(x, k);
      frags.delete(key);
      udp(full, src, dst);
    }
    // pcapng 可有多个节和接口。按每节的字节序检查长度与尾部长度副本。
    for (let pos = 0; pos < b.length; ) {
      const fail =
        "抓包格式错误或文件未写完，请在 Wireshark 停止抓包并另存为未压缩的 pcapng。";
      requireOk(pos + 12 <= b.length, fail);
      if (u32(pos) === 0x0a0d0d0a) {
        le = u32(pos + 8) === 0x4d3c2b1a;
        requireOk(u32(pos + 8, le) === 0x1a2b3c4d, fail);
        links = [];
        skipped += frags.size;
        frags.clear();
      }
      requireOk(le !== undefined, fail);
      const type = u32(pos, le),
        size = u32(pos + 4, le);
      requireOk(
        size >= 12 &&
          size % 4 === 0 &&
          pos + size <= b.length &&
          u32(pos + size - 4, le) === size,
        fail,
      );
      if (type === 1) {
        requireOk(size >= 20, fail);
        links.push(u16(pos + 8, le));
      }
      if (type === 6 || type === 2 || type === 3) {
        const simple = type === 3;
        requireOk(size >= (simple ? 16 : 32), fail);
        const ix = simple
          ? 0
          : type === 2
            ? u16(pos + 8, le)
            : u32(pos + 8, le);
        const cap = simple
          ? Math.min(size - 16, u32(pos + 8, le))
          : u32(pos + 20, le);
        requireOk(ix < links.length && cap <= size - (simple ? 16 : 32), fail);
        frames++;
        packet(links[ix], pos + (simple ? 12 : 28), cap);
      }
      pos += size;
    }
    requireOk(frames, "文件中未找到 pcapng 数据包。");
    return { sip, rtp, frames, seen, skipped: skipped + frags.size };
  }
  // 抓包侧按媒体段分别提取连接地址、方向、PT 和编码，避免两个 m= 段共用 PT 表。
  function decodeSDP(raw) {
    const body = raw.split("\n\n").slice(1).join("\n\n");
    if (!/^m=/m.test(body)) return null;
    const [session, ...sections] = body.split(/^m=/m);
    const address = (s) => s.match(/^c=IN\s+IP[46]\s+(\S+)/m)?.[1];
    const dir = (s) =>
      s.match(/^a=(sendrecv|recvonly|sendonly|inactive)$/m)?.[1];
    return sections.map((s) => {
      const [type, port, protocol, ...pts] = s
        .split("\n")[0]
        .trim()
        .split(/\s+/);
      const map = new Map(
        Array.from(s.matchAll(/^a=rtpmap:(\d+)\s+(\S+)/gm), (m) => [
          m[1],
          m[2],
        ]),
      );
      return {
        type,
        port,
        addr: address(s) || address(session) || "",
        direction: dir(s) || dir(session) || "sendrecv",
        codecs: pts.map(
          (pt) =>
            pt +
            " " +
            (map.get(pt) ||
              { 0: "PCMU", 8: "PCMA", 9: "G722" }[pt] ||
              "未映射"),
        ),
      };
    });
  }
  function fmt(s) {
    return s
      .map((x) =>
        [x.type, x.addr + ":" + x.port, x.direction, x.codecs.join(" · ")].join(
          " ",
        ),
      )
      .join("\n");
  }
  function validate(r) {
    requireOk(
      r?.format === version &&
        Array.isArray(r.messages) &&
        r.messages.length &&
        r.messages.length <= limit &&
        Array.isArray(r.media),
      "请选择本版客户端导出的非空 JSON。",
    );
    endpoint(r.uri);
    for (const m of r.messages)
      requireOk(
        m &&
          ["TX", "RX"].includes(m.dir) &&
          ["name", "cseq", "callId", "raw"].every(
            (k) => typeof m[k] === "string" && m[k],
          ),
        "JSON 缺少报文字段。",
      );
    return r;
  }

  function compare(record, buffer, file) {
    const r = validate(record),
      local = endpoint(r.uri),
      cap = packets(buffer, local);
    const groups = new Map(),
      rows = [],
      notes = [],
      streams = [];
    for (const m of r.messages) {
      if (!groups.has(m.callId)) groups.set(m.callId, { app: [], wire: [] });
      groups.get(m.callId).app.push(m);
    }
    let ignored = 0;
    for (const p of cap.sip) {
      // 全部会话还要检查客户端是否漏掉了整个 Call-ID。
      if (r.scope === "全部会话" && !groups.has(p.callId))
        groups.set(p.callId, { app: [], wire: [] });
      if (groups.has(p.callId)) groups.get(p.callId).wire.push(p);
      else ignored++;
    }
    let ok = 0,
      bad = 0,
      onlyApp = 0,
      onlyWire = 0,
      sdp = 0,
      checked = 0,
      partial = !!r.dropped;
    if (r.dropped) notes.push("前端历史已淘汰 " + r.dropped + " 条较早消息。");
    if (cap.skipped) {
      partial = true;
      notes.push("存在无法读取的帧或未完成的分片组：" + cap.skipped + "。");
    }
    if (!cap.seen)
      notes.push("没找到该本机 IPv4 的 UDP 包。请核对网卡和电脑。");
    if (ignored)
      notes.push(
        "另外 " +
          ignored +
          " 条本机 SIP 属于导出范围外的 Call-ID，未纳入判定。",
      );
    if (!cap.sip.length)
      notes.push("无本机 SIP，请检查端口、回环接口及捕获起止时间。");
    for (const [id, { app, wire }] of groups) {
      const pool = new Map();
      const key = (x) => [x.dir, x.cseq, x.name].join("|");
      for (const p of wire) {
        const k = key(p);
        if (!pool.has(k)) pool.set(k, []);
        pool.get(k).push(p);
      }
      let last = 0;
      for (const m of app) {
        const list = pool.get(key(m)),
          p = list?.shift();
        const row = {
          id,
          line: m.id,
          dir: m.dir,
          name: m.name,
          cseq: m.cseq,
          no: p?.no || "—",
          status: "一致",
          info: "",
        };
        rows.push(row);
        if (!p) {
          onlyApp++;
          row.status = "仅记录";
          row.info = "抓包缺失或方向、CSeq、状态不同";
          continue;
        }
        p.used = true;
        checked++;
        const issues = [];
        if (p.no < last) issues.push("同会话消息顺序不同");
        last = Math.max(p.no, last);
        const a = clean(m.raw).split("\n"),
          b = p.raw.split("\n");
        if (a.join("\n") !== p.raw) {
          const i = Array.from(
            { length: Math.max(a.length, b.length) },
            (_, j) => j,
          ).find((j) => a[j] !== b[j]);
          issues.push("脱敏报文第 " + (i + 1) + " 行不同");
        }
        if (m.sdp || p.summary) {
          const actual = p.summary ? fmt(p.summary) : "无";
          const shown = m.sdp ? fmt(m.sdp.streams) : "无";
          if (
            actual !== shown ||
            m.sdp?.side !== (p.dir === "TX" ? "本机" : "对端") ||
            m.sdp?.label !==
              (p.name === "INVITE" ? "INVITE 候选" : "200 OK 参数")
          ) {
            issues.push("SDP 不同");
            row.info = "页面：" + shown + "\n抓包：" + actual;
          } else {
            sdp++;
            row.info = actual;
          }
        }
        if (issues.length) {
          bad++;
          row.status = "差异";
          row.info = issues.join("、") + "\n" + row.info;
        } else ok++;
      }
      for (const p of wire)
        if (!p.used) {
          onlyWire++;
          rows.push({
            id,
            line: "—",
            no: p.no,
            name: p.name,
            cseq: p.cseq,
            dir: p.dir,
            status: "仅抓包",
            info: "检查导出范围、重传或日志是否完整",
          });
        }
      if (!app.length) continue;
      const lastInvite = wire.filter((p) => p.name === "INVITE").at(-1);
      if (
        lastInvite &&
        (!wire.some(
          (p) =>
            p.cseq === lastInvite.cseq && /^[2-6]\d\d INVITE$/.test(p.name),
        ) ||
          !wire.some(
            (p) =>
              p.name === "ACK" &&
              p.cseq.split(" ")[0] === lastInvite.cseq.split(" ")[0],
          ))
      ) {
        partial = true;
        notes.push(id + " 未见最后一次 INVITE 的最终应答或相应 ACK。");
      }
      const answer = wire.find((p) => p.name === "200 INVITE" && p.summary);
      const offer =
        answer &&
        wire.find(
          (p) =>
            p.name === "INVITE" &&
            p.summary &&
            p.cseq === answer.cseq &&
            p.dir !== answer.dir &&
            p.no < answer.no,
        );
      if (
        !wire.some((p) => p.name === "INVITE") &&
        app.some((m) => !m.cseq.endsWith(" REGISTER"))
      ) {
        partial = true;
        notes.push(id + " 缺少起始 INVITE，无法核验完整呼叫。");
      }
      if (!answer || !offer) {
        if (app.some((m) => m.name === "200 INVITE")) {
          partial = true;
          notes.push(id + " 接通的 SDP 配对不足，跳过 RTP。");
        }
        continue;
      }
      const end = wire.find((p) => p.name === "BYE" && p.no > answer.no);
      if (
        !end ||
        !wire.some((p) => p.name === "200 BYE" && p.cseq === end.cseq)
      ) {
        partial = true;
        notes.push(id + " 未见完整 BYE 及应答。");
      }
      if (
        wire
          .filter((p) => p.name === "200 INVITE")
          .some((p) => p.cseq !== answer.cseq)
      ) {
        notes.push(id + " 存在重新协商，本版跳过多轮 RTP 归属。");
        partial = true;
        continue;
      }
      const snapshot = r.media.find((x) => x.callId === id);
      const mine = offer.dir === "TX" ? offer : answer,
        peer = mine === offer ? answer : offer;
      for (const [i, kind] of ["audio", "video"].entries()) {
        const l = mine.summary.find((x) => x.type === kind),
          d = peer.summary.find((x) => x.type === kind);
        if (
          !l ||
          !d ||
          !+l.port ||
          !+d.port ||
          ["inactive", "recvonly"].includes(l.direction) ||
          ["inactive", "sendonly"].includes(d.direction)
        )
          continue;
        const tx = cap.rtp.filter(
          (x) =>
            x.no > offer.no &&
            (!end || x.no < end.no) &&
            x.src === local.ip &&
            x.dst === d.addr &&
            x.sp === +l.port &&
            x.dp === +d.port,
        );
        const pts = [...new Set(tx.map((x) => x.pt))];
        const codec = snapshot?.actual?.[i] || "—";
        let status = "一致";
        const pair = /^(.+)\/(\d+)$/.exec(codec);
        if (!pair || !tx.length) {
          status = "证据不足";
          partial = true;
        } else {
          const selected = answer.summary.find((x) => x.type === kind);
          const map = selected.codecs.find((c) => c.startsWith(pair[2] + " "));
          if (
            !pts.includes(+pair[2]) ||
            map?.split(" ")[1]?.split("/")[0]?.toLowerCase() !==
              pair[1].toLowerCase() ||
            pts.some(
              (pt) => !selected.codecs.some((c) => c.startsWith(pt + " ")),
            )
          ) {
            status = "差异";
            bad++;
          }
        }
        streams.push({
          id,
          kind,
          codec,
          status,
          count: tx.length,
          pt: pts.join(", ") || "—",
          path: l.port + " → " + d.addr + ":" + d.port,
          first: tx[0]?.no || "—",
        });
      }
    }
    if (!sdp)
      notes.push(
        "没有已核对一致的 SDP。注册、拒接或片段抓包可能不含完整媒体协商。",
      );
    const verdict = !checked
      ? "无法配对"
      : bad
        ? "发现差异"
        : onlyApp || onlyWire || partial
          ? "证据不全"
          : "所选记录一致";
    return {
      verdict,
      ok,
      bad,
      onlyApp,
      onlyWire,
      checked,
      sdp,
      rows,
      streams,
      notes,
      frames: cap.frames,
      file,
      uri: r.uri,
      created: new Date().toLocaleString(),
      exported: r.exported,
      scope: r.scope,
    };
  }
  // 报告不嵌入原始报文。所有来自抓包、文件名和 JSON 的文本必须转义。
  function html(out) {
    const esc = (s) =>
      String(s ?? "")
        .replaceAll("&", "&amp;")
        .replaceAll("<", "&lt;")
        .replaceAll(">", "&gt;")
        .replaceAll('"', "&quot;");
    const table = (heads, rows) =>
      "<table><thead><tr>" +
      heads.map((x) => "<th>" + esc(x) + "</th>").join("") +
      "</tr></thead><tbody>" +
      rows
        .map(
          (a) =>
            "<tr>" + a.map((x) => "<td>" + esc(x) + "</td>").join("") + "</tr>",
        )
        .join("") +
      "</tbody></table>";
    let page =
      "<title>计算机网络实践大作业 · 通信一致性报告</title><style>body{max-width:1080px;margin:4% auto;padding:0 20px;font:15px/1.65 Microsoft YaHei,sans-serif;color:#193447}h1,h2{color:#006f63}table{width:100%;border-collapse:collapse;font-size:13px}td,th{padding:7px;text-align:left;border-bottom:1px solid #ccdbe0;white-space:pre-line;overflow-wrap:anywhere}th{background:#eaf3f2}p,h3{overflow-wrap:anywhere}tr{break-inside:avoid}h3{break-after:avoid}strong{color:#a84918}</style><h1>计算机网络实践大作业 · 通信一致性报告</h1>";
    page +=
      "<p>" +
      [
        out.uri,
        out.file,
        out.frames + " 帧",
        out.scope,
        "导出 " + out.exported,
        "核验 " + out.created,
      ]
        .map(esc)
        .join("　") +
      "</p><h2>" +
      esc(out.verdict) +
      "</h2>";
    page += table(
      [
        "已配对 SIP",
        "一致 SIP",
        "一致 SDP",
        "差异项（含媒体）",
        "仅记录",
        "仅抓包",
      ],
      [[out.checked, out.ok, out.sdp, out.bad, out.onlyApp, out.onlyWire]],
    );
    for (const note of out.notes)
      page += "<p><strong>" + esc(note) + "</strong></p>";
    page +=
      "<h2>按 Call-ID 核对</h2><p>TX 为本机发出，RX 为本机收到。按方向、CSeq 和方法或响应码逐次配对。允许换行差异，认证字段值不参与核验。帧号对应 Wireshark No. 列。</p>";
    const calls = new Map();
    for (let x of out.rows) {
      if (!calls.has(x.id)) calls.set(x.id, []);
      calls
        .get(x.id)
        .push([x.line, x.no, x.dir, x.name, x.cseq, x.status, x.info]);
    }
    for (const [id, lines] of calls) {
      page +=
        "<h3>" +
        esc(id) +
        "</h3>" +
        table(
          ["记录", "帧号", "方向", "标签", "CSeq", "判定", "SDP 或差异原因"],
          lines,
        );
      const streams = out.streams.filter((x) => x.id === id);
      if (streams.length)
        page += table(
          [
            "本机发送",
            "栈编码 / PT",
            "端口与目标",
            "抓包 PT",
            "包数",
            "首帧号",
            "判定",
          ],
          streams.map((s) => [
            s.kind,
            s.codec,
            s.path,
            s.pt,
            s.count,
            s.first,
            s.status,
          ]),
        );
    }
    return (
      page +
      "<p>核验本机 IPv4 UDP，按所选会话范围比对。发送媒体按 SDP 端点、通话窗口和 PT 筛选。未比对绝对时间、逐帧音画、页面渲染或认证是否安全。仅记录或仅抓包也可能是截取范围不同，不能直接判为丢包。</p>"
    );
  }
  return { version, limit, event, validate, compare, html };
})();
if (typeof module !== "undefined") module.exports = Audit;
if (
  typeof WorkerGlobalScope !== "undefined" &&
  self instanceof WorkerGlobalScope
) {
  self.onmessage = ({ data }) => {
    try {
      const out = Audit.compare(...data);
      self.postMessage({ out, html: Audit.html(out) });
    } catch (e) {
      self.postMessage({ error: e.message });
    }
  };
}
