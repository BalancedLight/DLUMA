-- The Lab owns these HUD paths. The tree owns rules and progression.
return function(tree, hud)
    local root = "ApiLabMagicOverlay"
    local fills, owned, applied = {}, {}, {}
    for i = 1, 8 do fills[i] = (root .. "/XP/Fill%02d"):format(i) end
    local open, dirty = false, true
    local function show(path, visible)
        if applied[path] == visible then return true end
        local ok, problem = (visible and hud.show or hud.hide)(path)
        if ok then owned[path], applied[path] = true, visible end
        return ok, problem
    end
    local bar = assert(tree.bind_xp_visibility(fills, show))
    local token = assert(tree.on_change(function() dirty = true end))
    local overlay = {}

    function overlay.is_open()
        return open
    end

    function overlay.refresh()
        if not open or not dirty then return true end
        local tree_view, problem = tree.describe_tree()
        if not tree_view then return nil, problem end
        local spark, ward = tree_view.skills[1], tree_view.skills[2]
        local layers = {
            {"Spark", spark.active and "Active" or "Disabled", {"Active", "Disabled"}},
            {"Ward", ward.rank > 0 and "Learned" or ward.can_unlock and "Available" or "Locked",
                {"Locked", "Available", "Learned"}},
            {"Points", tree_view.points > 0 and "One" or "Zero", {"Zero", "One"}},
        }
        for _, layer in ipairs(layers) do
            local group, selected, states = layer[1], layer[2], layer[3]
            for _, state in ipairs(states) do
                local ok
                ok, problem = show(root .. "/" .. group .. "/" .. state, state == selected)
                if not ok then return nil, problem end
            end
        end
        local writes
        writes, problem = bar.refresh()
        if not writes then return nil, problem end
        dirty = false
        return true
    end

    function overlay.toggle()
        if open then
            local ok, problem = show(root, false)
            if ok then open = false end
            return ok, problem
        end
        -- A hidden view can outlive the scene it last painted.
        applied = {}
        assert(bar.invalidate())
        open, dirty = true, true
        local ok, problem = overlay.refresh()
        if ok then ok, problem = show(root, true) end
        if not ok then open = false end
        return ok, problem
    end

    function overlay.close()
        open = false
        if token then tree.off_change(token); token = nil end
        local first_problem
        for path in pairs(owned) do
            local ok, problem = hud.reset(path)
            if ok then owned[path], applied[path] = nil, nil
            elseif not first_problem then first_problem = problem or {code="magic_overlay_reset_failed"} end
        end
        if first_problem then return nil, first_problem end
        return true
    end
    return overlay
end
