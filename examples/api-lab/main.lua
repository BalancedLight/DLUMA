local mod = dluma.mod()
local std, timer, player = dluma.std, dluma.timer, dluma.player
local map_name, slot = "dluma_api_lab", "lab-rank"
local run, serial = nil, 0

local function emit(status, id, detail)
    dluma.log(status == "FAIL" and "warn" or "info",
        ("API_LAB %s %s run=%d %s"):format(status, id, run and run.id or 0, detail or ""))
end

local function issue(err)
    return err and err.code or "no_result"
end

local function number(v)
    return type(v) == "number" and v == v and v > -math.huge and v < math.huge
end

local function active(at)
    return run == at and dluma.map.is_current(at.map) == true
end

local function probe_player(at)
    local attempts, done = 0, {}
    local function check(id, fn, accept)
        if done[id] then return end
        local sample, err = fn()
        if sample then
            local valid, detail = accept(sample)
            emit(valid and "PASS" or "FAIL", id, detail)
        elseif err and err.retryable and attempts < 20 then
            return
        else
            emit("FAIL", id, issue(err))
        end
        done[id] = true
    end
    local token, err
    token, err = timer.every_game(0.25, function()
        if not active(at) then timer.cancel(token); return end
        attempts = attempts + 1
        check("player-position", player.position, function(p)
            local valid = number(p.x) and number(p.y) and number(p.z)
                and p.map_generation == at.map.map_generation
            return valid, valid and ("xyz=%.2f,%.2f,%.2f"):format(p.x, p.y, p.z) or "invalid position or stale map"
        end)
        check("player-vitals", player.vitals, function(v)
            local valid = number(v.health) and number(v.max_health) and v.health > 0
                and v.max_health > 0 and v.health <= v.max_health and v.alive == true
            return valid, valid and ("health=%.2f/%.2f alive=true"):format(v.health, v.max_health)
                or "expected living player at fresh spawn"
        end)
        if done["player-position"] and done["player-vitals"] then timer.cancel(token) end
    end)
    if not token then emit("BLOCKED", "player-spawn-samples", issue(err)) end
end

local function pause_probe()
    local at = run
    if not at or not active(at) or at.pause then return end
    local trial = {paused = false, resumed = false}
    at.pause = trial
    local token, err = timer.after_game(8, function()
        if not active(at) or at.pause ~= trial then return end
        at.pause = nil
        if not trial.paused or not trial.resumed then
            emit("INCONCLUSIVE", "pause-timer", "pause for at least 10 seconds and retry with F8")
        else
            emit("PASS", "pause-timer", "fired after observed pause >= 10s and resume")
        end
    end)
    if not token then
        at.pause = nil
        emit("BLOCKED", "pause-timer", issue(err))
    else
        emit("START", "pause-timer", "press Esc now, wait at least 10 seconds, then resume")
    end
end

local tree = {id = "lab:test", label = "Lab Skills", skills = {
    {id = "single", label = "Single Unlock", cost = 1, action = "lab:observe"}
}}

local function skill_probe()
    local at = run
    if not at or not active(at) then return end
    if not std or not std.new_skill_session then
        emit("BLOCKED", "skill-lua-dispatch", "build does not contain new_skill_session")
        return
    end
    local session, err = std.new_skill_session(tree, {}, 2)
    if not session then emit("FAIL", "skill-lua-dispatch", issue(err)); return end
    local calls, accept = 0, false
    assert(session.bind_action("lab:observe", function(event)
        assert(event.skill_id == "single" and event.previous_rank == 0 and event.rank == 1)
        calls = calls + 1
        return accept
    end))
    local denied, why = session.unlock("single")
    if denied or issue(why) ~= "skill_action_rejected" or calls ~= 1 or session.snapshot().points ~= 2 then
        session.close(); emit("FAIL", "skill-lua-dispatch", "declined purchase was not rolled back"); return
    end
    accept = true
    local bought, problem = session.unlock("single")
    local duplicate, duplicate_err = session.unlock("single")
    session.close()
    if not bought or bought.rank ~= 1 or bought.points ~= 1 or calls ~= 2
        or duplicate or issue(duplicate_err) ~= "skill_max_rank" then
        emit("FAIL", "skill-lua-dispatch", bought and "invalid rank, balance, or duplicate action" or issue(problem))
        return
    end
    emit("PASS", "skill-lua-dispatch", "accepted callback once; declined callback did not spend points")
    local saved, save_err = std.progress_save(slot, {version = 1, checkpoint = "ranked", data = "rank=1;points=1"})
    if saved then
        emit("START", "skill-storage-reload", "record saved; exit map and reopen it without pressing F9 again")
    else
        emit("FAIL", "skill-storage-reload", issue(save_err))
    end
end

local function readback()
    if not std or not std.progress_load then
        emit("BLOCKED", "skill-storage-reload", "progress storage API unavailable")
        return
    end
    local value, err = std.progress_load(slot)
    if err then
        emit("FAIL", "skill-storage-reload", issue(err))
    elseif value then
        local valid = value.version == 1 and value.checkpoint == "ranked" and value.data == "rank=1;points=1"
        emit(valid and "PASS" or "FAIL", "skill-storage-reload", valid and "rank=1 points=1" or "unexpected saved value")
    else
        emit("READY", "skill-storage-reload", "no lab record yet; first spawn runs the skill probe")
        return true
    end
end

-- The XP test is deliberately separate from the native Agility slot.
local xp_slot, xp_checkpoint = "lab-custom-xp", "xp-levelled"
local function progression_probe()
    if not std or not std.new_skill_progression or not std.progress_load or not std.progress_save then
        emit("BLOCKED", "custom-tree-xp", "custom progression helper or storage unavailable"); return
    end
    local stored, read_error = std.progress_load(xp_slot)
    if read_error then emit("FAIL", "custom-tree-xp-reload", issue(read_error)); return end
    local curve = {100, 150}
    if stored then
        local level, xp = stored.data:match("^level=(%d+);xp=(%d+)$")
        assert(stored.version == 1 and stored.checkpoint == xp_checkpoint and level and xp,
            "invalid lab XP record")
        local restored = assert(std.new_skill_progression(tree, curve,
            {tree_id = tree.id, level = tonumber(level), xp = tonumber(xp)}))
        assert(restored.snapshot().level == 2 and restored.snapshot().xp == 15
            and restored.next_level().remaining_xp == 135, "restored progression mismatch")
        emit("PASS", "custom-tree-xp-reload", "level=2 xp=15 remaining=135")
        return
    end
    local xp = assert(std.new_skill_progression(tree, curve))
    local other = assert(std.new_skill_progression(
        {id = "lab:other", label = "Other", skills = tree.skills}, {100}))
    assert(xp.grant_xp(80).xp == 80 and xp.next_level().remaining_xp == 20)
    assert(xp.remove_xp(20).xp == 60)
    local unavailable, why = xp.level_up()
    assert(not unavailable and issue(why) == "skill_xp_insufficient" and xp.snapshot().xp == 60)
    assert(xp.grant_xp(55).level == 1)
    local state = assert(xp.level_up())
    assert(state.level == 2 and state.xp == 15 and xp.next_level().remaining_xp == 135)
    assert(other.snapshot().level == 1 and other.snapshot().xp == 0)
    assert(std.progress_save(xp_slot, {version = 1, checkpoint = xp_checkpoint,
        data = ("level=%d;xp=%d"):format(state.level, state.xp)}))
    emit("PASS", "custom-tree-xp", "level=2 xp=15; second tree unchanged; snapshot written")
end

-- Live host check for this mod's own skills; never writes a stock skill or save.
local function skill_toggle_probe()
    local session = assert(std.new_skill_session(tree, {}, 1))
    if not session.list_skills then emit("BLOCKED", "custom-skill-toggle", "helper unavailable"); return end
    local calls = 0
    assert(session.bind_action("lab:observe", function() calls = calls + 1 end))
    assert(#session.list_skills(true) == 0)
    assert(session.set_enabled("single", false))
    local denied, problem = session.unlock("single")
    assert(not denied and issue(problem) == "skill_disabled" and calls == 0 and session.snapshot().points == 1)
    assert(session.set_enabled("single", true) and session.unlock("single").rank == 1 and calls == 1)
    assert(session.list_skills(true)[1].active)
    assert(session.set_enabled("single", false))
    local hidden = session.list_skills(true)[1]
    assert(hidden.rank == 1 and not hidden.enabled and not hidden.active and session.snapshot().points == 0)
    assert(session.set_enabled("single", true) and session.list_skills(true)[1].active and calls == 1)
    assert(session.close())
    emit("PASS", "custom-skill-toggle", "owned rank=1 survived disable and re-enable; one unlock")
end

-- Override one mod-owned node and leave its sibling's shared callback alone.
local function skill_override_probe()
    local custom = {id = "lab:override", label = "Override", skills = {
        {id = "one", label = "First", action = "lab:shared", max_rank = 2},
        {id = "two", label = "Second", action = "lab:shared"}
    }}
    local session = assert(std.new_skill_session(custom, {}, 3))
    if not session.set_unlock_handler then emit("BLOCKED", "custom-skill-override", "helper unavailable"); return end
    local default_calls, overrides = 0, 0
    assert(session.bind_action("lab:shared", function() default_calls = default_calls + 1 end))
    assert(session.set_unlock_handler("one", function(event)
        assert(event.skill_id == "one" and event.rank == 1)
        overrides = overrides + 1
        return false
    end))
    local rejected, why = session.unlock("one")
    assert(not rejected and issue(why) == "skill_action_rejected")
    assert(session.snapshot().points == 3 and not session.snapshot().ranks.one
        and overrides == 1 and default_calls == 0)
    assert(session.set_unlock_handler("one", function() overrides = overrides + 1 end))
    assert(session.unlock("one").rank == 1 and default_calls == 0)
    assert(session.unlock("two").rank == 1 and default_calls == 1)
    assert(session.set_unlock_handler("one", nil))
    assert(session.unlock("one").rank == 2 and default_calls == 2 and overrides == 2)
    assert(session.close())
    emit("PASS", "custom-skill-override", "veto spent zero; sibling unchanged; default restored")
end

-- Both halves of this tree live in one lab-only progress record.
local function combined_skill_save_probe(at)
    local custom={id="lab:save",label="Save Test",skills={
        {id="practice",label="Practice",max_rank=2}
    }}
    local curve,slot_name,checkpoint={80,100},"lab-skill-combined","training"
    local record,read_issue=std.progress_load(slot_name)
    assert(not read_issue,issue(read_issue))
    if not record then
        local xp=assert(std.new_skill_progression(custom,curve))
        assert(xp.grant_xp(125,true).xp==45)
        local session=assert(std.new_skill_session(custom,{practice=1},3))
        assert(session.unlock("practice").rank==2)
        local encoded,encode_issue=std.encode_skill_save(custom,curve,xp.snapshot(),session.snapshot())
        assert(encoded,issue(encode_issue))
        local ok,write_issue=std.progress_save(slot_name,{version=1,checkpoint=checkpoint,data=encoded})
        assert(ok,issue(write_issue))
        assert(session.close())
        emit("PASS","custom-skill-save","one slot: level=2 xp=45 points=2 practice rank=2")
        return
    end
    assert(record.version==1 and record.checkpoint==checkpoint,"unexpected lab slot schema")
    local decoded,decode_issue=std.decode_skill_save(custom,curve,record.data)
    assert(decoded,issue(decode_issue))
    local xp=assert(std.new_skill_progression(custom,curve,decoded.progression))
    local session=assert(std.new_skill_session(custom,decoded.skills.ranks,decoded.skills.points))
    assert(xp.snapshot().level==2 and xp.snapshot().xp==45 and xp.next_level().remaining_xp==55)
    assert(session.snapshot().points==2 and session.list_skills(true)[1].rank==2)
    assert(session.close())
    emit("PASS","custom-skill-save-reload","level=2 xp=45 remaining=55 points=2 practice rank=2")
    local paths={}
    for i=1,8 do paths[i]=("ApiLabXP/Fill%02d"):format(i) end
    local bar=assert(xp.bind_xp_bar(paths,function(path,alpha)
        if alpha>=0.5 then return dluma.hud.show(path) end
        return dluma.hud.hide(path)
    end))
    local attempts,token=0,nil
    token=assert(timer.every_game(0.25,function()
        if not active(at) then timer.cancel(token); return end
        attempts=attempts+1
        local writes,err=bar.refresh()
        if writes then
            local shown,show_issue=dluma.hud.show("ApiLabXP")
            if shown then
                timer.cancel(token)
                emit("DRAW","custom-skill-save-reload","restored 45% on the new HUD; check four purple segments")
                return
            end
            err=show_issue
        end
        if attempts>=12 or not err or not err.retryable then
            timer.cancel(token)
            emit("BLOCKED","custom-skill-save-reload-hud",issue(err))
        end
    end))
end
mod:on_map_load(function()
    local map, err = dluma.map.current()
    if not map then emit("BLOCKED", "map-context", issue(err)); return end
    if map.map ~= map_name then return end
    serial = serial + 1
    run = {id = serial, map = map}
    emit(dluma.map.is_current(map) and "PASS" or "FAIL", "map-context",
        ("map=%s project=%s generation=%s"):format(map.map, tostring(map.project), tostring(map.map_generation)))
    local saved_ok,saved_err=pcall(combined_skill_save_probe,run)
    if not saved_ok then emit("FAIL","custom-skill-save",tostring(saved_err)) end
    probe_player(run)
    local override_ok, override_err = pcall(skill_override_probe)
    if not override_ok then emit("FAIL", "custom-skill-override", tostring(override_err)) end
    local toggle_ok, toggle_err = pcall(skill_toggle_probe)
    if not toggle_ok then emit("FAIL", "custom-skill-toggle", tostring(toggle_err)) end
    local xp_ok, xp_err = pcall(progression_probe)
    if not xp_ok then emit("FAIL", "custom-tree-xp", tostring(xp_err)) end
    if readback() then
        local at = run
        local token, err = timer.after_game(1, function()
            if active(at) then skill_probe() end
        end)
        if not token then emit('BLOCKED', 'skill-lua-dispatch', issue(err)) end
    end
    emit("PENDING", "stock-skills-menu", "no native purchase route in this build")
end)

mod:on_map_unload(function()
    if run then
        if run.pause then emit("INCONCLUSIVE", "pause-timer", "map unloaded before observation") end
        run = nil
    end
end)

local pause_listener, pause_err = mod:on_game_pause_changed(function(_, paused)
    if not run or not run.pause then return end
    local trial = run.pause
    if paused then
        trial.paused = true
        trial.paused_at = dluma.clock.monotonic_ms()
    elseif trial.paused_at then
        local duration = dluma.clock.monotonic_ms() - trial.paused_at
        if duration >= 10000 then trial.resumed = true end
        trial.paused_at = nil
    end
end)
mod:on_key("119", function(_, pressed)
    if not pressed or not run then return end
    if pause_listener then pause_probe() else emit("BLOCKED", "pause-timer", issue(pause_err)) end
end)
mod:on_key("120", function(_, pressed)
    if pressed then
        local ok, err = pcall(skill_probe)
        if not ok then emit("FAIL", "skill-lua-dispatch", "unexpected Lua error: " .. tostring(err)) end
    end
end)
-- F7 cycles through deterministic XP awards and removals on the lab HUD.
local bar_steps = {25, 45, -40, -30}
local function xp_bar_probe()
    local at = run
    if not at or not active(at) then return end
    if not at.xp_bar then
        local xp = assert(std.new_skill_progression(tree, {100}))
        local paths = {}
        for i = 1, 8 do paths[i] = ("ApiLabXP/Fill%02d"):format(i) end
        at.xp_bar = {xp = xp, bar = assert(xp.bind_xp_bar(paths, function(path, level)
            if level >= 0.5 then return dluma.hud.show(path) end
            return dluma.hud.hide(path)
        end)), step = 1}
    end
    local meter = at.xp_bar
    -- If the UI is temporarily unavailable, retry the same award, not a new one.
    if not meter.pending then
        local amount = bar_steps[meter.step]
        if amount >= 0 then assert(meter.xp.grant_xp(amount))
        else assert(meter.xp.remove_xp(-amount)) end
        meter.pending = true
    end
    local writes, why = meter.bar.refresh()
    if not writes then emit("BLOCKED", "custom-xp-hud", issue(why)); return end
    if not meter.visible then
        local shown, why_show = dluma.hud.show("ApiLabXP")
        if not shown then emit("BLOCKED", "custom-xp-hud", issue(why_show)); return end
        meter.visible = true
    end
    emit("DRAW", "custom-xp-hud", ("percent=%d writes=%d; check the visible bar"):format(meter.xp.snapshot().xp, writes))
    meter.step = meter.step % #bar_steps + 1
    meter.pending = false
end
mod:on_key("118", function(_, pressed)
    if pressed then
        local ok, err = pcall(xp_bar_probe)
        if not ok then emit("FAIL", "custom-xp-hud", tostring(err)) end
    end
end)
-- F6 uses a learned custom ability and displays the XP it earns.
local function skill_use_bar_probe()
    local at = run
    if not at or not active(at) or at.use_bar_done then return end
    if not at.use_bar then
        local xp = assert(std.new_skill_progression(tree, {100}))
        local session = assert(std.new_skill_session(tree, {single=1}, 0))
        local paths = {}
        for i = 1, 8 do paths[i] = ("ApiLabXP/Fill%02d"):format(i) end
        local meter = {step=1,xp=xp,session=session,calls=0}
        meter.bar = assert(xp.bind_xp_bar(paths, function(path, alpha)
            if alpha >= 0.5 then return dluma.hud.show(path) end
            return dluma.hud.hide(path)
        end))
        assert(session.set_use_handler("single", function(event)
            assert(event.rank == 1 and event.skill_id == "single")
            assert(xp.grant_xp(25))
            meter.calls = meter.calls + 1
        end))
        at.use_bar = meter
    end
    local meter = at.use_bar
    local step = meter.step
    if not meter.pending then
        if step == 2 then assert(meter.session.set_enabled("single", false)) end
        if step == 3 then assert(meter.session.set_enabled("single", true)) end
        local result, why = meter.session.use_skill("single")
        if step == 2 then assert(not result and issue(why) == "skill_disabled")
        else assert(result and result.rank == 1, issue(why)) end
        assert(meter.session.snapshot().points == 0 and meter.session.snapshot().ranks.single == 1)
        meter.pending = true
    end
    local expected = step == 3 and 50 or 25
    assert(meter.xp.snapshot().xp == expected and meter.calls == expected / 25)
    local writes, why = meter.bar.refresh()
    if not writes then emit("BLOCKED","custom-skill-use-xp",issue(why)); return end
    if not meter.visible then
        local shown, problem = dluma.hud.show("ApiLabXP")
        if not shown then emit("BLOCKED","custom-skill-use-xp",issue(problem)); return end
        meter.visible = true
    end
    if step == 2 then assert(writes == 0) end
    emit(step == 3 and "PASS" or "DRAW", "custom-skill-use-xp",
        ("step=%d xp=%d calls=%d writes=%d"):format(step,expected,meter.calls,writes))
    meter.pending = false
    meter.step = step + 1
    if step == 3 then at.use_bar_done = true; assert(meter.session.close()) end
end
mod:on_key("117", function(_, pressed)
    if pressed then
        local ok, err = pcall(skill_use_bar_probe)
        if not ok then emit("FAIL", "custom-skill-use-xp", tostring(err)) end
    end
end)
-- F5 samples twice in one map: press it, walk, then press it again.
local function position_movement_probe()
    local at = run
    if not at or not active(at) then return end
    local p, err = player.position()
    if not p then emit("BLOCKED", "player-position-movement", issue(err)); return end
    assert(number(p.x) and number(p.y) and number(p.z)
        and p.map_generation == at.map.map_generation, "invalid sample or stale generation")
    if not at.position_baseline then
        at.position_baseline = {sample=p, x=p.x, y=p.y, z=p.z}
        emit("START", "player-position-movement", ("xyz=%.2f,%.2f,%.2f; walk then press F5"):format(p.x,p.y,p.z))
        return
    end
    local old = at.position_baseline
    assert(old.sample.x == old.x and old.sample.y == old.y and old.sample.z == old.z,
        "previous sample changed after a fresh read")
    local dx, dy, dz = p.x-old.x, p.y-old.y, p.z-old.z
    if dx*dx + dy*dy + dz*dz < 0.25 then
        emit("INCONCLUSIVE", "player-position-movement", "delta under 0.5; walk farther then press F5")
        return
    end
    at.position_baseline = nil
    emit("PASS", "player-position-movement",
        ("delta=%.2f,%.2f,%.2f old sample preserved generation=%d"):format(dx,dy,dz,p.map_generation))
end
mod:on_key("116", function(_, pressed)
    if pressed then
        local ok, err = pcall(position_movement_probe)
        if not ok then emit("FAIL", "player-position-movement", tostring(err)) end
    end
end)
-- F4 demonstrates one complete custom-tree level-up and unlock on this map.
local function skill_level_up_probe()
    local at = run
    if not at or not active(at) or at.level_up_done then return end
    if not at.level_up_trial then
        local custom = {id="lab:training",label="Training",skills={
            {id="practice",label="Practice"},
            {id="mastery",label="Mastery",action="lab:mastery",requires={"practice"}}
        }}
        local xp = assert(std.new_skill_progression(custom, {100,100}))
        local session = assert(std.new_skill_session(custom, {practice=1}, 0))
        local attempted, why = session.unlock("mastery")
        assert(not attempted and issue(why) == "skill_points_insufficient")
        local use_calls, unlock_calls = 0, 0
        assert(session.bind_action("lab:mastery", function(event)
            assert(event.skill_id == "mastery" and event.rank == 1)
            unlock_calls = unlock_calls + 1
        end))
        assert(session.set_use_handler("practice", function()
            assert(xp.grant_xp(125, true))
            use_calls = use_calls + 1
        end))
        local before = xp.snapshot().level
        assert(session.use_skill("practice").rank == 1 and use_calls == 1)
        local after = xp.snapshot()
        assert(after.level == 2 and after.xp == 25)
        assert(session.grant_points(after.level-before).points == 1)
        assert(session.unlock("mastery").points == 0 and unlock_calls == 1)
        assert(session.snapshot().ranks.practice == 1 and session.snapshot().ranks.mastery == 1)
        assert(session.close())
        local paths = {}
        for i = 1, 8 do paths[i] = ("ApiLabXP/Fill%02d"):format(i) end
        at.level_up_trial = assert(xp.bind_xp_bar(paths,function(path,alpha)
            if alpha >= 0.5 then return dluma.hud.show(path) end
            return dluma.hud.hide(path)
        end))
    end
    local writes, why = at.level_up_trial.refresh()
    if not writes then emit("BLOCKED","custom-skill-level-up",issue(why)); return end
    local shown, show_issue = dluma.hud.show("ApiLabXP")
    if not shown then emit("BLOCKED","custom-skill-level-up",issue(show_issue)); return end
    at.level_up_done = true
    emit("PASS","custom-skill-level-up","level=2 xp=25; 1 point earned and spent; mastery rank=1; existing skill unchanged")
end
mod:on_key("115", function(_, pressed)
    if pressed then
        local ok, err=pcall(skill_level_up_probe)
        if not ok then emit("FAIL","custom-skill-level-up",tostring(err)) end
    end
end)
-- F3 shows the same custom skill as locked, affordable, then learned.
-- Use the Lab's existing three leading HUD cells as stage indicators.
local function skill_preview_probe()
    local at = run
    if not at or not active(at) then return end
    if not at.preview then
        local spec = {id="lab:preview",label="Preview",skills={
            {id="guard",label="Guard",cost=1,action="lab:guard"}
        }}
        local trial = {session=assert(std.new_skill_session(spec, {}, 0)), step=1, calls=0}
        assert(trial.session.bind_action("lab:guard", function() trial.calls=trial.calls+1 end))
        at.preview = trial
    end
    local trial = at.preview
    if trial.step > 3 then return end
    local session, step = trial.session, trial.step
    if trial.pending ~= step then
        if step == 1 then
            local proposal, why = session.preview_unlock("guard")
            assert(not proposal and issue(why) == "skill_points_insufficient")
        elseif step == 2 then
            assert(session.grant_points(1))
            local proposal = assert(session.preview_unlock("guard"))
            assert(proposal.rank == 1 and proposal.cost == 1 and proposal.points == 0)
            assert(session.snapshot().points == 1 and not session.snapshot().ranks.guard)
            assert(trial.calls == 0)
        else
            assert(session.unlock("guard").points == 0)
            local proposal, why = session.preview_unlock("guard")
            assert(not proposal and issue(why) == "skill_max_rank")
            assert(session.snapshot().ranks.guard == 1 and trial.calls == 1)
        end
        trial.pending = step
    end
    local paths = {"locked","affordable","learned"}
    for i = 1, 8 do
        local path = ("ApiLabXP/Fill%02d"):format(i)
        local done, why
        if i == step then done, why = dluma.hud.show(path)
        else done, why = dluma.hud.hide(path) end
        if not done then emit("BLOCKED","custom-skill-preview",issue(why)); return end
    end
    local shown, why = dluma.hud.show("ApiLabXP")
    if not shown then emit("BLOCKED","custom-skill-preview",issue(why)); return end
    emit(step == 3 and "PASS" or "DRAW","custom-skill-preview",
        ("%s points=%d rank=%d calls=%d cell=%d"):format(paths[step],
            session.snapshot().points,session.snapshot().ranks.guard or 0,trial.calls,step))
    trial.step = step+1
end
mod:on_key("114", function(_, pressed)
    if pressed then
        local ok, err = pcall(skill_preview_probe)
        if not ok then emit("FAIL","custom-skill-preview",tostring(err)) end
    end
end)
-- F2 samples the same authored spawn marker from two control orientations.
local function marker_facing_probe()
    local at = run
    if not at or not active(at) or at.marker_facing_done then return end
    local api = std.player_facing_marker
    if type(api) ~= "function" then emit("BLOCKED","marker-facing","helper_missing"); return end
    local sample, why = api("MapStart", 0, "SpawnPoint")
    if not sample then emit("BLOCKED","marker-facing",issue(why)); return end
    local previous = at.marker_facing_first
    local info = ("dot=%.3f distance=%.2f generation=%d"):format(
        sample.dot,sample.horizontal_distance,sample.map_generation)
    if not previous then
        at.marker_facing_first = sample
        emit("START","marker-facing",info.."; turn around and press F2")
    elseif sample.map_generation == previous.map_generation
        and math.abs(sample.horizontal_distance-previous.horizontal_distance) < 0.4
        and math.abs(sample.dot-previous.dot) >= 1 and sample.facing ~= previous.facing then
        at.marker_facing_done = true
        emit("PASS","marker-facing",info.."; changed sides of marker")
    else
        emit("INCONCLUSIVE","marker-facing",info)
    end
end
mod:on_key("113", function(_, pressed)
    if pressed then
        local ok, err = pcall(marker_facing_probe)
        if not ok then emit("FAIL","marker-facing",tostring(err)) end
    end
end)
-- F1 tests a fresh pair of test-owned save slots; it never replaces an existing slot.
local function progress_slot_menu_probe()
    local at = run
    if not at or not active(at) or at.slot_menu_done then return end
    at.slot_menu_done = true
    local left, right = "lab-slot-menu-a", "lab-slot-menu-b"
    local version, first, later = 12491, "lab-menu-first", "lab-menu-later"
    local left_value, left_error = std.progress_load(left)
    local right_value, right_error = std.progress_load(right)
    if left_error or right_error or left_value or right_value then
        emit("BLOCKED","progress-slot-menu",issue(left_error or right_error).." or test slot occupied")
        return
    end
    local wrote_left, wrote_right = false, false
    local ok, failure = pcall(function()
        assert(std.progress_save(left,{version=version,checkpoint=first,data="alpha"}))
        wrote_left = true
        assert(std.progress_save(right,{version=version,checkpoint=later,data="beta"}))
        wrote_right = true
        local function listed(id)
            for _,row in ipairs(assert(std.progress_summaries())) do
                if row.id == id then return row end
            end
        end
        assert(listed(left).checkpoint == first and listed(right).checkpoint == later)
        assert(listed(right).version == version and listed(right).data == nil)
        assert(std.progress_resume_choice(version,{first,later}).id == right)
        assert(std.progress_reset(right))
        wrote_right = false
        local gone, err = std.progress_load(right)
        assert(gone == nil and err == nil and not listed(right))
        local preserved = assert(std.progress_load(left))
        assert(preserved.version == version and preserved.checkpoint == first and preserved.data == "alpha")
        assert(std.progress_resume_choice(version,{first,later}).id == left)
    end)
    local left_clean = not wrote_left or std.progress_reset(left)
    local right_clean = not wrote_right or std.progress_reset(right)
    if not left_clean or not right_clean then
        emit("FAIL","progress-slot-menu","could not clean up the disposable probe records")
    elseif not ok then
        emit("FAIL","progress-slot-menu",tostring(failure))
    else
        emit("PASS","progress-slot-menu","later slot recommended; reset removed only that slot; Continue fell back to the first")
    end
end
mod:on_key("112", function(_, pressed)
    if pressed then progress_slot_menu_probe() end
end)
return mod
