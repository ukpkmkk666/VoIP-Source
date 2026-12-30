// 在保留原测试证据的开发目录运行。旧测试日志在进程退出前停止写入，尾部应判“仅抓包”。
const fs = require("fs"),
  assert = require("node:assert/strict");
const Audit = require("../web/audit.js"),
  { parseSignal } = require("../web/signals.js");
const proxy = fs.readFileSync("captures/proxy-20261223-110014.pcapng");
let checked = 0,
  descs = 0,
  gaps = 0;
for (const [side, addr] of [
  ["a", "Hxp@127.0.0.1:25172"],
  ["b", "Zjy@127.0.0.1:25174"],
]) {
  for (const name of ["normal", "cancel", "reject"]) {
    const log = fs
      .readFileSync("work/" + side + "-" + name + ".log", "utf8")
      .replace(/\r/g, "");
    const messages = Array.from(
      log.matchAll(/^sip (TX|RX) ([\s\S]*?)^--end msg--/gm),
      ([, dir, s], i) => {
        const p = parseSignal(s);
        if (p.desc) p.desc.side = dir === "TX" ? "本机" : "对端";
        return Audit.event({ ...p, id: i + 1, group: p.id, dir });
      },
    );
    const callId = messages.find((m) => m.name === "INVITE").callId;
    const media =
      name === "normal"
        ? [
            {
              callId,
              actual: log
                .match(/^stats .+/m)[0]
                .split(" ")
                .slice(7, 9),
            },
          ]
        : [];
    const record = {
      format: Audit.version,
      uri: "sip:" + addr,
      messages,
      media,
    };
    assert(!/response="|nonce="/i.test(JSON.stringify(record)));
    const out = Audit.compare(record, proxy, "proxy");
    checked += out.ok;
    descs += out.sdp;
    gaps += out.onlyWire;
    console.log(
      side,
      name,
      out.verdict,
      out.ok,
      out.sdp,
      out.onlyWire,
      out.streams.map((s) => s.status),
    );
    assert.equal(out.bad, 0);
    assert.equal(out.onlyApp, 0);
    assert.equal(out.ok, messages.length);
    if (name === "normal") {
      assert.equal(out.streams.length, 2);
      assert(out.streams.every((s) => s.status === "一致" && s.count > 0));
      const offer = messages.find((m) => m.name === "INVITE");
      offer.sdp.streams[0].port = "11111";
      assert.equal(Audit.compare(record, proxy, "x").bad, 1);
      offer.raw += "\nchanged";
      messages.reverse();
      assert(Audit.compare(record, proxy, "x").bad > 1);
    }
  }
}
assert.deepEqual([checked, descs, gaps], [63, 11, 32]);
assert.throws(() =>
  Audit.compare(
    {
      format: Audit.version,
      uri: "sip:a@1.1.1.1:1",
      messages: [{ dir: "RX", raw: "x", name: "x", callId: "1", cseq: "c" }],
      media: [],
    },
    new Uint8Array([1, 2, 3]),
    "bad",
  ),
);
console.log("PASS: SIP, SDP, RTP, order, redaction, malformed input");
