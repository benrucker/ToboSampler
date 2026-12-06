-- TOBO SAMPLER: video sync.
-- Part of TOBO SAMPLER, Copyright (C) 2026 Tobokegao, a modified version of OtoSampler by tempma1n.
-- GNU Affero General Public License v3.0 (see LICENSE). Source: https://github.com/tobokegao/ToboSampler
-- Keeps REAPER's video window on the frame of the loaded video file that the sampler is playing right now.
-- The JSFX publishes (gmem "ToboSampler_video") the read position of its newest sounding voice and the file it loaded;
-- this script puts that file on the track "TOBO video" (one item, its sound turned down) and moves the item on every
-- cycle so that the frame at the play position (or the edit cursor when REAPER is stopped) is the frame at the read
-- position. While nothing sounds, the last frame stays.
-- Run it again to stop it. Started from Scripts/__startup.lua it runs from REAPER's start.
-- Needs the Video window's right-click menu > Performance tweaks (experimental) > Video cache > "All media and video FX
-- are not cached" (or a video cache of 0.1 s or less): with REAPER's default (1 s cache) the video is drawn ahead with
-- the item where it was then, and the picture shows about 1 s too far while REAPER plays (measured 2026-11-23 and
-- 2026-11-24: 29 frames at 30 fps; "not cached" alone fixed it).
-- Globals read at start (set them before dofile):
--   OTO_SYNC_ENSURE = true   start only if not already running (never stops a running one)
--   OTO_SYNC_QUIET = true    no console messages

local ENSURE = _G.OTO_SYNC_ENSURE or false
local QUIET = _G.OTO_SYNC_QUIET or false
local SECTION = "OtoSamplerToboUI"
local TRACK_NAME = "TOBO video"
local BAKE_NAME = "TOBO video (rendered)"
local VIDEO_EXT = { mp4 = true, mov = true, m4v = true, mkv = true, webm = true, avi = true, wmv = true, mpg = true, mpeg = true, flv = true }

local function say(s) if not QUIET then reaper.ShowConsoleMsg("TOBO SAMPLER video: " .. s .. "\n") end end

-- ---------------------------------------------------------------- one instance (heartbeat, so a killed one never blocks)
do
  local hb = tonumber(reaper.GetExtState(SECTION, "sync_hb")) or 0
  if reaper.time_precise() - hb < 1.0 then
    if not ENSURE then reaper.SetExtState(SECTION, "sync_stop", "1", false); say("stop") end
    return
  end
  reaper.SetExtState(SECTION, "sync_stop", "", false)
  reaper.SetExtState(SECTION, "sync_hb", tostring(reaper.time_precise()), false)
end

reaper.gmem_attach("ToboSampler_video")

-- ---------------------------------------------------------------- the video cache (REAPER.ini [reaper_video])
local function video_cache()
  local f = io.open(reaper.get_ini_file(), "r")
  if not f then return nil end
  local sec, cache, mode = nil, nil, nil
  for line in f:lines() do
    local s = line:match("^%[(.-)%]")
    if s then sec = s
    elseif sec == "reaper_video" then
      local x = line:match("^playback_cache=([%d%.]+)")
      if x then cache = tonumber(x) end
      x = line:match("^fx_mode=(%d+)")
      if x then mode = tonumber(x) end
    end
  end
  f:close()
  return cache or 1.0, mode
end
do
  local c, mode = video_cache()
  if c and c > 0.15 and mode ~= 3 then
    say("REAPER draws the video ahead (video cache), so the picture runs ahead of the sound while REAPER plays. In the Video window, " ..
        "right-click > Performance tweaks (experimental) > Video cache > \"All media and video FX are not cached\".")
  end
end

-- ---------------------------------------------------------------- the file the JSFX loaded
local function gmem_string(base)
  local t = {}
  for i = 0, 4095 do
    local c = math.floor(reaper.gmem_read(base + i))
    if c <= 0 then break end
    t[#t + 1] = string.char(c)
  end
  return table.concat(t)
end
local function is_video(path) local e = path:match("%.([%w]+)$"); return e and VIDEO_EXT[e:lower()] or false end

-- ---------------------------------------------------------------- the track and its item
local function find_track(proj, name)
  name = name or TRACK_NAME
  for i = 0, reaper.CountTracks(proj) - 1 do
    local tr = reaper.GetTrack(proj, i)
    local _, nm = reaper.GetSetMediaTrackInfo_String(tr, "P_NAME", "", false)
    if nm == name then return tr end
  end
end
local function source_path(take)
  local src = take and reaper.GetMediaItemTake_Source(take)
  return src and reaper.GetMediaSourceFileName(src) or ""
end

-- the tracks the scripts make are tagged (P_EXT:OtoSampler), so that only those are ever deleted
local TAG = "P_EXT:OtoSampler"
local function tag_of(tr) local _, v = reaper.GetSetMediaTrackInfo_String(tr, TAG, "", false); return v end
local function set_tag(tr, v) reaper.GetSetMediaTrackInfo_String(tr, TAG, v, true) end
local proj, vtr, vitem, vtake
local function forget() vtr, vitem, vtake = nil, nil, nil end

-- point the track's item at `path` (made when missing); nil path = no video: the item is removed
local function set_video(path)
  local p = reaper.EnumProjects(-1)
  proj = p
  vtr = find_track(p)
  if not path then
    if vtr then for i = reaper.CountTrackMediaItems(vtr) - 1, 0, -1 do reaper.DeleteTrackMediaItem(vtr, reaper.GetTrackMediaItem(vtr, i)) end end
    vitem, vtake = nil, nil
    return
  end
  reaper.PreventUIRefresh(1)
  if not vtr then
    -- on top (the upper track's video is the one shown), but under the rendered picture when there is one
    local at = 0
    for i = 0, reaper.CountTracks(p) - 1 do
      local t = tag_of(reaper.GetTrack(p, i))
      local _, nm = reaper.GetSetMediaTrackInfo_String(reaper.GetTrack(p, i), "P_NAME", "", false)
      if t == "rendered" or t == "rendered_grid" or t == "rendered_cell" or (t == "" and nm == BAKE_NAME) then at = i + 1 end
    end
    reaper.InsertTrackAtIndex(at, false)
    vtr = reaper.GetTrack(p, at)
    reaper.GetSetMediaTrackInfo_String(vtr, "P_NAME", TRACK_NAME, true)
    set_tag(vtr, "live")
  end
  vitem = reaper.CountTrackMediaItems(vtr) > 0 and reaper.GetTrackMediaItem(vtr, 0) or nil
  for i = reaper.CountTrackMediaItems(vtr) - 1, 1, -1 do reaper.DeleteTrackMediaItem(vtr, reaper.GetTrackMediaItem(vtr, i)) end
  if not vitem then vitem = reaper.AddMediaItemToTrack(vtr) end
  vtake = reaper.GetActiveTake(vitem) or reaper.AddTakeToMediaItem(vitem)
  if source_path(vtake) ~= path then
    local src = reaper.PCM_Source_CreateFromFile(path)
    reaper.SetMediaItemTake_Source(vtake, src)
  end
  reaper.SetMediaItemTakeInfo_Value(vtake, "D_VOL", 0)          -- the sound comes from the sampler
  reaper.SetMediaItemTakeInfo_Value(vtake, "D_PLAYRATE", 1)
  reaper.SetMediaItemInfo_Value(vitem, "B_LOOPSRC", 0)
  reaper.SetMediaItemInfo_Value(vitem, "C_LOCK", 0)
  reaper.PreventUIRefresh(-1)
  if reaper.GetToggleCommandState(50125) ~= 1 then reaper.Main_OnCommand(50125, 0) end   -- View: Video window
end

-- the last events, for tests and for finding problems (ExtState OtoSamplerToboUI/events, not saved)
local function note_event(what)
  local e = reaper.GetExtState(SECTION, "events")
  e = (string.format("%.2f %s", reaper.time_precise(), what) .. (e ~= "" and " | " .. e or "")):sub(1, 400)
  reaper.SetExtState(SECTION, "events", e, false)
end
-- ---------------------------------------------------------------- chord video (video tracks >= 2)
-- The tracks this script and the render script make carry P_EXT:OtoSampler (live, live_grid, live_cell; rendered,
-- rendered_grid, rendered_cell), so only those are ever deleted. A folder parent with a video processor tiles its
-- children by name (left to right, top to bottom); the cell of a voice that was let go keeps its last frame.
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
function OTO_GRID_CODE(prefix)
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
-- the grain video (the JSFX's Grain engine with 2 or more video tracks, gmem[9380] = 1): the same folder, its processor
-- mixes the cells by the weights the JSFX publishes (gmem[9364 + k], set here as its parameters w1 .. w16) as
-- sum(w f) / sum(w): cell 1 is the scan position (a tiny weight: it shows while no grain sounds), the others the grains
function OTO_LAYER_CODE(prefix)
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
local function is_live(tr)
  local t = tag_of(tr)
  if t == "live" or t == "live_grid" or t == "live_cell" then return true end
  if t ~= "" then return false end
  local _, nm = reaper.GetSetMediaTrackInfo_String(tr, "P_NAME", "", false)    -- made before the tags (single track)
  return nm == TRACK_NAME
end
local function remove_live(p)
  for i = reaper.CountTracks(p) - 1, 0, -1 do
    local tr = reaper.GetTrack(p, i)
    if is_live(tr) then reaper.DeleteTrack(tr) end
  end
end
local function has_live_grid(p)
  for i = 0, reaper.CountTracks(p) - 1 do if tag_of(reaper.GetTrack(p, i)) == "live_grid" then return true end end
  return false
end
local G = { n = 0, parent = nil, cells = {}, path = nil }
local function grid_valid(p)
  if G.n < 2 or not (G.parent and reaper.ValidatePtr2(p, G.parent, "MediaTrack*")) then return false end
  for k = 1, G.n do if not (G.cells[k] and reaper.ValidatePtr2(p, G.cells[k].tr, "MediaTrack*")) then return false end end
  return true
end
-- take over the folder already in the project (saved with it): the cells ordered by their number
local function adopt_grid(p, n, path)
  local parent, cells = nil, {}
  for i = 0, reaper.CountTracks(p) - 1 do
    local tr = reaper.GetTrack(p, i); local t = tag_of(tr)
    if t == "live_grid" then parent = parent or tr
    elseif t == "live_cell" then
      local _, nm = reaper.GetSetMediaTrackInfo_String(tr, "P_NAME", "", false)
      local k = tonumber(nm:match("(%d+)$"))
      if k then cells[k] = { tr = tr } end
    end
  end
  if not parent then return false end
  for k = 1, n do if not cells[k] then return false end end
  for k in pairs(cells) do if k > n then return false end end
  G = { n = n, parent = parent, cells = cells, path = path }
  return true
end
-- the video processor (its name in the FX browser; a language pack may show another name, so try a few)
function OTO_ADD_VIDEO_PROCESSOR(tr)
  for _, nm in ipairs({ "Video processor", "Video Processor", "video processor" }) do
    local fx = reaper.TrackFX_AddByName(tr, nm, false, -1)
    if fx >= 0 then return fx end
  end
  return -1
end
local warned_vp = false
local function build_grid(p, n, path)
  reaper.PreventUIRefresh(1)
  remove_live(p)
  -- under the rendered folder (when there is one): the rendered picture stays on top
  local at = 0
  for i = 0, reaper.CountTracks(p) - 1 do
    local t = tag_of(reaper.GetTrack(p, i))
    if t == "rendered" or t == "rendered_grid" or t == "rendered_cell" then at = i + 1 end
  end
  reaper.InsertTrackAtIndex(at, false)
  local parent = reaper.GetTrack(p, at)
  reaper.GetSetMediaTrackInfo_String(parent, "P_NAME", TRACK_NAME, true); set_tag(parent, "live_grid")
  reaper.SetMediaTrackInfo_Value(parent, "I_FOLDERDEPTH", 1)
  local fx = OTO_ADD_VIDEO_PROCESSOR(parent)
  if fx >= 0 then
    reaper.TrackFX_SetNamedConfigParm(parent, fx, "VIDEO_CODE", OTO_GRID_CODE(TRACK_NAME))
    reaper.TrackFX_SetParam(parent, fx, 0, n)
  elseif not warned_vp then
    warned_vp = true
    reaper.ShowConsoleMsg("TOBO SAMPLER video: could not add REAPER's Video processor to the \"TOBO video\" folder track, so the cells are not tiled.\n")
  end
  G = { n = n, parent = parent, cells = {}, path = path }
  for k = 1, n do
    reaper.InsertTrackAtIndex(at + k, false)
    local tr = reaper.GetTrack(p, at + k)
    reaper.GetSetMediaTrackInfo_String(tr, "P_NAME", TRACK_NAME .. " " .. k, true); set_tag(tr, "live_cell")
    if k == n then reaper.SetMediaTrackInfo_Value(tr, "I_FOLDERDEPTH", -1) end
    G.cells[k] = { tr = tr }
  end
  reaper.PreventUIRefresh(-1)
  if reaper.GetToggleCommandState(50125) ~= 1 then reaper.Main_OnCommand(50125, 0) end
end
-- the cell's item (made at the first note of its slot; checked by its track, as the single item is)
local function cell_item(p, c, path)
  local ok = c.item and reaper.ValidatePtr2(p, c.item, "MediaItem*") and reaper.GetMediaItem_Track(c.item) == c.tr
     and c.take and reaper.ValidatePtr2(p, c.take, "MediaItem_Take*") and reaper.GetMediaItemTake_Item(c.take) == c.item
  if not ok then
    c.item = reaper.CountTrackMediaItems(c.tr) > 0 and reaper.GetTrackMediaItem(c.tr, 0) or reaper.AddMediaItemToTrack(c.tr)
    c.take = reaper.GetActiveTake(c.item) or reaper.AddTakeToMediaItem(c.item)
  end
  if source_path(c.take) ~= path then
    reaper.SetMediaItemTake_Source(c.take, reaper.PCM_Source_CreateFromFile(path))
    reaper.SetMediaItemTakeInfo_Value(c.take, "D_VOL", 0); reaper.SetMediaItemTakeInfo_Value(c.take, "D_PLAYRATE", 1)
    reaper.SetMediaItemInfo_Value(c.item, "B_LOOPSRC", 0)
  end
  return c
end
-- the rendered picture: a single track ("rendered") or a folder ("rendered_grid" with "rendered_cell" children)
local function rendered_tracks(p)
  local out = {}
  for i = 0, reaper.CountTracks(p) - 1 do
    local tr = reaper.GetTrack(p, i); local t = tag_of(tr)
    local _, nm = reaper.GetSetMediaTrackInfo_String(tr, "P_NAME", "", false)
    if t == "rendered" or t == "rendered_grid" or t == "rendered_cell" or (t == "" and nm == BAKE_NAME) then out[#out + 1] = tr end
  end
  return out
end
local function baked_now(p)
  local trs, items, unmuted = rendered_tracks(p), 0, false
  for _, tr in ipairs(trs) do
    items = items + reaper.CountTrackMediaItems(tr)
    if reaper.GetMediaTrackInfo_Value(tr, "B_MUTE") == 0 then unmuted = true end
  end
  return #trs > 0 and unmuted and items > 0
end

-- ---------------------------------------------------------------- main loop
local seen_file, seen_open = nil, nil
local last_beat, beat_time = -1, 0
local function valid_item()
  -- REAPER reuses the memory of a deleted item (the video render deletes the live item and makes its own): a pointer
  -- that is still "valid" may be another item, so it must also be on the live track
  return vitem and reaper.ValidatePtr2(proj, vitem, "MediaItem*") and vtake and reaper.ValidatePtr2(proj, vtake, "MediaItem_Take*")
     and vtr and reaper.ValidatePtr2(proj, vtr, "MediaTrack*") and reaper.GetMediaItem_Track(vitem) == vtr
     and reaper.GetMediaItemTake_Item(vtake) == vitem
end

-- NOTE TURN, one picture: the live track's turn processor (found by its code; added when `make`)
local turn_tr, turn_ix, turn_seen = nil, -1, nil
local function turn_fx(tr, make)
  if turn_tr == tr and turn_ix >= 0 and turn_ix < reaper.TrackFX_GetCount(tr) then
    local _, code = reaper.TrackFX_GetNamedConfigParm(tr, turn_ix, "VIDEO_CODE")
    if code:find("TOBO video turn", 1, true) then return turn_ix end
  end
  turn_tr, turn_ix, turn_seen = tr, -1, nil
  for j = 0, reaper.TrackFX_GetCount(tr) - 1 do
    local _, code = reaper.TrackFX_GetNamedConfigParm(tr, j, "VIDEO_CODE")
    if code and code:find("TOBO video turn", 1, true) then turn_ix = j; return j end
  end
  if not make then return -1 end
  local fx = OTO_ADD_VIDEO_PROCESSOR(tr)
  if fx >= 0 then reaper.TrackFX_SetNamedConfigParm(tr, fx, "VIDEO_CODE", OTO_TURN_CODE()); turn_ix = fx end
  return fx
end
local function cycle()
  if reaper.GetExtState(SECTION, "sync_stop") == "1" then
    reaper.SetExtState(SECTION, "sync_stop", "", false); reaper.SetExtState(SECTION, "sync_hb", "", false)
    return
  end
  local now = reaper.time_precise()
  reaper.SetExtState(SECTION, "sync_hb", tostring(now), false)

  -- a project tab switch: find the track again
  local p = reaper.EnumProjects(-1)
  if p ~= proj then proj = p; forget(); seen_file = nil end

  -- is a sampler running? (its heartbeat counts blocks)
  local beat = reaper.gmem_read(0)
  if beat ~= last_beat then last_beat, beat_time = beat, now end
  local alive = now - beat_time < 0.5

  -- the panel asks for the file dialog (Open Sample, a click on the empty screen) by counting gmem[150]; this
  -- script's own heartbeat (gmem[151]) tells the panel that someone is there to answer
  reaper.gmem_write(81, reaper.gmem_read(81) + 1)
  local oq = reaper.gmem_read(80)
  if seen_open == nil then seen_open = oq end
  if oq ~= seen_open then
    seen_open = oq
    local ok, path = reaper.GetUserFileNameForRead("", "Open a sample (audio or video)", "")
    if ok and path ~= "" then
      for i = 1, #path do reaper.gmem_write(100 + i, path:byte(i)) end
      reaper.gmem_write(101 + #path, 0)
      reaper.gmem_write(100, reaper.gmem_read(100) + 1)
    end
  end

  local nvid = math.floor(reaper.gmem_read(91) + 0.5)
  if alive and nvid >= 2 then
    -- ---- chord video: one cell per video slot
    local path = gmem_string(5000)
    path = (path ~= "" and is_video(path)) and path or nil
    seen_file = reaper.gmem_read(98)
    if not path then
      -- (while a project opens, the sample is still loading and the path is not known yet: keep the folder)
      if reaper.gmem_read(2) == 1 and (G.n > 0 or has_live_grid(proj)) then remove_live(proj); G = { n = 0, cells = {} } end
    else
      if not grid_valid(proj) or G.n ~= nvid then
        if not adopt_grid(proj, nvid, path) then build_grid(proj, nvid, path) end
        forget()
      end
      G.path = path            -- a new file: the cells' items take it (cell_item swaps the source)
      local layers = reaper.gmem_read(9380) == 1
      if G.layers ~= layers and G.parent then
        reaper.TrackFX_SetNamedConfigParm(G.parent, 0, "VIDEO_CODE", layers and OTO_LAYER_CODE(TRACK_NAME) or OTO_GRID_CODE(TRACK_NAME))
        if not layers then reaper.TrackFX_SetParam(G.parent, 0, 0, G.n) end
        G.layers = layers; G.w = {}; G.t = {}
      end
      local playing = reaper.GetPlayState() & 1 == 1
      local baked = baked_now(proj)
      if baked then
        local bp, bc = reaper.GetExtState(SECTION, "bake_state"):match("^(.*)|(%d+)$")
        local changed = bp ~= tostring(proj) or tonumber(bc) ~= reaper.GetProjectStateChangeCount(proj)
        if changed or (not playing and reaper.gmem_read(13) == 1) then
          for _, tr in ipairs(rendered_tracks(proj)) do reaper.SetMediaTrackInfo_Value(tr, "B_MUTE", 1) end
          reaper.SetExtState(SECTION, "bake_state", "", false)
          note_event(changed and "rendered video hidden (the project changed)" or "rendered video hidden (played live)")
          baked = false
        end
      end
      if not baked then
        local at = playing and reaper.GetPlayPosition2() or reaper.GetCursorPosition()
        local pos = math.max(0, at - 1)
        for k = 1, G.n do
          local head = reaper.gmem_read(9300 + k - 1)
          if G.layers then
            local wk = reaper.gmem_read(9316 + k - 1) == 1 and math.max(0, math.min(1, reaper.gmem_read(9364 + k - 1))) or 0
            if G.w[k] ~= wk then reaper.TrackFX_SetParamNormalized(G.parent, 0, k - 1, wk); G.w[k] = wk end
          end
          -- NOTE TURN: each cell's turn (the grain video: one for all, its parameter 17)
          G.t = G.t or {}
          local tk = math.floor(reaper.gmem_read(9381 + k - 1) + 0.5)
          local ti = G.layers and 16 or k
          if G.parent and (not G.layers or k == 1) and G.t[ti] ~= tk then reaper.TrackFX_SetParamNormalized(G.parent, 0, ti, tk / 7); G.t[ti] = tk end
          if head >= 0 then
            local c = cell_item(proj, G.cells[k], path)
            reaper.SetMediaItemInfo_Value(c.item, "D_POSITION", pos)
            reaper.SetMediaItemTakeInfo_Value(c.take, "D_STARTOFFS", head - (at - pos))
            reaper.SetMediaItemInfo_Value(c.item, "D_LENGTH", 3)
          end
        end
      end
    end
  elseif alive then
    -- ---- one picture (video tracks = 1): the single track, as before
    if G.n > 0 or has_live_grid(proj) then remove_live(proj); G = { n = 0, cells = {} }; forget(); seen_file = nil end
    local fv = reaper.gmem_read(98)
    if fv ~= seen_file then
      seen_file = fv
      local path = gmem_string(5000)
      set_video(path ~= "" and is_video(path) and path or nil)
    end
    if not valid_item() then
      -- the item was deleted (by hand, or by the video render, which takes it away while it renders), or the project
      -- was reloaded: take the one on the track, or make it again
      vtr = find_track(proj)
      vitem = vtr and reaper.CountTrackMediaItems(vtr) > 0 and reaper.GetTrackMediaItem(vtr, 0) or nil
      vtake = vitem and reaper.GetActiveTake(vitem) or nil
      if not vitem and not baked_now(proj) then
        local path = gmem_string(5000)
        if path ~= "" and is_video(path) then set_video(path); note_event("made the live item again") end
      end
    end
    -- the rendered video (ToboSampler_render_video.lua) is shown until the project changes, or until the sampler is
    -- played live while REAPER is stopped: then it is muted and the live picture comes back
    local playing = reaper.GetPlayState() & 1 == 1
    local baked = baked_now(proj)
    if baked then
      local bp, bc = reaper.GetExtState(SECTION, "bake_state"):match("^(.*)|(%d+)$")
      local changed = bp ~= tostring(proj) or tonumber(bc) ~= reaper.GetProjectStateChangeCount(proj)
      if changed or (not playing and reaper.gmem_read(13) == 1) then
        for _, tr in ipairs(rendered_tracks(proj)) do reaper.SetMediaTrackInfo_Value(tr, "B_MUTE", 1) end
        local ltr = find_track(proj)
        if ltr then
          reaper.SetMediaTrackInfo_Value(ltr, "B_MUTE", 0)
          for k = 0, reaper.CountTrackMediaItems(ltr) - 1 do reaper.SetMediaItemInfo_Value(reaper.GetTrackMediaItem(ltr, k), "B_MUTE", 0) end
        end
        reaper.SetExtState(SECTION, "bake_state", "", false)
        note_event(changed and "rendered video hidden (the project changed)" or "rendered video hidden (played live)")
        baked = false
      end
    end
    if valid_item() then
      local tk = math.floor(reaper.gmem_read(9381) + 0.5)
      local fx = turn_fx(vtr, reaper.gmem_read(9397) > 0 or tk > 0)
      if fx >= 0 and turn_seen ~= tk then reaper.TrackFX_SetParamNormalized(vtr, fx, 0, tk / 7); turn_seen = tk end
    end
    if valid_item() and not baked then
      local head = reaper.gmem_read(1)
      local at = playing and reaper.GetPlayPosition2() or reaper.GetCursorPosition()
      -- the frame shown at `at` is the frame at `head`: the item starts 1 s before `at` (not before 0), the take's
      -- start offset makes up the rest (edits like these set no undo point)
      local pos = math.max(0, at - 1)
      reaper.SetMediaItemInfo_Value(vitem, "D_POSITION", pos)
      reaper.SetMediaItemTakeInfo_Value(vtake, "D_STARTOFFS", head - (at - pos))
      reaper.SetMediaItemInfo_Value(vitem, "D_LENGTH", 3)
    end
  end
  reaper.defer(cycle)
end

if not ENSURE then say("running") end
cycle()
