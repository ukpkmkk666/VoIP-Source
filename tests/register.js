// 本地协议测试替身，只绑定回环。使用随机测试凭据校验 PJSIP 的标准 Digest 交互。
const udp = require("node:dgram").createSocket("udp4");
const crypto = require("node:crypto");
const { spawn } = require("node:child_process");
const assert = require("node:assert/strict");
const secret = crypto.randomBytes(16).toString("hex"),
  nonce = crypto.randomBytes(12).toString("hex");
const md5 = (s) => crypto.createHash("md5").update(s).digest("hex");
const codes = [];
udp.on("message", (buf, r) => {
  const msg = buf.toString();
  if (!msg.startsWith("REGISTER ")) return;
  const get = (k) =>
    msg.match(new RegExp("^" + k + ":\\s*(.*)$", "mi"))?.[1] || "";
  const auth = Object.fromEntries(
    [...get("Authorization").matchAll(/(\w+)="([^"]*)"/g)].map((m) => [
      m[1],
      m[2],
    ]),
  );
  const a1 = md5("3001:lab:" + secret),
    a2 = md5("REGISTER:" + auth.uri);
  let code = !auth.response
    ? 401
    : auth.nonce === nonce &&
        auth.username === "3001" &&
        auth.response === md5([a1, nonce, a2].join(":"))
      ? 200
      : 403;
  codes.push(code);
  let lines = [
    "SIP/2.0 " +
      code +
      " " +
      { 401: "Unauthorized", 200: "OK", 403: "Forbidden" }[code],
    "Via: " + get("Via"),
    "From: " + get("From"),
    "To: " + get("To") + ";tag=lab",
    "Call-ID: " + get("Call-ID"),
    "CSeq: " + get("CSeq"),
  ];
  if (code === 401)
    lines.push(
      'WWW-Authenticate: Digest realm="lab", nonce="' +
        nonce +
        '", algorithm=MD5',
    );
  if (code === 200)
    lines.push(
      "Contact: " +
        get("Contact").split(";expires=")[0] +
        ";expires=" +
        (get("Expires") === "0" ? "0" : "300"),
    );
  udp.send(
    lines.concat("Content-Length: 0", "", "").join("\r\n"),
    r.port,
    r.address,
  );
});
udp.bind(25060, "127.0.0.1", () => {
  const mode = process.argv[2] || "register";
  const p = spawn("dist/Test.exe", ["a", mode], {
    env: {
      ...process.env,
      LAB_TEST_SECRET: mode === "wrong" ? "invalid" : secret,
    },
    stdio: "inherit",
    windowsHide: true,
  });
  p.on("exit", (c) => {
    udp.close();
    console.log(mode, codes);
    assert.equal(c, 0);
    assert(codes.includes(401) && codes.includes(mode === "wrong" ? 403 : 200));
  });
});
