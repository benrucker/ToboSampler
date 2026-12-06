-- TOBO SAMPLER: start the video sync together with REAPER.
-- Adds a few lines to Scripts/__startup.lua (REAPER runs that file at every start) that run ToboSampler_video_sync.lua
-- from the folder this script is in, and starts the sync now. Run it again to take the lines out.
-- Part of TOBO SAMPLER, Copyright (C) 2026 Tobokegao, a modified version of OtoSampler by tempma1n.
-- GNU Affero General Public License v3.0 (see LICENSE). Source: https://github.com/tobokegao/ToboSampler

local TITLE = "TOBO SAMPLER: video sync at startup"
local BEGIN, END = "-- >>> TOBO SAMPLER: video sync", "-- <<< TOBO SAMPLER"
local here = debug.getinfo(1, "S").source:match("^@(.*[\\/])") or ""
local sync = here .. "ToboSampler_video_sync.lua"
if not reaper.file_exists(sync) then
  reaper.MB("ToboSampler_video_sync.lua is not next to this script:\n" .. sync, TITLE, 0) return
end
local startup = reaper.GetResourcePath() .. "/Scripts/__startup.lua"
local f = io.open(startup, "r")
local text = f and f:read("a") or ""
if f then f:close() end

local s, e = text:find(BEGIN, 1, true)
if s then
  if reaper.MB("The video sync starts with REAPER. Stop starting it with REAPER?", TITLE, 4) ~= 6 then return end
  local _, e2 = text:find(END, e, true)
  text = text:sub(1, s - 1) .. (e2 and text:sub(e2 + 1):gsub("^\r?\n", "") or "")
  f = io.open(startup, "w"); f:write(text); f:close()
  reaper.MB("Done. The sync keeps running until REAPER closes (run ToboSampler_video_sync.lua to stop it now).", TITLE, 0)
  return
end

local block = BEGIN .. "\n" ..
  string.format("do local p = %q\n", sync) ..
  "  if reaper.file_exists(p) then _G.OTO_SYNC_ENSURE = true; dofile(p) end end\n" ..
  END .. "\n"
if text ~= "" and not text:match("\n$") then text = text .. "\n" end
reaper.RecursiveCreateDirectory(reaper.GetResourcePath() .. "/Scripts", 0)
f = io.open(startup, "w")
if not f then reaper.MB("Could not write " .. startup, TITLE, 0) return end
f:write(text .. block); f:close()
_G.OTO_SYNC_ENSURE = true
dofile(sync)
reaper.MB("The video sync now starts with REAPER (and runs now).", TITLE, 0)
