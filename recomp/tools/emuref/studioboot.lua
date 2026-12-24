-- Rugrats: Studio Tour boot in PCSX-Redux (no injection): Start at vsync 900, then from 1700 every 400 vsyncs Start
-- and 200 later Cross (the presses of the port test runs in HANDOFF "Studio Tour"); raw 16-bit screenshots
-- sNNNNN_WxH_16.raw every SB_EVERY vsyncs (raw2png.py). SB_DIR = output folder (forward slashes), SB_VSYNCS = length.
local DIR = os.getenv('SB_DIR')
local LAST = tonumber(os.getenv('SB_VSYNCS') or '12000')
local EVERY = tonumber(os.getenv('SB_EVERY') or '200')
local logf = io.open(DIR .. '/stboot.log', 'w')
local vsyncs, padState = 0, nil
local function setPad(b)
  if b == padState then return end
  local pad = PCSX.SIO0.slots[1].pads[1]
  if padState then pad.clearOverride(padState) end
  if b then pad.setOverride(b) end
  padState = b
end
listenVsync = PCSX.Events.createEventListener('GPU::Vsync', function()
  vsyncs = vsyncs + 1
  local B = PCSX.CONSTS.PAD.BUTTON
  local want = nil
  if vsyncs >= 900 and vsyncs < 906 then want = B.START end
  if vsyncs >= 1700 then
    local k = (vsyncs - 1700) % 400
    if k < 6 then want = B.START elseif k >= 200 and k < 206 then want = B.CROSS end
  end
  setPad(want)
  if vsyncs % EVERY == 0 then
    local ss = PCSX.GPU.takeScreenShot()
    local g = io.open(string.format('%s/s%05d_%dx%d_16.raw', DIR, vsyncs, ss.width, ss.height), 'wb')
    g:write(tostring(ss.data)); g:close()
    logf:write('shot ' .. vsyncs .. ' bpp ' .. tostring(ss.bpp) .. '\n'); logf:flush()
  end
  if vsyncs >= LAST then logf:write('done\n'); logf:close(); PCSX.quit(0) end
end)
