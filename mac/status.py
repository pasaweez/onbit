# /// script
# requires-python = ">=3.12"
# dependencies = ["pyserial", "pillow", "psutil", "pyobjc-framework-Cocoa; sys_platform == 'darwin'", "pyobjc-framework-CoreText; sys_platform == 'darwin'"]
# ///
"""Shows T3 Code threads that wait for the owner, and the home server, on an M5Stack.

  uv run status.py               run until stopped
  uv run status.py --png a.png   draw the thread list to a file, no board needed
  uv run status.py --test        self-check of the thread rules
"""
import collections, glob, io, json, math, pathlib, re, sqlite3, sys, tempfile, time, urllib.error, urllib.parse, urllib.request, zlib
from concurrent.futures import ThreadPoolExecutor
from datetime import datetime, timedelta, timezone

DB = pathlib.Path.home() / ".t3/userdata/statev2.sqlite"
CONFIG = pathlib.Path.home() / ".config/onbit"
CONTROL = "https://www.apple.com/library/test/success.html"  # is the Mac itself online?
POLL, SITE_POLL, QUOTA_POLL = 5, 60, 300
VOLUME = 180  # 0 to 255
DIM_AFTER, DIM_WAKE = 15 * 60, 60  # seconds without work until the screen dims; seconds of light after a button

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
# When each session and each subagent worked. A thread that belongs to a subagent is left out of the
# first part, because the second part has its time already.
SPANS = """select json_extract(r.payload_json, '$.startedAt') s, r.completed_at e, r.status
from orchestration_v2_projection_runs r join orchestration_v2_projection_threads t on t.thread_id = r.thread_id
where s is not null and (e is null or e > :day) and ifnull(json_extract(t.payload_json, '$.lineage.relationshipToParent'), '') <> 'subagent'
union all select started_at s, completed_at e, status from orchestration_v2_projection_subagents
where s is not null and (e is null or e > :day)"""
LAST = """select json_extract(payload_json, '$.text') from orchestration_v2_projection_messages
where thread_id = ? and role = 'assistant' order by created_at desc, message_id desc limit 1"""
# T3 Code writes the size of the chat after each step of a turn, and the size at which Claude Code compacts it.
CONTEXT = """select json_extract(payload_json, '$.tokenUsage.usedTokens') used, json_extract(payload_json, '$.tokenUsage.autoCompactThreshold'),
json_extract(payload_json, '$.tokenUsage.maxTokens') from orchestration_v2_projection_provider_turns
where thread_id = ? and used is not null order by ordinal desc limit 1"""
SAID = """select json_extract(payload_json, '$.text') from orchestration_v2_projection_messages
where thread_id = ? and role = 'assistant' order by created_at desc, message_id desc limit 10"""
# The rule for "the turn ends with a question" is from tiny-pal (agent_log.py),
# Copyright (c) 2026 pengpal, MIT License: https://github.com/pengpal/tiny-pal
_POLITE = r"(?:\s*(?:นะ|น้า|ครับ|ค่ะ|คะ|คับ|จ้ะ|จ๊ะ|จ้า))*"
_ASKS = r"(?:(?<!ผ้า)(?<!เส้น)ไหม|มั้ย|มั๊ย|(?:หรือ|รึ)(?:เปล่า|ยัง))"
QUESTION = re.compile(rf"(?:[?？](?:\s*[(（][^()（）]*[)）])?|{_ASKS}{_POLITE}(?:\s+หรือ.*)?"
                      rf"|(?:ไหน(?:ดี|ก่อน|บ้าง)*|(?:อะไร|ยังไง|เท่าไร|เมื่อไร)ดี){_POLITE}|[吗呢])\W*$")
ACTIVE = {"queued", "preparing", "starting", "running", "waiting"}
ORDER = ["running", "ask", "failed", "new", "seen"]
ROWS, HOME_AFTER = 4, {"list": 30, "thread": 90, "dress": 30}  # threads on the screen; seconds until the robot comes back


def sites(path=CONFIG / "sites"):
    """{name: address} from a file with one address in a line. The name is the first part of the host. No file: no websites."""
    lines = path.read_text().split() if path.exists() else []
    return {re.sub(r"^www\.", "", urllib.parse.urlsplit(u).hostname).partition(".")[0]: u for u in lines if re.match(r"https?://[^/]", u)}


SITES = sites()


def when(s):
    return datetime.fromisoformat(s.replace("Z", "+00:00")) if s else None


def asks(text):
    """A reply can end with an "EN: <summary>" line, so the question is above it."""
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


def dims(now, busy, touched, m):
    """Is the screen dark? busy: when something last worked. News and a dead site keep the light on."""
    return now - busy > DIM_AFTER and now - touched > DIM_WAKE and m not in ("fail", "ask", "done")


def mood(items, srv, event, quiet=False):
    """What the mascot does. It always means something real; news is loud for a short time only."""
    if srv[0] == "red":
        return "fail"
    if event:
        return event
    if any(i[0] == "running" for i in items):
        return "work"
    if quiet or items and min(i[2] for i in items) > DIM_AFTER:
        return "sleep"
    return "wait" if items else "idle"


def short(title):
    return title.partition(": ")[0].removeprefix("Operation ") if title.startswith("Operation ") else title


def speech(m, srv, who):
    """(icon, name) for the moods that are about one thing. The robot says the rest without words."""
    return {"fail": ("site", srv[1]), "ask": ("ask", short(who)), "done": ("done", short(who))}.get(m)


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


def gist(texts):
    """One sentence about a thread. An agent can end a reply with "EN: <summary>". If none does, the start of the last reply."""
    for text in texts:
        if found := re.findall(r"^EN:\s*(.+)$", text or "", re.M):
            return found[-1].replace("`", "").replace("*", "").strip()
    line = next((x for x in (texts[0] or "").splitlines() if x.strip()), "") if texts else ""
    return re.sub(r"\[([^\]]*)\]\([^)]*\)|[`*#]", r"\1", line).strip()


def details(tids):
    """{thread: (tokens in the context, tokens where it is compacted, one sentence)}"""
    try:
        db = sqlite3.connect(f"file:{DB}?mode=ro", uri=True, timeout=2)
        try:
            out = {}
            for tid in tids:
                used, limit, whole = db.execute(CONTEXT, (tid,)).fetchone() or (0, 0, 0)
                out[tid] = used, limit or whole or 0, gist([t for t, in db.execute(SAID, (tid,))])
            return out
        finally:
            db.close()
    except sqlite3.Error as e:
        print(f"T3 details failed: {e}", flush=True)
        return {}


# What a session does now. The robot has one pose for each, in this order (enum Job in scene.h).
JOBS = "any code write draw read web run think lead test advice look".split()
STEPS = """select type, status, updated_at, coalesce(json_extract(payload_json, '$.toolName'), ''),
coalesce(json_extract(payload_json, '$.fileName'), json_extract(payload_json, '$.input.file_path'), ''),
coalesce(json_extract(payload_json, '$.description'), json_extract(payload_json, '$.input.description'), ''),
case type when 'command_execution' then substr(json_extract(payload_json, '$.input'), 1, 4000) else '' end
from orchestration_v2_projection_turn_items
where thread_id = ? and type in ('command_execution', 'dynamic_tool', 'file_change', 'web_search', 'subagent') order by ordinal desc limit 8"""
DRAWN, WRITTEN = r"\.(?:svg|png|jpe?g|gif|css|excalidraw|drawio)\b", r"\.(?:md|mdx|txt|docx?|pptx?)\b"
PICTURE = r"\.(?:png|jpe?g|gif|webp|heic)$"  # an SVG is read as text
VERBS = {"draw": "draw|redraw|render|sketch|paint|design|screenshot", "web": "browse|download|fetch|open|sign in|log in|click|fill",
         "read": "read|locate|list|show|see|look|find|search|get|inspect|view|print|count|compare|check whether|outline|explore",
         "run": "run|test|build|flash|merge|commit|push|install|start|restart|stop|deploy|check|verify|measure|try|launch|wait|clean|remove|delete",
         "edit": "add|fix|write|change|update|edit|replace|move|make|create|put|polish|let|set|turn|rename|implement|pick|give"}
COMMANDS = {"web": r"curl |ego-browser|wget ", "edit": r"write_text|cat >|sed -i|apply_patch|tee ", "run": r"\b(?:test|build|pio|npm|pnpm|docker|gh|git (?:commit|push|merge))\b",
            "read": r"\b(?:rg|grep|cat|ls|find|head|tail|sed -n|git (?:log|diff|show|status))\b"}

# A test run at the start of a command. A path or a search that only has the word "test" in it does not count.
TESTS = re.compile(r"(?m)(?:^|[;|(]|&&)\s*(?:\w+=\S+\s+)*(?:timeout \d+ )?(?:(?:npx|bunx|uvx|uv run|pnpm exec)\s+(?:-\S+ )*)?"
                   r"(?:pytest|vitest|playwright test|tsc|eslint|node --test|go test|cargo test|(?:pnpm|npm|yarn|bun|turbo)\b[^\n|;&]{0,50}\b(?:test|lint|typecheck|check|e2e)\b"
                   r"|(?:python3?|uv run|bash|sh)\s+\S*test\w*\.(?:py|sh)\b|\S+/test\.sh\b)")
AGENTS = {"delegate_task", "SendMessage", "Workflow", "t3_thread_send", "t3_thread_launch", "create_threads"}  # they give work to another agent


def edits(text):
    """The kind of file that an edit is about."""
    return "code" if re.search(r"\.(?:py|[jt]sx?|cpp|h|c|go|rs|sh|java|swift|sql|vue|html|json|ya?ml|toml)\b", text) else "draw" if re.search(DRAWN, text) else "write" if re.search(WRITTEN, text) else "code"


def step(kind, tool, file, about, command):
    """The job of one tool call, or None if it says nothing."""
    tool = tool.rpartition("__")[2]
    if tool == "advisor":
        return "advice"
    if kind == "subagent" or tool in AGENTS:
        return "lead"
    if kind == "web_search" or re.match("Web|preview_|browser", tool):
        return "web"
    if kind == "file_change" or tool in ("Edit", "Write", "MultiEdit", "NotebookEdit"):
        return edits(file)
    if tool in ("Read", "Grep", "Glob", "LS") or "search" in tool:
        return "look" if re.search(PICTURE, file, re.I) else "read"
    if kind == "command_execution" or "run" in tool:
        if TESTS.search(command):
            return "test"
        found = next((j for j, v in VERBS.items() if re.match(rf"(?:{v})\b", about, re.I)), None) or next((j for j, v in COMMANDS.items() if re.search(v, command)), "run")
        return edits(command) if found == "edit" else found
    return "draw" if "html" in tool or tool == "Artifact" else None


def job(steps, now):
    """The job of one session from its last tool calls, the newest first. The most frequent one wins, so the robot does not jump between poses."""
    now_runs = {step(s[0], *s[3:]) for s in steps if s[1] == "running"}
    for long in ("advice", "test", "lead"):  # these take minutes, so they win over the calls before them
        if long in now_runs:
            return long
    if not steps:
        return "think"
    if all(s[1] != "running" for s in steps) and (now - when(steps[0][2])).total_seconds() > 20:
        return "think"  # no tool for a while: it thinks or writes its reply
    points = collections.Counter()
    for n, (kind, status, _, *rest) in enumerate(steps):
        if found := step(kind, *rest):
            points[found] += 4 if status == "running" else 2 if n == 0 else 1
    return points.most_common(1)[0][0] if points else "any"


def works(items, db, now):
    """The jobs of the sessions that work, up to six, always in the same order."""
    tids = sorted(i[3] for i in items if i[0] == "running")
    return [job(db.execute(STEPS, (tid,)).fetchall(), now) for tid in tids[:6]]


def job_line(jobs):
    return f"JOB {' '.join(str(JOBS.index(j)) for j in jobs) or 0}\n".encode()


def subagents(db):
    return sum(status in ACTIVE for status, in db.execute(SUBAGENTS))


def agent_hours(db, now):
    """Like man-hours: two agents that work for one hour at the same time are 2 agent hours. Today only."""
    day = now.astimezone().replace(hour=0, minute=0, second=0, microsecond=0)
    utc = day.astimezone(timezone.utc).strftime("%Y-%m-%dT%H:%M:%S.000Z")
    return sum(max(0, ((when(end) or now) - max(when(start), day)).total_seconds())
               for start, end, status in db.execute(SPANS, {"day": utc}) if end or status in ACTIVE) / 3600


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
    return "red", "All sites" if len(down) == len(SITES) else ", ".join(down)


# On a light picture, then on a dark one. Page adds "sky" and "ground", the colors that the board has too.
COLORS = ({"text": "0B1220", "dim": "45606E", "soft": "12301F", "line": "A3C6D4",
           "red": "B3202B", "amber": "8A4B00", "blue": "1B5C9E", "green": "17683F", "grey": "7F97A3"},
          {"text": "F2F0E6", "dim": "A9B3DB", "soft": "B4CEC0", "line": "3D4785",
           "red": "FF8A8A", "amber": "FFC46B", "blue": "8CC8FF", "green": "7FE0A8", "grey": "7C86B8"})
PAINT = {"k": "0B1220", "w": "FFFFFF", "P": "D6EDB9", "c": "7EE8FF", "d": "4C9DB5", "a": "FFB347", "r": "FF5A5A", "y": "FFD21F"}  # the same by day and by night
# One letter is one dot. "#" takes the color of the call, and "L" is yellow or red.
ICONS = {
    "ask": (".#######.", "####k####", "####k####", "####k####", "#########", "####k####", ".#######.", "..##.....", ".##......"),
    "new": ("##########", "#k######k#", "##k####k##", "###k##k###", "####kk####", "##########", "##########"),
    "seen": ("........##", ".......##.", "......##..", "##...##...", ".##.##....", "..###.....", "...#......"),
    "failed": ("##...##", ".##.##.", "..###..", "..###..", ".##.##.", "##...##"),
    "session": ("....aa....", "kkkkkkkkkk", "kPPPPPPPPk", "kPkkkkkkPk", "kPkckkckPk", "kPkkkkkkPk", "kPPPPPPPPk", "kkkkkkkkkk", "..dd..dd.."),
    "subagent": ("...a...", "kkkkkkk", "kPPPPPk", "kckkkck", "kPPPPPk", "kkkkkkk", ".d...d."),
    "hours": ("kkkkkkkkk", ".kwwwwwk.", ".kaaaaak.", "..kaaak..", "...kak...", "..kwawk..", ".kwwawwk.", ".kwaaawk.", ".kaaaaak.", "kkkkkkkkk"),
    "tokens": ("....####", "...####.", "..####..", ".#######", "....###.", "...###..", "..###...", ".##.....", ".#......"),
    "cost": ("...####...", ".###kk###.", ".##kkkkk#.", "###kk#####", "###kkkk###", "#####kk###", ".#kkkkk##.", ".###kk###.", "...####..."),
    "site": ("##########", "#k#k######", "##########", "#kkkkkkkk#", "#kk#kk#kk#", "#kkk##kkk#", "#kk#kk#kk#", "#kkkkkkkk#", "##########"),
    "cpu": ("..#.##.#..", ".########.", "##LLLLLL##", ".#LLLLLL#.", "##LL##LL##", "##LL##LL##", ".#LLLLLL#.", "##LLLLLL##", ".########.", "..#.##.#.."),
    "ram": ("############", "#LLLLLLLLLL#", "#LL#LL#LL#L#", "#LL#LL#LL#L#", "#LLLLLLLLLL#", "############", "#.#.#..#.#.#", "#.#.#..#.#.#"),
    "mute": ("...#......", "..##.#...#", "####..#.#.", "####...#..", "####..#.#.", "..##.#...#", "...#......"),
}
ICONS["done"] = ICONS["seen"]
KIND = {"ask": "red", "failed": "red", "new": "amber", "seen": "grey", "running": "blue"}
PLACE = 13.7563, 100.5018  # latitude and longitude of the sun on the screen: Bangkok
# Height of the sun in degrees, how light it is, then the colors of the sky, ground, bushes, hills, and clouds.
NIGHT, BLUE = (-14, 0, "232A5C 1E3A3A 152B2C 2F3A72 F2F0E6"), (-6, .2, "4A4685 2B4A48 203A3A 5A5292 F2E6E6")
NOON = (25, 1, "CFE9F3 5FA777 4A8C61 A9D3BF FFFFFF")
MORNING = NIGHT, BLUE, (-1, .6, "F0A3A6 57785F 446350 C08AA0 FFE0DC"), (5, .85, "FBD0B4 74A070 5A8659 DDB9A8 FFF4EA"), (12, .95, "E8E6DC 68A674 508B5F C4CDB8 FFFFFF"), NOON
EVENING = NIGHT, BLUE, (-1, .6, "EE9A78 5A7355 445E48 B9708A FFD9C0"), (5, .85, "F8BC7E 7C9C60 607F50 DBA47C FFF0DC"), (12, .95, "F3DDB2 70A56C 548A5B CFC79F FFFAF0"), NOON
# The dot theme is dark all day: the sky, ground, small dots, large dots, and white. The board draws the picture, snowNight() in scene.h.
DOTS = "12130F 12130F 55564F 8C8D84 F2F0E6"
THEME = CONFIG / "theme"  # has the word "dots" for the dot theme. Without it: the landscape
USAGE = pathlib.Path.home() / ".t3/userdata/usage-summary-cache-v1.json"
HUB = CONFIG / "hub-url"  # one line, the address of the CLIProxyAPI hub
ACCOUNTS = CONFIG / "accounts"  # one email in a line, and "big" after it for a large plan
HUB_KEY = CONFIG / "hub.env"  # has CLIPROXY_MGMT_KEY=...


def sun(now):
    """(height, hours, noon): degrees over the horizon at PLACE, degrees west of south, and that number at sunset.
    The short formula of the Astronomical Almanac, right to about 0.01 degrees until 2050."""
    sin, cos = lambda x: math.sin(math.radians(x)), lambda x: math.cos(math.radians(x))
    d, (lat, lon) = (now.timestamp() - 946728000) / 86400, PLACE  # days since noon UTC, 1 January 2000
    g, tilt = 357.529 + .98560028 * d, 23.439 - 3.6e-7 * d
    long = 280.459 + .98564736 * d + 1.915 * sin(g) + .02 * sin(2 * g)
    dec = math.degrees(math.asin(sin(tilt) * sin(long)))
    ra = math.degrees(math.atan2(cos(tilt) * sin(long), cos(long)))
    hour = (280.46062 + 360.98564737 * d + lon - ra + 180) % 360 - 180
    high = math.degrees(math.asin(sin(lat) * sin(dec) + cos(lat) * cos(dec) * cos(hour)))
    return high, hour, math.degrees(math.acos((sin(-.833) - sin(lat) * sin(dec)) / (cos(lat) * cos(dec))))


def air(high, part, night):
    """What the scene needs to know. part: how much of this day or night is over, 0 to 1."""
    high = round(high * 2) / 2  # new colors about every two minutes
    keys = EVENING if (part >= .5) != night else MORNING  # the first half of the night is an evening
    h = max(keys[0][0], min(keys[-1][0], high))
    a, b = next((a, b) for a, b in zip(keys, keys[1:]) if h <= b[0])
    f = (h - a[0]) / (b[0] - a[0])
    mix = lambda x, y: "".join(f"{round(m + (n - m) * f):02X}" for m, n in zip(bytes.fromhex(x), bytes.fromhex(y)))
    up = math.sin(math.pi * part) if night else max(0, math.sin(math.radians(high)))  # the moon has a simple arc
    return {"night": night, "part": int(part * 100), "up": int(up * 100), "light": round((a[1] + (b[1] - a[1]) * f) * 100),
            "colors": [mix(x, y) for x, y in zip(a[2].split(), b[2].split())]}


def sky(now):
    high, hour, dusk = sun(now)
    if abs(hour) <= dusk:
        return air(high, (hour + dusk) / (2 * dusk), False)
    return air(high, (hour - dusk) % 360 / (360 - 2 * dusk), True)


DAYLIGHT = air(60, .5, False)


# The hats in scene.h, in its order. Monday is the first day. The colors are the Thai colors of the days.
HATS = "plain cap helmet bow frog beanie headphones wizard santa party propeller hearts lunar flowers pumpkin krathong".split()
WEEK = ("helmet", "FFD21F"), ("bow", "FF7FB0"), ("frog", "35B36B"), ("beanie", "FF8A2B"), ("headphones", "5DB7F5"), ("wizard", "9A6BE0"), ("cap", "E5484D")
FEASTS = [((12, 20), (12, 26), "santa"), ((12, 31), (12, 31), "party"), ((1, 1), (1, 3), "party"), ((2, 14), (2, 14), "hearts"),
          ((4, 13), (4, 15), "flowers"), ((10, 25), (10, 31), "pumpkin")]
# These follow the moon. Without a date for the year, the day is a normal day.
MOON = {(2027, 2, 6): "lunar", (2028, 1, 26): "lunar", (2027, 11, 13): "krathong", (2028, 11, 1): "krathong"}


def skin(day):
    """(hat, color) for a date. A feast wins over the day of the week."""
    hat, color = WEEK[day.weekday()]
    if day.month == 1 and day.weekday() == 5 and 8 <= day.day <= 14:
        hat = "propeller"  # Children's Day in Thailand, the second Saturday of January
    hat = next((h for a, b, h in FEASTS if a <= (day.month, day.day) <= b), hat)
    return MOON.get((day.year, day.month, day.day), hat), color


# The dressing room. A choice is (hat, color), or None for Auto: the hat of the day, as skin() says.
OUTFIT = CONFIG / "outfit"  # one line, such as "frog FF7FB0". Without it: Auto
PICKS = [c for _, c in WEEK] + ["F4F4F4", "9A5B33", "4B5563"]  # the day colors, then white, brown, and slate


def outfit(path=OUTFIT):
    """The saved choice. A file that is missing or wrong means Auto."""
    try:
        hat, color = path.read_text().split()
    except (OSError, ValueError):
        return None
    return (hat, color) if hat in HATS and color in PICKS else None


def save(choice, path=OUTFIT):
    try:  # run() reads an OSError as a lost board
        if choice:
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_text(" ".join(choice) + "\n")
        else:
            path.unlink(missing_ok=True)
    except OSError as e:
        print(f"outfit not saved: {e}", flush=True)


def change(room, button, day):
    """room: (hat or "auto", color) on trial. A is the next hat, B the next color. B on Auto keeps the hat of the day."""
    hat, color = room
    if button == "A":
        ring = ["auto", *HATS]
        hat = ring[(ring.index(hat) + 1) % len(ring)]
    elif button == "B":
        if hat == "auto":
            hat, color = skin(day)
        color = PICKS[(PICKS.index(color) + 1) % len(PICKS)]
    return hat, color


def wears(room, day):
    return skin(day) if not room or room[0] == "auto" else room


def skin_line(wear):
    return f"SKIN {HATS.index(wear[0])} {wear[1]}\n".encode()


def themed(a, path=THEME):
    """The light of this minute in the saved theme. The moon of the dot theme goes as far as the real sun or moon."""
    return a | {"night": True, "light": 0, "colors": DOTS.split(), "dots": True} if dotted(path) else a


def dotted(path=THEME):
    try:
        return path.read_text().strip() == "dots"
    except (OSError, ValueError):
        return False


def switch(path=THEME):
    """The other theme, saved at once."""
    try:  # run() reads an OSError as a lost board
        if dotted(path):
            path.unlink()
        else:
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_text("dots\n")
    except OSError as e:
        print(f"theme not saved: {e}", flush=True)


def sky_line(a):
    return f"SKY {a['night']:d} {a['part']} {a['up']} {a['light']} {' '.join(a['colors'])} {a.get('dots', False):d}\n".encode()


def dark(color):
    """Does pale text read better on it than dark text?"""
    r, g, b = (((c / 255 + .055) / 1.055) ** 2.4 for c in bytes.fromhex(color))
    return .2126 * r + .7152 * g + .0722 * b < .18


def amount(n):
    return next((f"{n / d:.{0 if n >= 100 * d else 1}f}{s}" for d, s in ((1e9, "B"), (1e6, "M"), (1e3, "K")) if n >= d), str(n))


def usage(now, path=USAGE):
    """(tokens, dollars, old) for today, from the file T3 Code keeps for its usage page, or None.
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
    return amount(tokens), amount(round(cost)), old


class NoRedirect(urllib.request.HTTPRedirectHandler):
    redirect_request = lambda *_: None  # a redirect would carry the key to another place


def left(body):
    """Percent left of a Claude plan: the 5-hour or the weekly limit, whichever has less. None if there is no limit."""
    used = [w["utilization"] for w in (body.get("five_hour"), body.get("seven_day")) if w and w.get("utilization") is not None]
    return max(0, min(100, 100 - max(used))) if used else None


def plan_order(got, text):
    """[(email, percent left)] to [(big, percent left)]. First the accounts in the file, in its order, then the others, most left first."""
    known = {w[0]: (n, "big" in w[1:]) for n, w in enumerate(line.split() for line in text.splitlines()) if w}
    rows = [(*known.get(email, (len(known), False)), pc) for email, pc in got if pc is not None]
    return [row[1:] for row in sorted(rows, key=lambda r: (r[0], -r[2]))]


def quota():
    """plan_order() of the Claude accounts on the hub. None: could not read. False: the hub refused the key.
    The key is an admin key. It goes only to the hub, and never to the log or the board."""
    try:
        key = re.search(r"^(?:export )?CLIPROXY_MGMT_KEY=(.+)$", HUB_KEY.read_text(), re.M)[1].strip().strip("'\"")
        hub = HUB.read_text().strip().rstrip("/")
        web = urllib.request.build_opener(NoRedirect)

        def call(path, body=None):
            req = urllib.request.Request(f"{hub}/v0/management/{path}", body and json.dumps(body).encode(),
                                         {"Authorization": f"Bearer {key}", "Content-Type": "application/json"})
            with web.open(req, timeout=15) as res:
                return json.load(res)
        got = []
        for a in call("auth-files")["files"]:
            if a.get("provider") == "claude" and not a.get("disabled"):  # the hub puts the account's token in for $TOKEN$
                ans = call("api-call", {"auth_index": a["auth_index"], "method": "GET", "url": "https://api.anthropic.com/api/oauth/usage",
                                        "header": {"Authorization": "Bearer $TOKEN$", "anthropic-beta": "oauth-2025-04-20"}})
                if ans["status_code"] != 200:
                    raise ValueError
                got.append((a.get("email"), left(json.loads(ans["body"]))))
        return plan_order(got, ACCOUNTS.read_text() if ACCOUNTS.exists() else "")
    except Exception as e:  # print only the kind of error, its text could hold the key
        code = getattr(e, "code", None)
        print(f"quota read failed: {type(e).__name__} {code or ''}", flush=True)
        return False if code in (401, 403) else None


def ago(s):
    m = int(s // 60)
    return "now" if m < 1 else f"{m}m" if m < 60 else f"{m // 60}h" if m < 1440 else f"{m // 1440}d"


def move(view, tid, button, tids):
    """(view, thread) after a button. A is up, C is down, B opens a thread and goes back. Up from the first thread leaves the list.
    H, hold A on the robot, opens the dressing room. Only C leaves it."""
    if view == "dress":
        return ("home" if button == "C" else view), None
    if view == "home" and button == "H":
        return "dress", None
    at = tids.index(tid) if tid in tids else 0
    if view == "home":
        return ("list", tids[0] if tids else None) if button in ("A", "C") else (view, None)
    if view == "thread" and (button == "B" or tid not in tids):
        return "list", tids[at] if tids else None
    if button == "B" and tids:
        return "thread", tids[at]
    if view == "list" and (button == "B" or button == "A" and at == 0):
        return "home", None
    at = max(0, min(at + {"A": -1, "C": 1}.get(button, 0), len(tids) - 1))
    return view, tids[at] if tids else None


def press(view, sel, room, button, idle, tids, day, path=OUTFIT):
    """(view, thread, room) after a button, or after idle seconds without one. Only C in the room saves."""
    if button is None and view != "home" and idle > HOME_AFTER[view]:
        return "home", sel, None
    new, sel = move(view, sel, button, tids)
    if new != "dress":
        if view == "dress":
            save(None if room[0] == "auto" else room, path)
        return new, sel, None
    if view != "dress":
        return new, sel, outfit(path) or ("auto", skin(day)[1])
    return new, sel, change(room, button, day)


FONTS = pathlib.Path(__file__).parent / "fonts"
BIG, OTHER = ("Jersey20-Regular", 34), ("Thonburi", 21)  # at 34 one dot of the font is one pixel, and a capital letter is 20 dots high


class Page:
    """A small picture in a pixel font. macOS draws it, because it sets the marks of a Thai title right."""
    fonts = None

    def __init__(self, h, air, bg="sky", w=320):
        import AppKit as A
        back = dict(zip(("sky", "ground"), air["colors"]))
        self.A, self.h, self.colors = A, h, COLORS[dark(back[bg])] | back
        if not Page.fonts:
            import CoreText
            for f in FONTS.glob("*.ttf"):
                CoreText.CTFontManagerRegisterFontsForURL(A.NSURL.fileURLWithPath_(str(f.resolve())), CoreText.kCTFontManagerScopeProcess, None)
            Page.fonts = {f: A.NSFont.fontWithName_size_(*f) for f in (BIG, OTHER)}
            assert all(Page.fonts.values()), f"no fonts in {FONTS}"
        self.rep = A.NSBitmapImageRep.alloc().initWithBitmapDataPlanes_pixelsWide_pixelsHigh_bitsPerSample_samplesPerPixel_hasAlpha_isPlanar_colorSpaceName_bytesPerRow_bitsPerPixel_(
            None, w, h, 8, 4, True, False, A.NSDeviceRGBColorSpace, 0, 0)
        self.ctx = A.NSGraphicsContext.graphicsContextWithBitmapImageRep_(self.rep)
        self.ctx.setShouldAntialias_(False)
        self.box(0, 0, w, h, bg)

    def color(self, n):
        r, g, b = bytes.fromhex(PAINT.get(n) or self.colors.get(n, n))  # or n is a color in hex
        return self.A.NSColor.colorWithDeviceRed_green_blue_alpha_(r / 255, g / 255, b / 255, 1)

    def box(self, x, y, w, h, c):
        self.A.NSGraphicsContext.setCurrentContext_(self.ctx)
        self.color(c).set()
        self.A.NSRectFill(((x, self.h - y - h), (w, h)))

    def width(self, s, font):
        return self.A.NSString.stringWithString_(s).sizeWithAttributes_({self.A.NSFontAttributeName: self.fonts[font]}).width

    def icon(self, name, x, base, c="text", level="y"):
        """Stands on base, like a letter. Returns its width."""
        rows = ICONS[name]
        for j, row in enumerate(rows):
            for i, dot in enumerate(row):
                if dot != ".":
                    self.box(x + 2 * i, base - 2 * (len(rows) - j), 2, 2, {"#": c, "L": level}.get(dot, dot))
        return 2 * len(rows[0])

    def bar(self, plans, old=False):
        """Along the bottom edge, like a health bar: a part for each plan. Grey: the numbers are old."""
        dots = (324 - 4 * len(plans)) / (sum(3 if big else 1 for big, _ in plans) or 1) / 2
        x = 0
        for big, left in plans:
            w = round(dots * (3 if big else 1)) * 2
            self.box(x, self.h - 8, w, 8, "k")
            if left > 0:
                self.box(x, self.h - 6, max(2, round(left * w / 200) * 2), 6, "grey" if old else "r" if left <= 20 else "a" if left <= 50 else "P")
            x += w + 4

    def donut(self, cx, cy, r, hole, used, limit):
        """How full a chat is. It starts at the top and goes with the clock. Full is where the chat is compacted."""
        full = used / limit if limit else 0
        c = "red" if full >= .9 else "y" if full >= .75 else "green"
        for y in range(-r, r, 2):
            for x in range(-r, r, 2):
                if hole <= math.hypot(x + 1, y + 1) <= r:
                    self.box(cx + x, cy + y, 2, 2, c if math.atan2(x + 1, -y - 1) % math.tau / math.tau < full else "line")

    def wrap(self, s, w, lines):
        """Cut a sentence into lines in the large font. Thai has no spaces, so a long word is cut anywhere."""
        font, out = BIG if s.isascii() else OTHER, [""]
        for word in re.findall(r"\S+\s*", s):
            while word:
                if self.width((out[-1] + word).rstrip(), font) <= w:
                    out[-1] += word
                    break
                if out[-1]:
                    out.append("")
                    continue
                n = next(n for n in range(len(word), 0, -1) if n == 1 or self.width(word[:n], font) <= w)
                out[-1], word = word[:n], word[n:]
                out.append("")
        out = [x.strip() for x in out if x.strip()]
        return out if len(out) <= lines else out[:lines - 1] + [" ".join(out[lines - 1:])]  # text() ends the last one with ".."

    def row(self, icons, x, base, end):
        """One icon for each thing. What does not fit becomes "+3"."""
        for n, (name, c) in enumerate(icons):
            left = len(icons) - n
            wide = 2 * len(ICONS[name][0])
            rest = sum(2 * len(ICONS[i][0]) + 4 for i, _ in icons[n:]) - 4
            if x + rest > end and x + wide + 4 > end - 48:  # "+88" is 48 wide
                return self.text(f"+{left}", x, base, 48, BIG, "text")
            x += self.icon(name, x, base, c) + 4

    def text(self, s, x, base, w, font, c, align="left"):
        """One line. base is the y of the line that the letters stand on."""
        A = self.A
        A.NSGraphicsContext.setCurrentContext_(self.ctx)
        if font == BIG and not s.isascii():  # the pixel font has no Thai
            font = OTHER
        at = {A.NSFontAttributeName: self.fonts[font], A.NSForegroundColorAttributeName: self.color(c)}
        width = lambda t: self.width(t, font)
        if width(s) > w:
            while s and width(s.rstrip(" ,") + "..") > w:
                s = s[:-1]
            s = s.rstrip(" ,") + ".."
        x += {"left": 0, "right": w - width(s), "center": (w - width(s)) / 2}[align]
        A.NSString.stringWithString_(s).drawWithRect_options_attributes_context_(((round(x / 2) * 2, self.h - base), (w, 0)), 0, at, None)

    def png(self):
        from PIL import Image
        buf = io.BytesIO()
        Image.open(io.BytesIO(bytes(self.rep.TIFFRepresentation()))).convert("RGB").quantize(
            200, Image.Quantize.MAXCOVERAGE, dither=Image.Dither.NONE).save(buf, "PNG", optimize=True)
        return buf.getvalue()


def today():
    return f"{datetime.now():%-d %b}"


def clock():
    return datetime.now().strftime("%H:%M")


def computer(last=collections.deque(maxlen=6)):
    """(CPU, memory) of this Mac in percent. CPU is the mean of the last 6 calls, about 30 seconds, so a short peak shows nothing."""
    import psutil
    last.append(psutil.cpu_percent(None))
    return sum(last) / len(last), psutil.virtual_memory().percent


def heavy(load):
    """[(icon, level)] for what is nearly full. A Mac that is fine shows nothing."""
    return [(name, "r" if pc >= 90 else "y") for name, pc in zip(("cpu", "ram"), load) if pc >= 80]


def header(p, items, srv, muted=False, load=()):
    end = int(224 - p.width(today(), BIG)) // 2 * 2
    p.text(today(), end, 28, 120, BIG, "text")
    end -= 10
    for name, level in heavy(load)[::-1]:  # from the right to the left
        end -= 2 * len(ICONS[name][0])
        p.icon(name, end, 28, "text", level)
        end -= 8
    site = [("site", "red" if srv[0] == "red" else "grey")] * (srv[0] != "green")
    p.row(site + [(kind if kind != "seen" else "ask", KIND[kind]) for kind, *_ in items if kind != "running"] + [("mute", "dim")] * muted, 10, 28, end)
    p.text(clock(), 236, 28, 74, BIG, "text", "right")


def draw_list(items, srv, error=None, sel=None, air=DAYLIGHT, muted=False, load=(), info={}):
    """sel: the thread that B opens. info: from details()."""
    p = Page(240, air)
    header(p, items, srv, muted, load)
    if error:
        p.icon("failed", 12, 76, "red")
        p.text("T3 Code", 36, 78, 270, BIG, "text")
        for n, line in enumerate(p.wrap(error, 270, 4)):
            p.text(line, 36, 108 + 26 * n, 270, BIG, "dim")
    at = next((n for n, i in enumerate(items) if i[3] == sel), 0)
    top = at // ROWS * ROWS
    for n, (kind, title, _, tid, *_) in enumerate(items[top:top + ROWS]):
        y = 74 + n * 44
        if top + n == at:
            for x, dy, w, h in ((6, -30, 308, 2), (6, 8, 308, 2), (4, -28, 2, 36), (314, -28, 2, 36)):
                p.box(x, y + dy, w, h, "text")
        p.icon("session" if kind == "running" else kind, 14, y, KIND[kind])
        p.text(short(title), 44, y, 232, BIG, "dim" if kind == "seen" else "text")
        if info.get(tid, (0, 0))[1]:
            p.donut(296, y - 10, 14, 7, *info[tid][:2])
    for x, way, on in ((64, 1, True), (254, -1, at + 1 < len(items))):  # hints sit above the board's A and C buttons
        for k in range(4):
            p.box(x - 2 * k, 230 + (2 * k if way > 0 else 6 - 2 * k), 2 + 4 * k, 2, "text" if on else "line")
    return p.png()


def draw_thread(item, items, srv, air=DAYLIGHT, muted=False, load=(), info=(0, 0, "")):
    kind, title, age, *_ = item
    used, limit, said = info
    p = Page(240, air)
    header(p, items, srv, muted, load)
    p.icon("session" if kind == "running" else kind, 14, 70, KIND[kind])
    p.text(short(title), 44, 70, 268, BIG, "text")
    if limit:
        p.donut(56, 118, 40, 28, used, limit)
        p.text(f"{used / limit * 100:.0f}", 28, 128, 58, BIG, "text", "center")
        p.text(f"{amount(used)} / {amount(limit)}", 114, 112, 198, BIG, "text")
    p.text("working" if kind == "running" else "now" if age < 60 else f"{ago(age)} ago", 114, 142, 198, BIG, "dim")
    for n, line in enumerate(p.wrap(said, 296, 3)):
        p.text(line, 14, 181 + 26 * n, 298, BIG, "text")
    return p.png()


def draw_head(items, srv, air=DAYLIGHT, muted=False, load=()):
    p = Page(38, air)
    header(p, items, srv, muted, load)
    return p.png()


def draw_foot(news, busy, subs, hours, used, air=DAYLIGHT, plans=(), old=False):
    """news: what speech() says, or None. busy and subs: how many sessions and subagents work now.
    plans: from plan_order(). old: that number is not fresh."""
    p = Page(62, air, "ground")
    p.bar(plans, old)
    if news:
        p.icon(news[0], 12, 24, "w")
        p.text(news[1], 40, 24, 268, BIG, "text")
    elif 24 * busy + 18 * subs <= 296:
        p.row([("session", "text")] * busy + [("subagent", "text")] * subs, 12, 24, 308)
    else:  # too many to draw one by one
        x = 12
        for name, n in (("session", busy), ("subagent", subs)):
            if n:
                x += p.icon(name, x, 24) + 4
                p.text(str(n), x, 24, 60, BIG, "text")
                x = int((x + p.width(str(n), BIG) + 8) // 2 * 2)
    stats = [("hours", f"{hours:.1f}", "text")]
    if used:  # an old number is pale
        stats += [("tokens", used[0], "soft" if used[2] else "text"), ("cost", used[1], "soft" if used[2] else "text")]
    room = 296 - sum(26 + p.width(t, BIG) for _, t, _ in stats)
    x = 12
    for name, t, c in stats:
        p.icon(name, x, 52, "a")
        p.text(t, x + 26, 52, 120, BIG, c)
        x += 26 + p.width(t, BIG) + room / 2
        x = int(x // 2 * 2)
    return p.png()


def draw_room(room, air, day):
    """Under the robot in the dressing room: what it wears, and what A, B, and C do."""
    p = Page(62, air, "ground")
    hat, color = wears(room, day)
    name = "Auto" if room[0] == "auto" else "No hat" if hat == "plain" else hat.title()
    x = int(320 - 32 - p.width(name, BIG)) // 4 * 2
    p.box(x, 4, 22, 22, "k")
    p.box(x + 2, 6, 18, 18, color)
    p.text(name, x + 32, 24, 260, BIG, "text")
    for at, what in ((66, "Hat"), (160, "Color"), (254, "Save")):  # above the three buttons
        p.text(what, at - 48, 54, 96, BIG, "text", "center")
    return p.png()


def read():
    """(threads, running subagents, agent hours today, jobs, None) or ([], 0, 0, [], why)."""
    try:
        db = sqlite3.connect(f"file:{DB}?mode=ro", uri=True, timeout=2)
        try:
            now = datetime.now(timezone.utc)
            items = threads(db, now)
            return items, subagents(db), agent_hours(db, now), works(items, db, now), None
        finally:
            db.close()
    except (sqlite3.Error, ValueError, KeyError) as e:
        print(f"T3 read failed: {e}", flush=True)
        return [], 0, 0, [], str(e)[:60]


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
    say(port, b"TIME %d\n" % (time.time() + datetime.now().astimezone().utcoffset().total_seconds()))  # for the clock mode, when this Mac goes away
    return port


def run():
    srv, checked, port = ("grey", "Checking"), 0, None
    pool, job = ThreadPoolExecutor(2), None
    plans, asked, fresh, qjob = [], 0, 0, None  # plans: from plan_order()
    view, sel, button, touched, muted, prev = "home", None, None, 0, False, None
    room = None  # the choice on trial in the dressing room
    event, who, until = None, "", 0
    busy = time.time()  # when a session or a subagent last worked
    shown = {}  # what the board has now, so only changes are sent
    while True:
        if job and job.done():
            srv, job = job.result(), None
        if not job and time.time() - checked > SITE_POLL:
            job, checked = pool.submit(server), time.time()
        if qjob and qjob.done():
            got, qjob = qjob.result(), None
            if got is False:
                asked = float("inf")  # the hub locks out an address that tries a bad key again and again
            elif got is not None:
                plans, fresh = got, time.time()
        if not qjob and HUB.exists() and time.time() - asked > QUOTA_POLL:
            qjob, asked = pool.submit(quota), time.time()
        try:
            port = port or connect()
            items, subs, hours, jobs, error = read()
            old = view
            if button == "M" and view == "dress":
                switch(THEME)
            elif button == "M":
                muted = not muted
                if not muted:
                    say(port, b"SND done %d\n" % VOLUME)
            else:
                view, sel, room = press(view, sel, room, button, time.time() - touched, [i[3] for i in items], datetime.now(), OUTFIT)
            button = None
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
            if subs or event or any(i[0] == "running" for i in items):
                busy = time.time()
            m = mood(items, srv, event, time.time() - busy > DIM_AFTER)
            now = themed(sky(datetime.now()), THEME)
            load = computer()
            want = {"sky": sky_line(now), "skin": skin_line(wears(room or outfit(OUTFIT), datetime.now())), "dim": b"DIM %d\n" % dims(time.time(), busy, touched, m)}
            info = details([i[3] for i in items]) if view == "list" else details([sel]) if view == "thread" else {}
            if view == "dress":  # the robot stands still, with nothing in front of it
                want |= {"head": image(0, draw_head(items, srv, now, muted, load)), "foot": image(178, draw_room(room, now, datetime.now())),
                         "load": b"LOAD 0 0\n", "grow": b"GROW %d\n" % (hours * 10), "mood": b"MOOD dress\n"}
            elif view == "thread" and not error:
                page = draw_thread(next(i for i in items if i[3] == sel), items, srv, now, muted, load, info.get(sel, (0, 0, "")))
                want |= {"mood": b"MOOD off\n", "list": image(0, page)}
            elif error or view == "list":
                want |= {"mood": b"MOOD off\n", "list": image(0, draw_list(items, srv, error, sel, now, muted, load, info))}
            else:
                foot = draw_foot(speech(m, srv, who), sum(i[0] == "running" for i in items), subs, hours, usage(datetime.now()), now,
                                 plans, time.time() - fresh > 3 * QUOTA_POLL)
                want |= {"head": image(0, draw_head(items, srv, now, muted, load)), "foot": image(178, foot), "load": b"LOAD %d %d\n" % (sum(i[0] == "running" for i in items), subs), "grow": b"GROW %d\n" % (hours * 10), "job": job_line(jobs), "mood": f"MOOD {m}\n".encode()}
            if "list" in shown and "list" not in want or "head" in shown and "head" not in want:
                shown.clear()
            send = {k: v for k, v in want.items() if shown.get(k) != v} or {"ping": b"PING\n"}
            for k, v in send.items():
                ans = say(port, v)
                if k not in ("ping", "head") or ans != "OK":  # the head changes every few seconds
                    print(f"{datetime.now():%H:%M:%S} {k} {v.decode().strip() if k in ('mood', 'sky', 'skin', 'job', 'load', 'dim', 'grow') else len(v)} {ans}", flush=True)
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


def dress_run():
    """run() itself with a fake board: from the button lines to what the board gets."""
    class Stop(Exception):
        pass
    sent, clock_, seen = [], [1000.0], {}

    class Port:
        answers = []
        steps = [("H", None), ("A", None), ("M", None), ("B", None), ("C", None), ("H", None), ("A", "ask"), (None, "error"), (None, "late"), (None, "stop")]

        def write(self, data):
            sent.append(data)
            self.answers.append(b"OK\n")

        def readline(self):
            if self.answers:
                return self.answers.pop()
            if not self.steps:
                raise Stop
            button, then = self.steps.pop(0)
            if then == "ask":
                items.append(("ask", "Operation Big Cat: x", 1, "a", "completed", "t"))
            seen["error"] = "no table" if then == "error" else seen.get("error") if then is None else None
            clock_[0] += 31 if then in ("late", "stop") else 1
            return f"BTN {button}\n".encode() if button else b""

    class Blank:  # CI runs on Linux, where nothing can draw the text
        def __init__(self, *_, **__): pass
        def __getattr__(self, _): return lambda *_, **__: 0
        def png(self): return b""

    items, g = [], globals()
    with tempfile.TemporaryDirectory() as d:
        fake = {"connect": Port, "read": lambda: (list(items), 2, 1.0, [], seen.get("error")), "server": lambda: ("green", ""), "details": lambda tids: {},
                "usage": lambda now: None, "computer": lambda: (1, 1), "HUB": pathlib.Path(d) / "no", "OUTFIT": pathlib.Path(d) / "outfit", "THEME": pathlib.Path(d) / "theme", "POLL": 0.5}
        if sys.platform != "darwin":
            fake["Page"] = Blank
        real, real_time, old = {k: g[k] for k in fake}, time.time, sys.stdout
        g.update(fake)
        time.time = lambda: clock_.__setitem__(0, clock_[0] + .01) or clock_[0]
        sys.stdout = io.StringIO()
        try:
            run()
        except Stop:
            pass
        finally:
            sys.stdout, time.time = old, real_time
            g.update(real)
        saved = (pathlib.Path(d) / "outfit").read_text()
        assert dotted(pathlib.Path(d) / "theme")
        switch(pathlib.Path(d) / "theme")
        assert not dotted(pathlib.Path(d) / "theme")
    skies = [s.split()[-1] for s in sent if s.startswith(b"SKY")]
    assert skies[0] == b"0" and skies[-1] == b"1", skies  # hold B in the room
    worn = [s.decode().strip() for s in sent if s.startswith(b"SKIN")]
    moods = [s.decode().strip() for s in sent if s.startswith(b"MOOD")]
    today_ = skin_line(skin(datetime.now())).decode().strip()
    assert saved.startswith("plain "), saved
    first = worn[0]
    assert first == today_ and worn[-1] == "SKIN 0 " + saved.split()[1], worn  # after the timeout: the saved outfit again
    assert any(w.startswith(f"SKIN {HATS.index('cap')} ") for w in worn), worn  # the second visit tried the next hat
    assert "MOOD dress" in moods and b"SND ask %d\n" % VOLUME in sent and b"LOAD 0 0\n" in sent, moods
    assert moods[:5] == ["MOOD idle", "MOOD dress", "MOOD idle", "MOOD dress", "MOOD ask"], moods  # a question or a read error does not close the room, the timeout does


def test():
    db = sqlite3.connect(":memory:")
    db.executescript("""
      create table orchestration_v2_projection_threads(thread_id, title, payload_json, archived_at, deleted_at);
      create table orchestration_v2_projection_runs(thread_id, ordinal, status, completed_at, requested_at, payload_json);
      create table orchestration_v2_projection_messages(message_id, thread_id, role, created_at, payload_json);
      create table orchestration_v2_projection_runtime_requests(thread_id, status);
      create table orchestration_v2_projection_subagents(thread_id, status, started_at, completed_at);""")
    T = "2026-01-01T0%d:00:00.000Z"

    def add(name, status, pending=False, archived=None, **payload):
        db.execute("insert into orchestration_v2_projection_threads values(?,?,?,?,null)", (name, name, json.dumps(payload), archived))
        db.execute("insert into orchestration_v2_projection_runs values(?,1,'completed',?,?,'{}')", (name, T % 1, T % 1))
        db.execute("insert into orchestration_v2_projection_runs values(?,2,?,?,?,'{}')", (name, status, None if status == "running" else T % 3, T % 2))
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
    db.executemany("insert into orchestration_v2_projection_subagents values(?,?,?,?)", [("run", "running", None, None), ("child", "running", None, None),
                   ("run", "completed", None, T % 1), ("archived", "running", None, None)])
    assert subagents(db) == 2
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
        assert speech(m, args[1], "Operation Big Cat: x") == {"fail": ("site", "x"), "ask": ("ask", "Big Cat")}.get(m)
    assert mood([], ok, None, True) == "sleep"
    assert mood(one("running", 1), ok, None, True) == "work"
    for busy, touched, m, want in [(899, 9999, "wait", False), (901, 9999, "sleep", True), (901, 9999, "fail", False),
                                   (901, 9999, "ask", False), (901, 59, "sleep", False), (901, 61, "sleep", True)]:
        assert dims(10000, 10000 - busy, 10000 - touched, m) == want, (busy, touched, m)
    assert short("Operation Big Cat: x") == "Big Cat" and short("a: b") == "a: b"
    ids = ["a", "b", "c"]
    for before, button, after in [(("home", None), "A", ("list", "a")), (("home", None), "B", ("home", None)), (("list", "a"), "C", ("list", "b")), (("list", "c"), "C", ("list", "c")),
                                  (("list", "b"), "A", ("list", "a")), (("list", "a"), "A", ("home", None)), (("list", "b"), "B", ("thread", "b")), (("thread", "b"), "C", ("thread", "c")),
                                  (("thread", "b"), None, ("thread", "b")), (("thread", "b"), "B", ("list", "b")), (("thread", "gone"), "C", ("list", "a")), (("list", "gone"), None, ("list", "a"))]:
        assert move(*before, button, ids) == after, (before, button)
    assert move("list", None, "B", []) == ("home", None) and move("thread", "a", None, []) == ("list", None)
    assert gist(["ok\nEN: It `works`.", "EN: Old."]) == "It works." and gist(["## Hi [x](y)\nmore"]) == "Hi x" and gist([]) == ""
    for args, want in [(("command_execution", "", "", "Read the loop", "cat a.py"), "read"), (("command_execution", "", "", "Add the bar", "cat > bar.svg"), "draw"),
                       (("command_execution", "", "", "Update the README", "x README.md"), "write"), (("command_execution", "", "", "Fix it", "a.py b.md"), "code"),
                       (("command_execution", "", "", "", "pnpm test"), "test"), (("command_execution", "", "", "", "rg x"), "read"), (("dynamic_tool", "Read", "a.py", "", ""), "read"),
                       (("file_change", "", "spec.md", "", ""), "write"), (("dynamic_tool", "mcp__x__Edit", "a.ts", "", ""), "code"), (("web_search", "", "", "", ""), "web"),
                       (("dynamic_tool", "mcp__t3-code__preview_act", "", "", ""), "web"), (("dynamic_tool", "Skill", "", "", ""), None),
                       (("dynamic_tool", "Read", "a.PNG", "", ""), "look"), (("dynamic_tool", "Read", "a.svg", "", ""), "read"), (("dynamic_tool", "advisor", "", "", ""), "advice"), (("dynamic_tool", "mcp__t3-code__delegate_task", "", "", ""), "lead"),
                       (("dynamic_tool", "SendMessage", "", "", ""), "lead"), (("command_execution", "", "", "Fix it and test", "x\nCI=1 pnpm -C web test"), "test"), (("command_execution", "", "", "", "tools/sim/test.sh"), "test"),
                       (("command_execution", "", "", "", "rg pytest src"), "read")]:
        assert step(*args) == want, args
    t0 = when("2026-01-01T00:01:00.000Z")
    did = lambda tool, status="completed", at="00:58", kind="dynamic_tool": (kind, status, f"2026-01-01T00:{at}.000Z", tool, "a.py", "", "")
    assert job([did("Read", at="00:59"), did("Edit"), did("Edit"), did("Edit")], t0) == "code"  # one look at a file changes nothing
    assert job([did("Read", at="00:59"), did("Read"), did("Edit")], t0) == "read" and job([did("Read", at="00:20")], t0) == "think" and job([], t0) == "think"
    assert job([did("Read", at="00:20", status="running")], t0) == "read" and job([did("Read"), did("", "running", kind="subagent")], t0) == "lead"
    assert job([did("advisor", "running"), did("", "running", kind="subagent"), *[did("Read")] * 6], t0) == "advice"  # the session itself waits for the advisor
    assert job_line([]) == b"JOB 0\n" and job_line(["draw", "run", "read"]) == b"JOB 3 6 4\n"
    with tempfile.TemporaryDirectory() as d:
        f = pathlib.Path(d) / "sites"
        assert sites(f) == {}
        f.write_text("https://www.example.com/a\nhttp://shop.example.org\n\nnot-an-address\n")
        assert sites(f) == {"example": "https://www.example.com/a", "shop": "http://shop.example.org"}
    if sys.platform == "darwin":  # CI runs on Linux and skips this check
        p = Page(40, DAYLIGHT)
        assert len(p.wrap("one two three " * 20, 296, 3)) == 3 and all(p.width(x, OTHER) <= 296 for x in p.wrap("ทดสอบ" * 20, 296, 9))
    db.executescript("delete from orchestration_v2_projection_runs; delete from orchestration_v2_projection_subagents; delete from orchestration_v2_projection_threads;")
    noon = datetime(2026, 1, 1, 12).astimezone()
    z = lambda h: (noon + timedelta(hours=h - 12)).astimezone(timezone.utc).strftime("%Y-%m-%dT%H:%M:%S.000Z")
    for tid, kind, spans in [("a", None, [(9, 10, "completed"), (-1, 1, "completed"), (11, None, "running"), (-5, -4, "completed")]),
                             ("fork", "fork", [(9, 10, "completed")]), ("sub", "subagent", [(9, 10, "completed")])]:
        db.execute("insert into orchestration_v2_projection_threads values(?,?,?,null,null)", (tid, tid, json.dumps({"lineage": {"relationshipToParent": kind}})))
        for n, (start, end, status) in enumerate(spans):
            db.execute("insert into orchestration_v2_projection_runs values(?,?,?,?,?,?)", (tid, n, status, end and z(end), z(start), json.dumps({"startedAt": z(start)})))
    db.execute("insert into orchestration_v2_projection_subagents values('a','completed',?,?)", (z(9), z(10)))
    db.execute("insert into orchestration_v2_projection_subagents values('a','interrupted',?,null)", (z(9),))  # no end: not counted
    # 1 h done, 1 h after midnight, 1 h still running, 1 h in a fork, 1 h of a subagent
    assert abs(agent_hours(db, noon) - 5) < 1e-6, agent_hours(db, noon)
    bkk = lambda *t: datetime(*t, tzinfo=timezone(timedelta(hours=7)))
    # Sunrise and sunset in Bangkok, checked with the astral package
    for rise, dusk in [(bkk(2026, 3, 20, 6, 22, 34), bkk(2026, 3, 20, 18, 28, 37)), (bkk(2026, 6, 21, 5, 51, 45), bkk(2026, 6, 21, 18, 47, 45)),
                       (bkk(2026, 12, 29, 6, 40, 20), bkk(2026, 12, 29, 17, 59, 26))]:
        for t, night in [(rise - timedelta(minutes=2), True), (rise + timedelta(minutes=2), False), (dusk - timedelta(minutes=2), False), (dusk + timedelta(minutes=2), True)]:
            assert sky(t)["night"] == night, t
    assert sky(bkk(2026, 12, 29, 12, 20))["colors"] == NOON[2].split() and sky(bkk(2026, 12, 29, 0))["colors"] == NIGHT[2].split()
    assert dark(NIGHT[2][:6]) and not dark(NOON[2][:6]) and sky(bkk(2026, 12, 29, 6, 50))["colors"] != sky(bkk(2026, 12, 29, 17, 50))["colors"]
    assert [amount(n) for n in (0, 999, 1500, 425908635, 2.5e9)] == ["0", "999", "1.5K", "426M", "2.5B"]
    with tempfile.TemporaryDirectory() as d:
        f = pathlib.Path(d) / "u.json"
        now = datetime(2026, 1, 1, 12).astimezone()
        def put(day, read):
            t = dict.fromkeys(("uncachedInputTokens", "cachedInputTokens", "cacheCreationTokens", "outputTokens"), 1_000_000)
            f.write_text(json.dumps({"entries": [{"summary": {"readAt": read.isoformat(), "buckets": [{"day": day, "totals": t, "costUsd": 12.4}]}}]}))
        assert usage(now, f) is None
        put("2026-01-01", now)
        assert usage(now, f) == ("4.0M", "12", False)
        put("2026-01-01", now.replace(hour=9))
        assert usage(now, f) == ("4.0M", "12", True)  # old numbers say how old they are
        put("2025-12-31", now)
        assert usage(now, f) is None  # nothing for today is not zero
    pc = lambda *u: left(dict(zip(("five_hour", "seven_day"), [None if x is None else {"utilization": x} for x in u])))
    assert [pc(0, 100), pc(None, 45), pc(80, 10), pc(None, None), pc(0, 0)] == [0, 55, 20, None, 100]
    assert plan_order([("x@a", 9), ("t@a", 0), ("y@a", 80), ("g@a", 53), ("n@a", None)], "g@a big\nt@a\n\nbad") == [
        (True, 53), (False, 0), (False, 80), (False, 9)]
    assert [heavy(x) for x in [(79, 79), (80, 89.9), (90, 10)]] == [[], [("cpu", "y"), ("ram", "y")], [("cpu", "r")]]
    tue = datetime(2026, 12, 1)
    with tempfile.TemporaryDirectory() as d:
        f = pathlib.Path(d) / "new/outfit"
        assert outfit(f) is None
        go = lambda state, button, idle=0: press(state[0], None, state[1], button, idle, ids, tue, f)[::2]
        home = "home", None
        room = go(home, "H")
        assert room == ("dress", ("auto", "FF7FB0")) and not f.exists()
        hat = go(room, "A")
        assert hat == ("dress", ("plain", "FF7FB0")) and go(hat, "A")[1][0] == "cap"
        assert go(room, "B") == ("dress", ("bow", "35B36B"))  # out of Auto: the hat of the day, the next color
        assert change(("frog", PICKS[-1]), "B", tue) == ("frog", PICKS[0]) and change((HATS[-1], "9A5B33"), "A", tue) == ("auto", "9A5B33")
        assert go(hat, None, 29) == hat and go(hat, None, 31) == home and not f.exists()  # no save without C
        assert go(hat, "C") == home and outfit(f) == ("plain", "FF7FB0") and f.read_text() == "plain FF7FB0\n"
        assert go(home, "H") == hat  # the room opens with the saved choice
        assert wears(outfit(f), datetime(2026, 12, 25)) == ("plain", "FF7FB0")  # also on a feast day
        assert go(("dress", ("auto", "FF7FB0")), "C") == home and not f.exists()
        for day in (tue, datetime(2026, 12, 25), datetime(2027, 2, 6)):
            assert wears(None, day) == wears(("auto", "F4F4F4"), day) == skin(day)
        for broken in (b"", b"frog", b"crown FF7FB0", b"frog zz", b"\xff\xfe", b"a b c"):
            f.write_bytes(broken)
            assert outfit(f) is None, broken
        save(("frog", "FF7FB0"), pathlib.Path(d))  # it cannot write here: the job goes on
    assert move("home", None, "H", []) == ("dress", None) and move("dress", None, "A", ids) == ("dress", None)
    dress_run()
    class Port:  # a button that comes before the answer is kept
        lines = [b"BTN A\n", b"OK\n"]
        write = lambda self, data: None
        readline = lambda self: self.lines.pop(0)
    assert say(Port(), b"") == "OK" and PRESSED == ["A"]
    PRESSED.clear()
    wear = lambda *d: skin(datetime(*d))[0]
    assert [wear(2026, 12, d) for d in (19, 20, 26, 27, 30, 31)] == ["wizard", "santa", "santa", "cap", "frog", "party"]
    assert [wear(2027, *d) for d in ((1, 1), (1, 3), (1, 4), (1, 2), (1, 9), (1, 16), (2, 6), (4, 14), (11, 13))] == ["party", "party", "helmet", "party", "propeller", "wizard", "lunar", "flowers", "krathong"]
    assert {h for h, _ in WEEK} | {h for *_, h in FEASTS} | set(MOON.values()) | {"propeller", "plain"} == set(HATS)
    scene = pathlib.Path(__file__).parents[1] / "firmware/src/scene.h"
    if scene.exists():  # the board starts with these colors
        assert re.findall(r'^  \{"(\w+)", \d', scene.read_text(), re.M) == HATS
        pal = re.findall(r"0x([0-9A-F]{6})", scene.read_text())
        assert [[pal[n + k] for k in (0, 2, 8, 15, 10)] for n in (0, 16)] == [NOON[2].split(), NIGHT[2].split()]
    if scene.exists():
        assert re.search(r"enum Job \{(.*?), JOB_COUNT", scene.read_text())[1].count(",") + 1 == len(JOBS)
    for name, rows in ICONS.items():
        assert len({len(row) for row in rows}) == 1 and set("".join(rows)) <= set(PAINT) | set("#.L"), name
    print("ok")


if __name__ == "__main__":
    if "--test" in sys.argv:
        test()
    elif "--png" in sys.argv:
        items, *_, error = read()
        pathlib.Path(sys.argv[sys.argv.index("--png") + 1]).write_bytes(draw_list(items, server(), error, None, sky(datetime.now()), info=details([i[3] for i in items])))
    else:
        run()
