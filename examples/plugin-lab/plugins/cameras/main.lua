-- Cameras: the shots in cameras.txt. How to write one is in README.md.

local shots, order = {}, {}

local function trim(s) return (s:gsub("^%s+", ""):gsub("%s+$", "")) end
local known = { stand = 1, follow = 1, behind = 1, up = 1, side = 1, around = 1, far = 1, turn = 1, look = 1, when = 1, stay = 1, glide = 1, first = 1, walls = 1, soft = 1 }

local function point(text)
  local x, y, z = text:match("^(%-?[%d%.]+)%s+(%-?[%d%.]+)%s+(%-?[%d%.]+)$")
  if x then return { tonumber(x), tonumber(y), tonumber(z) } end
  local name, up = text:match("^(.-)%s+up%s+(%-?[%d%.]+)$")
  return { name = name or text, up = tonumber(up or 1) }
end

do
  local n, shot = 0, nil
  for line in ((game.read("cameras.txt") or "") .. "\n"):gmatch("(.-)\r?\n") do
    n = n + 1
    line = trim(line)
    local function wrong(why) error("cameras.txt, line " .. n .. ": " .. why, 0) end
    local name = line:match("^%[(.+)%]$")
    if name then
      if shots[name] then wrong("there are two shots called " .. name) end
      shot = { name = name, whens = {} }
      shots[name] = shot
      order[#order + 1] = shot
    elseif line ~= "" and line:sub(1, 1) ~= "#" then
      local key, value = line:match("^(%w+)%s*=%s*(.+)$")
      if not key or not known[key] then wrong("I don't know this: " .. line) end
      if not shot then wrong("a shot begins with its name, like [overview]") end
      if key == "when" then
        local w = {}
        for s in value:gmatch("%S+") do w[#w + 1] = s end
        local wants = ({ near = 3, used = 2, event = 2, key = 2, start = 1, always = 1, talking = 1 })[w[1]]
        if not wants or #w < wants then wrong("when is near <thing> <how far>, used <thing>, event <name>, key <key>, start, talking or always") end
        if w[1] == "near" and not tonumber(w[3]) then wrong("near <thing> wants a number for how far") end
        shot.whens[#shot.whens + 1] = w
      elseif key == "stand" or key == "follow" or key == "around" or key == "look" then
        shot[key] = point(value)
      elseif key == "walls" then shot.walls = value == "yes"
      else
        shot[key] = tonumber(value) or wrong(key .. " is a number")
      end
    end
  end
  for _, s in ipairs(order) do
    if (s.stand and 1 or 0) + (s.follow and 1 or 0) + (s.around and 1 or 0) ~= 1 then error("cameras.txt: the shot " .. s.name .. " needs one of stand, follow or around", 0) end
  end
end

-- ------------------------------------------------------------------- places

local function place(p)
  if p[1] then return p[1], p[2], p[3] end
  if p.name == "player" then
    local x, y, z = game.player()
    return x, y + p.up, z
  end
  local t = game.thing(p.name)
  if not t then return nil end
  local x, y, z = t:where()
  return x, y + p.up, z
end

local function mix(a, b, t) return a + (b - a) * t end

-- Where a shot has the camera now, and what it looks at.
local function aim(s, seconds)
  local x, y, z, lx, ly, lz
  if s.stand then
    x, y, z = place(s.stand)
    lx, ly, lz = place(s.look or { name = "player", up = 1 })
  elseif s.follow then
    lx, ly, lz = place(s.follow)
    if not lx then return nil end
    local yaw
    if s.follow.name == "player" then
      local dx, _, dz = game.look()
      yaw = math.atan(dx, dz)
    else
      yaw = math.rad(game.thing(s.follow.name):facing())
    end
    local back, side = s.behind or 5, s.side or 0
    x = lx - math.sin(yaw) * back + math.cos(yaw) * side
    y = ly + (s.up or 1.5)
    z = lz - math.cos(yaw) * back - math.sin(yaw) * side
    if s.look then lx, ly, lz = place(s.look) end
  else
    lx, ly, lz = place(s.around)
    if not lx then return nil end
    s.angle = (s.angle or 0) + math.rad(s.turn or 20) * seconds
    x, y, z = lx + math.sin(s.angle) * (s.far or 8), ly + (s.up or 3), lz + math.cos(s.angle) * (s.far or 8)
    if s.look then lx, ly, lz = place(s.look) end
  end
  if not x or not lx then return nil end
  -- Soft: behind what it follows by some tenths of a second.
  if s.soft and s.soft > 0 and s.was then
    local t = 1 - math.exp(-seconds / s.soft)
    x, y, z = mix(s.was[1], x, t), mix(s.was[2], y, t), mix(s.was[3], z, t)
    lx, ly, lz = mix(s.was[4], lx, t), mix(s.was[5], ly, t), mix(s.was[6], lz, t)
  end
  s.was = { x, y, z, lx, ly, lz }
  if not s.stand then
    if s.walls ~= false then
      -- In front of a wall rather than behind it.
      local dx, dy, dz = x - lx, y - ly, z - lz
      local far = math.sqrt(dx * dx + dy * dy + dz * dz)
      local skip = (s.follow or s.around).name
      local hit = far > 0.1 and game.ray(lx, ly, lz, dx, dy, dz, far, 0.2, skip)
      if hit then
        local t = math.max(hit - 0.2, 0.3) / far
        x, y, z = lx + dx * t, ly + dy * t, lz + dz * t
      end
    end
    y = math.max(y, game.ground(x, z) + 0.3)
  end
  return x, y, z, lx, ly, lz
end

-- --------------------------------------------------------------- which shot

local on, from, glide, since = nil, nil, 0, 0  -- the shot, the picture before it, how long to glide
local talking = false

local function wake(s, seconds) s.left = seconds or s.stay or 4 end

local function moment(kind, what)
  for _, s in ipairs(order) do
    for _, w in ipairs(s.whens) do
      if w[1] == kind and (w[2] == what or not w[2]) then wake(s) end
    end
  end
end

game.on("used", function(e) moment("used", e.thing) end)
game.on("event", function(e) moment("event", e.name) end)
game.on("start", function()
  on, from = nil, nil
  for _, s in ipairs(order) do s.left, s.was, s.angle = nil, nil, nil end
  moment("start")
end)
game.on("conversations:started", function() talking = true end)
game.on("conversations:over", function() talking = false end)
game.on("cameras:show", function(e)
  if e.shot == "none" then
    for _, s in ipairs(order) do s.left = nil end
  elseif shots[e.shot] then
    wake(shots[e.shot], e.seconds)
  else
    print("there is no shot called " .. tostring(e.shot))
  end
end)
game.on("cameras:shake", function(e) game.shake(e.much or 0.3, e.seconds or 0.4) end)

local function wanted(s)
  if s.left then return true end
  for _, w in ipairs(s.whens) do
    if w[1] == "always" or (w[1] == "talking" and talking) then return true end
    if w[1] == "near" then
      local t = game.thing(w[2])
      if t then
        local x, _, z = t:where()
        local px, _, pz = game.player()
        -- A little further to leave than to enter, or it flickers at the edge.
        local far = tonumber(w[3]) + (on == s and 0.5 or 0)
        if (x - px) ^ 2 + (z - pz) ^ 2 < far * far then return true end
      end
    end
  end
  return false
end

-- --------------------------------------------------------------- photo mode

local photo

local function toggle_photo()
  if photo then
    photo = nil
    game.typing(false)
    game.hud(true)
    game.camera()
    on, from = nil, nil
    return
  end
  local x, y, z = game.eye()
  local dx, dy, dz = game.look()
  photo = { x = x, y = y, z = z, yaw = math.atan(dx, dz), tilt = math.asin(math.max(-1, math.min(1, dy))), help = true }
  game.typing(true)
  game.hud(false)
end

game.on("key", function(e)
  if photo then
    if e.key == "escape" or e.key == game.setting("photo_key") then toggle_photo()
    elseif e.key == "h" then photo.help = not photo.help end
    return
  end
  if e.key == game.setting("photo_key") then toggle_photo() end
  moment("key", e.key)
end)

local function fly(seconds)
  local function axis(plus, minus) return (game.key(plus) and 1 or 0) - (game.key(minus) and 1 or 0) end
  local fast = (game.key("shift") and 12 or 4) * seconds
  photo.yaw = photo.yaw + axis("left", "right") * 1.2 * seconds
  photo.tilt = math.max(-1.4, math.min(1.4, photo.tilt + axis("up", "down") * 1.0 * seconds))
  local fx, fy, fz = math.sin(photo.yaw) * math.cos(photo.tilt), math.sin(photo.tilt), math.cos(photo.yaw) * math.cos(photo.tilt)
  local ahead, side = axis("w", "s") * fast, axis("a", "d") * fast
  photo.x = photo.x + fx * ahead + math.cos(photo.yaw) * side
  photo.y = math.max(photo.y + fy * ahead + axis("e", "q") * fast, game.ground(photo.x, photo.z) + 0.2)
  photo.z = photo.z + fz * ahead - math.sin(photo.yaw) * side
  game.camera(photo.x, photo.y, photo.z, photo.x + fx, photo.y + fy, photo.z + fz)
end

-- ------------------------------------------------------------------- playing

game.on("frame", function(e)
  if photo then return fly(e.seconds) end
  local best
  for _, s in ipairs(order) do
    if s.left then
      s.left = s.left - e.seconds
      if s.left <= 0 then s.left = nil end
    end
    if wanted(s) and (not best or (s.first or 0) > (best.first or 0)) then best = s end
  end
  if best ~= on then
    if best then best.was = nil end
    -- From where the picture is now, wherever that is.
    from = from and from.now or nil
    if not from then
      local x, y, z = game.eye()
      local dx, dy, dz = game.look()
      from = { x, y, z, x + dx * 6, y + dy * 6, z + dz * 6 }
    end
    glide, since = (best or on).glide or game.setting("glide"), 0
    on = best
  end
  if not on and not from then return end
  since = since + e.seconds
  local x, y, z, lx, ly, lz
  if on then
    x, y, z, lx, ly, lz = aim(on, e.seconds)
    if not x then return end
  else
    x, y, z = game.eye()
    local dx, dy, dz = game.look()
    lx, ly, lz = x + dx * 6, y + dy * 6, z + dz * 6
  end
  if since < glide then
    local t = since / glide
    t = t * t * (3 - 2 * t)
    x, y, z = mix(from[1], x, t), mix(from[2], y, t), mix(from[3], z, t)
    lx, ly, lz = mix(from[4], lx, t), mix(from[5], ly, t), mix(from[6], lz, t)
  elseif not on then
    from = nil
    game.camera()
    return
  end
  from.now = { x, y, z, lx, ly, lz }
  game.camera(x, y, z, lx, ly, lz)
end)

game.on("draw", function()
  if not photo or not photo.help then return end
  local w, h = game.screen()
  game.text(0, h - 46, "WASD fly   E Q up and down   arrows look   Shift faster   H hide this   " .. game.setting("photo_key"):upper() .. " back", { size = 20, alpha = 0.85, width = w, align = "middle" })
end)

game.command("shot", "<name> [seconds]: show a shot from cameras.txt; none ends it", function(name, seconds)
  if not name then
    local all = {}
    for _, s in ipairs(order) do all[#all + 1] = s.name end
    return "There are: " .. table.concat(all, ", ")
  end
  if name ~= "none" and not shots[name] then return "There is no shot called " .. name .. "." end
  game.tell("cameras:show", { shot = name, seconds = tonumber(seconds) })
end)
game.command("photo", "photo mode, on or off", function() toggle_photo() end)
game.command("shake", "[how much] [seconds]: the camera shakes", function(much, seconds) game.shake(tonumber(much) or 0.3, tonumber(seconds) or 0.5) end)
