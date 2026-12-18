-- Disposable API Lab demonstration. The stock rank observation is not a
-- native purchase receipt and is scoped to one loaded map generation.
local mod = dluma.mod()
local native_skill = "DLUMAApiLabRunnerSlot7"
local rank_id = "lab:second-wind-rank"
local skill_id = "second_wind_purchase"
local action_id = "lab:second-wind-purchased"
local active

local function report(message)
    dluma.log("info", "Skills Purchase Trial " .. message)
end

local function close(run)
    if not run or run.closed then return end
    run.closed = true
    if run.timer then dluma.timer.cancel(run.timer) end
    if run.watcher then run.watcher.close() end
    if run.ticket then run.button.cancel(run.ticket); run.ticket = nil end
    if run.button then run.button.close() end
    if run.ranks then run.ranks.close() end
    if run.skills then run.skills.close() end
    if active == run then active = nil end
end

local function observe(run)
    if active ~= run or not dluma.map.is_current(run.map) then close(run); return end
    run.samples = run.samples + 1
    if run.samples > 1200 then report("observation expired"); close(run); return end
    local value, problem = dluma.player.get_skill_rank(native_skill)
    if value == nil then
        -- A missing read breaks continuity: never infer an edge across the gap.
        if run.ticket then run.button.cancel(run.ticket); run.ticket = nil end
        if run.watcher then run.watcher.close(); run.watcher = nil end
        if not run.unavailable then
            report("rank unavailable " .. tostring(problem and problem.code))
            run.unavailable = true
        end
        if problem and (problem.code == "unsupported_capability" or problem.code == "not_found") then close(run) end
        return
    end
    run.unavailable = false
    if not run.watcher then
        local watcher, why = dluma.std.new_skill_rank_watcher(native_skill, 1, function(event)
            -- Consume before calling author code. A failure is never replayed.
            run.consumed = true
            local ticket = run.ticket
            run.ticket = nil
            if not ticket then report("action preview unavailable"); return end
            local accepted, issue = run.button.accept(ticket)
            if not accepted then report("action failed " .. tostring(issue and issue.code)); return end
            report(("observed rank advance rank=%d generation=%d"):format(event.rank, event.generation))
        end)
        if not watcher then report("watcher unavailable " .. tostring(why and why.code)); close(run); return end
        run.watcher = watcher
    end
    local observation, why = run.watcher.sample(run.map.map_generation, value)
    if not observation then
        report("observation failed " .. tostring(why and why.code))
        close(run)
        return
    end
    if observation.kind == "baseline" then
        report(("baseline rank=%d generation=%d"):format(value, run.map.map_generation))
        if value == 1 then close(run); return end
        local plan, ticket = run.button.open()
        if not plan then report("action preview failed " .. tostring(ticket and ticket.code)); close(run); return end
        run.ticket = ticket
    end
    -- The watcher is busy during its callback; dispose only after sample returns.
    if run.consumed then close(run) end
end

mod:on_map_load(function()
    close(active)
    local map = dluma.map.current()
    if not map or map.map ~= "dluma_api_lab" then return end
    local run = {map=map, samples=0, actions=0}
    active = run
    run.skills = dluma.std.new_skill_registry()
    local skill, why = run.skills.register({id=rank_id,label="Second Wind",skills={{
        id=skill_id,label="Second Wind",cost=0,action=action_id,
    }}},{100},{points=0})
    if not skill then report("skill setup failed " .. tostring(why and why.code)); close(run); return end
    local bound
    bound, why = skill.bind_action(action_id, function()
        run.actions = run.actions + 1
        report("named action " .. action_id .. " count=" .. tostring(run.actions))
        return true
    end)
    if not bound then report("action setup failed " .. tostring(why and why.code)); close(run); return end
    run.ranks = dluma.std.new_project_rank_registry()
    local rank
    rank, why = run.ranks.register({id=rank_id,label="Second Wind",visible=true}, skill)
    if not rank then report("rank setup failed " .. tostring(why and why.code)); close(run); return end
    if type(dluma.xui.new_project_purchase_button) ~= "function" then
        report("purchase button unavailable"); close(run); return
    end
    run.button, why = dluma.xui.new_project_purchase_button(run.ranks, {
        rank_id=rank_id,skill_id=skill_id,action_id=action_id,
    })
    if not run.button then report("button setup failed " .. tostring(why and why.code)); close(run); return end
    run.timer, why = dluma.timer.every_game(0.25, function() observe(run) end)
    if not run.timer then report("timer unavailable " .. tostring(why and why.code)); close(run) end
end)
mod:on_map_unload(function() close(active) end)

return mod
