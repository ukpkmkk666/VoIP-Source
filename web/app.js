const bridge = window.chrome.webview;
const send = (s) => bridge.postMessage(s);
let local,
  remote,
  seq = 0,
  started = 0,
  timer;
const vm = Vue.createApp({
  data: () => ({
    labels: {
      idle: "待机",
      dial: "正在呼叫",
      ring: "对端振铃",
      incoming: "收到来电",
      connecting: "连接中",
      live: "通话中",
    },
    heights: [
      6, 11, 20, 13, 32, 46, 22, 10, 26, 55, 74, 48, 23, 12, 38, 56, 35, 22, 12,
      26, 18, 10, 5,
    ],
    ...signalState(),
    fixture: false,
    server: false,
    reg: "offline",
    status: "未注册",
    host: "",
    port: "5060",
    user: "",
    auth: "",
    password: "",
    connectingCam: false,
    state: "idle",
    test: false,
    peer: "",
    uri: "",
    target: "",
    cam: false,
    picture: false,
    muted: false,
    notice: "",
    logs: [],
    counts: [0, 0, 0, 0],
    duration: "00:00",
  }),
  computed: signalViews,
  methods: {
    switchMode() {
      if (this.server) send("logout");
      this.server = !this.server;
      this.target = this.server
        ? this.test
          ? this.uri.includes("Hxp")
            ? "3002"
            : "3001"
          : ""
        : this.backup || "";
      this.notice = "";
    },
    login() {
      send(
        "login " +
          [this.host, this.port, this.user, this.auth, this.password].join(
            "\n",
          ),
      );
      this.password = "";
      this.reg = "pending";
      this.status = "注册中";
    },
    send,
    dial() {
      if (this.target && this.state === "idle") {
        this.notice = "";
        send((this.server ? "proxy " : "call ") + this.target);
      }
    },
    toggle() {
      this.connectingCam = true;
      send(this.cam ? "off" : "camera");
    },
    message(s) {
      const [kind, x, ...rest] = s.split(" "),
        body = s.slice(kind.length + 1);
      if (kind === "saved" || kind === "savefail")
        window.commAudit?.response(kind, body);
      if (kind === "reg") {
        if (x === "online") this.$refs.config.close();
        this.reg = x;
        this.status =
          x === "online"
            ? "已注册 · 有效期 " + rest[0] + " 秒"
            : rest.join(" ");
      }
      if (kind === "camera" || kind === "error") {
        this.connectingCam = false;
        if (kind === "camera") this.cam = false;
      }
      if (kind === "preview" && local) {
        paint("camera", local);
        this.cam = true;
        this.connectingCam = false;
      }
      if (kind === "fixture") this.fixture = true;
      if (kind === "ready") this.uri = body;
      if (kind === "test") {
        this.test = true;
        this.target = this.backup = body;
        this.host = "127.0.0.1";
        this.user = this.uri.includes("Hxp") ? "3001" : "3002";
      }
      if (kind === "copied" || kind === "error" || kind === "end") {
        clearTimeout(timer);
        this.notice =
          kind === "copied"
            ? "地址已复制"
            : kind === "error"
              ? body
              : { 486: "被叫拒接或忙线", 487: "呼叫已取消", 200: "通话已结束" }[
                  x
                ] || "呼叫结束 · " + x;
        timer = setTimeout(() => (this.notice = ""), 5000);
      }
      if (kind === "mute") this.muted = x === "1";
      if (kind === "state") {
        if (x === "incoming") this.$refs.config.close();
        if (x === "live" && this.state !== "live") {
          started = Date.now();
          this.duration = "00:00";
        }
        if (x === "idle") {
          this.picture = false;
          this.muted = false;
        }
        if (this.state === "idle" && x !== "idle") {
          this.counts = [0, 0, 0, 0];
          this.notice = "";
        }
        this.state = x;
        this.peer = rest.join(" ");
      }
      if (kind === "video" && remote && this.state === "live") {
        paint("remote", remote);
        this.picture = true;
      }
      if (kind === "stats") {
        this.counts = body.split(" ");
        this.actual = this.counts.slice(6, 8);
        this.actualId = this.counts[8] || this.lastMedia;
        window.commAudit?.tick(this.actualId, this.actual, this.counts);
      }
      if (kind === "sip") {
        appendSignal(this, x, body.slice(3), ++seq);
        window.commAudit?.remember(this.logs.at(-1));
      }
    },
  },
  mounted() {
    bridge.addEventListener("message", (e) => this.message(e.data));
    bridge.addEventListener("sharedbufferreceived", (e) => {
      const b = e.getBuffer();
      local = new Uint8ClampedArray(b, 0, 307200);
      remote = new Uint8ClampedArray(b, 307200, 307200);
      send("loaded");
    });
    setInterval(() => {
      if (this.state === "live") {
        let t = Math.floor((Date.now() - started) / 1000);
        this.duration = [Math.floor(t / 60), t % 60]
          .map((i) => String(i).padStart(2, "0"))
          .join(":");
      }
    }, 250);
    send("hello");
  },
}).mount("#app");
