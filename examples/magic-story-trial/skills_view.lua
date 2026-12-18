-- Pure projection for a host-owned Skills view; it does not touch stock UI.
local rank_id, skill_id, action_id = "lab:magic-story", "ward", "lab:magic-story-ward"
local legend_right = [[..\..\ApiLabMagicEntry\G_Inner\B_Btn]]
local magic_left = [[..\..\G_Legend\G_Inner\B_Btn]]
local page = "/screen/ApiLabMagicPage/"
local segments = 8

local function failure(code)
    return nil, {code=code}
end

return function(ranks)
    local menu, problem = dluma.xui.new_project_rank_menu(ranks)
    if not menu then return nil, problem end
    local button
    button, problem = dluma.xui.new_project_purchase_button(ranks, {
        rank_id=rank_id, skill_id=skill_id, action_id=action_id,
    })
    if not button then menu.close(); return nil, problem end
    local selected, ticket, closed = false, nil, false
    local view = {}

    local function available()
        if closed then return failure("magic_skills_view_closed") end
        return true
    end
    local function clear()
        if ticket then
            local ok, why = button.cancel(ticket)
            if not ok then return nil, why end
            ticket = nil
        end
        local ok, why = menu.clear_selection()
        if not ok then return nil, why end
        selected = false
        return true
    end
    local function card()
        local cards, why = menu.cards()
        if not cards then return nil, why end
        for _, row in ipairs(cards) do if row.id == rank_id then return row end end
    end

    local function details()
        local detail, why = menu.details()
        if not detail then return nil, why end
        local level, xp, points = detail.progression.level, detail.progression.xp, detail.points
        local next_level = detail.next_level
        local ward
        for _, skill in ipairs(detail.skills) do
            if skill.id == skill_id then ward = skill; break end
        end
        if not ward or not next_level or type(next_level.fraction) ~= "number" then
            return failure("magic_skills_view_incomplete_detail")
        end

        local purchasable = false
        if ward.can_unlock then
            local rank, rank_issue = ranks.get(rank_id)
            if not rank then return nil, rank_issue end
            local plan = rank.preview_purchase(skill_id)
            purchasable = plan ~= nil and plan.action == action_id
        end
        local fill = next_level.fraction * segments
        local fills = {}
        for index = 1, segments do
            fills[(page .. "MagicXP/Fill%02d"):format(index)] = math.max(0, math.min(1, fill - index + 1))
        end
        local xp_text = next_level.at_max and ("%d XP"):format(xp)
            or ("%d / %d XP"):format(xp, next_level.required_xp)
        return {level=level, xp=xp, points=points, xp_fraction=next_level.fraction, xp_segments=fills,
            ward={rank=ward.rank, max_rank=ward.max_rank, icon=ward.icon, purchasable=purchasable},
            text={
                [page .. "MagicLevel"]=("Level %d"):format(level),
                [page .. "MagicXPText"]=xp_text,
                [page .. "MagicPoints"]=points == 1 and "1 point" or ("%d points"):format(points),
                [page .. "WardRank"]=("%d / %d"):format(ward.rank, ward.max_rank),
            }}
    end

    function view.project(driver_visible)
        local ok, why = available()
        if not ok then return nil, why end
        if type(driver_visible) ~= "boolean" then return failure("magic_skills_view_invalid_driver") end
        local current
        current, why = card()
        if why then return nil, why end
        if not current and selected then
            ok, why = clear()
            if not ok then return nil, why end
        end
        local detail
        if selected then
            detail, why = details()
            if not detail then return nil, why end
        end
        return {entry_visible=current ~= nil, details_visible=detail ~= nil, card=current, detail=detail,
            frame=current and (driver_visible and "MagicDriverVisible" or "MagicDriverHidden")
                or (driver_visible and "Layout5" or "Layout4"),
            legend_right=current and legend_right or nil, magic_left=magic_left}
    end
    function view.select()
        local ok, why = available()
        if not ok then return nil, why end
        ok, why = clear()
        if not ok then return nil, why end
        local detail
        detail, why = menu.select_rank(rank_id)
        if not detail then return nil, why end
        selected = true
        return detail
    end
    function view.back()
        local ok, why = available()
        if not ok then return nil, why end
        return clear()
    end
    function view.open_purchase()
        local ok, why = available()
        if not ok then return nil, why end
        if not selected then return failure("magic_skills_view_no_selection") end
        if ticket then
            ok, why = view.cancel_purchase(ticket)
            if not ok then return nil, why end
        end
        local plan, value = button.open()
        if not plan then return nil, value end
        ticket = value
        return plan, ticket
    end
    function view.accept_purchase(value)
        local ok, why = available()
        if not ok then return nil, why end
        if not selected or not ticket or value ~= ticket then return failure("magic_skills_view_invalid_ticket") end
        ticket = nil
        return button.accept(value)
    end
    function view.cancel_purchase(value)
        local ok, why = available()
        if not ok then return nil, why end
        if not ticket or value ~= ticket then return failure("magic_skills_view_invalid_ticket") end
        ok, why = button.cancel(value)
        if not ok then return nil, why end
        ticket = nil
        return true
    end
    function view.close()
        if closed then return true end
        local ok, why = clear()
        if not ok then return nil, why end
        ok, why = button.close()
        if not ok then return nil, why end
        ok, why = menu.close()
        if not ok then return nil, why end
        closed = true
        return true
    end
    return view
end
