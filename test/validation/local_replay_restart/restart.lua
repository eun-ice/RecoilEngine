-- This file is part of the Spring engine (GPL v2 or later), see LICENSE.html.
-- Install only in a disposable test game. Reload twice, then quit.
function widget:GetInfo()
	return {name = "Local replay cache regression", desc = "Restart the same demo twice", layer = 0, enabled = true}
end

local sent, skipped, file = false, false, nil
function widget:Update()
	if sent or not Spring.IsReplay() then return end
	if not skipped then
		file = Spring.GetReplayFilePath()
		skipped = true
		Spring.SendCommands("skip f1")
		return
	end
	if Spring.GetGameFrame() < 15 then return end
	if not file or file == "" or file:find("[;{}%c]") then return end
	sent = true
	local count = Spring.GetConfigInt("TestRestartCount", 0)
	Spring.Echo("[ReplayCacheTest] pass " .. count)
	if count == 2 then
		Spring.SendCommands("quitforce")
		return
	end
	Spring.SetConfigInt("TestRestartCount", count + 1, true)
	Spring.Reload("[GAME]{IsHost=1;MyPlayerName=UnnamedPlayer;DemoFile=" .. file .. ";}")
end
