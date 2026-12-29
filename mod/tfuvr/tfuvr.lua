-- TFU VR game logic. Runs inside the game's own Lua and uses only its built-in script functions.
-- Edit and save while the game runs: it reloads within a second.
local BUILD = 37
local G = getfenv(0)
local function g(n) return rawget(G, n) end
local ronin, ren, camera, location, physics, game = g'ronin', g'ren', g'camera', g'location', g'physics', g'game'
if not (ronin and ren and camera and location and physics and game and ronin.OnUpdate and g'Vec' and g'Mat') then return false end
local rawtype, M = type, 9091129
local function vr(op, ...) return rawtype(M, op, ...) end
local function log(...) local t = {...} for i = 1, select('#', ...) do t[i] = tostring(t[i]) end vr(1, table.concat(t, ' ')) end
local ai, player, vfx, projectile, edl, attachment = g'ai', g'player', g'vfx', g'projectile', g'edl', g'attachment'
local Vec, Mat = g'Vec', g'Mat'
local sqrt, abs, min, max, floor = math.sqrt, math.abs, math.min, math.max, math.floor

-- ------------------------------------------------------------------ small vector kit on plain tables (no garbage in the engine)
local function v3(x, y, z) return {x = x, y = y, z = z} end
local function add(a, b) return v3(a.x + b.x, a.y + b.y, a.z + b.z) end
local function sub(a, b) return v3(a.x - b.x, a.y - b.y, a.z - b.z) end
local function mul(a, s) return v3(a.x * s, a.y * s, a.z * s) end
local function dot(a, b) return a.x * b.x + a.y * b.y + a.z * b.z end
local function cross(a, b) return v3(a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x) end
local function len(a) return sqrt(dot(a, a)) end
local function norm(a) local l = len(a) if l < 1e-6 then return v3(0, 0, 1) end return mul(a, 1 / l) end
local function flat(a) return norm(v3(a.x, 0, a.z)) end
local function P(a) return Vec(a.x, a.y, a.z, 1) end          -- engine point
local function D(a) return Vec(a.x, a.y, a.z, 0) end          -- engine direction
local function U(p) if p == nil then return nil end return v3(p.x, p.y, p.z) end
local function show(a) if not a then return 'nil' end return string.format('(%.2f %.2f %.2f)', a.x, a.y, a.z) end

-- ------------------------------------------------------------------ function lookup and protected features
local status = {}
local errs, runs = {}, {}
local function failed(what, e) vr(21) local n = (errs[what] or 0) + 1 errs[what] = n if n <= 3 then log('ERROR', what, e) end end
local function guard(what, f)                                   -- every call into the game goes through a crash-proof door
  if not vr(23, f) then return function(...) runs[what] = (runs[what] or 0) + 1 local ok, a, b, c, d = pcall(f, ...) if not ok then failed(what, a) return nil end return a, b, c, d end end
  return function(...) runs[what] = (runs[what] or 0) + 1 local ok, a, b, c, d = pcall(rawtype, M, 20, what, f, ...) if not ok then failed(what, a) return nil end return a, b, c, d end
end
local function fn(mod, modname, name)
  local f = mod and rawget(mod, name)
  if not f and mod then local ok, r = pcall(function() return mod[name] end) if ok then f = r end end
  status[#status + 1] = modname .. '.' .. name .. (f and '=ready' or '=MISSING')
  return f and guard(name, f)
end
local function findAny(name)                                    -- same function whichever module it was registered in
  for k, m in pairs(G) do if rawtype(m) == 'table' and rawtype(k) == 'string' and k ~= '_G' and rawtype(rawget(m, name)) == 'function' then status[#status + 1] = k .. '.' .. name .. '=ready' return guard(name, rawget(m, name)) end end
  status[#status + 1] = '?.' .. name .. '=MISSING'
end
if not rawget(ronin, 'tfuvr_listed') then rawset(ronin, 'tfuvr_listed', true)   -- names for crash reports
  for k, m in pairs(G) do if rawtype(m) == 'table' and rawtype(k) == 'string' and k ~= '_G' then for n, f in pairs(m) do if rawtype(n) == 'string' and rawtype(f) == 'function' then vr(22, k .. '.' .. n, f) end end end end vr(24)
end
local function try(what, f, ...)
  local ok, a, b, c, d, e = pcall(f, ...)
  runs[what] = (runs[what] or 0) + 1
  if not ok then failed(what, a) return nil end
  return a, b, c, d, e
end
local GetPlayer, IsValid, GetName = fn(ren, 'ren', 'GetPlayer'), fn(ren, 'ren', 'IsValid'), fn(ren, 'ren', 'GetName')
local MakeInvisible = fn(ren, 'ren', 'MakeInvisible')
local GetPos, SetPos, SetXform = fn(location, 'location', 'GetPosition'), fn(location, 'location', 'SetPosition'), fn(location, 'location', 'SetTransform')
local GetFwd, GetUp, SetFwd = fn(location, 'location', 'GetForward'), fn(location, 'location', 'GetUp'), fn(location, 'location', 'SetForward')
local GetEye, SetPosFixed, SetTarget, SetFOV, ResetToPlayer = fn(camera, 'camera', 'GetEye'), fn(camera, 'camera', 'SetPosFixed'), fn(camera, 'camera', 'SetTarget'), fn(camera, 'camera', 'SetFOV'), fn(camera, 'camera', 'ResetToPlayer')
local GetType, SetVel, GetVel = fn(physics, 'physics', 'GetCollisionType'), fn(physics, 'physics', 'SetLinearVelocity'), fn(physics, 'physics', 'GetLinearVelocity')
local SetAng, GetMass = fn(physics, 'physics', 'SetAngularVelocity'), fn(physics, 'physics', 'GetMass')
local IsChar, Gravity = fn(physics, 'physics', 'IsCharacter'), fn(physics, 'physics', 'GetGravity')
local DoDamage, IsDead, IsGripped = fn(game, 'game', 'DoDamage'), fn(game, 'game', 'IsDead'), fn(game, 'game', 'IsGripped')
local GetWeapon, IsType, Capsule = findAny 'GetMeleeWeapon', findAny 'IsOfActorType', findAny 'GetCharacterCapsuleRadiusAndHeight'
local Launch = fn(projectile, 'projectile', 'Launch')
local CinePlaying = fn(edl, 'edl', 'IsCinematicPlaying')
local HealthLeft, MaxHealth, SetHealth, Kill = findAny 'GetHealthFraction', fn(game, 'game', 'GetMaxHealth'), fn(game, 'game', 'OverrideHealth'), fn(game, 'game', 'Kill')
local SectorOf, SectorSeen, SectorShow = findAny 'GetSectorName', findAny 'IsSectorVisible', findAny 'ForceSectorVisible'
local kProj = physics.collisionFlags and physics.collisionFlags.kProjectile
local Box do for k, f in pairs(physics) do local l = rawtype(k) == 'string' and string.lower(k) or '' if rawtype(f) == 'function' and (l == 'getaabb' or string.find(l, 'aabb') or string.find(l, 'boundingbox')) and string.sub(l, 1, 3) == 'get' then Box = guard(k, f) log('size function: physics.' .. k) end end end
local BoltOff                                                    -- "Turn Projectile off": the only other function in the projectile module
do local n, nm = 0 if projectile then for k, f in pairs(projectile) do if rawtype(f) == 'function' and k ~= 'Launch' then n = n + 1 nm = k BoltOff = guard(k, f) end end end
  if n ~= 1 then BoltOff = nil end log('projectile off function:', n, nm) end
local DT = {} do local names = {} for k, v in pairs(game.damageTypes or {}) do DT[string.lower(tostring(k))] = v names[#names + 1] = tostring(k) end log('damage types:', table.concat(names, ' ')) end
local function dtype(...) for _, n in ipairs {...} do if DT[n] ~= nil then return DT[n] end end return (game.damageTypes or {}).kTrap end
local D_LIGHT, D_MED, D_HEAVY, D_BLAST = dtype('klight', 'kmedium'), dtype('kmedium', 'klight'), dtype('kheavy', 'kmedium'), dtype('kblaster', 'klight')
log('functions:', table.concat(status, ' ')) log('projectile type bit:', kProj)
if Gravity then log('gravity:', show(U(Gravity()))) end

-- ------------------------------------------------------------------ state
local S = {t = 0, n = 0, prev = {}, info = {}, sizes = 0, cut = {}, bolts = {}, pool = {}, near1 = {}, delayed = {}, checks = {}, foe = {}, hp = {}, near2 = {}, secOf = {}, seen = 0, hits = 0, deflects = 0}
local set = {} local function setting(k) return set[k] or 0 end
local KEYS = {'hideBody', 'noBlur', 'dmgMul', 'minSwing', 'gripReach', 'aimCone', 'gripLift', 'liftPeople', 'liftThings', 'gripDelay', 'gripHeavy', 'gripPull', 'gripTurn', 'throwPower', 'sceneFirst', 'blast', 'ownMark', 'hideBlade', 'saberSound', 'saberHum', 'swingSound', 'hideHud', 'keepNear', 'autoQte'}
local function alive(r) return r ~= nil and IsValid(r) end
local function has(v, bit) return bit and bit > 0 and floor((v or 0) / bit) % 2 >= 1 end
-- How wide and tall somebody is: a big Wookiee keeps the player 1.7 m away from his middle, so a thin post there can never be cut.
local function size(r, i)
  i.sized = true
    local how, rad, high = 'usual size', nil, nil if Capsule then rad, high = Capsule(r) end
    if rawtype(rad) == 'number' and rawtype(high) == 'number' and rad > .1 and rad < 6 and high > .5 and high < 15 then i.r, i.hi, how = max(.35, rad * .73), max(high, 2 * rad), 'its capsule'
    elseif Box then local a, b = Box(r) a, b = U(a), U(b) local p = U(GetPos(r)) if a and b and a.y > b.y then a, b = b, a end   -- the game gives the upper corner first
      if a and b and p and b.y - a.y > .3 and b.y - a.y < 15 then i.lo, i.hi, how = a.y - p.y, b.y - p.y, 'its box' i.r = max(.35, min(2, (abs(b.x - a.x) + abs(b.z - a.z)) * .16)) end end
    local k = floor(i.r * 10) * 1000 + floor(i.hi * 10) S.sizeSeen = S.sizeSeen or {}
    if not S.sizeSeen[k] and S.sizes < 30 then S.sizeSeen[k] = true S.sizes = S.sizes + 1 log('CHARACTER height', i.hi - i.lo, 'radius', i.r, 'from', how) end
end
local function info(r)
  local i = S.info[r] if i then return i end
  i = {char = IsChar(r) and true or false} S.info[r] = i
  if not i.char then i.proj = has(GetType(r), kProj) if i.proj and S.seen < 40 then S.seen = S.seen + 1 log('PROJECTILE seen', (GetName(r))) end end
  i.r, i.lo, i.hi = .35, 0, 1.8
  if i.char then size(r, i) end
  return i
end
local function isChar(r) return info(r).char end
-- location.GetAllInRadius breaks down now and then while parts of the level load (builds 5 and 6). The physics version kept working, so it goes first.
local near = {} for _, m in ipairs {{physics, 'physics'}, {location, 'location'}, {ai, 'ai'}} do local f = m[1] and rawget(m[1], 'GetAllInRadius') local n = m[2] .. '.GetAllInRadius' if f then near[#near + 1] = {f = guard(n, f), n = n} end end
local function scan(center, wide)                                -- {r=, p=, i=} for characters and bolts (and everything else only while gripping)
  local l, out, all, fresh = nil, {}, 0, 150                     -- look at no more than 150 new objects per tick
  for _ = 1, #near do local q = near[1] local e0 = errs[q.n] or 0 l = q.f(P(center), 30, 4096) if rawtype(l) == 'table' then break end
    S.nearBad = (S.nearBad or 0) + 1 if S.nearBad < 3 and (errs[q.n] or 0) == e0 then break end          -- an error: change over at once
    S.nearBad = 0 table.remove(near, 1) near[#near + 1] = q S.swaps = (S.swaps or 0) + 1 if S.swaps < 20 then log('SEARCH', q.n, 'failed, now using', near[1].n) end end
  if rawtype(l) == 'table' then S.nearBad = 0 for _, r in pairs(l) do if r ~= S.me and r ~= S.weapon and r ~= nil then all = all + 1
    local i = S.info[r] if not i then fresh = fresh - 1 end if (i or fresh >= 0) and (not i or i.char or i.proj or wide) and alive(r) then i = i or info(r)
    if i.char or i.proj or wide then local p = U(GetPos(r)) if p and p.x == p.x then out[#out + 1] = {r = r, p = p, i = i} end end end end end end
  S.nearAll = all return out
end
local function segClosest(p1, q1, p2, q2)                        -- closest points between two segments
  local d1, d2, r = sub(q1, p1), sub(q2, p2), sub(p1, p2)
  local a, e, f = dot(d1, d1), dot(d2, d2), dot(d2, r)
  local s, t
  if a < 1e-9 then s = 0 t = e < 1e-9 and 0 or max(0, min(1, f / e))
  else local c = dot(d1, r)
    if e < 1e-9 then t = 0 s = max(0, min(1, -c / a))
    else local b = dot(d1, d2) local dn = a * e - b * b
      s = dn > 1e-9 and max(0, min(1, (b * f - c * e) / dn)) or 0
      t = (b * s + f) / e
      if t < 0 then t = 0 s = max(0, min(1, -c / a)) elseif t > 1 then t = 1 s = max(0, min(1, (b - c) / a)) end
    end end
  local A, B = add(p1, mul(d1, s)), add(p2, mul(d2, t))
  return len(sub(A, B)), A, B, s, t
end

-- ------------------------------------------------------------------ camera: put the engine's own camera at the headset
local function camTick()
  local ex, ey, ez, tx, ty, tz, fov = vr(3)
  if S.camSet then local e = U(try('GetEye', GetEye)) if e then S.camN = (S.camN or 0) + 1 local d = len(sub(e, S.camSet)) S.camErr = max(S.camErr or 0, d) if d < .1 then S.camOk = (S.camOk or 0) + 1 end end end
  local e = v3(ex, ey, ez)
  try('SetPosFixed', SetPosFixed, P(e), true) try('SetTarget', SetTarget, P(v3(tx, ty, tz)), true) try('SetFOV', SetFOV, fov)
  S.camSet = e S.camOn = true S.look = flat(v3(tx - ex, 0, tz - ez))
end

-- ------------------------------------------------------------------ lightsaber
-- The blade points along the weapon's own 'up'. The mod used to work that out from the weapon's hit box, but that box belongs to a swing and not to the
-- blade: caught at a bad moment it said 'sideways', and the hilt lay across the hand (build 32). Darth Vader's saber has the same skeleton.
-- The saber's voice: the game's own sounds, by the names its own lightsaber uses, played by the game. The mod brings no sound files.
local Audio = g'audio'
local Play, StopCue, Cache = fn(Audio, 'audio', 'Play'), fn(Audio, 'audio', 'Stop'), fn(Audio, 'audio', 'CacheAudioCue')
local CUE = {on = 'wep_ls_sith_on', off = 'wep_ls_sith_off', hum = 'wep_ls_humSith_lp_03', slow = 'wep_ls_swingslow', med = 'wep_ls_swingmed', fast = 'wep_ls_swingfast', wild = 'wep_ls_swingviolent', hit = 'imp_ls_saberHuman'}
local ORDER = {'on', 'off', 'hum', 'slow', 'med', 'fast', 'wild', 'hit'}
local FILES = {} for _, k in ipairs(ORDER) do FILES[k] = CUE[k] .. '.cue.xml' end
rawset(ronin, 'tfuvr_names', {CUE, FILES, rawget(ronin, 'tfuvr_names')})        -- the game may keep looking at these names after the call: they must never be thrown away
local function sound(what)
  if not (Play and setting 'saberSound' > .5 and alive(S.me)) then return end
  local sw = what == 'on' or what == 'off'
  if sw then S.swAt = S.t if StopCue then StopCue(S.me, CUE[what == 'on' and 'off' or 'on']) end end      -- never both at once
  Play(S.me, CUE[what]) S.sounds = (S.sounds or 0) + 1 if sw or S.sounds <= 30 then log('SOUND', what) end
end
-- The game's own saber is put away by the mod, and the game may sound that too. Those voices are not the player's.
local function hushGame() if StopCue and setting 'hideBlade' > .5 and S.t - (S.swAt or -9) > 2 and alive(S.me) then StopCue(S.me, CUE.on) StopCue(S.me, CUE.off) end end
-- A hit is heard at the place it happens, as a sound of its own. On the player, the game seems to keep only one of each sound at a time, and a
-- second cut while the first still rang stayed silent.
local PlayAt = Audio and rawget(Audio, 'Play') and guard('PlayAt', rawget(Audio, 'Play'))
local function hitSound(p)
  if not Play or setting 'saberSound' <= .5 then return end
  if PlayAt and not errs.PlayAt then PlayAt(P(p), CUE.hit) end local at = PlayAt and not errs.PlayAt
  if not at then Play(S.me, CUE.hit) end
  S.hitSounds = (S.hitSounds or 0) + 1 if S.hitSounds <= 60 then log('HITSOUND', S.hitSounds, at and 'at the wound' or 'on the player') end
end
local function hum(want)
  want = want and Play and setting 'saberSound' > .5 and setting 'saberHum' > .5 or false
  if want == (S.humming or false) then return end S.humming = want
  if want then Play(S.me, CUE.hum) elseif StopCue then StopCue(S.me, CUE.hum) end
end
local function saberSounds(dt, show)
  local n = (S.cued or 0) + 1 if Cache and n <= #ORDER and S.n > 20 then S.cued = n Cache(FILES[ORDER[n]]) end   -- one per step, so nothing is loaded in the middle of a fight
  if S.n < 40 or not alive(S.me) then return end
  local on = S.bladeOn ~= false
  if S.voice == nil then S.voice = S.goesOn and on or false end
  if on ~= S.voice then S.voice = on sound(on and 'on' or 'off') end                 -- only ever when the player's own blade is switched, also during a short scene
  hum(on)
  -- swings: how fast the tip moves in the hand, not how fast the player runs. Heard at the height of the swing.
  local b = S.blade if not (on and b and not show) or dt <= 0 then S.tipWas = nil return end
  local tip = sub(b.b, S.feet) local was = S.tipWas S.tipWas = tip if not was then return end
  local move = sub(tip, was) local v, from = len(move) / dt, max(.2, setting 'swingSound') if v > 45 then return end                                 -- a turn or a jump of the player
  S.sinceSwing = (S.sinceSwing or 1) + dt
  if S.swing then S.swing.t = S.swing.t + dt
    if not S.swing.heard then S.swing.top = max(S.swing.top, v)
      if v < S.swing.top * .97 or S.swing.t > .07 then S.swing.heard = true S.swing.dir = norm(move) S.sinceSwing = 0 local t = S.swing.top sound(t > 15 and 'wild' or t > 10 and 'fast' or t > 6.5 and 'med' or 'slow') end
    elseif v < max(from * .7, S.swing.top * .45) or dot(norm(move), S.swing.dir) < 0 then S.swing = nil end        -- slowed down, or turned back: the next stroke is heard again
  elseif v > from and S.sinceSwing > .18 then S.swing = {top = v, t = 0} end
end
local function saberTick(dt, show)
  S.bladeOn = vr(28)
  local ok, px, py, pz, rx, ry, rz, ux, uy, uz, fx, fy, fz, L = vr(5)
  if not ok then S.blade = nil vr(9, 0) return end
  local p, r, u, f = v3(px, py, pz), v3(rx, ry, rz), v3(ux, uy, uz), v3(fx, fy, fz)
  local w = GetWeapon and GetWeapon(S.me)
  if alive(w) then
    if w ~= S.weapon then S.weapon, S.axis, S.flip = w, 'y', false end
       local now = U(GetPos(w))                                    -- the saber is drawn in the hand; tell the renderer where the game keeps its own
    local good = now and len(sub(now, S.feet)) < 4
    vr(9, 1, good and now.x or 0, good and now.y or 0, good and now.z or 0, S.axis == 'x' and 1 or S.axis == 'z' and 3 or 2, S.flip and 1 or 0)
  else vr(9, 1, 0, 0, 0, 2, 0) end
  if show or S.bladeOn == false then S.blade = nil return end                           -- VR menu open: saber visible for adjusting, but it does not cut
  local old = S.blade
  S.blade = {a = p, b = add(p, mul(f, L)), dir = f, vel = old and dt > 0 and mul(sub(p, old.a), 1 / dt) or v3(0, 0, 0)}
  S.blade.tip = old and dt > 0 and mul(sub(S.blade.b, old.b), 1 / dt) or v3(0, 0, 0)
  if not old or dt <= 0 then return end
  S.tipSpeed = len(sub(S.blade.b, old.b)) / dt
  if S.tipSpeed < setting 'minSwing' then return end
  for _, q in ipairs(S.busy and {} or S.list) do if (q.i.char or S.foe[q.r]) and (S.cut[q.r] or 0) <= S.t then if not q.i.sized then size(q.r, q.i) end
    local i = q.i local lo, hi = v3(q.p.x, q.p.y + i.lo + min(i.r, .4), q.p.z), v3(q.p.x, q.p.y + max(i.hi - min(i.r, .4), i.lo + .5), q.p.z)
    if len(sub(q.p, p)) < 4 + i.r then for k = 1, 5 do local h = k / 5          -- blade positions between the last frame and this one
      local a, b = add(old.a, mul(sub(S.blade.a, old.a), h)), add(old.b, mul(sub(S.blade.b, old.b), h))
      local dist, onBlade, _, along = segClosest(a, b, lo, hi)
      if dist < i.r + .06 then
        local sp = len(add(mul(sub(S.blade.a, old.a), (1 - along) / dt), mul(sub(S.blade.b, old.b), along / dt)))
        if sp >= setting 'minSwing' then
          S.cut[q.r] = S.t + .3
          local kind = sp > 9 and D_HEAVY or sp > 4.5 and D_MED or D_LIGHT
          local amount = min(8 + sp * 5, 70) * setting 'dmgMul'
          local left = HealthLeft and HealthLeft(q.r)
          DoDamage(q.r, S.me, amount, kind) hitSound(onBlade) S.hits = S.hits + 1
          if rawtype(left) == 'number' and left > 0 and #S.checks < 20 then S.checks[#S.checks + 1] = {r = q.r, t = S.t + .06, left = left, amount = amount, try = 0} end
          if S.hits <= 120 then log('CUT', GetName(q.r), 'speed', sp, 'damage', amount, 'dead', (IsDead(q.r))) end
          vr(7, 1, min(.35 + sp * .06, 1), .07)
        end
        break
      end end end
  end end
end

-- Did the cut do anything? Some enemies shrug off a kind of damage, or everything a script does to them. First the same cut is given as other kinds, never
-- stronger. If an enemy has never lost anything to any of them, the health is taken off directly, by the game's own numbers.
local OTHER = {D_MED, D_LIGHT, dtype('kexplosive', 'kheavy')}
local FoesIn, FOE, HuntsMe = nil, nil, fn(ai, 'ai', 'IsRenTargetingRen')
do local so = g'social' if so then local names = {}
  local function look(t, pre, deep) for k, v in pairs(t) do local ty = rawtype(v) if rawtype(k) == 'string' then
    if (ty == 'number' or ty == 'string') then names[#names + 1] = pre .. k .. '=' .. tostring(v) if string.find(string.lower(k), 'enem') and FOE == nil then FOE = v end
    elseif ty == 'table' and deep then look(v, pre .. k .. '.', false) end end end end
  pcall(look, so, '', true) log('social names:', table.concat(names, ' ')) FoesIn = FOE ~= nil and fn(so, 'social', 'GetAllInRadius') or nil end end
local function foeTick()                                         -- everybody the game itself counts as an enemy, whatever he is made of
  if not FoesIn or S.n % 10 ~= 5 then return end local l = FoesIn(S.me, FOE, 15, 64) if rawtype(l) ~= 'table' then return end
  for k, v in pairs(l) do local x = alive(v) and v or alive(k) and k if x and x ~= S.me then S.foe[x] = true
    if not info(x).char and not info(x).foeSaid and (S.foeLog or 0) < 20 then info(x).foeSaid = true S.foeLog = (S.foeLog or 0) + 1 size(x, info(x)) log('ENEMY of another build: height', info(x).hi - info(x).lo, 'radius', info(x).r) end end end
end
local function hostile(x) return S.foe[x] or HuntsMe and HuntsMe(x, S.me) or S.who == 1 and (info(x).r or 0) > .8 or false end
local Attr = fn(ren, 'ren', 'AttribGetString')
local function word(r, k) local v = Attr and Attr(r, k) return rawtype(v) == 'string' and v or '' end
local function kindOf(r) local h = word(r, 'ai_ability_file') return (string.match(h, '([^/\\]+)%.aiabilities') or h) .. ' of ' .. word(r, 'faction') end   -- for the log: names are empty in this game
local function say(...) if (S.checkLog or 0) < 90 then S.checkLog = (S.checkLog or 0) + 1 log(...) end end
-- Killed by a cut, but the game kept him alive: a big Wookiee in the middle of an attack cannot be hurt or killed at all. So it is tried again until he can.
do local KillAI, MoveState = fn(ai, 'ai', 'KillActor'), fn(ai, 'ai', 'GetCurrentMovesetState')
function S.finish(r, d)
  d.n = d.n + 1 SetHealth(r, .01) Kill(r, S.me) if not IsDead(r) then DoDamage(r, S.me, 200, ({D_HEAVY, D_MED, D_LIGHT, OTHER[3] or D_HEAVY})[d.n % 4 + 1]) end
  if not IsDead(r) and d.t > 2.5 and KillAI then KillAI(r) end
  if d.n == 1 or IsDead(r) then say('HEALTH last blow, try', d.n, 'after', d.t, 's dead', (IsDead(r)), 'he was in', MoveState and MoveState(r)) end
end
function S.dyingTick(dt)
  for r, d in pairs(S.dying) do d.t = d.t + dt d.w = (d.w or 0) + dt if not alive(r) or IsDead(r) or d.t > 6 then if alive(r) and not IsDead(r) then say('HEALTH he will not die', HealthLeft(r)) end S.dying[r] = nil elseif d.w > .12 then d.w = 0 S.finish(r, d) end end
end end
local function takeHealth(c)
  local h = S.hp[c.r] if not h then h = {n = 0, t0 = S.t} S.hp[c.r] = h end h.n = h.n + 1
  if not (MaxHealth and SetHealth and Kill) then return end local top = MaxHealth(c.r) if rawtype(top) ~= 'number' or top <= 0 or top > 2e4 then return say('HEALTH untouched, and the game made him unbreakable on purpose', top) end
  if not hostile(c.r) then return say('HEALTH untouched, and he is no enemy: left alone.', kindOf(c.r), 'full health', top) end
  local brain = word(c.r, 'ai_brain') local boss = brain == '' and top >= 2000 or string.find(brain, 'Boss') ~= nil if h.works and (boss or h.n < 2) then return end   -- hurt before: a boss is meant to be safe now, anybody else only for one cut
  if boss and (h.n < 6 or S.t - h.t0 < 15) then return end             -- a boss may be safe for a while on purpose, his fight is told by the game
  h.left = (h.left or c.left * top) - c.amount
  if h.left > 0 or boss then h.left = max(h.left, boss and top * .02 or 1) SetHealth(c.r, h.left) else S.dying[c.r] = S.dying[c.r] or {t = 0, n = 0} S.finish(c.r, S.dying[c.r]) end
  say('HEALTH taken directly:', kindOf(c.r), h.left, 'left of', top, boss and '(boss)' or '', 'now', HealthLeft(c.r), 'dead', (IsDead(c.r)))
end
local function cutCheck()
  for n = #S.checks, 1, -1 do local c = S.checks[n] if S.t >= c.t then
    local now = alive(c.r) and HealthLeft(c.r) or nil local h = S.hp[c.r]
    if rawtype(now) ~= 'number' or now < c.left - .0005 or IsDead(c.r) then
      if not (h and h.left) then S.hp[c.r] = {n = 0, t0 = S.t, works = true} elseif rawtype(now) == 'number' and MaxHealth then h.left = min(h.left, now * (MaxHealth(c.r) or 100)) end
      say('HEALTH after a cut', h and '' or kindOf(c.r), c.left, '->', now, c.try > 0 and 'with another kind of damage, try ' .. c.try or '') table.remove(S.checks, n)
    elseif c.try >= #OTHER or h and h.left then table.remove(S.checks, n) takeHealth(c)
    else c.try = c.try + 1 c.t = S.t + .06 DoDamage(c.r, S.me, c.amount, OTHER[c.try]) end end end
end
-- The game leaves out whole parts of a level that its own camera should not be able to see through the doorways between them. With the camera at the
-- player's head it gets that wrong now and then, and the ground around him is gone for a moment. So the parts he stands in or near are always kept.
local function sectorTick()
  if setting 'keepNear' <= .5 or not (SectorOf and SectorShow) then return end
  local function note(n) if rawtype(n) == 'string' and n ~= '' and n ~= 'UNSECTORED' and string.sub(n, 1, 1) ~= '(' then if not S.near2[n] and (S.secLog or 0) < 80 then S.secLog = (S.secLog or 0) + 1 log('SECTOR kept:', n) end S.near2[n] = S.t + 30 end end
  if S.n % 4 == 1 then note((SectorOf(S.me))) local fresh = 25
    for _, q in ipairs(S.list or {}) do local s = S.secOf[q.r] if s == nil or q.i.char and S.n % 16 == 1 then if fresh > 0 then fresh = fresh - 1 s = SectorOf(q.r) or false S.secOf[q.r] = s end end note(s) end end
  for n, t in pairs(S.near2) do if S.t > t then S.near2[n] = nil else SectorShow(n, 1) end end    -- every step: a gap of one step is a blink
  -- for the log: a sudden hole in the picture while the player hardly turned
  local w = vr(35) or 0 local usual = S.usualDraws or w S.usualDraws = usual + (w - usual) * .1
  local still = S.lookWas and dot(S.look, S.lookWas) > .998 S.lookWas = S.look
  if still and usual > 150 and w < usual * .65 and (S.blinkLog or 0) < 40 and S.t > (S.blinkAt or 0) then S.blinkLog = (S.blinkLog or 0) + 1 S.blinkAt = S.t + .5
    local l = {} for n in pairs(S.near2) do l[#l + 1] = n .. (SectorSeen and SectorSeen(n) and '+' or '-') end log('BLINK pieces', floor(usual), '->', w, 'player in', SectorOf(S.me), 'kept', table.concat(l, ' ')) end
end
-- ------------------------------------------------------------------ bolt deflection
-- ------------------------------------------------------------------ left hand: targeting, push, lightning, grip
local function handTarget(h, d, list, any)
  local best, ba = nil, math.cos(math.rad(setting 'aimCone'))
  for _, q in ipairs(list) do if any or q.i.char then
    local p = q.p if q.i.char then p = v3(p.x, p.y + (q.i.lo + q.i.hi) * .55, p.z) end local to = sub(p, h) local a = dot(norm(to), d)
    if a > ba and len(to) > .5 and not (q.i.char and IsDead(q.r)) then ba = a best = q.r end end end
  return best
end
local function handFrame(d, u) return {d = d, u = u, s = cross(u, d)} end
local function carry(a, b, x) return add(add(mul(b.d, dot(x, a.d)), mul(b.u, dot(x, a.u))), mul(b.s, dot(x, a.s))) end   -- turn x along with the hand from pose a to pose b
-- Things turn around their centre of mass, while the game gives their place as a point at the bottom. Steering that point made a thing swing
-- sideways when it was only turned, so the centre is what gets steered.
local GetCom = fn(physics, 'physics', 'GetCenterOfMass')
local HEAVY = 120
local function centre(r, p)
  local m = GetMass and GetMass(r) local i = S.info[r]
  -- a held person goes limp: his reported centre and box jump metres from step to step, and steering by that threw him to the ceiling (builds 19 to 22).
  -- his own place is steady, so it is that plus half his height
  local droid = rawtype(m) == 'number' and m > HEAVY and m < 1e7                            -- the game gives no weight at all for people
  if i and i.char and not droid then return add(p, v3(0, .95, 0)), 'the middle of the body' end
  local lo, hi if Box then lo, hi = Box(r) lo, hi = U(lo), U(hi) end
  local mid = lo and hi and mul(add(lo, hi), .5) if mid and not (len(sub(mid, p)) < 8) then mid = nil end
  local c = GetCom and U(GetCom(r)) if c and len(sub(c, p)) < 6 and (not mid or len(sub(c, mid)) < 1.5) then return c, 'centre of mass' end
  if c and len(c) < 6 then local f, u = U(GetFwd(r)), U(GetUp(r)) if f and u then local w = add(p, add(mul(cross(u, f), c.x), add(mul(u, c.y), mul(f, c.z)))) if mid and len(sub(w, mid)) < 1 then return w, 'centre of mass (own axes)' end end end
  if mid then return mid, 'middle of its box' end
  return p, 'its foot point'
end
-- Rolling the wrist also swings the pointing direction a little, a metre at some distance. While the hand mostly rolls, that swing is left out.
local function steadyAim(g, dt, d, hu)
  local o = g.aimWas g.aimWas = {d = d, u = hu} if not o then g.aim = d return d end
  local dd = sub(d, o.d) local side = cross(hu, d) local roll, swing = math.abs(dot(sub(hu, o.u), side)) / dt, len(dd) / dt
  local w = max(0, min(1, (swing / (roll + .15) - .45) / .55))
  g.aim = norm(add(g.aim, mul(dd, w))) if w > .5 then g.aim = norm(add(g.aim, mul(sub(d, g.aim), min(1, len(dd) * 1.5)))) end   -- real pointing brings it back in line
  return g.aim
end
local function gripStart(q, h, d, hu)
  local r, p0 = q.r, U(GetPos(q.r)) local p, by = centre(q.r, p0) local dist = max(1.2, len(sub(p, h))) local m = GetMass and GetMass(r) m = rawtype(m) == 'number' and m > 0 and m < 1e7 and m or 60
  S.held = r S.grip = {h0 = sub(h, S.feet), hand0 = handFrame(d, hu), dist = dist, off = 0, gap = sub(p, add(h, mul(d, dist))), soft = p, last = p, y0 = p.y - S.feet.y, t = 0, moved = 0, turned = 0, mass = m, heavy = max(.3, min(4, sqrt(m / 60))), char = q.i.char}
  do local f, u = U(GetFwd(r)), U(GetUp(r)) if f and u then S.grip.f0, S.grip.u0 = f, u end end
  log('GRIP holding', (GetName(r)), q.i.char and 'character' or 'object', 'at', dist, 'mass', m, 'turns around', by, 'at', show(sub(p, p0)))
end
-- Held people (60 in the logs, droids 200) are moved by the game's animation and undo every turn: they are drawn turned instead, see tilt.h.
-- A held character without such parts, a droid, is one solid body: the game does not report which way it hangs, so it simply gets the turning speed of the hand.
local function turnChar(dt, g, r, now)
  local w = v3(0, 0, 0) if g.handWas then local o = g.handWas w = mul(add(add(cross(o.d, now.d), cross(o.u, now.u)), cross(o.s, now.s)), .5 / dt) end g.handWas = now
  local k = min(1, dt / .07) g.spin = g.spin and add(g.spin, mul(sub(w, g.spin), k)) or w
  local l = len(g.spin) if l > .12 then g.still = 0 local v = l > 12 and mul(g.spin, 12 / l) or g.spin SetAng(r, D(v)) g.turned = g.turned + len(v) * dt
  elseif (g.still or 0) < .25 then g.still = (g.still or 0) + dt SetAng(r, D(v3(0, 0, 0))) end                -- stops with the hand, then hangs freely
end
local function gripMove(dt, h, d, hu)
  local g, r = S.grip, S.held local p0 = U(GetPos(r)) if not p0 or dt <= 0 then return end local p = centre(r, p0)
  local away, pull = vr(12, p0.x, p0.y, p0.z, g.char and g.mass <= HEAVY and 1 or 0, p.y - p0.y) g.t = g.t + dt
  g.dist = max(1.4, min(25, g.dist + ((away or 0) - (pull or 0)) * setting 'gripPull' * dt))   -- left trigger: closer, left stick forward: away
  local gl = len(g.gap) if gl > 1e-4 then g.gap = mul(g.gap, max(0, gl - setting 'gripLift' * dt) / gl) end        -- starts where it lay, rises to where the hand points at the chosen speed
  local moved, k = sub(sub(h, S.feet), g.h0), setting 'gripReach' - 1
  local want = add(add(add(h, mul(steadyAim(g, dt, d, hu), g.dist)), g.gap), mul(moved, max(0, k)))
  -- how much of the height the hand asks for it really gets, counted from where it was taken up; 1 = exactly where the hand points
  local base = S.feet.y + g.y0 if want.y > base then want = v3(want.x, base + (want.y - base) * (g.char and g.mass <= HEAVY and setting 'liftPeople' or setting 'liftThings'), want.z) end
  local tau = setting 'gripDelay' * (1 + setting 'gripHeavy' * (g.heavy - 1)) if tau < 0 then tau = 0 end
  local a = tau > .001 and 1 - math.exp(-dt / tau) or 1 local was = g.soft
  g.soft = add(g.soft, mul(sub(want, g.soft), a))
  local lag = sub(g.soft, p) if len(lag) > .8 then g.soft = add(p, mul(lag, .8 / len(lag))) lag = sub(g.soft, p) end   -- something is in the way: lean on it, do not hammer it
  local v = mul(lag, 8) if len(v) > 14 then v = mul(v, 14 / len(v)) end SetVel(r, D(v))
  if SetAng and g.char and setting 'gripTurn' > .5 then local now = handFrame(d, hu)
    if g.mass > HEAVY then turnChar(dt, g, r, now) end
  elseif SetAng and g.f0 and setting 'gripTurn' > .5 then
    local now, f, u = handFrame(d, hu), U(GetFwd(r)), U(GetUp(r))
    if f and u then local wf, wu = carry(g.hand0, now, g.f0), carry(g.hand0, now, g.u0)
      local e = mul(add(add(cross(f, wf), cross(u, wu)), cross(cross(u, f), cross(wu, wf))), .5) local c = (dot(f, wf) + dot(u, wu) + dot(cross(u, f), cross(wu, wf)) - 1) * .5
      if c < -.2 and len(e) < .5 then e = mul(norm(len(e) > .01 and e or u), 1) end                              -- nearly backwards: keep turning the same way
      local w = mul(e, min(10, 1 / (tau + .05))) if len(w) > 9 then w = mul(w, 9 / len(w)) end SetAng(r, D(w))
      g.turned = g.turned + len(w) * dt if g.t > 1 then g.off = max(g.off, 1 - c) end end end
  g.moved = g.moved + len(sub(p, g.last)) g.last = p
  if floor(g.t * 2) ~= g.said and (S.holdLog or 0) < 200 then g.said = floor(g.t * 2) S.holdLog = (S.holdLog or 0) + 1 log('HOLD', g.char and 'character' or 'object', 'height', p.y - S.feet.y, 'asked', g.soft.y - S.feet.y, 'hand points to', want.y - S.feet.y, 'speed', v.y) end
end
-- Sudden kicks that neither the player nor the mod gave: explosions and rushing air. Counted for the log, and softened if the slider says so.
local function blastTick(dt, force, list)
  if force ~= 0 or S.held or S.throw then S.mine = S.t + 1.5 end
  local old, now, n, top, far = S.vel or {}, {}, 0, 0, 0 S.vel = now local k = setting 'blast'
  for _, q in ipairs(list) do local r = q.r if r ~= S.me and r ~= S.weapon and r ~= S.held then local v = U(GetVel(r))
    if v and v.x == v.x then local o = old[r] if o and len(v) > len(o) + 4 then
        n = n + 1 local kick = len(sub(v, o)) top = max(top, kick) far = max(far, len(sub(q.p, S.feet)))
        if k < .99 and k > 0 and not q.i.char and (S.mine or 0) < S.t then v = add(o, mul(sub(v, o), k)) SetVel(r, D(v)) end end now[r] = v end end end
  if n >= 3 and (S.blastLog or 0) < 60 then S.blastLog = (S.blastLog or 0) + 1 log('BLAST kicked', n, 'things, hardest', top, 'm/s, farthest', far, 'm away', (S.mine or 0) >= S.t and '(during the player\'s own force)' or '') end
end
local function handTick(dt, force, list)
  local ok, px, py, pz, fx, fy, fz, ux, uy, uz, vx, vy, vz = vr(4, 0)
  if not ok then return end
  local h, d, hu, hv = v3(px, py, pz), v3(fx, fy, fz), v3(ux, uy, uz), v3(vx, vy, vz)
  local push, bolt, grip = force % 2 >= 1, floor(force / 2) % 2 >= 1, floor(force / 4) % 2 >= 1
  local drawn, loose = floor(force / 8) % 2 >= 1, floor(force / 16) % 2 >= 1       -- hand drawn back at the shoulder; the moment a charged push is let go
  if force ~= 0 and not S.held then                               -- the game aims powers from where the player faces: face the hand's target
    local t = handTarget(h, d, list, grip) local dir = t and sub(U(GetPos(t)), S.feet) or d
    if S.force == 0 or bolt or loose then local w = drawn and S.look or flat(dir) try('faceHand', SetFwd, S.me, D(w)) end
    if (S.force == 0 or loose and floor(S.force / 16) % 2 < 1) and (S.aimLog or 0) < 30 then S.aimLog = (S.aimLog or 0) + 1 log('POWER', force, 'hand', show(d), 'target', t and GetName(t) or 'none') end
    S.target = t
  elseif S.held then S.target = nil end
  if S.who == 1 then bolt = false end                              -- Darth Vader's power there is a choke, no lightning
  if bolt then local t = alive(S.target) and U(GetPos(S.target)) local i = t and info(S.target)     -- drawn from the left hand by the mod
    local to = t and v3(t.x, t.y + (i.lo + i.hi) * .55, t.z) local by = 'person'
    if alive(S.held) then local p = U(GetPos(S.held)) to = p and centre(S.held, p) or to by = 'held'          -- what is in the grip is what gets hit
    elseif not t then local o = handTarget(h, d, list, true) local p = o and U(GetPos(o)) if p and len(sub(p, h)) < 20 then to = centre(o, p) by = 'thing' end end
    if not to then to = add(h, mul(d, 9)) by = 'air' end vr(10, 1, to.x, to.y, to.z)
    if by ~= S.zapBy and (S.zapLog or 0) < 40 then S.zapBy = by S.zapLog = (S.zapLog or 0) + 1 log('LIGHTNING ends at', by, len(sub(to, h)), 'm away') end
  elseif S.zapping then vr(10, 0) end S.zapping = bolt
  if grip then
    if not S.held then for _, q in ipairs(list) do if IsGripped(q.r) then gripStart(q, h, d, hu) break end end
    elseif not alive(S.held) or not IsGripped(S.held) then S.held = nil
    else gripMove(dt, h, d, hu) S.heldV = hv end
  elseif S.held then
    if alive(S.held) and S.heldV and len(S.heldV) > .7 then S.throw = {r = S.held, v = mul(S.heldV, setting 'throwPower'), n = 3} end
    log('GRIP released after', S.grip.t, 's, object travelled', S.grip.moved, 'turned', S.grip.turned, 'worst turn error', S.grip.off, S.grip.sets and 'placed ' .. S.grip.sets .. ' times, kept ' .. (S.grip.kept or 0) or '') S.held = nil
  end
  if S.throw then local t = S.throw if alive(t.r) then try('throw', SetVel, t.r, D(t.v)) end t.n = t.n - 1 if t.n <= 0 then S.throw = nil end end
  S.force = force
end

-- ------------------------------------------------------------------ frame
-- The marker only shows what the hand points at, found by the very same call the grip uses. It decides nothing.
local Targets = fn(ai, 'ai', 'IsRenTargetingRen')
-- Only writes to the log: what was in front of the hand when a grip took hold of something, and when it did not.
local function gripLog(dt, force)
  if floor(force / 4) % 2 < 1 then S.gl = nil return end
  if not S.gl then S.gl = {t = 0, r = S.target} end local g = S.gl g.t = g.t + dt if g.done or not (S.held or g.t > .6) then return end g.done = true
  S.gripTries = (S.gripTries or 0) + 1 if S.gripTries > 150 then return end
  local r = S.held or g.r local p = alive(r) and U(GetPos(r)) if not p then log('GRIPTRY nothing held, nothing in front of the hand') return end
  local v = sub(p, S.head) local flatl = sqrt(v.x * v.x + v.z * v.z)
  log('GRIPTRY', S.held and 'held' or 'NOT held', S.held and S.held ~= g.r and '(another one)' or '', 'up', math.deg(math.atan2(v.y, flatl)), 'deg, away', len(v), 'type', GetType(r), 'mass', GetMass and GetMass(r) or '?', 'person', info(r).char, 'game targets it', Targets and tostring(Targets(S.me, r)) or '?')
end
local function markTick(force, list)
  if S.held or force ~= 0 or setting 'ownMark' <= .5 then return end local ok, x, y, z, dx, dy, dz = vr(4, 0) if not ok then return end
  local t, q = handTarget(v3(x, y, z), v3(dx, dy, dz), list, true) if not alive(t) then return end
  local p, a, b = U(GetPos(t)) if Box then a, b = Box(t) a, b = U(a), U(b) end if not (p and a and b) then return end
  local c, s = mul(add(a, b), .5), sub(b, a) if len(sub(c, p)) < 8 and s.y < 8 then vr(26, c.x, c.y, c.z, s.y * .5, max(s.x, s.z) * .5) end
end
local function faceView(dt, force)                               -- standing still, the (hidden) body turns to where the player looks; walking is left to the game
  local o = S.lastFeet S.lastFeet = S.feet if not o or dt <= 0 or not S.look then return end
  local v = sub(S.feet, o) if S.steer or S.cine or len(v) / dt > .25 or force ~= 0 or S.held then S.stand = 0 return end S.stand = (S.stand or 0) + dt
  if S.stand > .25 then local f = U(GetFwd(S.me)) if f and dot(flat(f), S.look) < .94 then SetFwd(S.me, D(S.look)) S.faced = (S.faced or 0) + 1 end end
end
-- Blocking and fighting make the game light its own blade. Its "cinematic mode" for sabers hands the blade to scripts: there it stays retracted.
local CineStart, CineRetract, CineEnd = fn(player, 'player', 'CinematicSaberStart'), fn(player, 'player', 'CinematicSaberRetract'), fn(player, 'player', 'CinematicSaberEnd')
local function bladeOff()
  if not CineStart or not CineEnd then return end local want = setting 'hideBlade' > .5 and not (S.cine and not S.cineMine and (S.play or 0) <= 8) and S.n > 45 and alive(S.weapon)
  if want and not S.bladeOff then S.bladeOff, S.bladeAgain, S.hush = S.n, nil, S.t + 1 CineStart(S.me, false) if CineRetract then CineRetract(S.me) end if (S.bladeLog or 0) < 10 then S.bladeLog = (S.bladeLog or 0) + 1 log('BLADE of the game held back') end
  elseif want and S.bladeAgain then S.bladeAgain = nil CineStart(S.me, false) if CineRetract then CineRetract(S.me) end S.hush = S.t + 1 log('BLADE of the game held back again after a scene')
  elseif want and CineRetract and (S.n - S.bladeOff) % 60 == 0 then CineRetract(S.me) S.hush = S.t + .3
  elseif not want and S.bladeOff then S.bladeOff = nil CineEnd(S.me) if (S.bladeLog or 0) < 10 then S.bladeLog = (S.bladeLog or 0) + 1 log('BLADE given back to the game') end end
end
local function body(hidden)
  bladeOff() if S.hush then if S.t < S.hush then hushGame() else S.hush = nil end end vr(27, hidden and 1 or 0)
  if S.hidden ~= hidden or hidden then S.hidden = hidden try('hideBody', MakeInvisible, S.me, hidden) if alive(S.weapon) and S.n % 30 == 0 then try('showSaber', MakeInvisible, S.weapon, false) end end
end
-- The game's own switch for its HUD, which its cutscenes use too. If nothing disappears, the renderer leaves the pieces out.
local UI = g'ui' local HudEnable = fn(UI, 'ui', 'hudEnable')
local function hudTick()
  local want = setting 'hideHud' > .5 and not S.qte and (S.sdT or 0) <= 0
  if want then
    if not S.hudOff then S.hudOff, S.hudWas, S.hudBy = S.n, vr(30), nil if S.hudWas >= 60 then S.hudOff = nil return end end
    if HudEnable and (S.n - S.hudOff) % 15 == 0 then HudEnable(false) end
    if not S.hudBy and S.n - S.hudOff > 45 then local now = vr(30) if now < 60 then S.hudBy = (now > S.hudWas * .6) and 'renderer' or 'game' log('HUD pieces', S.hudWas, '->', now, 'hidden by the', S.hudBy) end end
    if S.hudBy == 'renderer' then vr(31) end
  elseif S.hudOff then S.hudOff = nil if HudEnable then HudEnable(true) end log('HUD back on') end
end
local blurFn = {}
local function blurOff()
  for _, n in ipairs {'DepthOfFieldFarBlurAmount', 'DepthOfFieldNearBlurAmount'} do local k = 'PushForever' .. n if blurFn[n] == nil then local f = vfx and vfx[k] blurFn[n] = f and guard(k, f) or false end if blurFn[n] then blurFn[n](0) end end
end
local function release(quick) if S.camOn then S.camOn = false S.camSet = nil vr(9, 0) vr(10, 0) if alive(S.me) then try('ResetToPlayer', ResetToPlayer, S.me, quick and 0 or .3) end end if not quick then body(false) end end
-- Which character is being played: the prologue is Darth Vader's. The game answers that itself, by the file the character was made from.
local function whoAmI(me)
  local v = IsType and (IsType(me, 'playerDarthVader.actor.xml') or IsType(me, 'darthVader.actor.xml')) and true or false
  local w = GetWeapon and GetWeapon(me) local vw = IsType and alive(w) and IsType(w, 'lightSaberDarthVader.actor.xml') and true or false
  local rad, high = nil, nil if Capsule then rad, high = Capsule(me) end S.who = (v or vw) and 1 or 0 vr(34, S.who)
  log('WHO', S.who == 1 and 'Darth Vader' or 'Starkiller', 'by body', v, 'by weapon', vw, 'usual player file', IsType and IsType(me, 'player.actor.xml'), 'weapon there', alive(w), 'capsule', rad, high)
end
-- ------------------------------------------------------------------ quick-time events: finishing moves, saber locks, force locks, the cage
-- What each stage of a finishing move asks for, as written in the game's own finishing-move data: block = when the window opens, then the buttons
-- (X saber, B push, A jump, Y lightning; m = tap quickly). A stage without a button only plays.
;(function()
local STAGES = {
  ToShadowGuard = 'Stage1 Stage2=0.15YX Stage2_Failure Stage3_Saber Stage3_Push Stage3_Lightning',
  ToEmpPalpatine = 'Stage1=0.6A Stage1Failure Stage2=1.5B Stage2Failure Stage3=2X Stage3Failure Stage4=3B Stage4Failure Stage5',
  ToRoyalGuard = 'Stage1 Stage2=0.15B Stage2_Failure Stage3_Push',
  ToBDVader = 'Stage1 Stage2=0B Stage3=2.25B Stage4 Stage5=5.25X Stage6=6.25X Stage7',
  ToDarthVader = 'Stage1 Stage2=0.1B Stage2Failure Stage3=0.7B Stage3Failure Stage4 Stage5=0.12X Stage5Failure Stage6=0.75X Stage6Failure Stage7=3.2X Stage7Failure Stage8',
  ToFemaleRancor = 'Stage1=1.5Y Stage1_Failure Stage2=2.8X Stage2_Failure Stage3=1.4B Stage3_Failure Stage4=0.6Y Stage4_Failure Stage5_Saber Stage5_Push Stage5_Lightning',
  ToMaris = 'Stage1 Stage2=1A Stage2Failure Stage3=1.75B Stage3Failure Stage4 Stage5 Stage6=0X Stage6Failure Stage7=2.75X Stage7Failure Stage8',
  ToBullRancor = 'Stage1=1.5Y Stage1_Failure Stage2=2.8X Stage2_Failure Stage3=1B Stage3_Failure Stage4=0.4A Stage4_Failure Stage5_Push',
  ToShaakTi = 'Stage1=0.1X Stage1_Failure Stage1A Stage1B=0.5X Stage1C Stage2=16.5A Stage2_Failure=2A Stage3=0.1A Stage3_Failure Stage3_Win Stage4 Stage5 Stage6=0.2B Stage6A Stage6B Stage6C Stage6D Stage6_Failure Stage7=6.75Y Stage7_Failure=1.5Y Stage8 Stage9 Stage9_Failure=1.5Y Stage10 Stage11',
  ToGenericJedi = 'Stage1 Stage2=0.75B Stage3 Stage4=0.75B Stage5 Stage6=0.1B Stage7',
  ToMaul = 'Stage1=0.1X Stage2 Stage2Fallback Stage3 Stage3Fallback Stage4=0.1A Stage4Fallback Stage5 Stage5Fallback Stage6=0.1X Stage6Fallback Stage7 Stage7Fallback Stage8 Stage8Fallback Stage8Loop=0.1X Stage9',
  ToKota = 'Stage1=3.25X Stage1_Failure=2.5X Stage2 Stage3=1A Stage3a_Failure Stage3b_Failure Stage4=3B Stage4_Failure Stage5',
  ToJunkTitan = 'Stage1=1.5mY Stage1_Failure Stage2=0.6YB Stage2_Failure Stage3_Saber Stage3_Push Stage3_Lightning',
  ToKazdan = 'Stage1=0.2B Stage1Fallback Stage2=2X Stage2Fallback Stage3=0.45Y Stage3Fallback Stage4=2.5A Stage4Fallback Stage5',
  ToUltimateEvilBoss1 = 'Stage1=0.1X Stage1Fallback=1X Stage2=6A Stage2Fallback=0.8A Stage3',
  ToUltimateEvilBoss2 = 'Stage1=7.5X Stage1Fallback=3.5X Stage2=10A Stage2Fallback=9A Stage3',
  ToATST = 'Stage1=0A Stage1_Failure Stage2_Saber=0.3X Stage2_Saber_Failure Stage3_Saber',
}
local PAD = {X = 0x4000, B = 0x2000, A = 0x1000, Y = 0x8000}
local anim = g'animation'
local Playing, OutSig, ChoreNames = fn(anim, 'animation', 'IsBlockPlaying'), fn(anim, 'animation', 'IsOutSignalSet'), fn(anim, 'animation', 'GetAllChoreNames')
local BlockCount, BlockAt = fn(anim, 'animation', 'GetChoreBlockCount'), fn(anim, 'animation', 'GetChoreBlockNameByIndex')
local Synced, Find, Axis = fn(player, 'player', 'GetSyncedWithID'), fn(ren, 'ren', 'Find'), fn(ronin, 'ronin', 'InputGetMappedAxisValue')
local MashState, RockState, SwingState = findAny 'GetButtonMashTestState', findAny 'GetStickRockTestState', findAny 'GetButtonSwingMeterTestState'
local RUNS = 0 do local ok, v = pcall(function() return (game.miniGameTestState or player.miniGameTestState).kProcessing end) if ok and rawtype(v) == 'number' then RUNS = v end end
local MASTER, kept = 'FinishingMove_FromPlayer', {}               -- kept: which of several possible buttons was right last time

local function pad(btn, lx, hold) vr(36, btn or 0, lx or 0, hold and 1 or 0) end
local function tap(q, key, on, off) q.tn = (q.tn or 0) + 1 local down = (q.tn - 1) % (on + off) < on pad(down and PAD[key] or 0) return down end

local function parse(line)
  local list = {} for name, eq in line:gmatch '([%w_]+)(=?%S*)' do local b = {name = name} if eq ~= '' then local o, m, k = eq:match '^=([%d%.]+)(m?)(%u+)$' if o then b.open, b.mash, b.keys = tonumber(o), m == 'm', k end end list[#list + 1] = b end return list end
local function blocksOf(r, chore)                                   -- a finishing move that is not in the list: its stages are asked from the game, its buttons are found by trying
  local list, n = {}, BlockCount and BlockCount(r, chore) or 0
  for i = 0, min(n or 0, 30) do local b = BlockAt and BlockAt(r, chore, i) if rawtype(b) == 'string' and b ~= '' then list[#list + 1] = {name = b, open = .3, keys = '', new = true} end end
  if #list == 0 then for i = 1, 9 do list[i] = {name = 'Stage' .. i, open = .5, keys = '', new = true} end end return list end
local MatchState, Mode, State = findAny 'GetButtonMatchTestState', fn(camera, 'camera', 'GetPositionMode'), fn(ai, 'ai', 'GetCurrentMovesetState')
local ALL = {} for name, line in pairs(STAGES) do ALL[name] = parse(line) end
local EVERY = {} do local seen = {} for _, l in pairs(ALL) do for _, b in ipairs(l) do if not seen[b.name] then seen[b.name] = true EVERY[#EVERY + 1] = b.name end end end end
local function playsAny(r, chore, list) if Playing(r, chore) then return true end for _, b in ipairs(list) do if Playing(r, chore, b.name or b) then return true end end end
local function partner(q)
  local me, c = S.me, {} local r = Synced and Synced(0) if alive(r) and r ~= me then c[1] = r end
  for _, o in ipairs(S.list or {}) do if (o.i.char or S.foe[o.r]) and o.r ~= c[1] then c[#c + 1] = o.r end end
  for i = 1, min(#c, 8) do local has = {} local t = ChoreNames and ChoreNames(c[i]) if rawtype(t) == 'table' then for k, n in pairs(t) do n = rawtype(n) == 'string' and n or k if rawtype(n) == 'string' and n:find '^FinishingMove_To' then has[#has + 1] = n end end end
    if #has > 0 and not q.kind1 then q.kind1 = ALL[has[1]:sub(15)] log('QTE', GetName(c[i]), 'has the finishing move', table.concat(has, ' '), q.kind1 and 'known' or 'not in the list') end
    for name, l in pairs(ALL) do if playsAny(c[i], 'FinishingMove_' .. name, l) then return c[i], 'FinishingMove_' .. name, l end end
    for _, n in ipairs(has) do local l = blocksOf(c[i], n) if playsAny(c[i], n, l) then return c[i], n, l end end end
  if playsAny(me, MASTER, EVERY) then return me, MASTER, q.kind1 or blocksOf(me, MASTER) end
end
local function keysFor(b) local k = b.keys for c in ('XBYA'):gmatch '.' do if not k:find(c) then k = k .. c end end return k end
-- The stage cannot be seen: the buttons are found by trying. With luck the game tells when it waits for one; otherwise they take turns.
local function other(q) if #q.try < 2 then return 1 end if #q.try == 2 and math.random() < .35 then return q.at end return (q.at + math.random(#q.try - 1) - 1) % #q.try + 1 end   -- by chance: a fixed order can go round in circles with the game's own
local function blind(q, dt, auto)
  if not q.try then local l, seen = {}, {} for _, b in ipairs(q.kind1 or {}) do if b.keys then local k = b.keys:sub(1, 1) if not seen[k] then seen[k] = true l[#l + 1] = k end end end if #l == 0 then l = {'B', 'X', 'A', 'Y'} end q.try, q.at, q.bt = l, 1, 0 log('QTE stages not visible, trying', table.concat(l, ' ')) end
  local m = MatchState and MatchState(S.me) if rawtype(m) ~= 'number' or m < 0 then m = nil end
  if m ~= q.mWas then if q.mWas == RUNS then log('QTE button', q.try[q.at], 'answer', m) if q.lastKey then q.at = other(q) q.bt = 0 end q.lastKey = nil end q.mWas = m if m then q.sawMatch = true end end
  if not auto then return end
  q.bt = q.bt + dt if not q.sawMatch and q.bt > .55 then q.bt = 0 q.at = other(q) end
  if q.sawMatch and m ~= RUNS then pad() return end
  if q.bt < .12 then pad() return end tap(q, q.try[q.at], 3, 4) q.lastKey = q.try[q.at]
end
local function finisher(q, dt, auto)
  if not q.who and S.n % 6 == 0 then q.who, q.chore, q.blocks = partner(q) q.on = {} if q.who then log('QTE finishing move', q.chore, 'on', GetName(q.who), 'stages', #q.blocks) end end
  if q.t >= (q.say or 0) and q.t < 60 then q.say = q.t + 2 local r = Synced and Synced(0) log('QTE state', State and State(S.me), 'synced with', r, alive(r) and State and State(r), 'camera', Mode and Mode(), 'match', MatchState and MatchState(S.me), 'mash', MashState and MashState(S.me), 'window', OutSig(S.me, 'Out_FinishingMoveWindow'), 'ready', OutSig(S.me, 'Out_FinishingMoveReady'), 'plays', playsAny(S.me, MASTER, EVERY)) end
  if not q.who or not alive(q.who) then q.who = nil if q.t > 1 then blind(q, dt, auto) elseif auto then pad() end return end
  for _, b in ipairs(q.blocks) do local on = Playing(q.who, q.chore, b.name) and true or false
    if on and not q.on[b] then
      local was = q.cur if was and was.keys and q.pressed then                      -- did the button of the stage before work?
        local id = q.chore .. was.name local k = kept[id] or {i = 1, bad = 0} kept[id] = k local from, to = tonumber(was.name:match '%d+'), tonumber(b.name:match '%d+') local bad = b == was or b.name:find 'Fail' or b.name:find 'Fallback' or from and to and to < from
        if bad then k.bad = k.bad + 1 if k.bad >= ((#was.keys == 1 and not was.new and k.i == 1) and 3 or 1) then k.bad, k.i = 0, k.i % 4 + 1 end else k.bad = 0 end
        log('QTE stage', was.name, 'button', q.pressed, bad and 'did not count ->' or 'worked ->', b.name)
      else log('QTE stage', b.name, b.keys and 'wants ' .. (b.new and 'an unknown button' or b.keys) .. ' after ' .. b.open .. ' s' or 'plays') end
      q.cur, q.st, q.tn, q.pressed = b, 0, 0, nil end
    q.on[b] = on end
  local b = q.cur q.st = (q.st or 0) + dt if not auto then return end
  if not b or not b.keys or q.st < b.open + .1 then pad() return end
  local k = kept[q.chore .. b.name] local key = keysFor(b):sub(k and k.i or 1, k and k.i or 1) q.pressed = key
  if b.mash then tap(q, key, 2, 1) else tap(q, key, 3, 7) end
end
local function forceLock(q, dt, auto)
  local me = S.me local m, mp, r, rp, s, sp, st if MashState then m, mp = MashState(me) end if RockState then r, rp = RockState(me) end if SwingState then s, sp, st = SwingState(me) end
  if m == -1 then m = nil end local n = (m == RUNS and 1 or 0) + (r == RUNS and 1 or 0) + (s == RUNS and 1 or 0)
  if not q.how or n == 1 then local h = n == 1 and (m == RUNS and 'push' or r == RUNS and 'grip' or 'lightning') or (q.force % 8 >= 4 and 'grip' or q.force % 4 >= 2 and 'lightning' or 'push')
    if h ~= q.how then q.how = h log('QTE force lock with', h, 'states', m, r, s, 'running is', RUNS) end end
  q.st = (q.st or 0) + dt if q.st > .5 then q.st = 0 log('QTE force lock', q.how, 'push', m, mp, '| grip', r, rp, '| lightning', s, sp, st) end
  if not auto then return end
  if q.how == 'push' then tap(q, 'B', 2, 1) elseif q.how == 'grip' then pad(0, floor(q.t / .1) % 2 == 0 and 1 or -1, true)
  else local at = rawtype(st) == 'number' and st or (q.t - .04) % .7 q.gap = (q.gap or 9) + 1 if at > .48 and at < .55 and q.gap > 4 then q.gap = 0 end pad(q.gap < 2 and PAD.Y or 0) end   -- the needle is in the red from .50 to .60 s for everyone
end
-- Is a finishing move still going on? By the state of the player's figure, by its stages, or, if neither can be read, by asking for the camera now and then:
-- as long as the finishing move holds it, the game does not give it.
local function going(q)
  if q.t < 1.5 then return true end
  local st = State and State(S.me) if rawtype(st) == 'string' and st:find 'inishing' then q.told = true return true elseif q.told then return false end
  if q.who and alive(q.who) and playsAny(q.who, q.chore, q.blocks) then q.seen = q.t return true end
  if q.seen then return q.t - q.seen < .4 end
  if q.asked then q.asked = nil local e = U(try('GetEye', camera.GetEye)) if e and S.camSet and len(sub(e, S.camSet)) < .1 then return false end
  elseif q.t - (q.askAt or 0) > .5 then q.askAt = q.t q.asked = true camTick() end
  return true
end
local function which()
  local me = S.me if OutSig and OutSig(me, 'Out_IsSaberLocked') then return 'saber lock' end if OutSig and OutSig(me, 'Out_IsForceLocked') then return 'force lock' end
  if Playing and Playing(me, MASTER) or OutSig and OutSig(me, 'Out_FinishingMoveReady') then return 'finishing move' end
  if MashState and (S.qte or S.n % 5 == 0) and OutSig and OutSig(me, 'Out_Immobilised') and MashState(me) == RUNS then return 'cage' end
end
function S.qteTick(dt, force, cine)
  S.busy = nil if cine then S.qte = nil return end local kind = which() local q = S.qte if q and q.kind == 'finishing move' then if going(q) then kind = q.kind else kind = nil q.gone = 9 end end
  if q and q.kind ~= kind then q.gone = (q.gone or 0) + 1 if kind or q.gone > 3 then log('QTE', q.kind, 'over after', q.t, 's') S.qte = nil q = nil else kind = q.kind end elseif q then q.gone = 0 end
  if kind and not q then q = {kind = kind, t = 0, force = force or 0} S.qte = q log('QTE', kind, 'begins,', setting 'autoQte' > .5 and 'answered by the mod' or 'by hand', 'powers held', q.force) end
  if q then q.t = q.t + dt local fine = q.t < (kind == 'finishing move' and 180 or 20) local auto = setting 'autoQte' > .5 and fine S.busy = fine if fine then vr(37, 1) end
    if S.hudOff then S.hudOff = nil local ui = g'ui' if ui then try('hudEnable', ui.hudEnable, true) end end   -- the button on the screen has to be seen
    if kind == 'finishing move' then finisher(q, dt, auto) elseif kind == 'force lock' then forceLock(q, dt, auto) elseif auto then tap(q, kind == 'cage' and 'B' or 'X', 2, 1) end
    return end
  if S.sd == nil or S.n == 60 then S.sd = Find and Find('StarDestroyerScripts') and true or false if S.sd then log('QTE this is the Star Destroyer battle: both sticks go to the game while it is being pulled') end end
  if S.sd and Axis then local a, b = Axis('MiniGameLeftStickX', 0) or 0, Axis('MiniGameLeftStickY', 0) or 0 if abs(a) + abs(b) > .05 then S.sdT = 60 end S.sdT = (S.sdT or 0) - 1 if S.sdT > 0 then vr(37, 2) end end
end
end)()
local function tick(dt)
  S.t = S.t + dt S.n = S.n + 1
  local me = GetPlayer(0) if not alive(me) then S.me = nil S.camSet = nil return end
  if me ~= S.me then S.me = me S.info, S.prev, S.cut, S.list, S.pool, S.todo, S.n = {}, {}, {}, {}, {}, nil, 0 S.checks, S.near2, S.secOf, S.foe, S.hp, S.dying = {}, {}, {}, {}, {}, {} S.pooled, S.ltype, S.lok, S.noLaunch, S.lhow = nil, S.ltype, nil, nil, S.lhow S.humming, S.voice, S.cued, S.swing, S.tipWas, S.bladeOff = nil, nil, nil, nil, nil, nil S.weapon, S.held, S.blade, S.camOn, S.force, S.play = nil, nil, nil, nil, 0, 0
    local x, y, z, p = vr(32, 0) S.goesOn = p and p > 0 and len(sub(U(GetPos(me)), v3(x, y, z))) < 2.5 or false
    local f = U(GetFwd(me)) vr(8, math.atan2(f.x, f.z), S.goesOn and 1 or 0) whoAmI(me) log('PLAYER', GetName(me), 'at', show(U(GetPos(me)))) S.hudOff, S.qte, S.sd, S.sdT, S.scene, S.busy = nil, nil, nil, nil, nil, nil
    -- the options page of the game reloads everything around the player: that is no new start
    if S.goesOn then S.play = p log('PLAY goes on after', p, 's') end end
  if S.n == 20 or S.n == 90 then whoAmI(me) end
  if S.n % 15 == 1 then for _, k in ipairs(KEYS) do set[k] = vr(6, k) end end
  if S.n % 600 == 0 then S.prev, S.info = {}, {} end
  S.feet = U(GetPos(me)) S.head = add(S.feet, v3(0, 1.5, 0))
  local tracking, force, matched, menu, two, flatPic, turned, yawed = vr(2, dt, S.feet.x, S.feet.y, S.feet.z, (not S.scene and (not S.cine or S.cineMine or (S.play or 0) > 8 and setting 'sceneFirst' > .5)) and 1 or 0)
  local cine = CinePlaying and try('Cinematic', CinePlaying)
  try('quickTime', S.qteTick, dt, force, cine)
  if not tracking then S.cine = nil release() return end
  if cine and not S.cine then hum(false) S.cine, S.cineN, S.cineMine = true, 0, false log('CINEMATIC started after', S.play or 0, 's of play') if (S.play or 0) > 8 and setting 'sceneFirst' > .5 then vr(15, 6) end release(true) end
  if cine and not S.cineMine then S.cineN = S.cineN + 1                 -- a scene close to the player in the middle of play is watched from his own eyes; the first steps only find out where its camera stands
    if S.cineN == 4 and (S.play or 0) > 8 and setting 'sceneFirst' > .5 then local e = U(try('GetEye', GetEye)) local far = e and len(sub(e, S.head)) or 999 S.cineMine = far < 14 log('CINEMATIC camera', far, 'm away ->', S.cineMine and 'staying in first person' or 'its own camera') end
    if S.cineN >= 4 and not S.cineMine then body(false) end
    if not S.cineMine then S.play = S.cineN > 4 and 0 or S.play vr(32, 1, S.feet.x, S.feet.y, S.feet.z, S.play or 0) return end end
  if cine and S.cineMine then vr(15, 4) end
  if S.cine and not cine then S.cine = nil log('CINEMATIC over') S.bladeAgain = true if not S.cineMine then local f = U(GetFwd(me)) if f then vr(33, math.atan2(f.x, f.z)) end end end
  S.play = (S.play or 0) + dt if S.n % 10 == 0 then vr(32, 1, S.feet.x, S.feet.y, S.feet.z, S.play) end
  if S.busy then                                                    -- a quick-time event is a scene of the game: seen through the game's own camera, with the whole figure
    if not S.scene then S.scene = true hum(false) S.blade = nil release(true) log('SCENE third person for the', S.qte and S.qte.kind) end body(false) return
  elseif S.scene then S.scene = nil S.bladeAgain = true local f = U(GetFwd(me)) if f then vr(33, math.atan2(f.x, f.z)) end log('SCENE over, first person again') end
  camTick() vr(15, 4) body(setting 'hideBody' > .5 and setting 'hideBody' ~= nil) if not S.cine then pcall(hudTick) end
  if setting 'noBlur' > .5 and S.n % 60 == 2 then blurOff() end
  if menu then saberTick(dt, true) pcall(saberSounds, dt, true) return end
  S.list = scan(S.head, true)
  if turned then S.blade = nil                                   -- a snap turn is not a swing; in a smooth turn the last blade place turns along
  elseif S.blade and yawed and abs(yawed) > 1e-4 then local c, n = math.cos(yawed), math.sin(yawed)
    local function t(a) local x, z = a.x - S.feet.x, a.z - S.feet.z return v3(S.feet.x + x * c + z * n, a.y, S.feet.z + z * c - x * n) end S.blade.a, S.blade.b = t(S.blade.a), t(S.blade.b) end
  do local f = U(GetFwd(me)) if f then local turn, x, z = vr(11, dt, S.feet.x, S.feet.y, S.feet.z, f.x, f.z) S.steer = turn if turn and x and not S.cine then SetFwd(me, D(v3(x, 0, z))) end end end   -- walking: the body faces where the stick points
  faceView(dt, force) saberTick(dt) pcall(saberSounds, dt)
  local list = S.list pcall(foeTick) try('cutCheck', cutCheck) try('dying', S.dyingTick, dt) try('sectorTick', sectorTick)
  blastTick(dt, force, list) handTick(dt, force, list) markTick(force, list) pcall(gripLog, dt, force)
  if S.n % 300 == 0 then
    local e = {} for k, n in pairs(errs) do e[#e + 1] = k .. ':' .. n .. '/' .. (runs[k] or 0) end
    log('STATUS cam obeyed', S.camOk or 0, 'of', S.camN or 0, 'worst', S.camErr or 0, '| cuts', S.hits, 'deflects', S.deflects, 'body turned', S.faced or 0, '| bolts in flight at once', S.boltMax or 0, 'steps with bolts', S.boltSteps or 0, '| near', #list, 'of', S.nearAll or 0, '| errors', table.concat(e, ' '))
    S.camOk, S.camN, S.camErr, S.boltMax, S.boltSteps = 0, 0, 0, 0, 0
  end
end

local SM = {SCRIPT = 'tfuvr', RUN = true, OnMsg = function() end}
function SM.Update(self, dt) local ok, e = pcall(tick, rawtype(dt) == 'number' and dt or .033) if not ok then local n = (errs.tick or 0) + 1 errs.tick = n if n <= 5 then log('ERROR tick', e) end end end
ronin.OnUpdate.tfuvr = SM
log('script build', BUILD, 'attached to the game update')
return true
