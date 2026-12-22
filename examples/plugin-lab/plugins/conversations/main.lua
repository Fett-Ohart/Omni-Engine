-- Conversations: talks/<name>.txt is what the thing called <name> says when
-- the player uses it. How to write one is in README.md.

local talks = {}

-- ------------------------------------------------------------ reading a file

local function trim(s) return (s:gsub("^%s+", ""):gsub("%s+$", "")) end

local function what_is(word)
  if word == "yes" then return true elseif word == "no" then return false end
  return tonumber(word) or word
end

-- "met and coins >= 5" becomes a list of small questions.
local function conditions(text, wrong)
  local out = {}
  for one in (text .. " and "):gmatch("(.-)%s+and%s+") do
    one = trim(one)
    local name, how, value = one:match("^([%w_%-]+)%s*([<>=~]=?)%s*(.+)$")
    if name then
      if not ({ ["<"] = 1, [">"] = 1, ["<="] = 1, [">="] = 1, ["="] = 1, ["~="] = 1 })[how] then wrong("it is <, >, <=, >=, = or ~=, not " .. how) end
      out[#out + 1] = { name = name, how = how, value = what_is(value) }
    else
      local no, only = one:match("^(not%s+)([%w_%-]+)$")
      only = only or one:match("^[%w_%-]+$")
      if not only then wrong("this isn't a question I know: " .. one) end
      out[#out + 1] = { name = only, how = no and "no" or "yes" }
    end
  end
  return out
end

local orders = { set = 2, add = 2, value = 2, send = 1, sound = 1, music = 1, shot = 1, wait = 1, scene = 1, mood = 2, animate = 2, command = 1, ["if"] = 1 }

local function read(name, text)
  local talk = { name = name, parts = {}, first = nil }
  local part
  local jumps = {}
  local n = 0
  for line in (text .. "\n"):gmatch("(.-)\r?\n") do
    n = n + 1
    local here = n
    local function wrong(why) error("talks/" .. name .. ".txt, line " .. here .. ": " .. why, 0) end
    line = trim(line)
    local function to(where)
      jumps[#jumps + 1] = { where = where, wrong = wrong }
      return where
    end
    if line == "" or line:sub(1, 1) == "#" then
      -- nothing
    elseif line:sub(1, 1) == ":" then
      local id = trim(line:sub(2))
      if id == "" or id == "end" or talk.parts[id] then wrong("a part needs a name of its own, and not end") end
      part = {}
      talk.parts[id] = part
      talk.first = talk.first or id
    else
      if not part then wrong("the first line is the name of a part, like : start") end
      if line:sub(1, 2) == "->" then
        part[#part + 1] = { go = to(trim(line:sub(3))) }
      elseif line:sub(1, 1) == "?" then
        local say, where = line:sub(2):match("^(.*)%->%s*(.-)$")
        if not say then wrong("an answer ends with where it goes, like ? Yes! -> happy") end
        local ask, rest = trim(say):match("^%[(.-)%]%s*(.*)$")
        local answer = { text = rest or trim(say), go = to(where), only = ask and conditions(ask, wrong) or {} }
        local last = part[#part]
        if last and last.answers then
          table.insert(last.answers, answer)
        else
          part[#part + 1] = { answers = { answer } }
        end
      elseif line:sub(1, 1) == "*" then
        local order, rest = trim(line:sub(2)):match("^(%S+)%s*(.*)$")
        if not orders[order or ""] then wrong("there is no order called " .. (order or "nothing")) end
        local it = { order = order, rest = rest }
        if order == "if" then
          local ask, where = rest:match("^(.-)%s*%->%s*(.+)$")
          if not ask then wrong("it goes like * if met -> again") end
          it.only, it.go = conditions(ask, wrong), to(where)
        else
          it.a, it.b = rest:match("^(%S+)%s*(.*)$")
          if not it.a or (orders[order] == 2 and it.b == "") then wrong("something is missing after " .. order) end
          if (order == "add" or order == "value" or order == "wait") and not tonumber(order == "wait" and it.a or it.b) then wrong(order .. " wants a number") end
        end
        part[#part + 1] = it
      else
        local who, mood, say = line:match("^([^:%(>]+)(%b())%s*:%s+(.+)$")
        if not who then who, say = line:match("^([^:%(>]+):%s+(.+)$") end
        mood = mood and mood:sub(2, -2)
        if mood and not ({ calm = 1, smile = 1, angry = 1, surprised = 1, sad = 1 })[mood] then wrong("a mood is calm, smile, angry, surprised or sad, not " .. mood) end
        part[#part + 1] = { who = who and trim(who), mood = mood, say = say or line:gsub("^>%s*", "") }
      end
    end
  end
  if not talk.first then error("talks/" .. name .. ".txt is empty", 0) end
  for _, j in ipairs(jumps) do
    if j.where ~= "end" and not talk.parts[j.where] then j.wrong("there is no part called " .. j.where) end
  end
  return talk
end

for _, file in ipairs(game.files("talks/")) do
  local name = file:match("^talks/(.+)%.txt$")
  if name then talks[name] = read(name, game.read(file)) end
end

-- ------------------------------------------------------------- what is known

saved.known = saved.known or {}

-- A value of the game (Project > Save data) wins over what talks remember.
local function known(name)
  local v = game.value(name)
  if v == nil then v = saved.known[name] end
  return v
end

local function holds(only)
  for _, q in ipairs(only) do
    local v = known(q.name)
    local yes
    if q.how == "yes" or q.how == "no" then
      yes = v ~= nil and v ~= false and v ~= 0
      if q.how == "no" then yes = not yes end
    elseif q.how == "=" then
      yes = v == q.value or (v == nil and q.value == false)
    elseif q.how == "~=" then
      yes = not (v == q.value or (v == nil and q.value == false))
    else
      local a, b = tonumber(v) or 0, tonumber(q.value) or 0
      yes = q.how == "<" and a < b or q.how == ">" and a > b or q.how == "<=" and a <= b or q.how == ">=" and a >= b
    end
    if not yes then return false end
  end
  return true
end

local function filled(text)
  return (text:gsub("{([%w_%-]+)}", function(name)
    local v = known(name)
    if v == true then return "yes" elseif v == false or v == nil then return "nothing" end
    if type(v) == "number" and v == math.floor(v) then v = math.floor(v) end
    return tostring(v)
  end))
end

-- ------------------------------------------------------------------- talking

local now  -- { talk, part, at, line, shown, answers, pick, wait }
local fresh = false

local function speaker(who)
  if not who then return nil end
  return game.thing(who) or game.thing(who:lower()) or game.thing((who:lower():gsub("%s+", "-")))
end

local function over()
  local name = now.talk.name
  now = nil
  game.hold_player(false)
  game.camera()
  game.tell("conversations:over", { name = name })
end

local function look_at(thing)
  local x, y, z = thing:where()
  if not x then return end
  local px, py, pz = game.player()
  if game.setting("turn") then thing:turn_to(math.deg(math.atan(px - x, pz - z))) end
  if not game.setting("close_up") then return end
  local head = game.setting("head")
  local dx, dz = px - x, pz - z
  local far = math.max(math.sqrt(dx * dx + dz * dz), 0.01)
  dx, dz = dx / far, dz / far
  local g = game.ground(x, z)
  -- Beside the player's shoulder, unless something is in the way.
  for _, side in ipairs { 1.1, -1.1, 0 } do
    local ex, ey, ez = x + dx * 2.4 + dz * side, math.max(y, g) + head + 0.1, z + dz * 2.4 - dx * side
    if side == 0 or not game.ray(x, ey, z, ex - x, 0, ez - z, 2.8, 0.1, thing.name) then
      game.camera(ex, ey, ez, x, math.max(y, g) + head * 0.9, z)
      return
    end
  end
end

local function obey(it)
  local o = it.order
  if o == "if" then
    if holds(it.only) then return it.go end
  elseif o == "set" then
    local v = what_is(it.b)
    if not (type(v) == "number" and game.value(it.a, v)) then saved.known[it.a] = v end
  elseif o == "add" then
    local v = (tonumber(known(it.a)) or 0) + tonumber(it.b)
    if not game.value(it.a, v) then saved.known[it.a] = v end
  elseif o == "value" then
    if not game.value(it.a, tonumber(it.b)) then print("the game has no value called " .. it.a) end
  elseif o == "send" then
    if not game.send(it.a, tonumber(it.b) or 0) then print("the game has no event called " .. it.a) end
  elseif o == "sound" then
    if not game.sound(it.a) then print("could not play the sound " .. it.a) end
  elseif o == "music" then game.music(it.a)
  elseif o == "shot" then game.tell("cameras:show", { shot = it.a, seconds = tonumber(it.b) })
  elseif o == "wait" then now.wait = tonumber(it.a)
  elseif o == "scene" then game.go(it.a)
  elseif o == "command" then game.run_command(it.rest)
  elseif o == "mood" or o == "animate" then
    local t = speaker(it.a)
    if t and o == "mood" then t:mood(it.b) elseif t then t:animate(it.b, false) end
  end
end

-- Goes on until there is something to read, to pick or to wait for.
local function go_on()
  for _ = 1, 1000 do
    local it = now.part[now.at]
    now.at = now.at + 1
    now.line, now.answers, now.wait = nil, nil, nil
    local go = it == nil and "end" or it.go
    if it and it.order then go = obey(it) end
    if go == "end" then return over() end
    if go then
      now.part, now.at = now.talk.parts[go], 1
    elseif now.wait then
      return
    elseif it.answers then
      local can = {}
      for _, a in ipairs(it.answers) do
        if holds(a.only) then can[#can + 1] = { text = filled(a.text), go = a.go } end
      end
      if #can > 0 then
        now.answers, now.pick = can, 1
        return
      end
    elseif it.say then
      now.line = { who = it.who, text = filled(it.say) }
      now.shown = 0
      now.long = utf8.len(now.line.text) or #now.line.text
      now.last = now.line
      local t = speaker(it.who)
      if t then
        look_at(t)
        if it.mood then t:mood(it.mood) end
        t:talk(now.long / math.max(game.setting("speed"), 10))
      end
      return
    end
  end
  error("talks/" .. now.talk.name .. ".txt goes round and round without a word", 0)
end

local function begin(name)
  -- A thing another plugin brought is called <plugin>:<name>.
  local talk = talks[name] or talks[tostring(name):match(":(.+)$") or name]
  if not talk or now then return false end
  now = { talk = talk, part = talk.parts[talk.first], at = 1 }
  fresh = true
  game.hold_player(true)
  game.tell("conversations:started", { name = name })
  go_on()
  return true
end

game.on("used", function(e) begin(e.thing) end)
game.on("conversations:start", function(e) begin(e.name) end)
game.on("start", function()
  if now then over() end
end)
game.command("talk", "<name>: start a conversation", function(name)
  if not name then
    local all = {}
    for k in pairs(talks) do all[#all + 1] = k end
    table.sort(all)
    return "There are: " .. table.concat(all, ", ")
  end
  return begin(name) and "Talking." or "There is no talks/" .. name .. ".txt, or somebody is talking already."
end)
game.command("forget", "conversations start from nothing again", function()
  saved.known = {}
  return "Everything said is forgotten."
end)

local function choose(step)
  if now and now.answers then now.pick = (now.pick - 1 + step) % #now.answers + 1 end
end
local function next_one()
  if not now or fresh then return end
  if now.answers then
    local a = now.answers[now.pick]
    now.part, now.at = now.talk.parts[a.go] or {}, 1
    if a.go == "end" then return over() end
    go_on()
  elseif now.line then
    if now.shown < now.long then now.shown = now.long else go_on() end
  end
end

game.on("key", function(e)
  if not now then return end
  local n = tonumber(e.key)
  if e.key == "enter" then next_one()
  elseif n and now.answers and now.answers[n] and not fresh then
    now.pick = n
    next_one()
  end
end)

game.on("frame", function(e)
  if not now then return end
  if now.wait then
    now.wait = now.wait - e.seconds
    if now.wait <= 0 then go_on() end
    return
  end
  if game.pressed("menu-up") then choose(-1) elseif game.pressed("menu-down") then choose(1) end
  if game.pressed("confirm") or game.pressed("use") then next_one() end
  fresh = false
  if now and now.line then
    local speed = game.setting("speed")
    now.shown = speed > 0 and math.min(now.shown + speed * e.seconds, now.long) or now.long
  end
end)

-- ------------------------------------------------------------------- drawing

local ink, paper, bright = "#f4f1ea", "#0f1b22", "#ffcf6b"

-- Three dots over the head of who is near enough to talk to.
local function hint()
  local px, _, pz = game.player()
  for name in pairs(talks) do
    local t = game.thing(name)
    if t and t:seen() then
      local x, y, z = t:where()
      local sx, sy = game.on_screen(x, math.max(y, game.ground(x, z)) + game.setting("head") + 0.45, z)
      if sx and (x - px) ^ 2 + (z - pz) ^ 2 < 2.2 ^ 2 then
        game.box(sx - 27, sy - 32, 54, 28, { color = "#f4f1ea", alpha = 0.95, round = 14 })
        game.line(sx - 3, sy - 7, sx, sy + 1, { color = "#f4f1ea", size = 6 })
        for i = -1, 1 do
          local up = math.max(0, math.sin(game.time() * 5 - i * 0.8)) * 3
          game.box(sx + i * 13 - 3.5, sy - 21.5 - up, 7, 7, { color = "#0f1b22", round = 3.5 })
        end
      end
    end
  end
end

game.on("draw", function()
  if not now then return hint() end
  local w, h = game.screen()
  local wide = math.min(900, w - 60)
  local x = (w - wide) / 2
  local line = now.line or (now.answers and now.last)
  if line then
    local _, tall = game.text_size(line.text, { size = 25, width = wide - 64 })
    tall = math.max(tall + 52, 120)
    local y = h - tall - 34
    game.box(x, y, wide, tall, { color = paper, alpha = 0.88, round = 18 })
    if line.who then
      local nw = game.text_size(line.who, { size = 22, bold = true })
      game.box(x + 24, y - 20, nw + 32, 38, { color = bright, round = 19 })
      game.text(x + 40, y - 14, line.who, { size = 22, bold = true, color = paper })
    end
    local shown = line.text
    if now.line and now.shown < now.long then
      shown = line.text:sub(1, (utf8.offset(line.text, math.floor(now.shown) + 1) or #line.text + 1) - 1)
    elseif now.line then
      local up = math.sin(game.time() * 5) * 3
      game.line(x + wide - 44, y + tall - 28 + up, x + wide - 36, y + tall - 20 + up, { color = bright, size = 3 })
      game.line(x + wide - 28, y + tall - 28 + up, x + wide - 36, y + tall - 20 + up, { color = bright, size = 3 })
    end
    game.text(x + 32, y + 30, shown, { size = 25, color = ink, width = wide - 64 })
    h = y - 34
  end
  if now.answers then
    local tall = 0
    for _, a in ipairs(now.answers) do
      local _, ah = game.text_size(a.text, { size = 23, width = wide - 110 })
      a.tall = ah + 18
      tall = tall + a.tall + 8
    end
    local y = h - tall
    for i, a in ipairs(now.answers) do
      local on = i == now.pick
      game.box(x + 40, y, wide - 40, a.tall, { color = on and bright or paper, alpha = on and 0.95 or 0.8, round = 12 })
      game.text(x + 58, y + 9, i .. "  " .. a.text, { size = 23, color = on and paper or ink, width = wide - 80 })
      y = y + a.tall + 8
    end
  end
end)
