-- The command window. Every plugin can add commands with game.command; the
-- ones here work in any game. Turn this plugin off before you give a game to
-- players who shouldn't have them.

local open, line, at = false, "", 0  -- at: letters before the cursor
local log, back, past, pick = {}, 0, {}, 0
local size = 20

local function add(text, color)
  for one in (tostring(text) .. "\n"):gmatch("(.-)\n") do log[#log + 1] = { text = one, color = color } end
  while #log > 300 do table.remove(log, 1) end
  back = 0
end

-- ------------------------------------------------------------------ typing

local function bytes(n) return (utf8.offset(line, n + 1) or #line + 1) - 1 end
local function put(text)
  local b = bytes(at)
  line = line:sub(1, b) .. text .. line:sub(b + 1)
  at = at + (utf8.len(text) or 0)
end
local function cut(from, to)  -- letters from + 1 .. to
  line = line:sub(1, bytes(from)) .. line:sub(bytes(to) + 1)
  at = from
end

-- What the word at the end could become: a command, then names of the game.
local function guesses()
  local start, word = line:match("^(.-)(%S*)$")
  local from = {}
  if start == "" then
    for _, c in ipairs(game.commands()) do from[#from + 1] = c.name end
  else
    for _, list in ipairs { game.things(), game.scenes(), game.values() } do
      for _, n in ipairs(list) do from[#from + 1] = n end
    end
  end
  local out = {}
  for _, n in ipairs(from) do
    if n:sub(1, #word) == word and not n:find(" ") then out[#out + 1] = n end
  end
  table.sort(out)
  return out, start, word
end

local function complete()
  local all, start = guesses()
  if #all == 0 then return end
  local same = all[1]
  for _, n in ipairs(all) do
    while n:sub(1, #same) ~= same do same = same:sub(1, -2) end
  end
  line = start .. same .. (#all == 1 and " " or "")
  at = utf8.len(line) or #line
  if #all > 1 then add(table.concat(all, "   "), "#7fe3d4") end
end

local function run()
  local now = line:gsub("^%s+", ""):gsub("%s+$", "")
  line, at, pick = "", 0, 0
  if now == "" then return end
  if past[#past] ~= now then past[#past + 1] = now end
  add("> " .. now, "#ffcf6b")
  local answer = game.run_command(now)
  if answer ~= "" then add(answer) end
end

local function remember(step)
  if #past == 0 then return end
  pick = math.max(0, math.min(#past, pick + step))
  line = pick == 0 and "" or past[#past + 1 - pick]
  at = utf8.len(line) or #line
end

local function toggle()
  open = not open
  game.typing(open)
  if open and #log == 0 then add("Type help for what there is. Tab finishes a word, up brings back an earlier line.", "#7fe3d4") end
end

game.on("key", function(e)
  local k = e.key
  if k == game.setting("key") then return toggle() end
  if not open then return end
  if k == "escape" then toggle()
  elseif k == "enter" then run()
  elseif k == "tab" then complete()
  elseif k == "backspace" and at > 0 then cut(at - 1, at)
  elseif k == "delete" and at < (utf8.len(line) or 0) then cut(at, at + 1)
  elseif k == "left" then at = math.max(0, at - 1)
  elseif k == "right" then at = math.min(utf8.len(line) or 0, at + 1)
  elseif k == "home" then at = 0
  elseif k == "end" then at = utf8.len(line) or 0
  elseif k == "up" then remember(1)
  elseif k == "down" then remember(-1)
  elseif k == "page_up" then back = math.min(back + 8, math.max(0, #log - 5))
  elseif k == "page_down" then back = math.max(back - 8, 0)
  end
end)
game.on("typed", function(e)
  if open and e.text ~= game.setting("key") then put(e.text) end
end)
game.on("printed", function(e) add(e.plugin .. ": " .. e.text, "#9fb0b8") end)

-- ----------------------------------------------------------------- commands

local names, numbers = false, false

local function spot(a, b, c)
  if a == "player" or (a and game.thing(a)) then
    if a == "player" then return game.player() end
    return game.thing(a):where()
  end
  local x, y, z = tonumber(a), tonumber(b), tonumber(c)
  if x and y and not z then return x, game.ground(x, y), y end
  if x and y and z then return x, y, z end
end
local function short(...)
  local out = {}
  for _, n in ipairs { ... } do out[#out + 1] = string.format("%.1f", n) end
  return table.concat(out, " ")
end

game.command("help", "[word]: the commands, or those with a word in them", function(word)
  local out = {}
  for _, c in ipairs(game.commands()) do
    if not word or c.name:find(word, 1, true) or c.help:find(word, 1, true) then out[#out + 1] = c.name .. "  " .. c.help end
  end
  table.sort(out)
  return #out > 0 and table.concat(out, "\n") or "Nothing with " .. word .. " in it."
end)
game.command("clear", "empty this window", function()
  log = {}
  return ""
end)
game.command("things", "[word]: the things in this scene and where they are", function(word)
  local out = {}
  for _, n in ipairs(game.things()) do
    if not word or n:find(word, 1, true) then out[#out + 1] = n .. "  " .. short(game.thing(n):where()) end
  end
  return #out > 0 and table.concat(out, "\n") or "None."
end)
game.command("where", "where you are", function() return short(game.player()) .. " in " .. game.scene() end)
game.command("go", "<thing>, or x z, or x y z: be there", function(a, b, c)
  local x, y, z = spot(a, b, c)
  if not x then return "Go where? A thing's name, or numbers." end
  local yaw = 0
  if not tonumber(a) then
    -- In front of it, on the side you come from, looking at it.
    local px, _, pz = game.player()
    local dx, dz = x - px, z - pz
    local far = math.max(math.sqrt(dx * dx + dz * dz), 0.01)
    x, z, yaw = x - dx / far * 1.4, z - dz / far * 1.4, math.deg(math.atan(dx, dz))
    y = game.ground(x, z)
  end
  game.put_player(x, math.max(y, game.ground(x, z)), z, yaw)
  return "At " .. short(x, y, z) .. "."
end)
game.command("bring", "<thing>: put it in front of you", function(name)
  local t = name and game.thing(name)
  if not t then return "Bring what?" end
  local x, _, z = game.player()
  local dx, _, dz = game.look()
  local _, y = t:where()
  local ox, _, oz = t:where()
  local lift = y - game.ground(ox, oz)
  x, z = x + dx * 2.5, z + dz * 2.5
  t:move_to(x, game.ground(x, z) + lift, z)
end)
game.command("move", "<thing> x y z: put a thing somewhere", function(name, x, y, z)
  local t = name and game.thing(name)
  if not t or not tonumber(z) then return "It goes like: move door 1 0 5" end
  t:move_to(tonumber(x), tonumber(y), tonumber(z))
end)
game.command("hide", "<thing>: make it invisible, or visible again", function(name)
  local t = name and game.thing(name)
  if not t then return "Hide what?" end
  t:show(not t:seen())
  return t:seen() and "There it is." or "Gone from sight."
end)
game.command("scene", "[name]: go to another scene", function(name)
  if not name then return "You are in " .. game.scene() .. ". There are: " .. table.concat(game.scenes(), ", ") end
  return game.go(name) and "Going." or "There is no scene called " .. name .. "."
end)
game.command("value", "[name] [number]: see or change the game's saved values", function(name, to)
  if not name then
    local out = {}
    for _, n in ipairs(game.values()) do out[#out + 1] = n .. " = " .. game.value(n) end
    return #out > 0 and table.concat(out, "\n") or "This game has none."
  end
  if not game.value(name) then return "There is no value called " .. name .. "." end
  if to then
    if not tonumber(to) then return "A value is a number." end
    game.value(name, tonumber(to))
  end
  return name .. " = " .. game.value(name)
end)
game.command("send", "<event> [number]: send one of the game's events", function(name, n)
  return name and game.send(name, tonumber(n)) and "Sent." or "There is no such event."
end)
game.command("sound", "<name>: play a sound", function(name)
  return name and game.sound(name) and "Playing." or "There is no such sound here."
end)
game.command("names", "write every thing's name over it, on or off", function()
  names = not names
  return names and "On." or "Off."
end)
game.command("numbers", "pictures a second and where you are, on or off", function()
  numbers = not numbers
  return numbers and "On." or "Off."
end)

-- ------------------------------------------------------------------ drawing

local fps, times = 0, {}
game.on("frame", function(e)
  fps = e.fps
  if not numbers then return end
  times[#times + 1] = e.seconds
  if #times > 120 then table.remove(times, 1) end
end)

game.on("draw", function()
  local w, h = game.screen()
  if names then
    local px, _, pz = game.player()
    for _, n in ipairs(game.things()) do
      local x, y, z = game.thing(n):where()
      local sx, sy = game.on_screen(x, y, z)
      if sx and sx > -50 and sx < w + 50 and sy > 0 and sy < h and (x - px) ^ 2 + (z - pz) ^ 2 < 60 ^ 2 then
        local tw = game.text_size(n, { size = 16 })
        game.box(sx - tw / 2 - 5, sy - 11, tw + 10, 22, { color = "#0f1b22", alpha = 0.7, round = 5 })
        game.text(sx - tw / 2, sy - 9, n, { size = 16 })
      end
    end
  end
  if numbers then
    local x, y, z = game.player()
    game.box(w - 276, 14, 262, 112, { color = "#0f1b22", alpha = 0.75, round = 10 })
    game.text(w - 262, 22, string.format("%.0f pictures a second", fps), { size = 19 })
    game.text(w - 262, 46, short(x, y, z), { size = 19, color = "#7fe3d4" })
    -- One bar a picture; the line is a 60th of a second.
    for i, t in ipairs(times) do
      local tall = math.min(t * 1000, 42)
      game.box(w - 264 + i * 2, 118 - tall, 2, tall, { color = t > 0.018 and "#ff8f6b" or "#7fe3d4" })
    end
    game.line(w - 262, 118 - 16.7, w - 24, 118 - 16.7, { size = 1, alpha = 0.6 })
  end
  if not open then return end
  local tall = 330
  game.box(0, 0, w, tall, { color = "#0b151b", alpha = 0.9 })
  game.box(0, tall, w, 2, { color = "#ffcf6b" })
  local y = tall - 38
  game.text(18, y, "> " .. line, { size = size, color = "#ffffff" })
  if game.time() % 1 < 0.6 then
    local cw = game.text_size("> " .. line:sub(1, bytes(at)) .. "|", { size = size }) - game.text_size("|", { size = size })
    game.box(19 + cw, y + 1, 2, 24, { color = "#ffcf6b" })
  end
  for i = #log - back, 1, -1 do
    local _, th = game.text_size(log[i].text, { size = size - 2, width = w - 36 })
    y = y - th - 2
    if y < 4 then break end
    game.text(18, y, log[i].text, { size = size - 2, color = log[i].color or "#dfe8ea", width = w - 36 })
  end
end)
