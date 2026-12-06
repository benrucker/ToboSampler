-- TOBO SAMPLER: render the project with the video following the sampler.
-- Part of TOBO SAMPLER, Copyright (C) 2026 Tobokegao, a modified version of OtoSampler by tempma1n.
-- GNU Affero General Public License v3.0 (see LICENSE). Source: https://github.com/tobokegao/ToboSampler
-- 1. A dry-run render (nothing is written) lets the JSFX record, on a grid of 120 points a second, which part of its
--    video file it plays (the newest sounding voice).
-- 2. From that record, video items of the file are laid out on the track "TOBO video (rendered)" (made on top): one item
--    for each stretch where the read position moves at a steady speed (start offset + play rate), a still item where it
--    stands, the last frame held through silence.
-- 3. The live track "TOBO video" (moved around by the sync script) is muted, and the project is rendered with the most
--    recent render settings (choose a video format there first, e.g. MP4).
-- The rendered items stay and show in playback until the project changes or the sampler is played live while REAPER is
-- stopped; then the sync script hides them again (they are made anew at each render, so they never go stale).
-- One TOBO SAMPLER with a video per project: all instances share one record.

local REC_HZ, REC_B = 120, 1000000            -- the JSFX's grid and table (ToboSampler.jsfx @block)
local LIVE_NAME, BAKE_NAME = "TOBO video", "TOBO video (rendered)"
local SECTION = "OtoSamplerToboUI"
local STILL = 0.0001                          -- play rate of a still item (REAPER keeps it; a frame stays put)
local TOL = 1 / 120                           -- the most a stretch may be off the recorded position (s of the file)
local MAX_RATE = 8
local VIDEO_EXT = { mp4 = true, mov = true, m4v = true, mkv = true, webm = true, avi = true, wmv = true, mpg = true, mpeg = true, flv = true }

local function fail(msg) reaper.MB(msg, "TOBO SAMPLER: render video", 0) end

reaper.gmem_attach("ToboSampler_video")
local g, w = reaper.gmem_read, reaper.gmem_write

-- ---------------------------------------------------------------- checks
local function gmem_string(base)
  local t = {}
  for i = 0, 4095 do local c = math.floor(g(base + i)); if c <= 0 then break end; t[#t + 1] = string.char(c) end
  return table.concat(t)
end
local n_inst = 0
for i = 0, reaper.CountTracks(0) - 1 do
  local tr = reaper.GetTrack(0, i)
  for j = 0, reaper.TrackFX_GetCount(tr) - 1 do
    local _, nm = reaper.TrackFX_GetFXName(tr, j, "")
    if nm:find("^JS") and nm:find("TOBO SAMPLER", 1, true) then n_inst = n_inst + 1 end   -- (not the video grid processor)
  end
end
if n_inst == 0 then return fail("No TOBO SAMPLER in this project.") end
local path = gmem_string(5000)
local ext = path:match("%.([%w]+)$")
if path == "" or not (ext and VIDEO_EXT[ext:lower()]) then return fail("The sampler has no video file loaded (load a video, e.g. an MP4).") end
if n_inst > 1 then
  if reaper.MB(n_inst .. " TOBO SAMPLERs are in this project. They share one record, so the video follows all of them mixed.\n\nGo on?",
               "TOBO SAMPLER: render video", 1) ~= 1 then return end
end

-- the frame rate of the output: from the render format when it is FFmpeg video (PMFF), else the project's
local function b64dec(s)
  local A = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/"
  s = s:gsub("[^%w%+/=]", "")
  return (s:gsub(".", function(x) if x == "=" then return "" end local r, f = "", (A:find(x, 1, true) - 1)
    for i = 6, 1, -1 do r = r .. (f % 2 ^ i - f % 2 ^ (i - 1) > 0 and "1" or "0") end return r end)
    :gsub("%d%d%d?%d?%d?%d?%d?%d?", function(x) if #x ~= 8 then return "" end local c = 0
    for i = 1, 8 do c = c + (x:sub(i, i) == "1" and 2 ^ (8 - i) or 0) end return string.char(c) end))
end
local AUDIO = { evaw = "WAV", ffia = "AIFF", l3pm = "MP3", vggo = "OGG", calf = "FLAC", sggo = "Opus", kpvw = "WavPack", ["2 ad"] = "DDP" }
local fps
do
  local _, fmt = reaper.GetSetProjectInfo_String(0, "RENDER_FORMAT", "", false)
  local raw = b64dec(fmt or "")
  if raw:sub(1, 4) == "PMFF" and #raw >= 36 then fps = string.unpack("<f", raw, 33) end
  local kind = AUDIO[raw:sub(1, 4)]
  if kind and reaper.MB("The render format is " .. kind .. " (sound only): the video will not be in the file.\n\n" ..
      "Choose a video format (e.g. MP4) in File > Render first. Render anyway?", "TOBO SAMPLER: render video", 1) ~= 1 then return end
  if not fps or fps <= 0 or fps > 240 then fps = reaper.TimeMap_curFrameRate(0) end
  if not fps or fps <= 0 then fps = 30 end
end

-- ---------------------------------------------------------------- 0. nothing else may read the file during the passes
-- Two readers of the video file at the same moment (the live item, even muted; old rendered items; the Video window)
-- stalled renders for 30 s on some frames and left them blank (measured). So, before the dry run: the old rendered
-- items and the live items go (the sync script makes the live items again when nothing rendered is shown), the Video
-- window is closed (opened again at the end).
-- The tracks the scripts make carry P_EXT:OtoSampler (live, live_grid, live_cell; rendered, rendered_grid,
-- rendered_cell); tracks made before the tags are found by their names.
local TAG = "P_EXT:OtoSampler"
local function tag_of(tr) local _, v = reaper.GetSetMediaTrackInfo_String(tr, TAG, "", false); return v end
local function set_tag(tr, v) reaper.GetSetMediaTrackInfo_String(tr, TAG, v, true) end
local function name_of(tr) local _, nm = reaper.GetSetMediaTrackInfo_String(tr, "P_NAME", "", false); return nm end
local function tracks_where(f)
  local out = {}
  for t = 0, reaper.CountTracks(0) - 1 do local tr = reaper.GetTrack(0, t); if f(tr, tag_of(tr), name_of(tr)) then out[#out + 1] = tr end end
  return out
end
local function is_rendered(tr, t, nm) return t == "rendered" or t == "rendered_grid" or t == "rendered_cell" or (t == "" and nm == BAKE_NAME) end
local function is_live(tr, t, nm) return t == "live" or t == "live_grid" or t == "live_cell" or (t == "" and nm == LIVE_NAME) end
local function clear_items(tr) for k = reaper.CountTrackMediaItems(tr) - 1, 0, -1 do reaper.DeleteTrackMediaItem(tr, reaper.GetTrackMediaItem(tr, k)) end end
-- NOTE TURN: the processors' drawing. A turn parameter is turn / 7 (0..1; turn 0..7 = (turn % 4) quarter turns
-- clockwise, + 4 = mirrored first). Turn 0 draws as before (fitted); a quarter turn is cropped to fill its cell, the
-- others are fitted.
OTO_TBLIT = "function tblit(in, x, y, w, h, o) local(sw, sh, r, rw, rh, k, dw, dh, aU, aV, bU, bV) (\n" ..
  "  o = floor(o * 7 + 0.5);\n" ..
  "  o <= 0 ? gfx_blit(in, 1, x, y, w, h) : input_info(in, sw, sh) && sw > 0 && sh > 0 ? (\n" ..
  "    r = o % 4;\n" ..
  "    r == 1 || r == 3 ? ( rw = sh; rh = sw; k = max(w / rw, h / rh); ) : ( rw = sw; rh = sh; k = min(w / rw, h / rh); );\n" ..
  "    dw = min(w, rw * k); dh = min(h, rh * k);\n" ..
  "    r == 0 ? ( aU = 1; aV = 0; bU = 0; bV = 1; ) : r == 1 ? ( aU = 0; aV = 1; bU = -1; bV = 0; )\n" ..
  "    : r == 2 ? ( aU = -1; aV = 0; bU = 0; bV = -1; ) : ( aU = 0; aV = -1; bU = 1; bV = 0; );\n" ..
  "    o >= 4 ? ( aU = -aU; aV = -aV; );\n" ..
  "    gfx_deltablit(in, x + (w - dw) / 2, y + (h - dh) / 2, dw, dh,\n" ..
  "      sw / 2 - (aU * dw + aV * dh) / (2 * k), sh / 2 - (bU * dw + bV * dh) / (2 * k), aU / k, bU / k, aV / k, bV / k, 0, 0);\n" ..
  "  );\n" ..
  ");\n"
local function tsel(name)   -- "t1 .. t16" picked by k (0-based)
  local c = ""
  for k = 1, 15 do c = c .. string.format("k == %d ? %s%d : ", k - 1, name, k) end
  return c .. name .. "16"
end
OTO_TSEL = tsel("t")
-- one picture: the track's own video, turned (only added while NOTE TURN is used)
function OTO_TURN_CODE()
  return "// TOBO video turn (TOBO SAMPLER NOTE TURN): the track's video, turned\n" ..
    "//@param1:t 'turn' 0 0 1 0.5 0.0001\n" .. OTO_TBLIT ..
    "gfx_set(0); gfx_fillrect(0, 0, project_w, project_h);\n" ..
    "input_info(0, iw, ih) ? tblit(0, 0, 0, project_w, project_h, t);\n"
end
local function turn_params()   -- the grid's parameters 2..17: each cell's turn
  local c = ""
  for k = 1, 16 do c = c .. string.format("//@param%d:t%d 'turn %d' 0 0 1 0.5 0.0001\n", k + 1, k, k) end
  return c
end
-- the grain video's processor (the same code as the sync script's OTO_LAYER_CODE): mixes the tracks "<prefix> 1" ..
-- "<prefix> 16" as sum(w f) / sum(w), the weights its 16 parameters
local function layer_code(prefix)
  local c = "// TOBO video layers (TOBO SAMPLER grain video): mixes the tracks \"" .. prefix .. " 1\" .. by the weights w1 .. w16\n"
  for k = 1, 16 do c = c .. string.format("//@param%d:w%d 'w%d' 0 0 1 0.5 0.0001\n", k, k, k) end
  c = c .. "//@param17:t 'turn' 0 0 1 0.5 0.0001\n" .. OTO_TBLIT   -- (NOTE TURN: all layers the newest note's)
  return c .. "gfx_set(0); gfx_fillrect(0, 0, project_w, project_h);\n" ..
    "ws = 0; i = 0;\n" ..
    "loop(16, w = i == 0 ? w1 : i == 1 ? w2 : i == 2 ? w3 : i == 3 ? w4 : i == 4 ? w5 : i == 5 ? w6 : i == 6 ? w7 : i == 7 ? w8 :\n" ..
    "    i == 8 ? w9 : i == 9 ? w10 : i == 10 ? w11 : i == 11 ? w12 : i == 12 ? w13 : i == 13 ? w14 : i == 14 ? w15 : w16;\n" ..
    "  sprintf(#nm, \"" .. prefix .. " %d\", i + 1); in = input_matchi(0, #nm);\n" ..
    "  in > -1000 && w > 0 ? ( ws += w; gfx_a = w / ws; tblit(in, 0, 0, project_w, project_h, t); ); i += 1);\n" ..
    "gfx_a = 1;\n"
end
-- the grid processor (the same code as the sync script's): tiles the tracks "<prefix> 1" .. "<prefix> N", each turned
local function grid_code(prefix)
  return "// TOBO video grid (TOBO SAMPLER chord video): tiles the tracks \"" .. prefix .. " 1\" .. \"" .. prefix .. " N\"\n" ..
    "//@param1:n 'cells' 4 1 16 8 1\n" .. turn_params() .. OTO_TBLIT ..
    "n = max(1, min(16, floor(n + 0.5)));\n" ..
    "cols = ceil(sqrt(n)); rows = ceil(n / cols);\n" ..
    "cw = project_w / cols; ch = project_h / rows;\n" ..
    "gfx_set(0); gfx_fillrect(0, 0, project_w, project_h);\n" ..
    "k = 0;\n" ..
    "loop(n, sprintf(#nm, \"" .. prefix .. " %d\", k + 1); in = input_matchi(0, #nm);\n" ..
    "  in > -1000 ? tblit(in, (k % cols) * cw, floor(k / cols) * ch, cw, ch, " .. OTO_TSEL .. "); k += 1);\n"
end

reaper.Undo_BeginBlock()
for _, tr in ipairs(tracks_where(is_rendered)) do clear_items(tr) end
for _, tr in ipairs(tracks_where(is_live)) do clear_items(tr) end
local vwin = reaper.GetToggleCommandState(50125) == 1
if vwin then reaper.Main_OnCommand(50125, 0) end
local function finish() if vwin then reaper.Main_OnCommand(50125, 0) end reaper.Undo_EndBlock("TOBO SAMPLER: render video", -1) end

-- ---------------------------------------------------------------- 1. record
local T0 = reaper.time_precise()
local id = math.floor(g(85)) + 1
w(83, 0); w(84, 0); w(86, 0); w(90, 0)
w(82, id)
reaper.Main_OnCommand(43349, 0)              -- File: Dry run render project, using the most recent render settings
w(82, 0)
local T1 = reaper.time_precise()
if g(84) < 1 then finish(); return fail("The sampler recorded nothing during the dry run (is it bypassed, or not in the render?).") end
-- the record: 2 values a point (pass id, the newest voice) with one video track; 17 (pass id, 16 slots) with more;
-- 33 (pass id, 16 positions, 16 weights) for the grain video (the Grain engine with more)
local STRIDE = math.floor(g(89) + 0.5)
STRIDE = (STRIDE == 17 or STRIDE == 33) and STRIDE or 2
local LAYERS = STRIDE == 33
local NSLOT = STRIDE == 2 and 1 or math.max(2, math.min(16, math.floor(g(91) + 0.5)))
if g(90) == 1 then
  finish()
  return fail(string.format("The render is too long for the record (at most about %d minutes with %s).",
    math.floor(math.min(3000000, (7900000 - REC_B) / STRIDE) / REC_HZ / 60), STRIDE == 2 and "one video track" or "2 or more video tracks"))
end
local kmax = math.floor(g(83))
local kmin
for k = 0, kmax do if g(REC_B + STRIDE * k) == id then kmin = k break end end
if not kmin then finish(); return fail("The record is empty.") end
-- (a sounding position carries the voice's NOTE TURN as + 1000000 x turn: split here)
local function raw(k, s) if k < 0 or k > kmax or g(REC_B + STRIDE * k) ~= id then return nil end return g(REC_B + STRIDE * k + 1 + s) end
local function grid(k, s) local v = raw(k, s); if v and v >= 0 then v = v - 1000000 * math.floor(v / 1000000) end return v end
local function turn_at(t, s) local v = raw(math.floor(t * REC_HZ + 0.5), s); return (v and v >= 0) and math.floor(v / 1000000) or nil end
local function weight(k, s) if not LAYERS or k < 0 or k > kmax or g(REC_B + STRIDE * k) ~= id then return 0 end return g(REC_B + STRIDE * k + 17 + s) end
local function head_at(t, s)                  -- recorded position of slot s at time t, nil = not recorded, -1 = silent
  local x = t * REC_HZ
  local k = math.floor(x)
  local a, b = grid(k, s), grid(k + 1, s)
  if a and b and a >= 0 and b >= a and b - a < 0.1 then return a + (b - a) * (x - k) end   -- between two points of one stretch
  return grid(math.floor(x + 0.5), s)
end
local T_START = g(88)                         -- the render's first frame starts here

-- the position wanted at the middle of every output frame (REAPER samples a frame at its middle); silence holds.
-- One video track: the time before the first note shows the first note's frame. More: a cell stays empty (no item)
-- until its slot's first note.
local f0, f1 = 0, math.floor((kmax / REC_HZ - T_START) * fps)
local slots, any = {}, false
local USE_TURN = false
local slots_w = nil
for s = 0, NSLOT - 1 do
  local want, first, ffirst = {}, nil, nil
  for f = f0, f1 do
    local h = head_at(T_START + (f + 0.5) / fps, s)
    if h and h >= 0 then want[f] = h; if not first then first, ffirst = h, f end end
  end
  if first then
    any = true
    if LAYERS then   -- (grain video: the weight at each frame's middle; 0 where the slot is empty, the held position hides)
      local wt = {}
      for f = f0, f1 do local h = want[f]; wt[f] = (h and h >= 0) and weight(math.floor((T_START + (f + 0.5) / fps) * REC_HZ + 0.5), s) or 0 end
      slots_w = slots_w or {}; slots_w[s] = wt
    end
    local from = NSLOT == 1 and f0 or ffirst
    local last = first
    for f = from, f1 do if want[f] then last = want[f] else want[f] = last end end
    -- NOTE TURN: the turn at each frame's middle, held through silence (before the first note: the first note's)
    local turn, lt = {}, nil
    for f = ffirst, f1 do local tv = want[f] and turn_at(T_START + (f + 0.5) / fps, s); if tv then lt = tv end; turn[f] = lt or 0 end
    for f = from, ffirst - 1 do turn[f] = turn[ffirst] end
    for f = from, f1 do if turn[f] ~= 0 then USE_TURN = true end end
    slots[s] = { want = want, from = from, turn = turn }
  end
end
if not any then finish(); return fail("The sampler did not sound in the rendered range: nothing to show.") end

-- ---------------------------------------------------------------- 2. stretches
local function stretches(want, from)
  local segs = {}
  local i = from
  while i <= f1 do
    local best = { i = i, n = 1, offs = want[i] - STILL * 0.5 / fps, rate = STILL }
    local j = i + 1
    while j <= f1 and j - i < 1800 do
      local span = (j - i) / fps
      local r = (want[j] - want[i]) / span
      local ok
      if math.abs(r) < 0.001 then
        ok = true
        for m = i, j do if math.abs(want[m] - want[i]) > TOL then ok = false break end end
        if ok then best = { i = i, n = j - i + 1, offs = want[i] - STILL * 0.5 / fps, rate = STILL } end
      elseif r > 0 and r <= MAX_RATE then
        ok = true
        for m = i, j do if math.abs(want[i] + r * (m - i) / fps - want[m]) > TOL then ok = false break end end
        if ok then best = { i = i, n = j - i + 1, offs = want[i] - r * 0.5 / fps, rate = r } end
      end
      if not ok then break end
      j = j + 1
    end
    segs[#segs + 1] = best
    i = i + best.n
  end
  return segs
end

-- ---------------------------------------------------------------- lay them out, render
reaper.PreventUIRefresh(1)
-- the rendered tracks: reused when their shape matches the video tracks setting (their items were cleared above, any
-- FX on them stays), else made anew on top of the project
local rparent        -- (the rendered folder: the grain video's weights go on its processor)
local cells = {}
do
  local trs = tracks_where(is_rendered)
  if NSLOT == 1 then
    if #trs == 1 and reaper.GetMediaTrackInfo_Value(trs[1], "IP_TRACKNUMBER") == 1 and tag_of(trs[1]) ~= "rendered_grid" then cells[0] = trs[1] end
  else
    local parent, n = nil, 0
    for _, tr in ipairs(trs) do
      local t = tag_of(tr)
      if t == "rendered_grid" then parent = parent or tr; rparent = tr
      elseif t == "rendered_cell" then local k = tonumber(name_of(tr):match("(%d+)$")); if k then cells[k - 1] = tr; n = n + 1 end end
    end
    local ok = parent and reaper.GetMediaTrackInfo_Value(parent, "IP_TRACKNUMBER") == 1 and n == NSLOT
    if ok then local _, code = reaper.TrackFX_GetNamedConfigParm(parent, 0, "VIDEO_CODE"); ok = (code:find("TOBO video layers", 1, true) ~= nil) == LAYERS end
    for s = 0, NSLOT - 1 do if not cells[s] then ok = false end end
    if not ok then cells = {} end
  end
  if next(cells) then
    for _, tr in ipairs(trs) do reaper.SetMediaTrackInfo_Value(tr, "B_MUTE", 0) end
  else
    for _, tr in ipairs(trs) do reaper.DeleteTrack(tr) end
  end
end
if next(cells) then
  -- reused (the processor's code renewed: an older one has no turn parameters)
  if rparent then
    reaper.TrackFX_SetNamedConfigParm(rparent, 0, "VIDEO_CODE", LAYERS and layer_code(BAKE_NAME) or grid_code(BAKE_NAME))
    if not LAYERS then reaper.TrackFX_SetParam(rparent, 0, 0, NSLOT) end
  end
elseif NSLOT == 1 then
  reaper.InsertTrackAtIndex(0, false)             -- on top: the upper track's video is the one shown
  cells[0] = reaper.GetTrack(0, 0)
  reaper.GetSetMediaTrackInfo_String(cells[0], "P_NAME", BAKE_NAME, true); set_tag(cells[0], "rendered")
else
  reaper.InsertTrackAtIndex(0, false)
  local parent = reaper.GetTrack(0, 0)
  reaper.GetSetMediaTrackInfo_String(parent, "P_NAME", BAKE_NAME, true); set_tag(parent, "rendered_grid")
  reaper.SetMediaTrackInfo_Value(parent, "I_FOLDERDEPTH", 1)
  local fx = -1
  for _, nm in ipairs({ "Video processor", "Video Processor", "video processor" }) do
    fx = reaper.TrackFX_AddByName(parent, nm, false, -1)
    if fx >= 0 then break end
  end
  if fx < 0 then
    reaper.PreventUIRefresh(-1); finish()
    return fail("Could not add REAPER's Video processor to the \"TOBO video (rendered)\" folder track, so the cells cannot be tiled.")
  end
  reaper.TrackFX_SetNamedConfigParm(parent, fx, "VIDEO_CODE", LAYERS and layer_code(BAKE_NAME) or grid_code(BAKE_NAME))
  if not LAYERS then reaper.TrackFX_SetParam(parent, fx, 0, NSLOT) end
  rparent = parent
  for s = 0, NSLOT - 1 do
    reaper.InsertTrackAtIndex(1 + s, false)
    local tr = reaper.GetTrack(0, 1 + s)
    reaper.GetSetMediaTrackInfo_String(tr, "P_NAME", BAKE_NAME .. " " .. (s + 1), true); set_tag(tr, "rendered_cell")
    if s == NSLOT - 1 then reaper.SetMediaTrackInfo_Value(tr, "I_FOLDERDEPTH", -1) end
    cells[s] = tr
  end
end
local nitems = 0
for s = 0, NSLOT - 1 do
  if slots[s] then
    for _, seg in ipairs(stretches(slots[s].want, slots[s].from)) do
      local it = reaper.AddMediaItemToTrack(cells[s])
      local tk = reaper.AddTakeToMediaItem(it)
      reaper.SetMediaItemTake_Source(tk, reaper.PCM_Source_CreateFromFile(path))   -- each take owns its own source
      reaper.SetMediaItemInfo_Value(it, "D_POSITION", T_START + seg.i / fps)
      reaper.SetMediaItemInfo_Value(it, "D_LENGTH", seg.n / fps)
      reaper.SetMediaItemInfo_Value(it, "B_LOOPSRC", 0)
      reaper.SetMediaItemTakeInfo_Value(tk, "D_STARTOFFS", seg.offs)
      reaper.SetMediaItemTakeInfo_Value(tk, "D_PLAYRATE", seg.rate)
      reaper.SetMediaItemTakeInfo_Value(tk, "B_PPITCH", 0)
      reaper.SetMediaItemTakeInfo_Value(tk, "D_VOL", 0)       -- the sound comes from the sampler
      nitems = nitems + 1
    end
  end
end
local npts = 0
if LAYERS and rparent then
  for s = 0, 15 do
    local env = reaper.GetFXEnvelope(rparent, 0, s, true)
    reaper.DeleteEnvelopePointRange(env, -1, 1e9)
    local wt = slots_w and slots_w[s]
    local last
    for f = f0, f1 do
      local v = wt and wt[f] or 0
      if v ~= last then reaper.InsertEnvelopePoint(env, T_START + f / fps, v, 1, 0, false, true); npts = npts + 1; last = v end
    end
    if last == nil then reaper.InsertEnvelopePoint(env, T_START, 0, 1, 0, false, true); npts = npts + 1 end
    reaper.Envelope_SortPoints(env)
  end
end
-- NOTE TURN: square envelopes on the turn parameters (the grid: one a cell; the grain video: one for all; one picture: a
-- turn processor on the rendered track, only while a turn is used)
local function turn_env(tr, fx, ix, turn)
  local env = reaper.GetFXEnvelope(tr, fx, ix, true)
  reaper.DeleteEnvelopePointRange(env, -1, 1e9)
  local last
  for f = f0, f1 do
    local v = (turn and turn[f] or 0) / 7
    if v ~= last then reaper.InsertEnvelopePoint(env, T_START + (f - 0.5) / fps, v, 1, 0, false, true); npts = npts + 1; last = v end
  end
  reaper.Envelope_SortPoints(env)
end
if NSLOT == 1 then
  local tr, fx = cells[0], -1
  for j = reaper.TrackFX_GetCount(tr) - 1, 0, -1 do
    local _, code = reaper.TrackFX_GetNamedConfigParm(tr, j, "VIDEO_CODE")
    if code and code:find("TOBO video turn", 1, true) then if USE_TURN and fx < 0 then fx = j else reaper.TrackFX_Delete(tr, j) end end
  end
  if USE_TURN and fx < 0 then
    for _, nm in ipairs({ "Video processor", "Video Processor", "video processor" }) do
      fx = reaper.TrackFX_AddByName(tr, nm, false, -1)
      if fx >= 0 then break end
    end
    if fx >= 0 then reaper.TrackFX_SetNamedConfigParm(tr, fx, "VIDEO_CODE", OTO_TURN_CODE()) end
  end
  if USE_TURN and fx >= 0 then turn_env(tr, fx, 0, slots[0] and slots[0].turn) end
elseif rparent then
  if LAYERS then turn_env(rparent, 0, 16, slots[0] and slots[0].turn)
  else for s = 0, NSLOT - 1 do turn_env(rparent, 0, s + 1, slots[s] and slots[s].turn) end end
end
reaper.PreventUIRefresh(-1)
reaper.UpdateArrange()
local T2 = reaper.time_precise()

reaper.Main_OnCommand(42230, 0)              -- File: Render project, using the most recent render settings, auto-close render dialog
finish()
-- the sync script shows the rendered items until the project changes (or the sampler is played live while stopped)
reaper.SetExtState(SECTION, "bake_state", tostring(reaper.EnumProjects(-1)) .. "|" .. reaper.GetProjectStateChangeCount(0), false)
reaper.SetExtState(SECTION, "bake_info", string.format("%d items, %d video track(s)%s, %.3f fps, frames %d..%d; dry run %.1f s, items %.1f s, render %.1f s",
  nitems, NSLOT, (LAYERS and string.format(" (grain layers, %d envelope points)", npts) or "") .. (USE_TURN and ", note turn" or ""), fps, f0, f1, T1 - T0, T2 - T1, reaper.time_precise() - T2), false)
