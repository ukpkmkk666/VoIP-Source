// WSL2 默认 NAT 不把 Windows 的 UDP 5060 暴露给局域网。
// 每个允许的客户端使用一个固定的上游 socket，让 Kamailio 按来源区分两台设备。
const udp = require("node:dgram"),
  net = require("node:net");
const [host, peer, upstream] = process.argv.slice(2);
if (![host, peer, upstream].every(net.isIPv4))
  throw Error("IPv4 address required");
const front = udp.createSocket("udp4"),
  sockets = new Map();
front.on("message", (buf, from) => {
  if (
    ![host, peer].includes(from.address) ||
    ![5080, 25172, 25174].includes(from.port)
  )
    return;
  const id = from.address + ":" + from.port;
  if (!sockets.has(id)) {
    const back = udp.createSocket("udp4");
    back.on("message", (data) => front.send(data, from.port, from.address));
    back.on("error", (e) => console.error(e.message));
    back.connect(5060, upstream, () => back.send(buf));
    sockets.set(id, back);
    return;
  }
  sockets.get(id).send(buf);
});
front.bind(5060, host, () =>
  console.log("SIP UDP " + host + ":5060   Ctrl+C 结束"),
);
