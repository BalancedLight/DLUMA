local mod = dluma.mod()
local std, timer, player = dluma.std, dluma.timer, dluma.player
local new_magic_page = require("magic_page")
local new_magic_overlay = require("magic_overlay")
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

-- Separate storage key for the registered, headless progression trial.
local headless_tree = {id="lab:headless",label="Training",skills={
    {id="practice",label="Practice"},
    {id="mastery",label="Mastery",requires={"practice"},action="lab:headless-mastery"},
    {id="advanced",label="Advanced",requires={"mastery"}}
}}
local headless_costs, headless_slot = {100,100}, "lab-headless-registry-v1"

local function new_headless_trial(saved)
    local registry = std.new_skill_registry()
    local options = {points_per_level=1}
    if saved then options.saved = saved
    else options.ranks, options.points = {practice=1}, 0 end
    local handle, problem = registry.register(headless_tree, headless_costs, options)
    if not handle then registry.close(); return nil, problem end
    local trial = {registry=registry,handle=handle,stage=saved and "render" or "earn",
        uses=0,unlocks=0,events={}}
    local bound, bind_problem = handle.set_use_handler("practice", function(event)
        assert(event.skill_id == "practice" and event.rank == 1)
        trial.uses = trial.uses + 1
        return 125
    end)
    if not bound then registry.close(); return nil, bind_problem end
    bound, bind_problem = handle.bind_action("lab:headless-mastery", function(event)
        assert(event.skill_id == "mastery" and event.previous_rank == 0 and event.rank == 1)
        trial.unlocks = trial.unlocks + 1
    end)
    if not bound then registry.close(); return nil, bind_problem end
    if not saved then
        local token, listener_problem = handle.on_change(function(event)
            trial.events[#trial.events + 1] = event
        end)
        if not token then registry.close(); return nil, listener_problem end
    end
    return trial
end

local function headless_state_is_expected(handle)
    local state = handle.snapshot()
    return state.progression.level == 2 and state.progression.xp == 25
        and state.skills.points == 0 and state.skills.ranks.practice == 1
        and state.skills.ranks.mastery == 1
end

local function headless_reload(at)
    if type(std.new_skill_registry) ~= "function" then
        emit("BLOCKED", "headless-registry", "skill registry unavailable")
        return
    end
    local record, problem = std.progress_load(headless_slot)
    if problem then emit("BLOCKED", "headless-registry-reload", issue(problem)); return end
    if not record then return end
    if record.version ~= 1 or record.checkpoint ~= "headless-training" then
        emit("BLOCKED", "headless-registry-reload", "unexpected lab slot schema")
        return
    end
    local trial, why = new_headless_trial(record.data)
    if not trial then emit("BLOCKED", "headless-registry-reload", issue(why)); return end
    if not headless_state_is_expected(trial.handle) then
        trial.registry.close()
        emit("BLOCKED", "headless-registry-reload", "unexpected saved state")
        return
    end
    at.headless_trial = trial
    emit("PASS", "headless-registry-reload", "level=2 xp=25 points=0 practice=1 mastery=1")
end

-- Observe two stock Agility skills without changing their ranks.
local function stock_rank_probe(at)
    if not active(at) then return end
    if type(player.get_skill_rank) ~= "function" then
        emit("BLOCKED", "stock-skill-rank", "get_skill_rank unavailable")
        return
    end
    local dodge, dodge_error = player.get_skill_rank("Dodge")
    local slide, slide_error = player.get_skill_rank("Slide")
    if dodge == nil or slide == nil then
        emit("BLOCKED", "stock-skill-rank", "Dodge=" .. issue(dodge_error) .. " Slide=" .. issue(slide_error))
        return
    end
    if not number(dodge) or not number(slide) or dodge < 0 or slide < 0
        or dodge % 1 ~= 0 or slide % 1 ~= 0 then
        emit("FAIL", "stock-skill-rank", "invalid rank result")
        return
    end
    local first = at.stock_rank_initial
    local detail = ("Dodge=%d Slide=%d generation=%s"):format(dodge, slide, tostring(at.map.map_generation))
    if not first then
        at.stock_rank_initial = {dodge = dodge, slide = slide}
        emit("START", "stock-skill-rank-initial", detail)
    elseif first.dodge == 0 and first.slide == 0 and dodge == 1 and slide == 0 then
        emit("PASS", "stock-skill-rank-purchase", detail .. "; initial Dodge=0 Slide=0")
    else
        emit("OBSERVED", "stock-skill-rank-resample", detail ..
            ("; initial Dodge=%d Slide=%d"):format(first.dodge, first.slide))
    end
end

-- Read-only screen diagnostics. Invoke while the Skills menu is visible.
local function skills_screen_probe()
    if not run or not active(run) then return end
    local skills = "MenuSkills.xui"
    local wrapper = "MenuBackgroundGameplayTabs.xui"
    local function document(screen)
        local value, problem = dluma.hud.get_registered_document(screen)
        if value == nil then
            emit("OBSERVED", "skills-xui-document", screen .. " error=" .. issue(problem))
        else
            emit("OBSERVED", "skills-xui-document", screen .. " script=" .. value)
        end
    end
    local function children(screen)
        local ids, next_or_problem = dluma.hud.list_children("screen", screen, 0)
        if ids == nil then
            emit("OBSERVED", "skills-xui-children", screen .. " error=" .. issue(next_or_problem))
        else
            emit("OBSERVED", "skills-xui-children", screen .. " ids=" .. table.concat(ids, ",")
                .. " next=" .. tostring(next_or_problem))
        end
    end
    local function visible(path)
        local value, problem = dluma.hud.get_property(path, "visible", skills)
        if value == nil then
            emit("OBSERVED", "skills-xui-control", path .. " error=" .. issue(problem))
        else
            emit("OBSERVED", "skills-xui-control", path .. " visible=" .. tostring(value))
        end
    end
    document(skills)
    children(skills)
    visible("/screen/G_Tabs")
    visible("/screen/G_Tabs/ApiLabMagicEntry")
    visible("/screen/ApiLabMagicPage")
    document(wrapper)
    children(wrapper)
end
mod:on_key("124", function(_, pressed)
    if not pressed then return end
    local ok, problem = pcall(skills_screen_probe)
    if not ok then emit("FAIL", "skills-xui-diagnostic", tostring(problem)) end
end)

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
    local headless_ok, headless_error = pcall(headless_reload,run)
    if not headless_ok then emit("FAIL","headless-registry-reload",tostring(headless_error)) end
    probe_player(run)
    local at = run
    local stock_token, stock_error = timer.after_game(1, function()
        if active(at) then stock_rank_probe(at) end
    end)
    if not stock_token then emit("BLOCKED", "stock-skill-rank", issue(stock_error)) end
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
    emit("PENDING", "native-skill-dispatch", "the stock Skills menu does not dispatch custom Lua purchase handlers")
end)

mod:on_map_unload(function()
    if run then
        if run.pause then emit("INCONCLUSIVE", "pause-timer", "map unloaded before observation") end
        if run.use_bar then
            if run.use_bar.overlay then
                local ok, problem = run.use_bar.overlay.close()
                if not ok then emit("BLOCKED", "magic-overlay-cleanup", issue(problem)) end
            end
            if run.use_bar.page then
                local ok, problem = run.use_bar.page.close()
                if not ok then emit("BLOCKED", "magic-skills-page-cleanup", issue(problem)) end
            end
            run.use_bar.registry.close()
        end
        if run.headless_trial then run.headless_trial.registry.close() end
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
-- F10 reads the same stock ranks after the player returns from Skills.
mod:on_key("121", function(_, pressed)
    if pressed and run then stock_rank_probe(run) end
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
local magic_slot, magic_checkpoint = "lab-magic-registry-v1", "magic-rank"

local function magic_trial(at)
    if at.use_bar then return at.use_bar end
    if type(std.new_skill_registry) ~= "function" then
        emit("BLOCKED", "custom-skill-use-xp", "skill registry unavailable")
        return
    end
    local magic = {id="lab:magic",label="Magic",skills={
        {id="spark",label="Spark",description="Practice a spark of magic.",icon="ApiLabXP/MagicSpark"},
        {id="ward",label="Ward",description="Learn to form a protective ward.",
         icon="ApiLabMagicOverlay/Ward/Icon",requires={"spark"},cost=1}
    }}
    local record, problem = std.progress_load(magic_slot)
    if problem then emit("BLOCKED", "magic-registry-reload", issue(problem)); return end
    if record and (record.version ~= 1 or record.checkpoint ~= magic_checkpoint
        or type(record.data) ~= "string") then
        emit("BLOCKED", "magic-registry-reload", "unexpected lab slot schema")
        return
    end
    local registry = std.new_skill_registry()
    local tree
    tree, problem = registry.register(magic, {100}, record and {saved=record.data} or {ranks={spark=1}})
    if not tree then
        registry.close()
        emit("BLOCKED", "magic-registry-reload", issue(problem))
        return
    end
    local trial = {step=record and 4 or 1,registry=registry,tree=tree,calls=0,unlocks=0}
    assert(tree.set_use_handler("spark", function(event)
        assert(event.rank == 1 and event.skill_id == "spark")
        trial.calls = trial.calls + 1
        return 25
    end))
    assert(tree.set_unlock_handler("ward", function(event)
        assert(event.previous_rank == 0 and event.rank == 1)
        trial.unlocks = trial.unlocks + 1
    end))
    assert(tree.on_change(function(event)
        if event.kind ~= "use" and event.kind ~= "unlock" then return end
        local payload, save_problem = tree.save()
        if not payload then emit("BLOCKED", "magic-registry-save", issue(save_problem)); return end
        local saved
        saved, save_problem = std.progress_save(magic_slot,
            {version=1,checkpoint=magic_checkpoint,data=payload})
        if not saved then emit("BLOCKED", "magic-registry-save", issue(save_problem)); return end
        emit("PASS", "magic-registry-save", event.kind .. " saved")
    end))
    if record then
        local state = assert(tree.snapshot())
        emit("PASS", "magic-registry-reload", ("level=%d xp=%d points=%d spark=%d ward=%d"):format(
            state.progression.level,state.progression.xp,state.skills.points,
            state.skills.ranks.spark or 0,state.skills.ranks.ward or 0))
    end
    at.use_bar = trial
    return trial
end

local function draw_magic_meter(meter)
    if not meter.bar then
        local view = assert(meter.tree.describe_tree())
        local paths = {}
        for i = 1, 8 do paths[i] = ("ApiLabXP/Fill%02d"):format(i) end
        meter.icon = view.skills[1].icon
        meter.bar = assert(meter.tree.bind_xp_visibility(paths))
    end
    local writes, why = meter.bar.refresh()
    if not writes then return nil, why end
    if not meter.visible then
        local icon_shown, icon_problem = dluma.hud.show(meter.icon)
        if not icon_shown then return nil, icon_problem end
        local shown, problem = dluma.hud.show("ApiLabXP")
        if not shown then return nil, problem end
        meter.visible = true
    end
    return writes
end

local function refresh_magic_overlay(trial)
    if not trial.overlay then return end
    local ok, problem = trial.overlay.refresh()
    if not ok then emit("BLOCKED", "magic-overlay", issue(problem)) end
end

-- F6 advances gameplay first. Each view is an independent optional consumer.
local function skill_use_bar_probe()
    local at = run
    if not at or not active(at) then return end
    local meter = magic_trial(at)
    if not meter then return end
    local step, tree = meter.step, meter.tree
    if step == 2 then assert(tree.set_enabled("spark", false)) end
    if step == 3 then assert(tree.set_enabled("spark", true)) end
    local result, why = tree.use_skill("spark")
    if step == 2 then assert(not result and issue(why) == "skill_disabled")
    else assert(result and result.rank == 1 and result.xp_awarded == 25, issue(why)) end
    meter.step = step + 1
    local state = assert(tree.snapshot())
    assert(state.skills.ranks.spark == 1)
    local expected = step == 3 and 50 or 25
    if step <= 3 then
        assert(state.skills.points == 0 and state.progression.xp == expected and meter.calls == expected / 25)
    end
    local writes, problem = draw_magic_meter(meter)
    if not writes then emit("BLOCKED", "magic-compact-meter", issue(problem)) end
    if not meter.page then meter.page = new_magic_page(tree, dluma.hud) end
    assert(meter.page.invalidate())
    local page_writes, page_issue = meter.page.refresh()
    if not page_writes then emit("PENDING", "magic-skills-page", issue(page_issue)) end
    refresh_magic_overlay(meter)
    emit(step == 3 and "PASS" or "DRAW", "custom-skill-use-xp",
        ("skill=spark step=%d xp=%d calls=%d writes=%s level=%d points=%d ward=%d"):format(
            step,state.progression.xp,meter.calls,tostring(writes),
            state.progression.level,state.skills.points,state.skills.ranks.ward or 0))
end
mod:on_key("117", function(_, pressed)
    if pressed then
        local ok, err = pcall(skill_use_bar_probe)
        if not ok then emit("FAIL", "custom-skill-use-xp", tostring(err)) end
    end
end)
-- F11 opens the authored HUD panel. Page Down learns Ward through the same tree.
local function magic_overlay_action(unlock)
    local at = run
    if not at or not active(at) then return end
    local trial = magic_trial(at)
    if not trial then return end
    if not trial.overlay then trial.overlay = new_magic_overlay(trial.tree, dluma.hud) end
    local overlay = trial.overlay
    if unlock then
        if not overlay.is_open() then return end
        local unlocked, problem = trial.tree.unlock("ward")
        if not unlocked then emit("OBSERVED", "magic-ward-unlock", issue(problem)); return end
        assert(unlocked.rank == 1 and unlocked.points == 0 and trial.unlocks == 1)
        refresh_magic_overlay(trial)
        emit("PASS", "magic-ward-unlock", "ward=1 points=0 callback=1")
    else
        local ok, problem = overlay.toggle()
        if not ok then emit("BLOCKED", "magic-overlay", issue(problem)); return end
        local state = assert(trial.tree.snapshot())
        emit("DRAW", "magic-overlay", ("%s level=%d xp=%d points=%d spark=%d ward=%d"):format(
            overlay.is_open() and "open" or "closed",state.progression.level,state.progression.xp,state.skills.points,
            state.skills.ranks.spark,state.skills.ranks.ward or 0))
    end
end
for index, key in ipairs({"122", "34"}) do
    mod:on_key(key, function(_, pressed)
        if not pressed then return end
        local ok, problem = pcall(magic_overlay_action, index == 2)
        if not ok then emit("FAIL", "magic-overlay", tostring(problem)) end
    end)
end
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
-- F4 earns and saves without UI, then draws that same registered state.
local function skill_level_up_probe()
    local at = run
    if not at or not active(at) then return end
    if type(std.new_skill_registry) ~= "function" then
        emit("BLOCKED", "headless-registry", "skill registry unavailable")
        return
    end
    if not at.headless_trial then
        local trial, problem = new_headless_trial()
        if not trial then emit("BLOCKED", "headless-registry", issue(problem)); return end
        at.headless_trial = trial
    end
    local trial, handle = at.headless_trial, at.headless_trial.handle
    if trial.stage == "earn" then
        local missing, missing_problem = handle.preview_unlock("advanced")
        assert(not missing and issue(missing_problem) == "skill_prerequisite_missing")
        local preview, preview_problem = handle.preview_unlock("mastery")
        assert(not preview and issue(preview_problem) == "skill_points_insufficient")
        local used, problem = handle.use_skill("practice")
        if not used then emit("BLOCKED", "headless-registry-use", issue(problem)); return end
        trial.stage = "unlock"
        assert(used.rank == 1 and used.xp_awarded == 125 and trial.uses == 1)
        local event = trial.events[1]
        assert(#trial.events == 1 and event.kind == "use" and event.skill_id == "practice"
            and event.snapshot.progression.level == 2 and event.snapshot.progression.xp == 25
            and event.snapshot.skills.points == 1 and not event.snapshot.skills.ranks.mastery)
    end
    if trial.stage == "unlock" then
        local unlocked, problem = handle.unlock("mastery")
        if not unlocked then emit("BLOCKED", "headless-registry-unlock", issue(problem)); return end
        trial.stage = "save"
        assert(unlocked.rank == 1 and trial.unlocks == 1 and headless_state_is_expected(handle))
        local event = trial.events[2]
        assert(#trial.events == 2 and event.kind == "unlock" and event.skill_id == "mastery"
            and event.snapshot.skills.points == 0 and event.snapshot.skills.ranks.mastery == 1)
    end
    if trial.stage == "save" then
        local payload, problem = handle.save()
        if not payload then emit("BLOCKED", "headless-registry-save", issue(problem)); return end
        local existing, load_problem = std.progress_load(headless_slot)
        if load_problem then emit("BLOCKED", "headless-registry-save", issue(load_problem)); return end
        if existing then
            if existing.version ~= 1 or existing.checkpoint ~= "headless-training" or existing.data ~= payload then
                emit("BLOCKED", "headless-registry-save", "lab slot already occupied")
                return
            end
        else
            local saved, save_problem = std.progress_save(headless_slot,
                {version=1,checkpoint="headless-training",data=payload})
            if not saved then emit("BLOCKED", "headless-registry-save", issue(save_problem)); return end
        end
        trial.stage = "render"
        emit("PASS", "headless-registry-earn", "level=2 xp=25 points=0 practice=1 mastery=1; points/prerequisite gated; use=1 unlock=1 events=use,unlock; saved without UI")
        return
    end
    if trial.stage == "render" then
        assert(headless_state_is_expected(handle))
        local uses, unlocks, events = trial.uses, trial.unlocks, #trial.events
        local paths = {}
        for i = 1, 8 do paths[i] = ("ApiLabXP/Fill%02d"):format(i) end
        if not trial.bar then
            trial.bar = assert(handle.bind_xp_visibility(paths, function(path, visible)
                return (visible and dluma.hud.show or dluma.hud.hide)(path)
            end))
        end
        local writes, problem = trial.bar.refresh()
        if not writes then emit("BLOCKED", "headless-registry-hud", issue(problem)); return end
        local shown, show_problem = dluma.hud.show("ApiLabXP")
        if not shown then emit("BLOCKED", "headless-registry-hud", issue(show_problem)); return end
        assert(headless_state_is_expected(handle) and trial.uses == uses
            and trial.unlocks == unlocks and #trial.events == events)
        trial.stage = "done"
        emit("DRAW", "headless-registry-hud", ("xp=25 writes=%d; check two purple segments"):format(writes))
    end
end
mod:on_key("115", function(_, pressed)
    if pressed then
        local ok, err=pcall(skill_level_up_probe)
        if not ok then emit("FAIL","headless-registry",tostring(err)) end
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
