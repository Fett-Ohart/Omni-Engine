-- Treasures: treasures.txt says where they are. Everything they need, the
-- models, the picture and the sounds, is in this folder.

local places = {}   -- scene -> list of { kind, id, x, z, turn, holds }

local function read()
  local here
  local n = 0
  for line in (game.read("treasures.txt") .. "\n"):gmatch("(.-)\r?\n") do
    n = n + 1
    line = line:gsub("#.*", ""):gsub("^%s+", ""):gsub("%s+$", "")
    local function wrong(why) error("treasures.txt, line " .. n .. ": " .. why, 0) end
    local scene = line:match("^%[(.+)%]$")
    if scene then
      here = {}
      places[scene] = here
    elseif line ~= "" then
      if not here then wrong("first comes the scene, like [main]") end
      local kind = line:match("^%a+")
      local function numbers(word, count)
        local rest = line:match("%f[%a]" .. word .. "%s+(.*)")
        if not rest then return end
        local out = {}
        for one in rest:gmatch("%S+") do
          if #out == count or not tonumber(one) then break end
          out[#out + 1] = tonumber(one)
        end
        if #out < count then wrong(word .. " wants " .. count .. (count == 1 and " number" or " numbers")) end
        return table.unpack(out)
      end
      -- The line itself is its name in what is remembered, so moving one
      -- treasure doesn't bring the others back.
      local function put(k, x, z)
        here[#here + 1] = { kind = kind == "chest" and "chest" or "coin", id = line .. " " .. k, x = x, z = z, turn = numbers("turn", 1) or 0, holds = numbers("holds", 1) or 1 }
      end
      local x, z = numbers("at", 2)
      if (kind == "coin" or kind == "chest") and x then
        put(1, x, z)
      elseif kind == "coins" then
        local count = math.max(1, math.min(200, numbers("count", 1) or 5)) // 1
        local fx, fz = numbers("from", 2)
        local tx, tz = numbers("to", 2)
        local ax, az = numbers("around", 2)
        for k = 1, count do
          if fx and tx then
            local t = count > 1 and (k - 1) / (count - 1) or 0
            put(k, fx + (tx - fx) * t, fz + (tz - fz) * t)
          elseif ax then
            local a, far = k / count * 2 * math.pi, numbers("far", 1) or 2
            put(k, ax + math.sin(a) * far, az + math.cos(a) * far)
          else
            wrong("coins go from ... to ..., or around ...")
          end
        end
      else
        wrong("it is a coin at, a chest at, or coins")
      end
    end
  end
end
read()

saved.found = saved.found or {}
saved.count = saved.count or 0

local lying, chests = {}, {}   -- thing's name -> its place
local shown = 0                -- seconds the number stays
local flying = {}              -- "+5" on its way up

local function mark(p) return game.scene() .. ": " .. p.id end

local function count()
  return math.floor(game.value(game.setting("value")) or saved.count)
end

local function gain(n, x, y, z)
  local value = game.setting("value")
  if game.value(value) then game.value(value, game.value(value) + n) else saved.count = saved.count + n end
  shown = 3
  flying[#flying + 1] = { text = "+" .. math.floor(n), x = x, y = y, z = z, age = 0 }
  game.tell("treasures:found", { coins = n, now = count() })
end

local first = true
game.on("start", function()
  -- What was found stays found, so what it was worth has to stay too.
  local value = game.setting("value")
  if first and game.setting("keep") and saved.has and game.value(value) then game.value(value, saved.has) end
  first = false
  lying, chests, flying = {}, {}, {}
  for k, p in ipairs(places[game.scene()] or {}) do
    local found = saved.found[mark(p)]
    local y = game.ground(p.x, p.z)
    if p.kind == "chest" then
      local t = game.add("chest.glb", "chest_" .. k, p.x, y, p.z)
      t:turn_to(p.turn)
      if found then
        t:animate("open", false, 100)   -- so fast that it is open at once
      else
        t:usable(true)
        chests[t.name] = p
      end
    elseif not found then
      local t = game.add("coin.glb", "coin_" .. k, p.x, y, p.z)
      t:turn_to(k * 40)                 -- or they would all turn as one
      t:animate("spin")
      lying[t.name] = p
    end
  end
end)

game.on("used", function(e)
  local p = chests[e.thing]
  if not p then return end
  chests[e.thing] = nil
  saved.found[mark(p)] = true
  local t = game.thing(e.thing)
  t:usable(false)
  t:animate("open", false)
  game.sound("open.wav")
  local x, y, z = t:where()
  game.after(0.6, function() gain(p.holds, x, y + 0.9, z) end)
end)

game.on("frame", function(e)
  if game.setting("keep") then saved.has = game.value(game.setting("value")) end
  local x, y, z = game.player()
  for name, p in pairs(lying) do
    if (p.x - x) ^ 2 + (p.z - z) ^ 2 < 0.8 then
      local t = game.thing(name)
      local tx, ty, tz = t:where()
      if math.abs(ty - y) < 2 then
        lying[name] = nil
        saved.found[mark(p)] = true
        t:remove()
        game.sound("coin.wav", 80)
        gain(p.holds, tx, ty + 0.7, tz)
      end
    end
  end
  shown = math.max(0, shown - e.seconds)
  for k = #flying, 1, -1 do
    flying[k].age = flying[k].age + e.seconds
    if flying[k].age > 1 then table.remove(flying, k) end
  end
end)

game.on("draw", function()
  for _, f in ipairs(flying) do
    local x, y = game.on_screen(f.x, f.y + f.age * 0.5, f.z)
    if x then game.text(x - 100, y, f.text, { size = 30, bold = true, color = "#ffe08a", width = 200, align = "middle", alpha = math.min(1, (1 - f.age) * 3) }) end
  end
  if shown <= 0 or not game.setting("count") then return end
  local w = game.screen()
  local alpha = math.min(1, shown * 2)
  local text = tostring(count())
  local look = { size = 34, bold = true, alpha = alpha }
  local wide = game.text_size(text, look)
  game.box(w - wide - 108, 28, wide + 80, 60, { color = "#14101e", alpha = 0.7 * alpha, round = 30 })
  game.picture("coin.png", w - wide - 102, 34, 48, 48, { alpha = alpha })
  game.text(w - wide - 44, 39, text, look)
end)

game.command("treasures", "[again]: how many are left here; again puts them all back", function(again)
  if again == "again" then
    saved.found = {}
    game.run_command("plugin treasures again")
    return "They are back."
  end
  local coins, boxes = 0, 0
  for _ in pairs(lying) do coins = coins + 1 end
  for _ in pairs(chests) do boxes = boxes + 1 end
  return "Still to find: " .. coins .. " coins and " .. boxes .. " chests."
end)
