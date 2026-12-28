# /// script
# requires-python = ">=3.11"
# dependencies = ["pyserial", "pillow", "pyobjc-framework-Cocoa"]
# ///
"""Shows T3 Code threads that wait for the owner, and the home server, on an M5Stack.

  uv run status.py               run until stopped
  uv run status.py --png a.png   draw the thread list to a file, no board needed
  uv run status.py --test        self-check of the thread rules
"""
import glob, io, json, pathlib, re, sqlite3, sys, time, urllib.error, urllib.request, zlib
from concurrent.futures import ThreadPoolExecutor
from datetime import datetime, timezone

DB = pathlib.Path.home() / ".t3/userdata/statev2.sqlite"
SITES = {n: f"https://{n}.helix-code-labs.com/" for n in
         ("inlay", "papermile", "secretfill", "zen-garden-banner", "pasaweez")}
CONTROL = "https://www.apple.com/library/test/success.html"  # is the Mac itself online?
POLL, SITE_POLL = 5, 60
VOLUME = 180  # 0 to 255

# ponytail: reads T3 Code's private tables; a T3 update can break this, and the
# screen then shows the error. Move to a T3 API if one lists threads.
SQL = """
select t.title, t.payload_json,
  (select count(*) from orchestration_v2_projection_runtime_requests q
     where q.thread_id = t.thread_id and q.status = 'pending'),
  r.status, r.completed_at, r.requested_at, t.thread_id
from orchestration_v2_projection_threads t
join orchestration_v2_projection_runs r on r.thread_id = t.thread_id
 and r.ordinal = (select max(ordinal) from orchestration_v2_projection_runs
                  where thread_id = t.thread_id and status <> 'rolled_back')
where t.archived_at is null and t.deleted_at is null
  and json_extract(t.payload_json, '$.lineage.parentThreadId') is null
"""
LAST = """select json_extract(payload_json, '$.text') from orchestration_v2_projection_messages
where thread_id = ? and role = 'assistant' order by created_at desc, message_id desc limit 1"""
# The rule for "the turn ends with a question" is from tiny-pal (agent_log.py),
# Copyright (c) 2026 pengpal, MIT License: https://github.com/pengpal/tiny-pal
_POLITE = r"(?:\s*(?:นะ|น้า|ครับ|ค่ะ|คะ|คับ|จ้ะ|จ๊ะ|จ้า))*"
_ASKS = r"(?:(?<!ผ้า)(?<!เส้น)ไหม|มั้ย|มั๊ย|(?:หรือ|รึ)(?:เปล่า|ยัง))"
QUESTION = re.compile(rf"(?:[?？](?:\s*[(（][^()（）]*[)）])?|{_ASKS}{_POLITE}(?:\s+หรือ.*)?"
                      rf"|(?:ไหน(?:ดี|ก่อน|บ้าง)*|(?:อะไร|ยังไง|เท่าไร|เมื่อไร)ดี){_POLITE}|[吗呢])\W*$")
ACTIVE = {"queued", "preparing", "starting", "running", "waiting"}
ORDER = ["running", "ask", "failed", "new", "seen"]
ROWS, SCROLL_RESET = 4, 30  # threads on the screen; seconds until it goes back to the top


def when(s):
    return datetime.fromisoformat(s.replace("Z", "+00:00")) if s else None


def asks(text):
    """FRIDAY closes each reply with an "EN:" line, so the question is above it."""
    lines = [l for l in (text or "").splitlines() if l.strip() and not l.startswith("EN:")]
    return bool(lines and QUESTION.search(lines[-1]))


def alert(prev, items):
    """(tune, title) for what changed since the last look. A question goes before a finished job."""
    found = {}
    for kind, title, age, tid, status, done in items:
        old = prev.get(tid)
        if old == (kind, done) or (old is None and age > 30):  # an old thread that came back is not news
            continue
        if kind == "ask":
            found.setdefault("ask", title)
        elif status == "completed" and (old is None or old[1] != done):
            found.setdefault("done", title)
    return next(((t, found[t]) for t in ("ask", "done") if t in found), (None, ""))


def mood(items, srv, event):
    """What the mascot does. It always means something real; news is loud for a short time only."""
    if srv[0] == "red":
        return "fail"
    if event:
        return event
    if any(i[0] == "running" for i in items):
        return "work"
    if not items:
        return "idle"
    return "sleep" if min(i[2] for i in items) > 900 else "wait"


def short(title):
    return title.partition(": ")[0].removeprefix("Operation ") if title.startswith("Operation ") else title


def speech(m, items, srv, who):
    run = [short(i[1]) for i in items if i[0] == "running"]
    wait = [short(i[1]) for i in items if i[0] != "running"]
    return {
        "fail": (srv[1], "ฉันเห็นแล้ว บอสควรเห็นด้วย"),
        "ask": (short(who), "รอคำตอบจากบอส"),
        "done": (short(who), "เสร็จแล้ว บอส"),
        "work": (f"กำลังทำ {len(run)} งาน", ", ".join(run)),
        "wait": (f"รอบอส {len(wait)} งาน", ", ".join(wait)),
        "sleep": ("เงียบดี ขอพักจอ", f"ยังมี {len(wait)} งานรอบอส ไม่รีบ"),
        "idle": ("ว่างทุกงาน", "เงียบจนน่าสงสัย"),
    }[m]


def threads(db, now):
    out = []
    for title, payload, pending, status, done, asked, tid in db.execute(SQL).fetchall():
        p = json.loads(payload)
        snoozed = when(p.get("snoozedUntil"))
        if p.get("settledOverride") == "settled" or (snoozed and snoozed > now):
            continue
        seen = when(p.get("lastVisitedAt"))
        done = when(done)
        if pending:
            kind = "ask"
        elif status in ACTIVE:
            kind = "running"
        elif status == "failed":
            kind = "failed"
        elif status == "completed" and asks((db.execute(LAST, (tid,)).fetchone() or [""])[0]):
            kind = "ask"
        else:
            kind = "seen" if done and seen and seen >= done else "new"
        out.append((kind, title, (now - (done or when(asked) or now)).total_seconds(), tid, status, done))
    return sorted(out, key=lambda t: (ORDER.index(t[0]), t[2]))


def up(url):
    try:
        req = urllib.request.Request(url, headers={"User-Agent": "status-screen", "Cache-Control": "no-cache"})
        with urllib.request.urlopen(req, timeout=10) as r:
            return r.status < 400
    except (OSError, urllib.error.URLError):
        return False


def server():
    """(color, text). A Mac with no internet must not look like a dead server."""
    with ThreadPoolExecutor(8) as ex:
        control = ex.submit(up, CONTROL)
        res = dict(zip(SITES, ex.map(up, SITES.values())))
        down = [n for n, ok in res.items() if not ok]
        if len(down) == len(SITES) and not control.result():
            return "grey", "Mac ไม่มีเน็ต"
    if not down:
        return "green", "server ปกติ"
    return "red", "server ล่ม" if len(down) == len(SITES) else f"ล่ม: {', '.join(down)}"


COLORS = {"bg": "F6F3EA", "text": "0B1220", "dim": "6A6F76", "line": "C9C3B2", "green": "30A46C", "white": "FFFFFF",
          "red": "D13438", "amber": "B86200", "blue": "1F6FBF", "grey": "A9AEB4"}
KIND = {"ask": ("red", "รอคำตอบ"), "failed": ("red", "พัง"), "new": ("amber", "ยังไม่อ่าน"),
        "seen": ("grey", "อ่านแล้ว"), "running": ("blue", "กำลังทำ")}


def ago(s):
    m = int(s // 60)
    return "เมื่อกี้" if m < 1 else f"{m} นาที" if m < 60 else f"{m // 60} ชม." if m < 1440 else f"{m // 1440} วัน"


def scroll(top, button, total):
    top += {"A": -ROWS, "C": ROWS}.get(button, 0)
    return 0 if button == "B" else max(0, min(top, total - ROWS))


class Page:
    """A small picture drawn by macOS, because it sets Thai marks right."""

    def __init__(self, h, w=320):
        import AppKit as A
        self.A, self.h = A, h
        self.rep = A.NSBitmapImageRep.alloc().initWithBitmapDataPlanes_pixelsWide_pixelsHigh_bitsPerSample_samplesPerPixel_hasAlpha_isPlanar_colorSpaceName_bytesPerRow_bitsPerPixel_(
            None, w, h, 8, 4, True, False, A.NSDeviceRGBColorSpace, 0, 0)
        self.ctx = A.NSGraphicsContext.graphicsContextWithBitmapImageRep_(self.rep)
        self.box(0, 0, w, h, "bg")

    def color(self, n):
        r, g, b = bytes.fromhex(COLORS[n])
        return self.A.NSColor.colorWithDeviceRed_green_blue_alpha_(r / 255, g / 255, b / 255, 1)

    def box(self, x, y, w, h, c, r=0):
        self.A.NSGraphicsContext.setCurrentContext_(self.ctx)
        self.color(c).set()
        self.A.NSBezierPath.bezierPathWithRoundedRect_xRadius_yRadius_(((x, self.h - y - h), (w, h)), r, r).fill()

    def text(self, s, x, y, w, h, size, c, bold=False, align="left"):
        A = self.A
        A.NSGraphicsContext.setCurrentContext_(self.ctx)
        st = A.NSMutableParagraphStyle.alloc().init()
        st.setLineBreakMode_(A.NSLineBreakByTruncatingTail)
        st.setAlignment_({"left": A.NSTextAlignmentLeft, "right": A.NSTextAlignmentRight, "center": A.NSTextAlignmentCenter}[align])
        font = A.NSFont.systemFontOfSize_weight_(size, A.NSFontWeightSemibold if bold else A.NSFontWeightRegular)
        A.NSString.stringWithString_(s).drawInRect_withAttributes_(((x, self.h - y - h), (w, h)), {
            A.NSFontAttributeName: font, A.NSForegroundColorAttributeName: self.color(c), A.NSParagraphStyleAttributeName: st})

    def png(self):
        from PIL import Image
        buf = io.BytesIO()
        Image.open(io.BytesIO(bytes(self.rep.TIFFRepresentation()))).convert("RGB").quantize(
            200, Image.Quantize.MAXCOVERAGE, dither=Image.Dither.NONE).save(buf, "PNG", optimize=True)
        return buf.getvalue()


def header(p, items, srv, error=None):
    waiting = [i for i in items if i[0] != "running"]
    running = len(items) - len(waiting)
    head = "อ่าน T3 ไม่ได้" if error else f"รอบอส {len(waiting)}" if waiting else "ไม่มีใครรอ"
    p.text(head, 10, 5, 150, 28, 19, "red" if error or any(i[0] == "ask" for i in items) else "amber" if waiting else "green", True)
    if running and not error:
        p.text(f"ทำ {running}", 112, 10, 50, 22, 14, "blue", True)
    p.text(srv[1], 160, 9, 132, 22, 13, "text", align="right")
    p.box(298, 13, 12, 12, srv[0], 6)


def draw_list(items, srv, error=None, top=0, muted=False):
    p = Page(240)
    header(p, items, srv, error)
    p.box(0, 37, 320, 1, "line")
    if error:
        p.text(error, 10, 60, 300, 24, 14, "dim")
    for n, (kind, title, age, *_) in enumerate(items[top:top + ROWS]):
        y = 42 + n * 45
        c, label = KIND[kind]
        # "Operation Iron Harvest: topic": the name is big, the topic is under it.
        topic = title.partition(": ")[2] if title.startswith("Operation ") else ""
        state = f"{label} · {ago(age)}"
        p.box(8, y + 4, 4, 36, c, 2)
        p.text(short(title), 20, y, 172 if topic else 292, 24, 17, "dim" if kind in ("seen", "running") else "text", True)
        if topic:
            p.text(state, 192, y + 5, 120, 18, 11.5, c if kind in ("ask", "failed", "new") else "dim", align="right")
        p.text(topic or state, 20, y + 23, 292, 19, 12.5, "dim")
    if len(items) > ROWS:  # hints sit above the board's A and C buttons
        p.text("▲", 45, 222, 40, 17, 11, "text" if top else "line", align="center")
        p.text(f"{top + 1}-{min(top + ROWS, len(items))} จาก {len(items)}", 100, 222, 120, 17, 11, "dim", align="center")
        p.text("▼", 235, 222, 40, 17, 11, "text" if top + ROWS < len(items) else "line", align="center")
    p.text(datetime.now().strftime("%H:%M"), 270, 222, 42, 17, 11, "dim", align="right")
    return p.png()


def draw_head(items, srv):
    p = Page(38)
    header(p, items, srv)
    return p.png()


def draw_foot(line, small, muted):
    p = Page(62)
    p.box(8, 4, 304, 52, "white", 10)
    p.text(line, 20, 8, 226, 25, 17, "text", True)
    p.text(small, 20, 32, 280, 20, 13, "dim")
    p.text("ปิดเสียง" if muted else datetime.now().strftime("%H:%M"), 246, 11, 56, 18, 12, "red" if muted else "dim", align="right")
    return p.png()


def read():
    """(threads, None) or ([], why)."""
    try:
        db = sqlite3.connect(f"file:{DB}?mode=ro", uri=True, timeout=2)
        try:
            return threads(db, datetime.now(timezone.utc)), None
        finally:
            db.close()
    except (sqlite3.Error, ValueError, KeyError) as e:
        print(f"T3 read failed: {e}", flush=True)
        return [], str(e)[:60]


def say(port, data):
    port.write(data)
    end = time.time() + 6
    while time.time() < end:
        line = port.readline().decode("ascii", "replace").strip()
        if line == "OK" or line.startswith("ERR"):
            return line
    return "ERR no reply"


def image(y, png):
    return b"IMG %d %08x %d\n" % (len(png), zlib.crc32(png), y) + png


def connect():
    import serial
    found = glob.glob("/dev/cu.usbserial-*")
    if not found:
        raise OSError("no board")
    port = serial.Serial(baudrate=230400, timeout=0.5, exclusive=True)
    port.port, port.dtr, port.rts = found[0], False, False
    port.open()
    time.sleep(2)  # opening can reset the board
    print(f"connected {found[0]}", flush=True)
    return port


def run():
    srv, checked, port = ("grey", "กำลังเช็ก"), 0, None
    pool, job = ThreadPoolExecutor(1), None
    view, top, button, touched, muted, prev = "home", 0, None, 0, False, None
    event, who, until = None, "", 0
    shown = {}  # what the board has now, so only changes are sent
    while True:
        if job and job.done():
            srv, job = job.result(), None
        if not job and time.time() - checked > SITE_POLL:
            job, checked = pool.submit(server), time.time()
        try:
            port = port or connect()
            items, error = read()
            old = view
            if button == "M":
                muted = not muted
                if not muted:
                    say(port, b"SND done %d\n" % VOLUME)
            elif view == "home" and button in ("A", "C"):
                view, top = "list", 0
            elif view == "list" and (button == "B" or time.time() - touched > SCROLL_RESET):
                view = "home"
            top, button = scroll(top, button, len(items)), None
            if not error:
                tune, title = alert(prev, items) if prev is not None else (None, "")
                prev = {i[3]: (i[0], i[5]) for i in items}
                if tune:
                    event, who, until = tune, title, time.time() + (45 if tune == "ask" else 12)
                    if not muted:
                        print(f"{datetime.now():%H:%M:%S} sound {tune} {say(port, f'SND {tune} {VOLUME}\n'.encode())}", flush=True)
            if event and (time.time() > until or not any(i[1] == who and i[0] != "running" for i in items)):
                event = None  # told long enough, or the owner answered
            if view != old:
                shown.clear()
            if error or view == "list":
                want = {"mood": b"MOOD off\n", "list": image(0, draw_list(items, srv, error, top))}
            else:
                m = mood(items, srv, event)
                want = {"head": image(0, draw_head(items, srv)),
                        "foot": image(178, draw_foot(*speech(m, items, srv, who), muted)), "mood": f"MOOD {m}\n".encode()}
            if "list" in shown and "list" not in want or "head" in shown and "head" not in want:
                shown.clear()
            send = {k: v for k, v in want.items() if shown.get(k) != v} or {"ping": b"PING\n"}
            for k, v in send.items():
                ans = say(port, v)
                if k != "ping" or ans != "OK":
                    print(f"{datetime.now():%H:%M:%S} {k} {v.decode().strip() if k == 'mood' else len(v)} {ans}", flush=True)
                if ans != "OK":
                    shown.clear()
                    break
                shown[k] = v
            end = time.time() + POLL
            while time.time() < end and not button:
                line = port.readline().decode("ascii", "replace").strip()
                if line.startswith("BTN "):
                    button, touched = line[4:], time.time()
        except OSError as e:  # SerialException is one too
            if port:
                print(f"board lost: {e}", flush=True)
                port.close()
            port = None
            shown.clear()
            time.sleep(POLL)


def test():
    db = sqlite3.connect(":memory:")
    db.executescript("""
      create table orchestration_v2_projection_threads(thread_id, title, payload_json, archived_at, deleted_at);
      create table orchestration_v2_projection_runs(thread_id, ordinal, status, completed_at, requested_at);
      create table orchestration_v2_projection_messages(message_id, thread_id, role, created_at, payload_json);
      create table orchestration_v2_projection_runtime_requests(thread_id, status);""")
    T = "2026-01-01T0%d:00:00.000Z"

    def add(name, status, pending=False, archived=None, **payload):
        db.execute("insert into orchestration_v2_projection_threads values(?,?,?,?,null)", (name, name, json.dumps(payload), archived))
        db.execute("insert into orchestration_v2_projection_runs values(?,1,'completed',?,?)", (name, T % 1, T % 1))
        db.execute("insert into orchestration_v2_projection_runs values(?,2,?,?,?)", (name, status, None if status == "running" else T % 3, T % 2))
        if pending:
            db.execute("insert into orchestration_v2_projection_runtime_requests values(?,'pending')", (name,))
    add("run", "running")
    add("ask", "running", pending=True)
    add("new", "completed", lastVisitedAt=T % 2)
    add("seen", "completed", lastVisitedAt=T % 4)
    add("bad", "failed")
    add("woke", "completed", snoozedUntil=T % 4)
    add("settled", "completed", settledOverride="settled")
    add("snoozed", "completed", snoozedUntil=T % 9)
    add("archived", "completed", archived=T % 4)
    add("child", "completed", lineage={"parentThreadId": "new"})
    add("question", "completed", lastVisitedAt=T % 4)
    for n, text in enumerate(["เสร็จ", "ทำเลยไหม\n\nEN: Shall I?"]):
        db.execute("insert into orchestration_v2_projection_messages values(?,'question','assistant',?,?)", (n, T % n, json.dumps({"text": text})))
    got = {t: k for k, t, *_ in threads(db, when(T % 5))}
    assert got == {"run": "running", "ask": "ask", "new": "new", "seen": "seen", "bad": "failed", "woke": "new", "question": "ask"}, got
    assert not asks("เสร็จแล้ว\nEN: Done.") and asks("Ready?") and not asks("")
    was = {"a": ("running", None)}
    for item, want in [(("new", "", 1, "a", "completed", "t1"), "done"), (("ask", "", 1, "a", "completed", "t1"), "ask"),
                       (("new", "", 1, "a", "interrupted", "t1"), None), (("running", "", 1, "a", "running", None), None),
                       (("new", "", 9999, "b", "completed", "t0"), None)]:
        assert alert(was, [item])[0] == want, item
    assert alert({"a": ("new", "t1")}, [("seen", "", 1, "a", "completed", "t1")]) == (None, "")
    ok, one = ("green", ""), lambda k, age: [(k, "Operation Big Cat: x", age)]
    for args, m in [((one("running", 1), ("red", "x"), "ask"), "fail"), ((one("ask", 1), ok, "ask"), "ask"), ((one("running", 1), ok, None), "work"),
                    ((one("new", 60), ok, None), "wait"), ((one("seen", 9999), ok, None), "sleep"), (([], ok, None), "idle")]:
        assert mood(*args) == m, m
        assert all(isinstance(x, str) for x in speech(m, args[0], args[1], "Operation Big Cat: x"))
    assert short("Operation Big Cat: x") == "Big Cat" and short("a: b") == "a: b"
    assert [scroll(0, "C", 6), scroll(2, "C", 6), scroll(2, "A", 6), scroll(4, "B", 9), scroll(0, "C", 3), scroll(5, None, 6)] == [2, 2, 0, 0, 0, 2]
    print("ok")


if __name__ == "__main__":
    if "--test" in sys.argv:
        test()
    elif "--png" in sys.argv:
        items, error = read()
        pathlib.Path(sys.argv[sys.argv.index("--png") + 1]).write_bytes(draw_list(items, server(), error))
    else:
        run()
