// Generate an additional passive capture driver from the bundled GPL null device.
const fs = require("fs");
let s = fs
  .readFileSync("work/core/pjmedia/src/pjmedia-videodev/null_dev.c", "utf8")
  .replaceAll("pjmedia_null_factory", "web_factory")
  .replace('"Null capture"', '"Web camera"')
  .replace('"Null"', '"VoIPweb"')
  .replace(
    /static pjmedia_format_id null_fmts\[\] = \{[^}]+}/,
    "static pjmedia_format_id null_fmts[] = { PJMEDIA_FORMAT_I420 }",
  )
  .replace(/#define DEFAULT_WIDTH +352/, "#define DEFAULT_WIDTH 320")
  .replace(/#define DEFAULT_HEIGHT +288/, "#define DEFAULT_HEIGHT 240")
  .replace(/#define DEFAULT_FPS +25/, "#define DEFAULT_FPS 15")
  .replace(
    "status = pjmedia_video_format_fill_black",
    `extern int read_camera(pjmedia_frame*,const pjmedia_format*);
        if (read_camera(frame,&strm->param.fmt)) return PJ_SUCCESS;
        status = pjmedia_video_format_fill_black`,
  );
if (!s.includes("read_camera(frame")) throw Error("Driver mismatch");
fs.writeFileSync("work/webcam.c", s);
