# @name Pixovue
# @desc Pixel dashboard
# @version 0.3.0
# @needs secret
# @secret token label="Device token" help="Register a clock in Pixovue" hosts=api.pixovue.com
# @config night bool "Automatic night mode" default=true
# @config night_start text "Night starts (HH:MM)" default="00:00"
# @config night_end text "Night ends (HH:MM)" default="07:00"
# @config night_wake_sec number "Night display wake duration" default=120 min=30 max=900 unit=s
# @config base text "HTTPS API URL" default="https://api.pixovue.com"

import json
import secret
import string

# Parse UTC ISO timestamps into seconds. The API emits UTC only.
def epoch(s)
  if type(s) != "string" return nil end
  var m = re.match("^(\\d\\d\\d\\d)-(\\d\\d)-(\\d\\d)T(\\d\\d):(\\d\\d):(\\d\\d)(\\.\\d+)?Z$", s)
  if m == nil return nil end
  var y = int(m[1])
  var mo = int(m[2])
  var d = int(m[3])
  if y < 1970 || y > 2100 || mo < 1 || mo > 12 || d < 1 || d > 31 || int(m[4]) > 23 || int(m[5]) > 59 || int(m[6]) > 59 return nil end
  var days = 0
  var yr = 1970
  while yr < y
    days += (yr % 4 == 0 && (yr % 100 != 0 || yr % 400 == 0)) ? 366 : 365
    yr += 1
  end
  var months = [31,28,31,30,31,30,31,31,30,31,30,31]
  if y % 4 == 0 && (y % 100 != 0 || y % 400 == 0) months[1] = 29 end
  if d > months[mo-1] return nil end
  for i: 0..(mo-1)
    if i < mo-1 days += months[i] end
  end
  return (days + d - 1) * 86400 + int(m[4]) * 3600 + int(m[5]) * 60 + int(m[6])
end

def valid_text(s, limit)
  return type(s) == "string" && size(s) > 0 && size(s) <= limit && re.match("^[ -~]+$",s) != nil
end

def color(s)
  if type(s) != "string" || size(s) != 7 || re.match("^#[0-9A-Fa-f]+$",s) == nil return nil end
  var result = 0
  var hex = "0123456789ABCDEF"
  for i: 1..6
    var n = string.find(hex, s[i])
    if n < 0 n = string.find("0123456789abcdef",s[i]) end
    if n < 0 return nil end
    result = result * 16 + n
  end
  return result
end

def two(n)
  return n < 10 ? "0" + str(n) : str(n)
end

class Pixovue
  var base, modes, mode, pages, idx, revision, config_rev
  var offsets, offsets_until, auto_night, daytime_mode, scheduled_night, night_start, night_end, night_wake_sec, night_override_until, night_pause_restore
  var pending, serial, next_poll, delay, due, paused, select_until, long_press, press_woke, queued_step, visible
  var label, value, tint, status, alerts, seen, ack, alert_end, current_alert, alert_count
  var glyphs, layout_key, layout_rects, layout_builds

  def init()
    self.base = store.get("base","https://api.pixovue.com")
    self.modes = ["standard","market","environment","developer","night"]
    self.mode = 0
    self.daytime_mode = 0
    self.scheduled_night = false
    self.auto_night = store.get("night",true)
    self.night_start = self.local_minutes(store.get("night_start","00:00"))
    self.night_end = self.local_minutes(store.get("night_end","07:00"))
    self.night_wake_sec = store.get("night_wake_sec",120)
    if type(self.night_wake_sec) != "int" || self.night_wake_sec < 30 || self.night_wake_sec > 900 self.night_wake_sec = 120 end
    self.night_override_until = 0
    self.night_pause_restore = false
    self.offsets = []
    self.offsets_until = -1
    self.pages = []
    self.idx = 0
    self.revision = -1
    self.config_rev = -1
    self.pending = false
    self.serial = 0
    self.next_poll = 0
    self.delay = 60
    self.due = 0
    self.paused = false
    self.select_until = 0
    self.long_press = false
    self.press_woke = false
    self.queued_step = 0
    self.visible = false
    self.label = "PIXOVUE"
    self.value = "--"
    self.tint = 0xF0F4F8
    self.status = ""
    self.alerts = []
    self.seen = store.get("seen", [])
    self.ack = store.get("ack", [])
    self.alert_end = 0
    self.current_alert = nil
    self.alert_count = 0
    self.glyphs = {
      "A":"010101111101101", "B":"110101110101110", "C":"011100100100011", "D":"110101101101110", "E":"111100110100111", "F":"111100110100100", "G":"011100101101011", "H":"101101111101101", "I":"111010010010111", "J":"001001001101010", "K":"101101110101101", "L":"100100100100111", "M":"101111111101101", "N":"101111111111101", "O":"010101101101010", "P":"110101110100100", "Q":"010101101111011", "R":"110101110101101", "S":"011100010001110", "T":"111010010010010", "U":"101101101101111", "V":"101101101101010", "W":"101101111111101", "X":"101101010101101", "Y":"101101010010010", "Z":"111001010100111",
      "0":"111101101101111", "1":"010110010010111", "2":"110001010100111", "3":"110001010001110", "4":"101101111001001", "5":"111100110001110", "6":"011100111101111", "7":"111001010010010", "8":"111101111101111", "9":"111101111001110",
      ".":"00001", ":":"01010", "!":"11101", "-":"000000111000000", "+":"000010111010000", "/":"001001010100100", "%":"101001010100101", "$":"010111110011010", "~":"000000011110000", "?":"110001010000010", "&":"010101010101011", " ":"000000000000000"
    }
    self.layout_key = nil
    self.layout_rects = []
    self.layout_builds = 0
  end

  def local_minutes(value)
    var m = re.match("^(\\d\\d):(\\d\\d)$",value)
    if m == nil || int(m[1]) > 23 || int(m[2]) > 59 return nil end
    return int(m[1])*60+int(m[2])
  end

  def set_mode(mode)
    self.mode = mode
    self.pages = []
    self.idx = 0
    self.serial += 1
    self.next_poll = 0
    self.queued_step = 0
  end

  def wake_night()
    if !self.scheduled_night return end
    self.night_override_until = now_ms() + self.night_wake_sec * 1000
    if self.mode == 4
      var resume = self.daytime_mode
      if resume < 0 || resume > 3 resume = 0 end
      self.set_mode(resume)
      self.paused = false
    end
  end

  def check_night()
    if !self.auto_night || hour() < 0 || self.night_start == nil || self.night_end == nil || self.night_start == self.night_end return end
    var local = hour()*60+minute()
    var is_night = self.night_start < self.night_end ? local >= self.night_start && local < self.night_end : local >= self.night_start || local < self.night_end
    if is_night && !self.scheduled_night
      self.daytime_mode = self.mode == 4 ? 0 : self.mode
      self.scheduled_night = true
      self.night_override_until = 0
      self.night_pause_restore = self.paused
      if self.current_alert != nil && self.current_alert.find("severity") != "critical" self.current_alert = nil end
      self.set_mode(4)
    elif !is_night && self.scheduled_night
      self.scheduled_night = false
      self.night_override_until = 0
      self.paused = self.night_pause_restore
      self.select_until = 0
      self.set_mode(self.daytime_mode)
    elif is_night && self.scheduled_night && self.night_override_until > 0 && now_ms() >= self.night_override_until
      self.night_override_until = 0
      self.paused = self.night_pause_restore
      self.select_until = 0
      if self.current_alert != nil && self.current_alert.find("severity") != "critical" self.current_alert = nil end
      self.set_mode(4)
    end
  end

  def setup()
    self.loop()
  end

  def fail(auth)
    self.delay = auth ? 300 : self.delay * 2
    if self.delay > 900 self.delay = 900 end
    self.next_poll = now_ms() + self.delay * 1000
    self.status = auth ? "AUTH" : "OFFLINE"
  end

  def poll()
    if self.pending return end
    if re.match("^https://", self.base) == nil || !secret.allows("token",self.base)
      self.fail(true)
      return
    end
    self.pending = true
    self.serial += 1
    var seq = self.serial
    var wanted = self.modes[self.mode]
    var url = self.base + "/v1/device/feed?mode=" + wanted
    var id = http.get(url, def(body, code)
      self.pending = false
      if seq != self.serial || wanted != self.modes[self.mode]
        self.next_poll = 0
        return
      end
      if code != 200 || body == nil || size(body) > 6144
        self.fail(code == 401 || code == 403)
        return
      end
      try
        if !self.apply_feed(json.load(body), wanted)
          self.fail(false)
          return
        end
      except ..
        self.fail(false)
        return
      end
      self.status = ""
    end, {"headers":{"Authorization":"Bearer {secret:token}"},"timeout":10,"cap":6145})
    if id == nil
      self.pending = false
      self.fail(false)
    end
  end

  def apply_feed(feed, wanted)
    if feed.find("schemaVersion") != 1 || feed.find("mode") != wanted return false end
    var rev = feed.find("revision")
    var cfg = feed.find("configRevision")
    if type(rev) != "int" || type(cfg) != "int" || rev < self.revision || cfg < self.config_rev return false end
    var poll_after = feed.find("pollAfterSec")
    if type(poll_after) != "int" || poll_after < 60 || poll_after > 900 return false end
    var raw = feed.find("pages")
    var notices = feed.find("alerts")
    if size(raw) > 16 || size(notices) > 5 || epoch(feed.find("serverTime")) == nil return false end
    var times=feed.find("clockOffsets")
    var until=epoch(times.find("validUntil"))
    var offsets=[]
    for key: ["tokyoMinutes","newYorkMinutes","londonMinutes"]
      var offset=times.find(key)
      if type(offset)!="int" || offset < -720 || offset > 840 return false end
      offsets.push(offset)
    end
    if until==nil return false end
    var pages = []
    for p: raw
      var id = p.find("id")
      var label = p.find("label")
      var value = p.find("value")
      var tint = color(p.find("color"))
      var quality = p.find("quality")
      var fresh = epoch(p.find("freshUntil"))
      var expires = epoch(p.find("expiresAt"))
      var duration = p.find("durationSec")
      if !valid_text(id,48) || !valid_text(label,12) || !valid_text(value,12) || tint == nil || fresh == nil || expires == nil return false end
      if quality != "ok" && quality != "delayed" && quality != "closed" && quality != "stale" && quality != "unavailable" return false end
      if type(duration) != "int" || duration < 3 || duration > 15 || expires < fresh || type(p.find("estimate")) != "bool" return false end
      pages.push({"id":id,"label":label,"value":value,"color":tint,"quality":quality,"fresh":fresh,"expires":expires,"duration":duration,"estimate":p.find("estimate")})
    end
    var checked = []
    for a: notices
      var id = a.find("id")
      var created = epoch(a.find("createdAt"))
      var expires = epoch(a.find("expiresAt"))
      var sev = a.find("severity")
      if !valid_text(id,64) || !valid_text(a.find("label"),12) || !valid_text(a.find("value"),12) || created == nil || expires == nil return false end
      if sev != "info" && sev != "warn" && sev != "critical" return false end
      checked.push({"id":id,"label":a.find("label"),"value":a.find("value"),"severity":sev,"created":created,"expires":expires})
    end
    var current = size(self.pages) > 0 ? self.pages[self.idx].find("id") : ""
    self.idx = 0
    if size(pages) > 0
      for i: 0..(size(pages)-1)
        if pages[i].find("id") == current self.idx = i end
      end
    end
    self.pages = pages
    if size(self.pages) > 0 && self.queued_step != 0
      var offset = self.queued_step % size(self.pages)
      if offset < 0 offset += size(self.pages) end
      self.idx = (self.idx + offset) % size(self.pages)
      self.queued_step = 0
    end
    self.offsets=offsets
    self.offsets_until=until
    self.alerts = checked
    self.revision = rev
    self.config_rev = cfg
    self.delay = 60
    self.next_poll = now_ms() + poll_after * 1000
    self.due = now_ms() + (size(self.pages) > 0 ? self.pages[self.idx].find("duration") * 1000 : 5000)
    self.alert_count = 0
    return true
  end

  def contains(values, id)
    for v: values
      if v == id return true end
    end
    return false
  end

  def alert_step()
    var t = now_ms()
    var utc = epoch_ms() < 0 ? -1 : int(epoch_ms()/1000)
    if self.current_alert != nil && t >= self.alert_end
      var id = self.current_alert.find("id")
      self.seen.push(id)
      if size(self.seen) > 32 self.seen.remove(0) end
      self.ack.push(id)
      if size(self.ack) > 5 self.ack.remove(0) end
      store.set("seen",self.seen)
      store.set("ack",self.ack)
      self.current_alert = nil
    end
    if self.current_alert != nil || !self.visible || self.alert_count >= 3 || utc < 0 return end
    for sev: ["critical","warn","info"]
      if self.mode == 4 && sev != "critical" continue end
      for a: self.alerts
        if a.find("severity") == sev && !self.contains(self.seen,a.find("id")) && a.find("created") <= utc && a.find("expires") > utc
          self.current_alert = a
          self.alert_end = t + 5000
          self.alert_count += 1
          return
        end
      end
    end
  end

  def send_acks()
    if size(self.ack) == 0 || self.pending || !secret.allows("token",self.base) return end
    self.pending = true
    var ids = []
    for ack_id: self.ack ids.push(ack_id) end
    var id = http.post(self.base + "/v1/device/acks", json.dump({"ids":ids}), def(body, code)
      self.pending = false
      if code == 204
        var remaining = []
        for pending_id: self.ack
          if !self.contains(ids,pending_id) remaining.push(pending_id) end
        end
        self.ack = remaining
        store.set("ack",self.ack)
      end
    end, {"headers":{"Authorization":"Bearer {secret:token}","Content-Type":"application/json"},"timeout":10})
    if id == nil self.pending = false end
  end

  def step(n)
    if size(self.pages) == 0
      self.queued_step += n
      return
    end
    self.idx = (self.idx + n + size(self.pages)) % size(self.pages)
    self.due = now_ms() + self.pages[self.idx].find("duration") * 1000
  end

  def loop()
    var t = now_ms()
    self.check_night()
    if t >= self.next_poll && !self.pending self.poll() end
    self.alert_step()
    if t >= self.next_poll - 50000 && t % 10000 < 1000 self.send_acks() end
    if self.select_until > 0 && t < self.select_until
      self.label = "MODE"
      self.value = ["STANDARD","MARKET","ENVIRONMENT","DEVELOPER","NIGHT"][self.mode]
      self.tint = 0x26B9D1
      return
    end
    if self.current_alert != nil
      self.label = self.current_alert.find("label")
      self.value = self.current_alert.find("value")
      self.tint = 0xF5B942
      return
    end
    if size(self.pages) > 0 && !self.paused && t >= self.due self.step(1) end
    if size(self.pages) == 0 || self.mode == 4 || self.pages[self.idx].find("id") == "clock.local"
      self.label = self.status == "" ? "TIME" : self.status
      self.value = hour() < 0 ? "--" : two(hour()) + ":" + two(minute())
      self.tint = 0xF0F4F8
      return
    end
    var p = self.pages[self.idx]
    var utc = epoch_ms() < 0 ? -1 : int(epoch_ms()/1000)
    if p.find("id")=="clock.world"
      self.label="WORLD"
      self.value="--"
      self.tint=0xF0F4F8
      if utc>=0 && utc < self.offsets_until && size(self.offsets)==3
        var zone=int(t/5000)%3
        var minutes=(int(utc/60)+self.offsets[zone]+1440)%1440
        self.label=["TOKYO","NY","LONDON"][zone]
        self.value=two(int(minutes/60))+":"+two(minutes%60)
      end
      return
    end
    self.label = p.find("label")
    self.value = p.find("value")
    self.tint = p.find("color")
    if utc < 0 || utc >= p.find("expires") || p.find("quality") == "unavailable"
      self.value = "--"
      self.tint = 0x777777
    elif utc >= p.find("fresh") || p.find("quality") == "stale"
      self.label = "!" + self.label
      self.tint = 0x777777
    elif p.find("quality") == "closed"
      self.label = "CL " + self.label
    elif p.find("quality") == "delayed"
      self.label = "D " + self.label
    end
    if p.find("estimate") self.value = "~" + self.value end
  end

  def on_show()
    self.visible = true
  end

  def on_hide()
    self.visible = false
    self.select_until = 0
    self.current_alert = nil
    self.long_press = false
    self.press_woke = false
    self.queued_step = 0
  end

  def on_knob(event)
    if event == "press"
      self.long_press = false
      self.press_woke = self.scheduled_night && self.mode == 4
      if self.scheduled_night self.wake_night() end
      return true
    elif event == "long"
      self.long_press = true
      if self.scheduled_night self.wake_night() end
      self.select_until = now_ms() + 5000
      return true
    elif event == "release"
      if !self.long_press && !self.press_woke self.paused = !self.paused end
      self.press_woke = false
      return true
    elif event == "left" || event == "right"
      var direction = event == "left" ? -1 : 1
      if self.select_until > now_ms()
        if self.scheduled_night self.wake_night() end
        var mode_count = self.scheduled_night ? 4 : size(self.modes)
        self.mode = (self.mode + direction + mode_count) % mode_count
        self.daytime_mode = self.mode
        self.set_mode(self.mode)
        self.select_until = now_ms() + 5000
      else
        if self.scheduled_night self.wake_night() end
        self.step(direction)
      end
      return true
    end
    return false
  end

  def on_button(button)
    if button == "select"
      var was_sleeping = self.scheduled_night && self.mode == 4
      if self.scheduled_night
        self.wake_night()
      end
      if !was_sleeping self.paused = !self.paused end
      self.press_woke = false
      return true
    elif button == "left" || button == "right"
      if self.scheduled_night self.wake_night() end
      self.step(button == "left" ? -1 : 1)
      return true
    end
    return false
  end

  def on_button_event(button, event)
    if event == "press"
      if button == "select" return true end
      return self.on_button(button)
    elif button == "select" && event == "release"
      self.on_button(button)
    end
    return false
  end

  def glyph_width(ch)
    if ch == "." || ch == ":" || ch == "!" return 1 end
    if ch == " " return 2 end
    return 3
  end

  def glyph_pattern(ch)
    var pattern = self.glyphs.find(ch)
    if pattern == nil pattern = self.glyphs.find("?") end
    return pattern
  end

  def line_width(value, sx, gap)
    var result = 0
    var count = size(value)
    if count == 0 return 0 end
    for i: 0..(count-1)
      result += self.glyph_width(value[i]) * sx
    end
    return result + (count - 1) * gap
  end

  def add_text_rects(value, x, y, sx, sy, gap, ink)
    var cursor = x
    var count = size(value)
    if count == 0 return end
    for i: 0..(count-1)
      var ch = value[i]
      var pattern = self.glyph_pattern(ch)
      var gw = self.glyph_width(ch)
      for row: 0..4
        var run = -1
        for col: 0..(gw-1)
          var on = false
          if gw == 1
            on = pattern[row] == "1"
          elif pattern[row*3+col] == "1"
            on = true
          end
          if on && run < 0
            run = col
          elif !on && run >= 0
            self.layout_rects.push([cursor+run*sx,y+row*sy,(col-run)*sx,sy,ink])
            run = -1
          end
        end
        if run >= 0 self.layout_rects.push([cursor+run*sx,y+row*sy,(gw-run)*sx,sy,ink]) end
      end
      cursor += gw*sx + gap
    end
  end

  def label_split(value, max_width)
    var count = size(value)
    if count < 2 return nil end
    var best = nil
    var best_score = 2147483647
    var best_word = false
    for i: 1..(count-1)
      var left = value[0..(i-1)]
      var right = value[i..(count-1)]
      var word = left[size(left)-1] == " " || right[0] == " "
      if word
        while size(left) > 0 && left[size(left)-1] == " "
          if size(left) == 1 left = "" else left = left[0..(size(left)-2)] end
        end
        while size(right) > 0 && right[0] == " "
          if size(right) == 1 right = "" else right = right[1..(size(right)-1)] end
        end
      end
      if size(left) == 0 || size(right) == 0 continue end
      var left_width = self.line_width(left,1,1)
      var right_width = self.line_width(right,1,1)
      if left_width > max_width || right_width > max_width continue end
      var score = left_width > right_width ? left_width-right_width : right_width-left_width
      if (word && !best_word) || (word == best_word && score < best_score)
        best = [left,right]
        best_score = score
        best_word = word
      end
    end
    return best
  end

  def prepare_layout()
    var label = string.toupper(self.label)
    var value = string.toupper(self.value)
    var key = label + "|" + value + "|" + str(self.tint)
    if key == self.layout_key return end
    self.layout_key = key
    self.layout_rects = []
    self.layout_builds += 1

    # Prefer large horizontally adjacent text. Keep one physical-pixel gap
    # between glyphs, and at least two columns between label and value.
    for value_sx: [3,2,1]
      var value_width = self.line_width(value,value_sx,1)
      var value_x = width()-1-value_width
      for label_sx: [2,1]
        var label_width = self.line_width(label,label_sx,1)
        if label_width + value_width + 4 > width() continue end
        var value_sy = value_sx >= 2 ? 3 : 2
        var value_y = value_sx >= 2 ? 0 : 3
        self.add_text_rects(label,1,3,label_sx,2,1,0xAAB6C5)
        self.add_text_rects(value,value_x,value_y,value_sx,value_sy,1,self.tint)
        return
      end
      var left_width = value_x-3
      var lines = self.label_split(label,left_width)
      if lines != nil
        var value_sy = value_sx >= 2 ? 3 : 2
        var value_y = value_sx >= 2 ? 0 : 3
        self.add_text_rects(lines[0],1,2,1,1,1,0xAAB6C5)
        self.add_text_rects(lines[1],1,8,1,1,1,0xAAB6C5)
        self.add_text_rects(value,value_x,value_y,value_sx,value_sy,1,self.tint)
        return
      end
    end

    # Last resort: preserve the full label and value on two rows.
    var label_gap = 1
    if self.line_width(label,1,label_gap) > width() label_gap = 0 end
    var label_width = self.line_width(label,1,label_gap)
    var label_x = (width()-label_width)/2
    var value_sx = self.line_width(value,2,1) <= width()-2 ? 2 : 1
    var value_gap = 1
    if self.line_width(value,value_sx,value_gap) > width() value_gap = 0 end
    var value_width = self.line_width(value,value_sx,value_gap)
    self.add_text_rects(label,label_x,0,1,1,label_gap,0xAAB6C5)
    self.add_text_rects(value,(width()-value_width)/2,6,value_sx,2,value_gap,self.tint)
  end

  def draw()
    clear()
    self.prepare_layout()
    for rect: self.layout_rects
      rect_fill(rect[0],rect[1],rect[2],rect[3],rect[4])
    end
  end
end

return Pixovue()
