-- Pure projection of the real Story and project rank registry, no native UI.
dluma={hud={},_source_fingerprint=function() return 7 end}
local api=assert(loadfile('src/dlw_lua54_stdlib.lua'))()
dluma.std,dluma.xui=api.std,api.xui
local new_story=assert(loadfile('examples/api-lab/magic_story.lua'))()
local new_view=assert(loadfile('examples/magic-story-trial/skills_view.lua'))()
local records={}
local host={new_skill_registry=dluma.std.new_skill_registry}
function host.progress_load(slot) return records[slot] end
function host.progress_save(slot,row) records[slot]=row; return true end
local reveals,gates=0,0
local story=assert(new_story(host,'story',{
    on_reveal=function() reveals=reveals+1; return true end,
    on_ward_gate=function() gates=gates+1; return true end,
}))
local saved=assert(story.retry_provider().snapshot())
local ranks=dluma.std.new_project_rank_registry()
assert(ranks.register({id='lab:magic-story',label='Magic',visible_when=story.is_revealed},
    assert(story.rank_provider())))
local view=assert(new_view(ranks))
local function failed(value,why) assert(value==nil and why and why.code) end
local controls={entry='/screen/G_Tabs/ApiLabMagicEntry/G_Inner/B_Btn',
    purchase='/screen/ApiLabMagicPage/WardPurchase',return_focus='/screen/G_Tabs/G_Legend/G_Inner/B_Btn'}

for _,driver in ipairs({false,true}) do
    local projection=assert(view.project(driver))
    assert(not projection.entry_visible and not projection.details_visible and not projection.card and projection.legend_right==nil)
    assert(projection.frame==(driver and 'Layout5' or 'Layout4'))
    assert(projection.magic_left==[[..\..\G_Legend\G_Inner\B_Btn]])
end

-- A failed redraw after a committed purchase must not make its ticket reusable.
for _,failure_mode in ipairs({'refused','threw'}) do
    local gate_calls=0
    local retry_story=assert(new_story(host,'redraw-'..failure_mode,{
        on_reveal=function() return true end,
        on_ward_gate=function() gate_calls=gate_calls+1; return true end,
    }))
    local retry_ranks=dluma.std.new_project_rank_registry()
    assert(retry_ranks.register({id='lab:magic-story',label='Magic',
        visible_when=retry_story.is_revealed},assert(retry_story.rank_provider())))
    assert(retry_story.signal())
    local retry_native={generation=1,driver_visible=false,focus=controls.return_focus}
    local fail_redraw,shown=false,nil
    local retry_owner={
        read_state=function() return retry_native end,
        apply=function(_,projection,focus)
            if fail_redraw then
                if failure_mode=='threw' then error('fixture redraw failure') end
                return nil,{code='fixture_redraw_refused'}
            end
            shown=projection
            if focus then retry_native.focus=focus end
            return true
        end,
        restore=function(_,focus)
            if focus then retry_native.focus=focus end
            return true
        end,
    }
    local binding=assert(dluma.xui.bind_project_rank_host(assert(new_view(retry_ranks)),retry_owner,controls))
    assert(binding.refresh())
    retry_native.focus=controls.entry
    assert(binding.activate(controls.entry))
    local plan,ticket=binding.activate(controls.purchase)
    assert(plan.rank==1 and ticket)
    retry_native.confirmation_ticket=ticket
    retry_native.focus='/screen/confirmation/Confirm'
    assert(binding.refresh().detail.ward.rank==0)
    assert(retry_native.confirmation_ticket==ticket)
    fail_redraw=true
    local purchased,problem=binding.confirm(ticket)
    assert(purchased and purchased.rank==1 and problem)
    assert(problem.code==(failure_mode=='threw' and 'project_rank_host_callback_failed' or 'fixture_redraw_refused'))
    assert(gate_calls==1 and retry_story.snapshot().skill.skills.points==0)
    failed(binding.confirm(ticket))
    assert(gate_calls==1)
    retry_native.confirmation_ticket=nil
    fail_redraw=false
    local refreshed=assert(binding.refresh())
    assert(refreshed==shown and refreshed.detail.ward.rank==1 and refreshed.detail.points==0)
    assert(gate_calls==1)
    assert(binding.close() and retry_ranks.close() and retry_story.close())
end

-- The projection carries committed progression through both Ward purchases.
-- A host confirmation redraws the same selected page from the saved rank.
do
    local calls=0
    local training_story=assert(new_story(host,'saved-tier-projection',{
        on_reveal=function() return true end,
        on_ward_gate=function() calls=calls+1; return true end,
    }))
    local training_ranks=dluma.std.new_project_rank_registry()
    assert(training_ranks.register({id='lab:magic-story',label='Magic',
        visible_when=training_story.is_revealed},assert(training_story.rank_provider())))
    local training_native={generation=1,driver_visible=true,focus=controls.return_focus}
    local shown,draws,cleanups=nil,0,0
    local training_owner={
        read_state=function() return training_native end,
        apply=function(_,projected,focus)
            shown,draws=projected,draws+1
            if focus then training_native.focus=focus end
            return true
        end,
        restore=function(_,focus)
            cleanups=cleanups+1
            if focus then training_native.focus=focus end
            return true
        end,
    }
    local training_view=assert(new_view(training_ranks))
    local binding=assert(dluma.xui.bind_project_rank_host(training_view,training_owner,controls))
    local hidden=assert(binding.refresh())
    assert(not hidden.entry_visible and not hidden.details_visible and hidden.detail==nil)
    assert(training_story.signal())
    assert(binding.refresh().entry_visible)
    training_native.focus=controls.entry
    assert(binding.activate(controls.entry))
    local detail=assert(shown.detail)
    assert(shown.details_visible and detail.level==2 and detail.xp==25 and detail.points==1
        and detail.xp_fraction==0.25)
    assert(detail.ward.rank==0 and detail.ward.max_rank==2 and detail.ward.purchasable)
    assert(detail.ward.icon=='/screen/ApiLabMagicPage/WardIcon')
    for index=1,8 do
        local path=('/screen/ApiLabMagicPage/MagicXP/Fill%02d'):format(index)
        assert(detail.xp_segments[path]==(index<=2 and 1 or 0))
    end
    assert(detail.text['/screen/ApiLabMagicPage/MagicLevel']=='Level 2'
        and detail.text['/screen/ApiLabMagicPage/MagicXPText']=='25 / 100 XP'
        and detail.text['/screen/ApiLabMagicPage/MagicPoints']=='1 point'
        and detail.text['/screen/ApiLabMagicPage/WardRank']=='0 / 2')

    local plan,ticket=binding.activate(controls.purchase)
    assert(plan.rank==1 and ticket)
    training_native.confirmation_ticket=ticket
    training_native.focus='/screen/confirmation/Confirm'
    local previous_draws=draws
    assert(binding.confirm(ticket))
    assert(draws==previous_draws+1)
    detail=assert(shown.detail)
    assert(detail.level==2 and detail.xp==25 and detail.points==0 and detail.xp_fraction==0.25)
    assert(detail.ward.rank==1 and detail.ward.max_rank==2 and not detail.ward.purchasable and calls==1)
    assert(detail.text['/screen/ApiLabMagicPage/WardRank']=='1 / 2')

    training_native.confirmation_ticket=nil
    assert(training_story.complete_ward_training())
    assert(binding.refresh())
    detail=assert(shown.detail)
    assert(detail.level==3 and detail.xp==25 and detail.points==1 and detail.xp_fraction==1)
    assert(detail.ward.rank==1 and detail.ward.max_rank==2 and detail.ward.purchasable)
    for index=1,8 do
        local path=('/screen/ApiLabMagicPage/MagicXP/Fill%02d'):format(index)
        assert(detail.xp_segments[path]==1)
    end
    assert(detail.text['/screen/ApiLabMagicPage/MagicLevel']=='Level 3'
        and detail.text['/screen/ApiLabMagicPage/MagicXPText']=='25 XP'
        and detail.text['/screen/ApiLabMagicPage/MagicPoints']=='1 point'
        and detail.text['/screen/ApiLabMagicPage/WardRank']=='1 / 2')
    training_native.focus=controls.purchase
    plan,ticket=binding.activate(controls.purchase)
    assert(plan.rank==2 and ticket)
    training_native.confirmation_ticket=ticket
    training_native.focus='/screen/confirmation/Confirm'
    previous_draws=draws
    assert(binding.confirm(ticket))
    assert(draws==previous_draws+1)
    detail=assert(shown.detail)
    assert(detail.level==3 and detail.xp==25 and detail.points==0 and detail.xp_fraction==1)
    assert(detail.ward.rank==2 and detail.ward.max_rank==2 and not detail.ward.purchasable and calls==1)
    assert(detail.text['/screen/ApiLabMagicPage/WardRank']=='2 / 2')

    training_native.confirmation_ticket=nil
    training_native.focus=controls.purchase
    failed(binding.activate(controls.purchase))
    assert(binding.back() and training_native.focus==controls.entry)
    assert(shown.entry_visible and not shown.details_visible and shown.detail==nil)
    assert(binding.close() and cleanups==1 and training_native.focus==controls.return_focus)
    assert(training_ranks.close() and training_story.close())
end
failed(view.select())
assert(story.signal() and reveals==1)
for _,driver in ipairs({false,true}) do
    local projection=assert(view.project(driver))
    assert(projection.entry_visible and projection.card.id=='lab:magic-story' and projection.card.label=='Magic')
    assert(projection.card.level==2 and projection.card.xp==25 and projection.card.points==1)
    assert(projection.frame==(driver and 'MagicDriverVisible' or 'MagicDriverHidden'))
    -- Both keyboard and controller use these same reciprocal authored edges.
    assert(projection.legend_right==[[..\..\ApiLabMagicEntry\G_Inner\B_Btn]])
    assert(projection.magic_left==[[..\..\G_Legend\G_Inner\B_Btn]])
    local detail=assert(view.select())
    assert(detail.id=='lab:magic-story' and detail.points==1)
    assert(view.project(driver).details_visible)
    assert(view.back())
    assert(not view.project(driver).details_visible and view.project(driver).entry_visible)
end

assert(view.select())
local plan,ticket=view.open_purchase()
assert(plan and ticket and plan.skill_id=='ward' and plan.action=='lab:magic-story-ward')
assert(view.cancel_purchase(ticket))
failed(view.accept_purchase(ticket))
assert(story.snapshot().skill.skills.points==1 and gates==0)
plan,ticket=view.open_purchase(); assert(plan and ticket)
local before_hide=assert(story.retry_provider().snapshot())
assert(story.retry_provider().restore(before_hide.revision,saved.data,
    {session='fixture',checkpoint='pre-reveal',retry_sequence=1}))
assert(not assert(view.project(false)).entry_visible)
failed(view.accept_purchase(ticket))
assert(story.signal() and reveals==2 and view.select())
plan,ticket=view.open_purchase()
assert(plan and ticket and view.accept_purchase(ticket))
assert(story.snapshot().skill.skills.points==0 and story.snapshot().skill.skills.ranks.ward==1 and gates==1)
failed(view.accept_purchase(ticket))

-- Retry removes the derived entry and invalidates a pending selection.
local current=assert(story.retry_provider().snapshot())
assert(story.retry_provider().restore(current.revision,saved.data,
    {session='fixture',checkpoint='pre-reveal',retry_sequence=2}))
local projection=assert(view.project(false))
assert(not projection.entry_visible and projection.frame=='Layout4')
failed(view.open_purchase())
assert(view.close() and view.close())
failed(view.project(false))

-- A live owner would drive the binding with its own focus and generation.
-- This fixture deliberately applies only the project delta, with no UI calls.
local native={generation=7,driver_visible=true,focus=controls.return_focus}
local applied,restored,last=0,0,nil
local owner={
    read_state=function() return native end,
    apply=function(generation, projected, focus)
        assert(native.generation==generation)
        applied,last=applied+1,projected
        if focus then native.focus=focus end
        return true
    end,
    restore=function(generation, focus)
        assert(native.generation==generation)
        restored=restored+1
        if focus then native.focus=focus end
        return true
    end,
}
local binding=assert(dluma.xui.bind_project_rank_host(assert(new_view(ranks)),owner,controls))
assert(not assert(binding.refresh()).entry_visible and native.focus==controls.return_focus)
local before=applied
assert(binding.activate('/screen/G_Tabs/G_Runner/G_Inner/B_Btn')==false)
assert(binding.back()==false and applied==before)
assert(story.signal())
assert(binding.refresh().frame=='MagicDriverVisible' and native.focus==controls.return_focus)
native.focus=controls.entry
assert(binding.activate(controls.entry).id=='lab:magic-story')
assert(last.details_visible and native.focus==controls.purchase)
local preview,host_ticket=binding.activate(controls.purchase)
assert(preview and host_ticket)
native.confirmation_ticket=host_ticket
native.focus='/screen/confirmation/Cancel'
assert(binding.cancel(host_ticket))
native.confirmation_ticket=nil
failed(binding.confirm(host_ticket))
assert(story.snapshot().skill.skills.points==1 and gates==1)
native.focus=controls.purchase
assert(binding.back() and native.focus==controls.entry)
assert(binding.activate(controls.entry))
preview,host_ticket=binding.activate(controls.purchase)
assert(preview and host_ticket)
native.confirmation_ticket=host_ticket
native.focus='/screen/confirmation/Confirm'
current=assert(story.retry_provider().snapshot())
assert(story.retry_provider().restore(current.revision,saved.data,
    {session='fixture',checkpoint='pre-reveal',retry_sequence=3}))
assert(not binding.refresh().entry_visible and native.focus==controls.return_focus)
native.confirmation_ticket=nil
failed(binding.confirm(host_ticket))
assert(binding.close() and binding.close() and restored==1)

assert(story.signal())
local stale=assert(dluma.xui.bind_project_rank_host(assert(new_view(ranks)),owner,controls))
assert(stale.refresh())
native.focus=controls.entry
assert(stale.activate(controls.entry))
preview,host_ticket=stale.activate(controls.purchase)
assert(preview and host_ticket)
native.confirmation_ticket=host_ticket
native.generation=8
local accepted,issue=stale.confirm(host_ticket)
assert(accepted==nil and issue.code=='stale_project_rank_host')
assert(stale.close() and restored==1 and gates==1 and story.snapshot().skill.skills.points==1)
native.confirmation_ticket=nil

local current_binding=assert(dluma.xui.bind_project_rank_host(assert(new_view(ranks)),owner,controls))
assert(current_binding.refresh())
native.focus=controls.entry
assert(current_binding.activate(controls.entry))
preview,host_ticket=current_binding.activate(controls.purchase)
assert(preview and host_ticket)
native.confirmation_ticket=host_ticket
native.focus='/screen/confirmation/Confirm'
assert(current_binding.confirm(host_ticket))
native.confirmation_ticket=nil
native.focus=controls.purchase
failed(current_binding.confirm(host_ticket))
assert(gates==2 and story.snapshot().skill.skills.points==0 and story.snapshot().skill.skills.ranks.ward==1)
assert(current_binding.close() and restored==2 and native.focus==controls.return_focus)
assert(ranks.close() and story.close())
print('PASS Magic Skills view projection')

-- The owner marks only the active confirmation, even when the modal has focus.
-- Dismissing it or leaving its tab permanently invalidates the old ticket.
do
    local test_story=assert(new_story(host,'confirmation-lifetime',{
        on_reveal=function() return true end,
        on_ward_gate=function() return true end,
    }))
    local test_ranks=dluma.std.new_project_rank_registry()
    assert(test_ranks.register({id='lab:magic-story',label='Magic',visible_when=test_story.is_revealed},
        assert(test_story.rank_provider())))
    assert(test_story.signal())
    local test_owner={generation=1,driver_visible=false,focus=controls.return_focus}
    local restores=0
    local owner_adapter={
        read_state=function() return test_owner end,
        apply=function(_,_,focus) if focus then test_owner.focus=focus end; return true end,
        restore=function(_,focus) restores=restores+1; if focus then test_owner.focus=focus end; return true end,
    }
    local test_binding=assert(dluma.xui.bind_project_rank_host(assert(new_view(test_ranks)),owner_adapter,controls))
    assert(test_binding.refresh())
    test_owner.focus=controls.entry
    assert(test_binding.activate(controls.entry))

    -- A refresh after native dismissal retires the ticket.
    local _,dismissed=test_binding.activate(controls.purchase)
    assert(dismissed)
    test_owner.confirmation_ticket=dismissed
    test_owner.focus='/screen/confirmation/Confirm'
    assert(test_binding.refresh())
    test_owner.confirmation_ticket=nil
    test_owner.focus=controls.return_focus
    assert(test_binding.refresh())
    test_owner.confirmation_ticket=dismissed
    failed(test_binding.confirm(dismissed))
    assert(test_story.snapshot().skill.skills.points==1)

    -- A different modal's ticket cannot authorize this view's purchase.
    test_owner.confirmation_ticket=nil
    test_owner.focus=controls.purchase
    local _,displaced=test_binding.activate(controls.purchase)
    assert(displaced)
    test_owner.confirmation_ticket={}
    failed(test_binding.confirm(displaced))
    test_owner.confirmation_ticket=displaced
    failed(test_binding.confirm(displaced))
    assert(test_story.snapshot().skill.skills.points==1)

    -- A late reply before any refresh must also retire the ticket.
    test_owner.confirmation_ticket=nil
    test_owner.focus=controls.purchase
    local _,late=test_binding.activate(controls.purchase)
    assert(late)
    test_owner.confirmation_ticket=late
    test_owner.confirmation_ticket=nil
    test_owner.focus=controls.return_focus
    failed(test_binding.confirm(late))
    test_owner.confirmation_ticket=late
    failed(test_binding.confirm(late))
    assert(test_story.snapshot().skill.skills.points==1)
    test_owner.confirmation_ticket=nil
    test_owner.focus=controls.purchase

    -- A stock Back event still belongs to the native menu.
    test_owner.focus=controls.return_focus
    assert(test_binding.back()==false)
    test_owner.focus=controls.purchase
    local _,active=test_binding.activate(controls.purchase)
    assert(active)
    test_owner.confirmation_ticket=active
    test_owner.focus='/screen/confirmation/Confirm'
    assert(test_binding.close() and restores==1 and test_owner.focus==controls.return_focus)
    failed(test_binding.confirm(active))
    assert(test_story.snapshot().skill.skills.points==1)
    assert(test_ranks.close() and test_story.close())
end
