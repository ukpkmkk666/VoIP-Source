const { spawn } = require("child_process"),
  fs = require("fs"),
  assert = require("assert/strict");
function run(role, mode) {
  return new Promise((resolve, reject) => {
    const p = spawn("dist/Test.exe", [role, mode], { windowsHide: true });
    let text = "";
    p.on("error", reject);
    for (let s of [p.stdout, p.stderr]) s.on("data", (d) => (text += d));
    p.on("close", (code) => {
      text = text.replace(/\r/g, "");
      fs.writeFileSync("work/" + role + "-" + mode + ".log", text);
      if (code || /^error /m.test(text))
        reject(
          Error(role + " " + mode + " exit " + code + " " + text.slice(-200)),
        );
      else resolve(text);
    });
  });
}
(async () => {
  for (const m of process.argv[2]
    ? [process.argv[2]]
    : ["normal", "cancel", "reject"]) {
    const [b, a] = await Promise.all([run("b", m), run("a", m)]);
    assert.match(a, /sip TX INVITE /);
    assert.match(a, /180 Ringing/);
    if (m === "normal") {
      assert.match(a, /sip TX ACK /);
      assert.match(b, /sip RX BYE /);
      for (const side of [a, b]) {
        assert.match(side, /rtpmap:\d+ H264\/90000/);
        const last = side
          .match(/^stats .*/gm)
          .at(-1)
          .split(" ")
          .slice(1, 7)
          .map(Number);
        assert(last.length === 6 && last.every((n) => n > 0));
        console.log("audio tx/rx, video tx/rx, decoded, captured", last);
      }
    } else {
      assert(![a, b].some((s) => s.includes("state live")));
      if (m === "cancel") {
        assert.match(b, /sip RX CANCEL /);
        assert.match(b, /sip TX SIP\/2.0 200 OK/);
        assert.match(b, /487 Request Terminated/);
      } else assert.match(a, /486 Busy Here/);
    }
    console.log("PASS", m);
  }
})().catch((e) => {
  console.error(e);
  process.exitCode = 1;
});
