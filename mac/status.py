# /// script
# requires-python = ">=3.11"
# dependencies = ["pyserial", "pillow", "pyobjc-framework-Cocoa"]
# ///
"""Shows T3 Code threads that wait for the owner, and the home server, on an M5Stack.

  uv run status.py               run until stopped
  uv run status.py --png a.png   draw the thread list to a file, no board needed
  uv run status.py --test        self-check of the thread rules
"""
import glob, io, json, pathlib, re, sqlite3, sys, tempfile, time, urllib.error, urllib.request, zlib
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
# Subagents of every thread, also the ones that a subagent started.
SUBAGENTS = """select s.status from orchestration_v2_projection_subagents s
join orchestration_v2_projection_threads t on t.thread_id = s.thread_id
where t.archived_at is null and t.deleted_at is null and s.completed_at is null"""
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
        "fail": (srv[1], "Checked in the last minute"),
        "ask": (short(who), "Needs your answer"),
        "done": (short(who), "Finished"),
        "work": (f"Working on {len(run)}", ", ".join(run)),
        "wait": ("Your turn", ", ".join(wait)),
        "sleep": ("Napping", f"{len(wait)} can wait"),
        "idle": ("All clear", "Nothing needs you"),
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


def subagents(db):
    return sum(status in ACTIVE for status, in db.execute(SUBAGENTS))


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
            return "grey", "Mac is offline"
    if not down:
        return "green", "Sites up"
    return "red", "All sites are down" if len(down) == len(SITES) else f"Down: {', '.join(down)}"


# Day, then night. "sky" and "ground" are C_SKY and C_GROUND in scene.h: a difference shows as a line on the screen.
COLORS = ({"sky": "CFE9F3", "ground": "5FA777", "text": "0B1220", "dim": "45606E", "soft": "12301F", "line": "A3C6D4",
           "red": "B3202B", "amber": "8A4B00", "blue": "1B5C9E", "green": "17683F", "grey": "7F97A3"},
          {"sky": "232A5C", "ground": "1E3A3A", "text": "F2F0E6", "dim": "A9B3DB", "soft": "B4CEC0", "line": "3D4785",
           "red": "FF8A8A", "amber": "FFC46B", "blue": "8CC8FF", "green": "7FE0A8", "grey": "7C86B8"})
KIND = {"ask": ("red", "Needs your answer"), "failed": ("red", "Failed"), "new": ("amber", "Not read yet"),
        "seen": ("grey", "Read"), "running": ("blue", "Working")}
DAY = 6, 18  # hours. It is light between them.
USAGE = pathlib.Path.home() / ".t3/userdata/usage-summary-cache-v1.json"


def sky(now):
    """(night, part): is it night, and how much of this day or night is over, 0 to 100."""
    h, (rise, dusk) = now.hour + now.minute / 60, DAY
    if rise <= h < dusk:
        return False, int((h - rise) / (dusk - rise) * 100)
    return True, int((h - dusk) % 24 / (24 - dusk + rise) * 100)


def amount(n):
    return next((f"{n / d:.{0 if n >= 100 * d else 1}f}{s}" for d, s in ((1e9, "B"), (1e6, "M"), (1e3, "K")) if n >= d), str(n))


def usage(now, path=USAGE):
    """(tokens, note) for today, from the file T3 Code keeps for its usage page, or None.
    The dollars are T3's estimate at API prices, not a bill. T3 decides when to refresh the file."""
    try:
        s = max((e["summary"] for e in json.loads(path.read_text())["entries"]), key=lambda s: s["readAt"])
        today = [b for b in s["buckets"] if b["day"] == f"{now:%Y-%m-%d}"]
        tokens = sum(b["totals"][k] for b in today for k in
                     ("uncachedInputTokens", "cachedInputTokens", "cacheCreationTokens", "outputTokens"))
        read = when(s["readAt"]).astimezone()
        cost = sum(b["costUsd"] or 0 for b in today)
    except (OSError, ValueError, KeyError, TypeError, AttributeError):
        return None
    if not tokens:
        return None
    old = (now.astimezone() - read).total_seconds() > 1800
    return f"{amount(tokens)} tokens", f"at {read:%H:%M}" if old else f"${cost:,.0f} at API rates"


def ago(s):
    m = int(s // 60)
    return "just now" if m < 1 else f"{m} min" if m < 60 else f"{m // 60} hr" if m < 1440 else f"{m // 1440} d"


def scroll(top, button, total):
    top += {"A": -ROWS, "C": ROWS}.get(button, 0)
    return 0 if button == "B" else max(0, min(top, total - ROWS))


class Page:
    """A small picture drawn by macOS, because it sets Thai marks right."""

    def __init__(self, h, night, bg="sky", w=320):
        import AppKit as A
        self.A, self.h, self.colors = A, h, COLORS[night]
        self.rep = A.NSBitmapImageRep.alloc().initWithBitmapDataPlanes_pixelsWide_pixelsHigh_bitsPerSample_samplesPerPixel_hasAlpha_isPlanar_colorSpaceName_bytesPerRow_bitsPerPixel_(
            None, w, h, 8, 4, True, False, A.NSDeviceRGBColorSpace, 0, 0)
        self.ctx = A.NSGraphicsContext.graphicsContextWithBitmapImageRep_(self.rep)
        self.box(0, 0, w, h, bg)

    def color(self, n):
        r, g, b = bytes.fromhex(self.colors[n])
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
        # A narrow face gives big letters on a small screen. macOS adds a Thai font for a Thai title.
        font = A.NSFont.fontWithName_size_("AvenirNextCondensed-" + ("Bold" if bold else "DemiBold"), size)
        A.NSString.stringWithString_(s).drawInRect_withAttributes_(((x, self.h - y - h), (w, h)), {
            A.NSFontAttributeName: font, A.NSForegroundColorAttributeName: self.color(c), A.NSParagraphStyleAttributeName: st})

    def png(self):
        from PIL import Image
        buf = io.BytesIO()
        Image.open(io.BytesIO(bytes(self.rep.TIFFRepresentation()))).convert("RGB").quantize(
            200, Image.Quantize.MAXCOVERAGE, dither=Image.Dither.NONE).save(buf, "PNG", optimize=True)
        return buf.getvalue()


def clock():
    return datetime.now().strftime("%H:%M")


def count(n, word):
    return f"{n} {word}" + "s" * (n != 1)


def header(p, items, srv, subs=0, error=None):
    waiting = [i for i in items if i[0] != "running"]
    running = len(items) - len(waiting)
    head = "Can't read T3 Code" if error else f"{len(waiting)} waiting" if waiting else "All clear"
    p.text(head, 10, 3, 170, 32, 23, "red" if error or any(i[0] == "ask" for i in items) else "amber" if waiting else "green", True)
    if (running or subs) and not error:  # what works now
        p.text(count(running, "session"), 112, 1, 72, 19, 14, "blue", True)
        p.text(count(subs, "subagent"), 112, 17, 72, 19, 14, "blue", True)
    p.text(clock(), 236, 3, 74, 32, 23, "text", True, "right")
    p.text(srv[1], 184, 9, 64, 24, 14, "red" if srv[0] == "red" else "dim", align="right")


def draw_list(items, srv, error=None, top=0, night=False, subs=0):
    p = Page(240, night)
    header(p, items, srv, subs, error)
    if error:
        p.text(error, 10, 60, 300, 40, 16, "dim")
    for n, (kind, title, age, *_) in enumerate(items[top:top + ROWS]):
        y = 42 + n * 45
        c, label = KIND[kind]
        p.box(10, y + 4, 5, 35, c)
        p.text(short(title), 24, y - 1, 288, 27, 20, "dim" if kind in ("seen", "running") else "text", True)
        p.text(f"{label}, {ago(age)}", 24, y + 21, 288, 21, 14.5, c if kind in ("ask", "failed", "new") else "dim")
    if len(items) > ROWS:  # hints sit above the board's A and C buttons
        p.text("▲", 45, 222, 40, 17, 11, "text" if top else "line", align="center")
        p.text(f"{top + 1} to {min(top + ROWS, len(items))} of {len(items)}", 100, 219, 120, 20, 14, "dim", align="center")
        p.text("▼", 235, 222, 40, 17, 11, "text" if top + ROWS < len(items) else "line", align="center")
    return p.png()


def draw_head(items, srv, night=False, subs=0):
    p = Page(38, night)
    header(p, items, srv, subs)
    return p.png()


def draw_foot(line, small, muted, used=None, night=False):
    p = Page(62, night, "ground")
    p.text(line, 12, 1, 186 if used else 296, 32, 23, "text", True)
    p.text("Sound off, hold B" if muted else small, 12, 31, 186 if used else 296, 24, 16, "soft")
    if used:
        p.text(used[0], 200, 6, 110, 26, 18, "text", True, "right")
        p.text(used[1], 200, 32, 110, 22, 14.5, "soft", align="right")
    return p.png()


def read():
    """(threads, running subagents, None) or ([], 0, why)."""
    try:
        db = sqlite3.connect(f"file:{DB}?mode=ro", uri=True, timeout=2)
        try:
            return threads(db, datetime.now(timezone.utc)), subagents(db), None
        finally:
            db.close()
    except (sqlite3.Error, ValueError, KeyError) as e:
        print(f"T3 read failed: {e}", flush=True)
        return [], 0, str(e)[:60]


PRESSED = []  # buttons that arrive while the Mac waits for an answer


def say(port, data):
    port.write(data)
    end = time.time() + 6
    while time.time() < end:
        line = port.readline().decode("ascii", "replace").strip()
        if line == "OK" or line.startswith("ERR"):
            return line
        if line.startswith("BTN "):
            PRESSED.append(line[4:])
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
    srv, checked, port = ("grey", "Checking"), 0, None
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
            items, subs, error = read()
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
            dark, part = sky(datetime.now())
            want = {"sky": b"SKY %d %d\n" % (dark, part)}
            if error or view == "list":
                want |= {"mood": b"MOOD off\n", "list": image(0, draw_list(items, srv, error, top, dark, subs))}
            else:
                m = mood(items, srv, event)
                foot = draw_foot(*speech(m, items, srv, who), muted, usage(datetime.now()), dark)
                want |= {"head": image(0, draw_head(items, srv, dark, subs)), "foot": image(178, foot), "load": b"LOAD %d\n" % sum(i[0] == "running" for i in items), "mood": f"MOOD {m}\n".encode()}
            if "list" in shown and "list" not in want or "head" in shown and "head" not in want:
                shown.clear()
            send = {k: v for k, v in want.items() if shown.get(k) != v} or {"ping": b"PING\n"}
            for k, v in send.items():
                ans = say(port, v)
                if k != "ping" or ans != "OK":
                    print(f"{datetime.now():%H:%M:%S} {k} {v.decode().strip() if k in ('mood', 'sky', 'load') else len(v)} {ans}", flush=True)
                if ans != "OK":
                    shown.clear()
                    break
                shown[k] = v
            if PRESSED:
                button, touched = PRESSED.pop(0), time.time()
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
      create table orchestration_v2_projection_runtime_requests(thread_id, status);
      create table orchestration_v2_projection_subagents(thread_id, status, completed_at);""")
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
    db.executemany("insert into orchestration_v2_projection_subagents values(?,?,?)", [
        ("run", "running", None), ("child", "running", None), ("run", "completed", T % 1), ("archived", "running", None)])
    assert subagents(db) == 2 and [count(n, "session") for n in (0, 1, 2)] == ["0 sessions", "1 session", "2 sessions"]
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
    at = lambda h, m=0: datetime(2026, 1, 1, h, m)
    assert [sky(at(*t)) for t in [(6,), (12,), (17, 59), (18,), (0,), (5, 59)]] == [(False, 0), (False, 50), (False, 99), (True, 0), (True, 50), (True, 99)]
    assert [amount(n) for n in (0, 999, 1500, 425908635, 2.5e9)] == ["0", "999", "1.5K", "426M", "2.5B"]
    with tempfile.TemporaryDirectory() as d:
        f = pathlib.Path(d) / "u.json"
        now = datetime(2026, 1, 1, 12).astimezone()
        def put(day, read):
            t = dict.fromkeys(("uncachedInputTokens", "cachedInputTokens", "cacheCreationTokens", "outputTokens"), 1_000_000)
            f.write_text(json.dumps({"entries": [{"summary": {"readAt": read.isoformat(), "buckets": [{"day": day, "totals": t, "costUsd": 12.4}]}}]}))
        assert usage(now, f) is None
        put("2026-01-01", now)
        assert usage(now, f) == ("4.0M tokens", "$12 at API rates")
        put("2026-01-01", now.replace(hour=9))
        assert usage(now, f) == ("4.0M tokens", "at 09:00")  # old numbers say how old they are
        put("2025-12-31", now)
        assert usage(now, f) is None  # nothing for today is not zero
    class Port:  # a button that comes before the answer is kept
        lines = [b"BTN A\n", b"OK\n"]
        write = lambda self, data: None
        readline = lambda self: self.lines.pop(0)
    assert say(Port(), b"") == "OK" and PRESSED == ["A"]
    PRESSED.clear()
    scene = pathlib.Path(__file__).parents[1] / "firmware/src/scene.h"
    if scene.exists():  # the pictures and the stage must have the same sky and ground
        pal = re.findall(r"0x([0-9A-F]{6})", scene.read_text())
        assert [(c["sky"], c["ground"]) for c in COLORS] == [(pal[0], pal[2]), (pal[16], pal[18])]
    print("ok")


if __name__ == "__main__":
    if "--test" in sys.argv:
        test()
    elif "--png" in sys.argv:
        items, subs, error = read()
        pathlib.Path(sys.argv[sys.argv.index("--png") + 1]).write_bytes(draw_list(items, server(), error, 0, sky(datetime.now())[0], subs))
    else:
        run()
