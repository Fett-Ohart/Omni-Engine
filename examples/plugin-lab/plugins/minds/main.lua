-- Minds: what each character in minds.txt wants, most important first. It is a
-- behaviour tree written as an indented list. README.md explains the words.

local minds = {}

local function trim(s) return (s:gsub("^%s+", ""):gsub("%s+$", "")) end

-- What each word needs behind it: how many at least.
local groups = { first = 0, all = 0, ["not"] = 0, chance = 1, rest = 1 }
local deeds = {
  sees = 1, near = 2, far = 2, hears = 1, value = 3,
  go = 1, patrol = 1, chase = 1, flee = 1, follow = 1, wander = 0, home = 0, face = 1, wait = 0,
  say = 1, mood = 1, animate = 1, talk = 0, color = 1, sound = 1, send = 1, tell = 1, remember = 1, forget = 1, remembers = 1,
}

local function pieces(text)
  local out = {}
  for quoted, plain in (text:gsub('"([^"]*)"', function(q) return " \1" .. q:gsub(" ", "\2") .. " " end)):gmatch("(\1?)(%S+)") do
    out[#out + 1] = (quoted .. plain):gsub("[\1]", ""):gsub("\2", " ")
  end
  return out
end

do
  local n, mind, stack = 0, nil, {}
  for line in ((game.read("minds.txt") or "") .. "\n"):gmatch("(.-)\r?\n") do
    n = n + 1
    local function wrong(why) error("minds.txt, line " .. n .. ": " .. why, 0) end
    local deep = #line:match("^ *")
    if line:match("^%s*\t") then wrong("use spaces, not tabs") end
    line = trim(line)
    if line ~= "" and line:sub(1, 1) ~= "#" then
      local w = pieces(line)
      if deep == 0 then
        if w[2] then wrong("a mind begins with only the name of a thing; what it does comes under it, with spaces in front") end
        mind = { name = w[1], root = { word = "first", kids = {}, line = n }, speed = 2.5, sight = nil, clips = nil }
        minds[#minds + 1] = mind
        stack = { { deep = -1, node = mind.root } }
        -- The root's kids are as deep as the first of them.
      elseif not mind then wrong("a mind begins with the name of a thing, with no spaces in front")
      elseif w[1] == "clips" and #stack == 1 then
        mind.clips = { stand = w[2], walk = w[3], run = w[4] or w[3] }
      elseif w[1] == "speed" and #stack == 1 then
        mind.speed = tonumber(w[2]) or wrong("speed is a number")
      else
        while stack[#stack].deep >= deep do table.remove(stack) end
        local over = stack[#stack]
        if over.kids and over.kids ~= deep then wrong("this has a different number of spaces in front than the line it belongs with") end
        over.kids = deep
        local need = groups[w[1]] or deeds[w[1]]
        if not need then wrong("I don't know the word " .. w[1]) end
        if #w - 1 < need then wrong("something is missing after " .. w[1]) end
        if over.node.word ~= "root" and not over.node.kids then wrong(over.node.word .. " can't have anything under it") end
        local node = { word = w[1], w = w, line = n, kids = groups[w[1]] and {} or nil, memory = {} }
        if (w[1] == "chance" or w[1] == "rest") and not tonumber(w[2]) then wrong(w[1] .. " wants a number") end
        if (w[1] == "near" or w[1] == "far") and not tonumber(w[3]) then wrong(w[1] .. " <thing> wants a number for how far") end
        table.insert(over.node.kids, node)
        stack[#stack + 1] = { deep = deep, node = node }
      end
    end
  end
  local function check(node)
    if not node.kids then return end
    if #node.kids == 0 then error("minds.txt, line " .. node.line .. ": there is nothing under " .. node.word, 0) end
    if (node.word == "not" or node.word == "chance" or node.word == "rest") and #node.kids > 1 then error("minds.txt, line " .. node.line .. ": " .. node.word .. " takes one thing under it", 0) end
    for _, k in ipairs(node.kids) do check(k) end
  end
  for _, m in ipairs(minds) do check(m.root) end
end

-- ------------------------------------------------------------------- places

local function place(name)
  if name == "player" then return game.player() end
  local t = game.thing(name)
  if t then return t:where() end
end

local function flat(ax, az, bx, bz) return math.sqrt((ax - bx) ^ 2 + (az - bz) ^ 2) end

local function turned(from, to, most)
  local d = (to - from + 180) % 360 - 180
  return from + math.max(-most, math.min(most, d))
end

-- One step towards a place, around what stands in the way. There is no map of
-- the whole level here: it feels ahead, a little further to the sides each
-- time, and keeps to the side it chose. A maze will catch it.
local function walk(m, tx, tz, speed, seconds)
  local dx, dz = tx - m.x, tz - m.z
  local far = math.sqrt(dx * dx + dz * dz)
  if far < 0.05 then return true end
  local want = math.atan(dx, dz)
  m.feel = (m.feel or 0) - seconds
  if m.feel <= 0 then
    m.feel = 0.12
    local look = math.min(math.max(speed * 0.5, 1.2), far)
    local function open(turn, side)
      local a = want + turn * side
      return not game.ray(m.x, m.y + 0.4 - m.lift, m.z, math.sin(a), 0, math.cos(a), look, m.wide, m.name) and a or nil
    end
    local free = open(0, 1)
    if free then
      -- Past it; but round a corner the way may close again at once.
      m.clear = (m.clear or 0) + 1
      if m.clear > 3 then m.side = nil end
    else
      m.clear = 0
      local turns = { 0.4, 0.8, 1.2, 1.6, 2.1, 2.6 }
      if not m.side then
        for _, turn in ipairs(turns) do
          local side = open(turn, 1) and 1 or open(turn, -1) and -1
          if side then
            m.side = side
            break
          end
        end
      end
      for _, side in ipairs { m.side or 1, -(m.side or 1) } do
        for _, turn in ipairs(turns) do
          free = free or open(turn, side)
        end
        if free then
          m.side = side
          break
        end
      end
    end
    m.way = free
  end
  if not m.way then return false end
  local step = math.min(speed * seconds, far)
  m.x, m.z = m.x + math.sin(m.way) * step, m.z + math.cos(m.way) * step
  m.y = game.ground(m.x, m.z) + m.lift
  m.yaw = turned(m.yaw, math.deg(m.way), 540 * seconds)
  m.moving = speed
  return true
end

local function sees(m, name, far, wide)
  local x, y, z = place(name)
  if not x then return false end
  local d = flat(m.x, m.z, x, z)
  if d > far then return false end
  if d > 0.5 then
    local away = math.abs((math.deg(math.atan(x - m.x, z - m.z)) - m.yaw + 180) % 360 - 180)
    if away > wide / 2 then return false end
  end
  -- From its eyes to their chest; what it hits first is them or nobody.
  local ey, hy = m.y - m.lift + 1.4, y + 1.0
  local hit, _, _, _, what = game.ray(m.x, ey, m.z, x - m.x, hy - ey, z - m.z, math.max(d - 0.6, 0.01), 0, m.name)
  return not hit or what == name
end

-- --------------------------------------------------------------- the words

local yes, no, busy = "yes", "no", "busy"
local heard = {}  -- events of this frame

local did = {}
function did.sees(m, n, w) return sees(m, w[2], tonumber(w[3]) or 12, tonumber(w[4]) or 120) and yes or no end
function did.near(m, n, w)
  local x, _, z = place(w[2])
  return x and flat(m.x, m.z, x, z) <= tonumber(w[3]) and yes or no
end
function did.far(m, n, w)
  local x, _, z = place(w[2])
  return x and flat(m.x, m.z, x, z) > tonumber(w[3]) and yes or no
end
function did.hears(m, n, w) return heard[w[2]] and yes or no end
function did.value(m, n, w)
  local v, b = game.value(w[2]) or 0, tonumber(w[4]) or 0
  local how = w[3]
  return (how == "<" and v < b or how == ">" and v > b or how == "=" and v == b or how == "<=" and v <= b or how == ">=" and v >= b) and yes or no
end
function did.remember(m, n, w) m.known[w[2]] = true return yes end
function did.forget(m, n, w) m.known[w[2]] = nil return yes end
function did.remembers(m, n, w) return m.known[w[2]] and yes or no end

local function reach(m, x, z, speed, near, seconds, own, name)
  if not x then return no end
  if flat(m.x, m.z, x, z) <= near then return yes end
  -- Something solid is reached when it is right in front.
  if name and flat(m.x, m.z, x, z) < 6 then
    local _, _, _, _, what = game.ray(m.x, m.y - m.lift + 0.4, m.z, x - m.x, 0, z - m.z, 0.8, 0, m.name)
    if what == name then
      m.face = { x, z }
      return yes
    end
  end
  -- Not getting any closer for a while is a no, so the next thing gets its turn.
  local d = flat(m.x, m.z, x, z)
  if not own.best or d < own.best - 0.2 then own.best, own.stuck = d, 0 else own.stuck = own.stuck + seconds end
  if not walk(m, x, z, speed, seconds) or own.stuck > 6 then
    own.best = nil
    return no
  end
  return busy
end

function did.go(m, n, w, s)
  local x, _, z = place(w[2])
  if tonumber(w[2]) then x, z = tonumber(w[2]), tonumber(w[3]) end
  return reach(m, x, z, tonumber(w[tonumber(w[2]) and 4 or 3]) or m.speed, 0.3, s, n.memory, w[2])
end
function did.home(m, n, w, s) return reach(m, m.homeX, m.homeZ, tonumber(w[2]) or m.speed, 0.3, s, n.memory) end
function did.patrol(m, n, w, s)
  local own = n.memory
  -- Where it was on its round survives what came in between.
  m.round_at = m.round_at or {}
  local at = m.round_at[n] or 2
  if own.pause then
    own.pause = own.pause - s
    if own.pause > 0 then return busy end
    own.pause = nil
  end
  local got = reach(m, place(w[at]), select(3, place(w[at])), m.speed, 0.3, s, own, w[at])
  if got ~= busy then
    m.round_at[n] = at < #w and at + 1 or 2
    own.best = nil
    own.pause = got == yes and 0.8 or 0.2
  end
  return busy
end
function did.chase(m, n, w, s)
  local x, _, z = place(w[2])
  local got = reach(m, x, z, tonumber(w[3]) or m.speed * 1.6, tonumber(w[4]) or 1.5, s, n.memory)
  if got == yes then m.face = { x, z } end
  return got
end
did.follow = function(m, n, w, s)
  local x, _, z = place(w[2])
  if not x then return no end
  -- Never done: it keeps them company.
  if flat(m.x, m.z, x, z) > (tonumber(w[3]) or 3) then walk(m, x, z, tonumber(w[4]) or m.speed * 1.3, s) else m.face = { x, z } end
  return busy
end
function did.flee(m, n, w, s)
  local x, _, z = place(w[2])
  if not x then return no end
  local d = flat(m.x, m.z, x, z)
  if d >= (tonumber(w[3]) or 10) then return yes end
  local ax, az = (m.x - x) / math.max(d, 0.01), (m.z - z) / math.max(d, 0.01)
  walk(m, m.x + ax * 5, m.z + az * 5, tonumber(w[4]) or m.speed * 1.8, s)
  return busy
end
function did.wander(m, n, w, s)
  local own = n.memory
  if own.pause then
    own.pause = own.pause - s
    if own.pause <= 0 then own.pause = nil end
    return busy
  end
  if not own.x then
    local a, r = math.random() * 2 * math.pi, math.sqrt(math.random()) * (tonumber(w[2]) or 6)
    own.x, own.z = m.homeX + math.sin(a) * r, m.homeZ + math.cos(a) * r
  end
  if reach(m, own.x, own.z, m.speed * 0.7, 0.3, s, own) ~= busy then own.x, own.best, own.pause = nil, nil, 1 + math.random() * 3 end
  return busy
end
function did.face(m, n, w)
  local x, _, z = place(w[2])
  if not x then return no end
  m.face = { x, z }
  local away = math.abs((math.deg(math.atan(x - m.x, z - m.z)) - m.yaw + 180) % 360 - 180)
  return away < 8 and yes or busy
end
function did.wait(m, n, w, s)
  n.memory.left = (n.memory.left or tonumber(w[2]) or 1) - s
  return n.memory.left > 0 and busy or yes
end
function did.say(m, n, w)
  m.says, m.saysFor = w[2], tonumber(w[3]) or 2.5
  m.thing:talk(m.saysFor * 0.6)
  return yes
end
function did.mood(m, n, w)
  if not ({ calm = 1, smile = 1, angry = 1, surprised = 1, sad = 1 })[w[2]] then error("minds.txt, line " .. n.line .. ": a mood is calm, smile, angry, surprised or sad", 0) end
  m.thing:mood(w[2], tonumber(w[3]) or 3)
  return yes
end
function did.animate(m, n, w) m.thing:animate(w[2], false) m.clip = w[2] return yes end
function did.color(m, n, w) m.thing:color(w[2]) return yes end
function did.sound(m, n, w) game.sound(w[2], tonumber(w[3])) return yes end
function did.send(m, n, w) game.send(w[2], tonumber(w[3])) return yes end
function did.tell(m, n, w) game.tell(w[2], { by = m.name, name = w[3], shot = w[3], seconds = tonumber(w[4]) }) return yes end

-- ------------------------------------------------------------------ the tree

-- What was under way below a node is over: next time it starts anew.
local function drop(node)
  node.memory = {}
  if node.kids then
    for _, k in ipairs(node.kids) do drop(k) end
  end
end

local function think(m, node, s)
  local word = node.word
  if word == "first" or word == "not" then
    -- From the top every time, so something more important takes over at once.
    for i, k in ipairs(node.kids) do
      local got = think(m, k, s)
      if word == "not" then return got == yes and no or got == no and yes or busy end
      if got ~= no then
        if node.memory.at and node.memory.at ~= i then drop(node.kids[node.memory.at]) end
        node.memory.at = got == busy and i or nil
        return got
      end
      if node.memory.at == i then
        drop(k)
        node.memory.at = nil
      end
    end
    return no
  elseif word == "all" then
    -- Questions are asked again every time; deeds that are done stay done.
    local own = node.memory
    own.done = own.done or {}
    for i, k in ipairs(node.kids) do
      if not own.done[i] then
        local got = think(m, k, s)
        if got == no then
          drop(node)
          return no
        end
        if got == busy then return busy end
        if not k.asks then own.done[i] = true end
      end
    end
    drop(node)
    return yes
  elseif word == "chance" then
    if node.memory.go == nil then node.memory.go = math.random(100) <= tonumber(node.w[2]) end
    local got = node.memory.go and think(m, node.kids[1], s) or no
    if got ~= busy and node.memory.go then drop(node) end
    return got
  elseif word == "rest" then
    -- At most once in so many seconds.
    if (m.rests[node] or 0) > m.time then return no end
    local got = think(m, node.kids[1], s)
    if got == yes then m.rests[node] = m.time + tonumber(node.w[2]) end
    return got
  end
  local got = did[word](m, node, node.w, s)
  if got ~= no and not node.asks then m.thought = table.concat(node.w, " ") end
  if got ~= busy then node.memory = {} end
  return got
end

local asking = { sees = 1, near = 1, far = 1, value = 1, remembers = 1 }
local function mark(node)
  if not node.kids then
    node.asks = asking[node.word] ~= nil
    return node.asks
  end
  local all = true
  for _, k in ipairs(node.kids) do all = mark(k) and all end
  node.asks = all and node.word ~= "chance" and node.word ~= "rest"
  return node.asks
end
for _, m in ipairs(minds) do mark(m.root) end

-- ------------------------------------------------------------------- playing

local still = {}  -- who somebody talks to: they stand still

game.on("start", function()
  still = {}
  for _, m in ipairs(minds) do
    m.thing = game.thing(m.name)
    drop(m.root)
    m.known, m.rests, m.time, m.round_at, m.says, m.clip = {}, {}, 0, nil, nil, nil
    if m.thing then
      m.x, m.y, m.z = m.thing:where()
      m.lift = m.y - game.ground(m.x, m.z)
      m.yaw = m.thing:facing()
      m.homeX, m.homeZ, m.wide = m.x, m.z, 0.3
    end
  end
end)
game.on("event", function(e) heard[e.name] = true end)
game.on("used", function(e) heard[e.thing] = true end)
game.on("conversations:started", function(e) still[e.name] = true end)
game.on("conversations:over", function(e) still[e.name] = nil end)

game.on("frame", function(e)
  local s = e.seconds
  for _, m in ipairs(minds) do
    if m.thing and m.thing:there() then
      m.time = m.time + s
      m.moving, m.face = nil, nil
      if still[m.name] then
        m.thought = "talks"
        m.yaw = m.thing:facing()
      else
        local x, z, yaw = m.x, m.z, m.yaw
        think(m, m.root, s)
        if m.face then m.yaw = turned(m.yaw, math.deg(math.atan(m.face[1] - m.x, m.face[2] - m.z)), 360 * s) end
        if m.x ~= x or m.z ~= z then m.thing:move_to(m.x, m.y, m.z) end
        if m.yaw ~= yaw then m.thing:turn_to(m.yaw) end
      end
      if m.clips then
        local clip = not m.moving and m.clips.stand or m.moving > m.speed * 1.2 and m.clips.run or m.clips.walk
        if clip and clip ~= m.clip then
          m.thing:animate(clip, true, 1, 0.25)
          m.clip = clip
        end
      end
      if m.says then
        m.saysFor = m.saysFor - s
        if m.saysFor <= 0 then m.says = nil end
      end
    end
  end
  heard = {}
end)

local thoughts = false
game.on("draw", function()
  local all = thoughts or game.setting("thoughts")
  for _, m in ipairs(minds) do
    if m.thing and m.x and (m.says or all) then
      local x, y = game.on_screen(m.x, m.y - m.lift + 2.1, m.z)
      if x then
        if m.says then
          local w, h = game.text_size(m.says, { size = 22, width = 320 })
          game.box(x - w / 2 - 14, y - h - 22, w + 28, h + 14, { color = "#fbf7ee", alpha = 0.95, round = 14 })
          game.line(x - 5, y - 9, x, y - 1, { color = "#fbf7ee", size = 6 })
          game.text(x - w / 2, y - h - 15, m.says, { size = 22, color = "#0f1b22", width = w + 1, align = "middle" })
        end
        if all then
          local t = m.name .. ": " .. (m.thought or "nothing")
          local w = game.text_size(t, { size = 17 })
          game.box(x - w / 2 - 8, y + 2, w + 16, 26, { color = "#0f1b22", alpha = 0.75, round = 6 })
          game.text(x - w / 2, y + 5, t, { size = 17, color = "#7fe3d4" })
        end
      end
    end
  end
end)

game.command("thoughts", "show above everyone's head what they are doing, on or off", function()
  thoughts = not thoughts
  return thoughts and "On." or "Off."
end)
