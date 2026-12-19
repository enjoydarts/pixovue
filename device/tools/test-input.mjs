import { spawnSync } from 'node:child_process';
import { mkdtemp, readFile, rm, writeFile } from 'node:fs/promises';
import { tmpdir } from 'node:os';
import { join } from 'node:path';

const berry = process.argv[2];
if (!berry)
  throw new Error('Usage: node device/tools/test-input.mjs /path/to/berry');

// Supply the host functions used by the input state machine and a deterministic
// clock. The script itself is the same Berry source installed on the TC002.
const globals = String.raw`
var test_t = 0
var test_hour = 1
var test_rects = []
def now_ms() return test_t end
def hour() return test_hour end
def minute() return 0 end
def clear() test_rects = [] end
def width() return 52 end
def height() return 16 end
def rect_fill(x, y, w, h, color)
  assert(x >= 0 && y >= 0 && w > 0 && h > 0 && x + w <= 52 && y + h <= 16)
  test_rects.push([x,y,w,h,color])
  return true
end
class TestStore
  def get(key, fallback)
    if key == "night_wake_sec" return 120 end
    return fallback
  end
end
class TestRe
  def match(pattern, value)
    if value == "00:00" return [value,"00","00"] end
    if value == "07:00" return [value,"07","00"] end
    if value == "2026-12-19T00:00:00Z" return [value,"2026","12","19","00","00","00"] end
    return [value]
  end
end
var store = TestStore()
var re = TestRe()
var http, secret, epoch_ms, font, text_ink_width, text
`;

const assertions = String.raw`
var app = Pixovue()
app.check_night()
assert(app.mode == 4 && app.scheduled_night)

# First knob press wakes rotation; the matching release must not pause it.
assert(app.on_knob("press"))
assert(app.mode == 0 && !app.paused)
assert(app.on_knob("release"))
assert(!app.paused)
assert(app.night_override_until == 120000)

# A turn while the first request is pending is applied to the arriving feed.
test_t = 5000
assert(app.on_knob("right"))
assert(app.queued_step == 1 && app.night_override_until == 125000)
var stamp = "2026-12-19T00:00:00Z"
var feed = {"schemaVersion":1,"revision":1,"configRevision":1,"mode":"standard","pollAfterSec":60,"serverTime":stamp,"clockOffsets":{"tokyoMinutes":540,"newYorkMinutes":-300,"londonMinutes":0,"validUntil":stamp},"alerts":[],"pages":[{"id":"clock.local","label":"TIME","value":"01:00","color":"#F0F4F8","quality":"ok","freshUntil":stamp,"expiresAt":stamp,"durationSec":5,"estimate":false},{"id":"weather.current","label":"WEATHER","value":"--","color":"#F0F4F8","quality":"unavailable","freshUntil":stamp,"expiresAt":stamp,"durationSec":5,"estimate":false}]}
assert(app.apply_feed(feed,"standard"))
assert(app.idx == 1 && app.queued_step == 0)
assert(app.on_button("left"))
assert(app.idx == 0)

# Ordinary press while awake toggles pause; the override still expires.
assert(app.on_knob("press"))
assert(app.on_knob("release"))
assert(app.paused)
test_t = 125001
app.check_night()
assert(app.mode == 4 && app.night_override_until == 0)

# The physical middle button gives the same first-press wake behavior.
assert(app.on_button_event("select", "press"))
assert(app.mode == 4)
app.on_button_event("select", "release")
assert(app.mode == 0 && !app.paused)

# Long knob press opens mode selection even in the scheduled night window.
assert(app.on_knob("press"))
assert(app.on_knob("long"))
assert(app.on_knob("right"))
assert(app.mode == 1)
assert(app.on_knob("release"))
assert(!app.paused)

# Daylight resumes the selected daytime mode and normal controls.
test_hour = 7
app.check_night()
assert(!app.scheduled_night && app.mode == 1)
assert(app.on_button("select"))
assert(app.paused)
assert(app.on_button("select"))
assert(!app.paused)

# Drawing uses bounded native 52x16 rectangles and caches unchanged content.
app.label = "USDJPY"
app.value = "161.79"
app.tint = 0xFFAA00
app.draw()
assert(size(test_rects) > 0 && app.layout_builds == 1)
for rect: test_rects
  assert(rect[0] >= 0 && rect[1] >= 0 && rect[2] > 0 && rect[3] > 0)
  assert(rect[0] + rect[2] <= 52 && rect[1] + rect[3] <= 16)
end
app.draw()
assert(app.layout_builds == 1)
app.label = "TOPIX DAY"
app.value = "4095.1"
app.draw()
assert(app.layout_builds == 2)
for rect: test_rects
  assert(rect[0] >= 0 && rect[1] >= 0 && rect[2] > 0 && rect[3] > 0)
  assert(rect[0] + rect[2] <= 52 && rect[1] + rect[3] <= 16)
end
app.label = "HELLOWORLD12"
app.value = "123456789012"
app.draw()
for rect: test_rects
  assert(rect[0] >= 0 && rect[1] >= 0 && rect[2] > 0 && rect[3] > 0)
  assert(rect[0] + rect[2] <= 52 && rect[1] + rect[3] <= 16)
end
print("Berry knob and night override tests passed")
`;

const script = await readFile(
  new URL('../awtrix-ng/pixovue.be', import.meta.url),
  'utf8',
);
const runnable = script
  .replace(/^import secret\s*$/m, '')
  .replace(/return Pixovue\(\)\s*$/, '');
const directory = await mkdtemp(join(tmpdir(), 'pixovue-input-'));
try {
  const path = join(directory, 'test.be');
  await writeFile(path, globals + runnable + assertions);
  const result = spawnSync(berry, [path], { stdio: 'inherit' });
  if (result.error) throw result.error;
  if (result.status !== 0) process.exitCode = result.status ?? 1;
} finally {
  await rm(directory, { recursive: true, force: true });
}
