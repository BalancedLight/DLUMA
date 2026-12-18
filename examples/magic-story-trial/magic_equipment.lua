-- Reconcile a committed story snapshot through a caller-scoped slot controller.

local function failure(code)
    return nil, {code=code}
end

return function(slot, spec)
    if type(slot) ~= "table" or type(slot.snapshot) ~= "function"
        or type(slot.claim) ~= "function" or type(slot.replace) ~= "function"
        or type(slot.release) ~= "function"
        or type(spec) ~= "table" or type(spec.skill_id) ~= "string" or spec.skill_id == ""
        or type(spec.tiers) ~= "table" then
        return failure("magic_equipment_invalid_options")
    end

    local skill_id = spec.skill_id
    local use_policy, count_display = spec.use_policy, spec.count_display
    if use_policy == nil then use_policy = "stock" end
    if count_display == nil then count_display = "stock" end
    if (use_policy ~= "stock" and use_policy ~= "unlimited")
        or (count_display ~= "stock" and count_display ~= "hidden") then
        return failure("magic_equipment_invalid_options")
    end

    local tiers, rank_by_item, count = {}, {}, 0
    for rank, item_id in pairs(spec.tiers) do
        if type(rank) ~= "number" or rank < 1 or rank > 100 or rank % 1 ~= 0
            or type(item_id) ~= "string" or item_id == "" or rank_by_item[item_id] then
            return failure("magic_equipment_invalid_options")
        end
        tiers[rank], rank_by_item[item_id] = item_id, rank
        count = count + 1
    end
    if count == 0 then return failure("magic_equipment_invalid_options") end
    for rank = 1, count do
        if not tiers[rank] then return failure("magic_equipment_invalid_options") end
    end

    local function release()
        local current, err = slot.snapshot()
        if not current then return nil, err end
        local reservation = current.reservation
        if reservation == nil then return true end
        if not reservation.owned or not rank_by_item[current.item.id] then
            return failure("magic_equipment_reservation_conflict")
        end
        return slot.release(current.revision)
    end

    local function reconcile(snapshot, wanted)
        if wanted == false then return release() end
        if wanted ~= nil and wanted ~= true then
            return failure("magic_equipment_invalid_intent")
        end
        local skill = type(snapshot) == "table" and snapshot.skill
        local skills = type(skill) == "table" and skill.skills
        local ranks = type(skills) == "table" and skills.ranks
        if type(ranks) ~= "table"
            or (snapshot.reveal ~= 0 and snapshot.reveal ~= 1 and snapshot.reveal ~= 2) then
            return failure("magic_equipment_invalid_snapshot")
        end
        local rank = ranks[skill_id]
        if rank == nil then rank = 0 end
        if rank ~= 0 and not tiers[rank] then
            return failure("magic_equipment_invalid_rank")
        end
        if snapshot.reveal ~= 2 or rank == 0 then return true end

        local current, err = slot.snapshot()
        if not current then return nil, err end
        local reservation = current.reservation
        local item_id = tiers[rank]
        if reservation == nil then
            return slot.claim(item_id, {
                use_policy=use_policy,
                count_display=count_display,
            }, current.revision)
        end
        if not reservation.owned or reservation.use_policy ~= use_policy
            or reservation.count_display ~= count_display then
            return failure("magic_equipment_reservation_conflict")
        end
        local current_rank = rank_by_item[current.item.id]
        if not current_rank or current_rank > rank then
            return failure("magic_equipment_reservation_conflict")
        end
        if current_rank == rank then return true end
        return slot.replace(item_id, current.revision)
    end

    return {reconcile=reconcile, release=release}
end
