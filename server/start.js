// 不向命令解释器拼接输入，两个地址都必须通过 IPv4 检查。
const { spawn, execFileSync } = require("node:child_process");
const { isIPv4 } = require("node:net");
const readline = require("node:readline/promises");
process.chdir(__dirname);
process.env.WSL_UTF8 = "1";
const base = ["-d", "VoIP-Lab", "-u", "root", "--"];
function run(...args) {
  execFileSync("wsl.exe", [...base, ...args], { stdio: "inherit" });
}
async function main() {
  let host = "127.0.0.1",
    peer = host;
  if (process.argv[2] === "lan") {
    const rl = readline.createInterface({
      input: process.stdin,
      output: process.stdout,
    });
    host = (await rl.question("本机局域网 IPv4 > ")).trim();
    peer = (await rl.question("组员局域网 IPv4 > ")).trim();
    rl.close();
  }
  if (!isIPv4(host) || !isIPv4(peer)) throw Error("请输入正确的 IPv4 地址");
  run("systemctl", "start", "docker");
  run("bash", "start.sh", host);
  const ip = execFileSync("wsl.exe", [...base, "hostname", "-I"], {
    encoding: "utf8",
  })
    .trim()
    .split(/\s+/)[0];
  const keeper = spawn(
    "wsl.exe",
    [...base, "docker", "wait", "voip-lab-sip-1"],
    { windowsHide: true, stdio: "ignore" },
  );
  const child = spawn(process.execPath, ["gateway.js", host, peer, ip], {
    stdio: "inherit",
  });
  const stop = () => {
    if (!child.killed) child.kill();
  };
  keeper.on("exit", stop);
  process.on("SIGINT", stop);
  child.on("exit", () => run("docker", "compose", "-p", "voip-lab", "down"));
}
main().catch((e) => {
  console.error(e.message);
  process.exitCode = 1;
});
