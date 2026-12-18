-- Private Lab page driver. The caller decides when the Skills page is open.
return function(progression, hud)
    local screen = "MenuSkills.xui"
    local root = "/screen/ApiLabMagicPage"
    local controls, owned = {}, {}
    for i = 1, 8 do controls[i] = (root .. "/MagicXP/Fill%02d"):format(i) end
    local closed = false
    local bar = assert(progression.bind_xp_visibility(controls, function(path, visible)
        local ok, problem = (visible and hud.show or hud.hide)(path, screen)
        if ok then owned[path] = true end
        return ok, problem
    end))
    local page = {}

    function page.refresh()
        if closed then return nil, {code="magic_page_closed"} end
        local visible, problem = hud.get_property(root, "visible", screen)
        if visible == nil then return nil, problem end
        if type(visible) ~= "boolean" then return nil, {code="magic_page_unavailable"} end
        return bar.refresh()
    end

    function page.show()
        local updated, problem = page.refresh()
        if updated == nil then return nil, problem end
        local ok, show_problem = hud.show(root, screen)
        if ok then owned[root] = true end
        return ok, show_problem
    end

    function page.invalidate()
        if closed then return nil, {code="magic_page_closed"} end
        return bar.invalidate()
    end

    function page.close()
        if closed then return true end
        local first_problem
        for path in pairs(owned) do
            local ok, problem = hud.reset(path, screen)
            if ok then owned[path] = nil
            elseif not first_problem then first_problem = problem or {code="magic_page_reset_failed"} end
        end
        if first_problem then return nil, first_problem end
        closed = true
        return true
    end
    return page
end
