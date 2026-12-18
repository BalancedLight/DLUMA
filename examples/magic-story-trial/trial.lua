return function(open_inventory, subscribe_skills)
    local mod = dluma.mod()
    local new_magic_story = require("magic_story")
    local new_equipment_preference = require("equipment_preference")
    local start_floor_recovery = require("floor_recovery")
    local new_skills_view = require("skills_view")
    local quest = "Quest_DlumaMagicSession1"
    local story_map = "dluma_api_lab"
    local ward_checkpoint_id = "MagicRespawnCheckpoint"
    local trained_checkpoint_id = "WardTrainedCheckpoint"
    local magic_rank_id = "lab:magic-story"
    local skills_controls = {
        entry="/screen/G_Tabs/ApiLabMagicEntry/G_Inner/B_Btn",
        purchase="/screen/ApiLabMagicPage/WardPurchase",
        return_focus="/screen/G_Tabs/G_Legend/G_Inner/B_Btn",
    }
    local primary_slot = "magic-story-primary"
    local isolated_slot = "magic-story-isolated"
    local preference_slot = "magic-equipment-primary"
    local equipment_preference = assert(new_equipment_preference(dluma.std, primary_slot, preference_slot))
    local active

    local function report(message, level)
        dluma.log(level or "info", "Magic Story Trial " .. message)
    end

    local function report_equipment_preference(wanted, issue)
        if issue then
            report("equipment preference " .. issue.code, "warn")
            return
        end
        report("equipment preference " .. (wanted and "re-equip" or "release") .. " (intent only)")
    end

    local function describe(map, slot, reason, state)
        local progression = state.skill.progression
        local skills = state.skill.skills
        report(("%s map=%s generation=%d slot=%s reveal=%d level=%d xp=%d points=%d spark=%d ward=%d gate=%d"):format(
            reason, map.map, map.map_generation, slot, state.reveal, progression.level,
            progression.xp, skills.points, skills.ranks.spark or 0, skills.ranks.ward or 0, state.ward_gate))
    end

    local function emit(action, ok, issue)
        local waiting = issue and issue.code == "magic_story_delivery_failed" and active.ward_request
        if not ok and not waiting then report(action .. " " .. issue.code, "warn") end
        describe(active.map, primary_slot, action, active.story.snapshot())
    end

    local function clear()
        local run = active
        if not run then return end
        active = nil
        if run.skills_route then
            local ok, issue = run.skills_route.close()
            if not ok then report("Skills cleanup " .. tostring(issue and issue.code), "warn") end
        end
        if run.skills_detach and not pcall(run.skills_detach) then
            report("Skills subscription teardown failed", "warn")
        end
        if run.reward_timer then dluma.timer.cancel(run.reward_timer) end
        if run.floor_recovery then run.floor_recovery.close() end
        if run.retry then run.retry.close() end
        if run.slot then run.slot.close() end
        if run.skills_view then run.skills_view.close() end
        if run.ranks then run.ranks.close() end
        run.story.close()
    end

    local function authored(event, phase)
        return active and active.map.map == story_map and event.source_kind == 2
            and event.map_generation == active.map.map_generation
            and event.quest_id == quest and event.phase_id == phase
            and dluma.map.is_current(active.map) == true
    end

    local function checkpoint_argument(event, expected)
        return type(event.arguments) == "table" and event.arguments.checkpoint_id == expected
    end

    local function request_ward(run, event_id, delivery)
        local request = run.ward_request
        if request then return request.delivery == delivery and request.acknowledged end
        if not run.ready then return false end
        local queued, detail = dluma.quests.advance_to_phase(quest, "WardGranted")
        if not queued then
            report("quest transition refused " .. detail.code, "warn")
            return false
        end
        run.ward_request = {delivery=delivery, acknowledged=false}
        report("quest transition queued " .. event_id)
        return false
    end

    local function queue_ward_reward(run)
        if run.inventory_mode then return end
        local request = run.ward_request
        if not request or not request.acknowledged or run.reward_queued or run.reward_timer then return end
        if run.story.ward_delivery_token(2) ~= request.delivery then return end
        -- Let the current synchronized quest transition finish before requesting the next phase.
        local token, issue = dluma.timer.after_game(0.25, function()
            if active ~= run then return end
            run.reward_timer = nil
            if not dluma.map.is_current(run.map) or run.story.ward_delivery_token(2) ~= request.delivery then return end
            local queued, detail = dluma.quests.advance_to_phase(quest, "GrantTrialWand")
            if not queued then
                report("wand reward transition refused " .. detail.code, "warn")
                return
            end
            run.reward_queued = true
            report("wand reward transition queued")
        end)
        if not token then
            report("could not schedule wand reward transition " .. issue.code, "warn")
            return
        end
        run.reward_timer = token
    end

    local function open_inventory_session(run)
        local adapter, issue = open_inventory(run.map)
        if not adapter then return nil, issue or {code="unsupported_capability"} end
        local slot
        slot, issue = dluma.std.new_secondary_slot_controller(adapter, 4)
        if not slot then return nil, issue end
        local equipment
        equipment, issue = require("magic_equipment")(slot, require("equipment_tiers"))
        if not equipment then slot.close(); return nil, issue end
        local retry
        retry, issue = dluma.std.new_project_retry_controller(slot, assert(run.story.retry_provider()))
        if not retry then slot.close(); return nil, issue end
        run.slot, run.retry = slot, retry
        run.preference = assert(new_equipment_preference(dluma.std, primary_slot, preference_slot, equipment))
        return true
    end

    local function open_skills_session(run, owner)
        if active ~= run or not run.skills_subscribed or not dluma.map.is_current(run.map) then
            return nil, {code="magic_trial_skills_stale"}
        end
        if run.skills_route then
            if not run.skills_closing then return nil, {code="magic_trial_skills_already_open"} end
            local closed, issue = run.skills_route.close()
            if not closed then return nil, issue end
        end
        local view, issue = new_skills_view(run.ranks)
        if not view then return nil, issue end
        local binding
        binding, issue = dluma.xui.bind_project_rank_host(view, owner, skills_controls)
        if not binding then view.close(); return nil, issue end

        local route = {}
        for _, name in ipairs({"refresh", "activate", "back", "confirm", "cancel"}) do
            local action = binding[name]
            route[name] = function(...)
                if active ~= run or run.skills_route ~= route or run.skills_closing
                    or not dluma.map.is_current(run.map) then
                    return nil, {code="magic_trial_skills_stale"}
                end
                return action(...)
            end
        end
        function route.close()
            if run.skills_route ~= route then return true end
            run.skills_closing = true
            local ok, problem = binding.close()
            if not ok then return nil, problem end
            run.skills_route, run.skills_closing = nil, nil
            return true
        end
        run.skills_route = route
        run.skills_dirty = false
        local projection
        projection, issue = route.refresh()
        if not projection then route.close(); return nil, issue end
        return route
    end

    local function observe_skills(run)
        run.skills_subscribed = true
        local called, detach, issue = pcall(subscribe_skills, run.map, function(owner)
            return open_skills_session(run, owner)
        end)
        if called and type(detach) == "function" then
            run.skills_detach = detach
        else
            run.skills_subscribed = nil
            if run.skills_route then run.skills_route.close() end
            local code = type(issue) == "table" and issue.code or "unsupported_capability"
            report("Skills subscription " .. tostring(code), "warn")
        end
    end

    local function reconcile_inventory(run)
        local row, issue = run.slot.snapshot()
        if not row then return nil, issue end
        if row.restored_checkpoint == ward_checkpoint_id and row.retry_sequence > run.retry_sequence then
            local ok
            ok, issue = run.preference.restore_after_retry(run.retry, run.checkpoint, run.story, row.retry_sequence)
            if not ok or issue then return nil, issue end
            run.retry_sequence = row.retry_sequence
            run.equipment_dirty = false
            emit("checkpoint-retry", true)
            return true
        end
        if not run.equipment_dirty then return true end
        local state = run.story.snapshot()
        if state.ward_gate ~= 2 then
            run.equipment_dirty = false
            return true
        end
        local wanted
        wanted, issue = run.preference.get()
        if issue then return nil, issue end
        local applied
        applied, issue = run.preference.reconcile(state)
        if not applied then return nil, issue end
        if wanted and state.skill.progression.level < 3 then
            local trained
            trained, issue = run.story.complete_ward_training()
            if not trained then return nil, issue end
            emit("ward-reserved", true)
        end
        run.equipment_dirty = false
        return true
    end

    local function update_inventory(run, ctx, delta)
        if not run.checkpoint or ctx.game_paused ~= false or type(delta) ~= "number" or delta <= 0 then return end
        run.inventory_elapsed = run.inventory_elapsed + delta
        if run.inventory_elapsed < 0.25 then return end
        run.inventory_elapsed = 0
        local ok, issue = reconcile_inventory(run)
        local code = not ok and (issue and issue.code or "inventory_reconcile_failed") or nil
        if code and run.inventory_issue ~= code then
            report("inventory reconciliation " .. code, "warn")
        end
        run.inventory_issue = code
    end

    if open_inventory or subscribe_skills then
        mod:on_update(function(ctx, delta)
            local run = active
            if not run or not dluma.map.is_current(run.map) then return end
            update_inventory(run, ctx, delta)
            if run.skills_route and not run.skills_closing and run.skills_dirty then
                run.skills_dirty = false
                local projection, issue = run.skills_route.refresh()
                if not projection then report("Skills refresh " .. issue.code, "warn") end
            end
        end)
    end

    mod:on_map_load(function()
        clear()
        local map, issue = dluma.map.current()
        if not map then report("map " .. issue.code, "warn"); return end
        if map.map ~= story_map and map.map ~= "example" then return end
        local run = {map=map, inventory_mode=open_inventory ~= nil and map.map == story_map,
            equipment_dirty=true, inventory_elapsed=0}
        local story, problem = new_magic_story(dluma.std, primary_slot, {
            on_reveal=function() return true end,
            can_request_ward=function() return run.ward_request == nil end,
            on_ward_gate=function(event_id, delivery) return request_ward(run, event_id, delivery) end,
            on_change=function(event)
                if event.kind ~= "restore" then run.equipment_dirty = true end
                if run.skills_route then run.skills_dirty = true end
            end
        })
        if not story then report("open " .. problem.code, "warn"); return end
        run.story = story
        active = run
        run.ranks = dluma.std.new_project_rank_registry()
        local rank, rank_issue = run.ranks.register({
            id=magic_rank_id, label="Magic", visible_when=story.is_revealed
        }, assert(story.rank_provider()))
        if not rank then
            report("rank registration " .. tostring(rank_issue and rank_issue.code), "warn")
            clear()
            return
        end
        if subscribe_skills and map.map == story_map then
            observe_skills(run)
        else
            local view, view_issue = new_skills_view(run.ranks)
            if not view then
                report("Skills view " .. tostring(view_issue and view_issue.code), "warn")
                clear()
                return
            end
            run.skills_view = view
        end
        emit("load", true)
        local wanted, preference_issue = equipment_preference.get()
        report_equipment_preference(wanted, preference_issue)
        if run.inventory_mode then
            local ok, inventory_issue = open_inventory_session(run)
            if not ok then report("inventory unavailable " .. inventory_issue.code, "warn") end
        elseif not preference_issue and map.map == story_map then
            local _, reconcile_issue = equipment_preference.reconcile(story.snapshot())
            if reconcile_issue and reconcile_issue.code ~= "unsupported_capability" then
                report("equipment reconciliation " .. reconcile_issue.code, "warn")
            end
        end

        local isolated, isolate_error = new_magic_story(dluma.std, isolated_slot, {
            on_reveal=function() return false end,
            on_ward_gate=function() return false end
        })
        if not isolated then report("isolate " .. isolate_error.code, "warn"); return end
        describe(map, isolated_slot, "load", isolated.snapshot())
        isolated.close()
    end)

    mod:on_map_unload(clear)

    assert(mod:handle("session1-reveal", function(_, event)
        if not authored(event, "MagicReveal") then return end
        active.ready = true
        emit("session1-reveal", active.story.signal())
        if active.story.snapshot().ward_gate == 1 then
            emit("resume-ward", active.story.resume())
        end
        queue_ward_reward(active)
    end))

    assert(mod:handle("checkpoint-reached", function(_, event)
        if not authored(event, "CheckpointReached") or active.floor_recovery or active.checkpoint then return end
        local arguments = event.arguments
        if type(arguments) ~= "table" or arguments.checkpoint_id ~= ward_checkpoint_id then
            report("checkpoint identity mismatch", "warn")
            return
        end
        local run = active
        run.lesson_checkpoint = true
        report("authored checkpoint " .. ward_checkpoint_id)
        if run.inventory_mode then
            if run.retry then
                local baseline, issue = run.slot.snapshot()
                if not baseline then
                    report("inventory checkpoint " .. issue.code, "warn")
                    return
                end
                local token
                token, issue = run.retry.capture_checkpoint(arguments.checkpoint_id)
                if token then
                    run.checkpoint = token
                    run.retry_sequence = baseline.retry_sequence or 0
                else
                    report("inventory checkpoint " .. issue.code, "warn")
                end
            end
            return
        end
        local recovery, issue = start_floor_recovery(run.map, function()
            return active == run and run.reward_observed == true
        end, function()
            if active ~= run or not dluma.map.is_current(run.map) then
                return nil, {code="magic_trial_stale"}
            end
            if not run.trained_checkpoint then
                return dluma.quests.advance_to_phase(quest, "WardGranted")
            end
            if run.checkpoint_resume_pending then
                return nil, {code="magic_trial_resume_pending"}
            end
            local queued, detail = dluma.quests.advance_to_phase(quest, "ResumeWardCheckpoint")
            if queued and not run.checkpoint_resume_done then
                run.checkpoint_resume_pending = true
                report("project checkpoint resume requested " .. trained_checkpoint_id)
            end
            return queued, detail
        end, report)
        if recovery then run.floor_recovery = recovery
        else report("floor recovery unavailable " .. tostring(issue and issue.code), "warn") end
    end))

    assert(mod:handle("session1-ward-lesson", function(_, event)
        if not authored(event, "Session1WardLesson") or subscribe_skills
            or not checkpoint_argument(event, ward_checkpoint_id) then return end
        local run = active
        if not run.ready or not run.lesson_checkpoint or run.lesson_observed
            or run.story.snapshot().reveal ~= 2 then return end
        local state = run.story.snapshot()
        if state.ward_gate == 0 then
            local ok, issue = run.story.unlock_ward()
            emit("session1-ward-lesson", ok, issue)
        elseif state.ward_gate == 1 then
            emit("session1-ward-resume", run.story.resume())
        end
        run.lesson_observed = run.ward_request ~= nil or run.story.snapshot().ward_gate == 2
        queue_ward_reward(run)
    end))

    assert(mod:handle("ward-granted", function(_, event)
        if not authored(event, "WardGranted") or not active.ward_request then return end
        if active.reward_observed then
            -- A synchronized jump past the native award can execute it again.
            return
        end
        if active.reward_queued then return end
        local request = active.ward_request
        if active.story.ward_delivery_token(1) == request.delivery then
            request.acknowledged = true
            emit("ward-granted", active.story.resume())
        end
        queue_ward_reward(active)
    end))

    assert(mod:handle("ward-equipment-granted", function(_, event)
        if not authored(event, "WardEquipmentGranted") or not active.reward_queued then return end
        local request = active.ward_request
        if not request or active.story.ward_delivery_token(2) ~= request.delivery then return end
        active.reward_observed = true
        if active.training_complete then return end
        local ok, issue = active.story.complete_ward_training()
        if ok then active.training_complete = true end
        emit("ward-equipment-granted", ok, issue)
    end))

    assert(mod:handle("ward-checkpoint-captured", function(_, event)
        if not authored(event, "WardTrainedCheckpointReached")
            or not checkpoint_argument(event, trained_checkpoint_id) then return end
        local run = active
        if run.inventory_mode or not run.lesson_checkpoint or not run.reward_observed
            or not run.training_complete or run.trained_checkpoint then return end
        local provider, issue = run.story.retry_provider()
        local snapshot
        if provider then snapshot, issue = provider.snapshot() end
        if not snapshot then
            report("project checkpoint capture " .. tostring(issue and issue.code), "warn")
            return
        end
        run.trained_checkpoint = {provider=provider, data=snapshot.data}
        report("project checkpoint captured " .. trained_checkpoint_id)
    end))

    -- This authored lesson changes only saved Magic progress after the checkpoint.
    assert(mod:handle("session1-ward-practice", function(_, event)
        if not authored(event, "WardPracticeII") or subscribe_skills
            or not checkpoint_argument(event, trained_checkpoint_id) then return end
        local run = active
        local captured = run.trained_checkpoint
        if not captured or captured.practiced or run.checkpoint_resume_pending or run.checkpoint_resume_done then return end
        local skills = run.story.snapshot().skill.skills
        if skills.ranks.ward ~= 1 then return end
        local provider, issue = run.story.rank_provider()
        local plan
        if provider then plan, issue = provider.unlock("ward") end
        if plan then captured.practiced = true end
        emit("session1-ward-practice", plan, issue)
    end))

    assert(mod:handle("ward-checkpoint-resumed", function(_, event)
        if not checkpoint_argument(event, trained_checkpoint_id) then return end
        local primary = authored(event, "ResumeWardCheckpoint")
        if not primary and not authored(event, "WardCheckpointReplay") then return end
        local run = active
        local checkpoint = run.trained_checkpoint
        if not checkpoint or not run.checkpoint_resume_pending or run.checkpoint_resume_done
            or (not primary and not run.checkpoint_resume_acknowledged) then
            report("project checkpoint replay ignored " .. trained_checkpoint_id)
            return
        end
        -- The accepted phase acknowledges a project reconciliation request.
        -- It does not claim the engine restored its checkpoint or inventory.
        run.checkpoint_resume_acknowledged = true
        local current, issue = checkpoint.provider.snapshot()
        if not current then
            report("project checkpoint read " .. tostring(issue and issue.code), "warn")
            return
        end
        if current.data ~= checkpoint.data then
            local ok
            ok, issue = checkpoint.provider.restore(current.revision, checkpoint.data, {
                session="lab-session-" .. tostring(run.map.map_generation),
                checkpoint=trained_checkpoint_id, retry_sequence=1,
            })
            if not ok then
                report("project checkpoint restore " .. tostring(issue and issue.code), "warn")
                return
            end
            local verified
            verified, issue = checkpoint.provider.snapshot()
            if not verified or verified.data ~= checkpoint.data then
                report("project checkpoint verification " .. tostring(issue and issue.code), "warn")
                return
            end
            report("project checkpoint restored " .. trained_checkpoint_id)
        else
            report("project checkpoint unchanged " .. trained_checkpoint_id)
        end
        run.checkpoint_resume_pending = false
        run.checkpoint_resume_done = true
        describe(run.map, primary_slot, "project-checkpoint-resumed", run.story.snapshot())
    end))

    -- Disposable project input for the independent progression check.
    local function purchase_ward(run)
        local selected, issue = run.skills_view.select()
        if not selected then return nil, issue end
        local plan, ticket = run.skills_view.open_purchase()
        local purchased, problem
        if plan then purchased, problem = run.skills_view.accept_purchase(ticket)
        else problem = ticket end
        run.skills_view.back()
        return purchased, problem
    end

    mod:on_key("34", function(_, pressed)
        if pressed and active and active.map.map == story_map and not subscribe_skills then
            local state = active.story.snapshot()
            if state.reveal ~= 2 then
                emit("qa-ward-unlock", nil, {code="magic_story_reveal_pending"})
            elseif state.ward_gate == 1 then
                emit("qa-ward-resume", active.story.resume())
            elseif state.ward_gate == 0 then
                emit("qa-ward-unlock", purchase_ward(active))
            end
            queue_ward_reward(active)
        end
    end)

    local function bind_equipment_preference(key, wanted)
        mod:on_key(key, function(_, pressed)
            if pressed and active and active.map.map == story_map then
                local _, issue = equipment_preference.set(wanted, active.story.snapshot())
                if not issue then active.equipment_dirty = true end
                report_equipment_preference(wanted, issue)
            end
        end)
    end

    -- QA keys record intent. The inventory owner applies it after checking Retry.
    bind_equipment_preference("118", false) -- F7
    bind_equipment_preference("119", true)  -- F8

    return mod
end
