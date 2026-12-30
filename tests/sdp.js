// 检查真实回环日志里的 offer 和 answer，避免只测手写示例。
const fs = require("fs"),
  assert = require("node:assert/strict");
const { parseSignal } = require("../web/signals.js");
const messages = fs
  .readFileSync("work/a-normal.log", "utf8")
  .replace(/\r/g, "")
  .split(/^sip (?:TX|RX) /m)
  .slice(1)
  .map(parseSignal);
const offer = messages.find((m) => m.name === "INVITE" && m.desc);
const answer = messages.find((m) => m.name === "200 INVITE");
assert.equal(offer.id, answer.id);
for (const m of [offer, answer]) {
  const audio = m.desc.streams.find((s) => s.type === "audio");
  const video = m.desc.streams.find((s) => s.type === "video");
  assert(audio.port > 0 && video.port > 0 && video.addr);
  assert(video.codecs.some((c) => c.includes("H264/90000")));
}
console.log("PASS SDP", offer.id);
