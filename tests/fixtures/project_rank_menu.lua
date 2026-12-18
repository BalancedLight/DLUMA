-- Offline menu contract using the production rank and skill registries.
dluma={hud={},_source_fingerprint=function() return 7 end}
local api=assert(loadfile('src/dlw_lua54_stdlib.lua'))()
local std,xui=api.std,api.xui

local function failed(value,problem)
  assert(value==nil and type(problem)=='table' and type(problem.code)=='string')
end

local function fixture()
  local skills=std.new_skill_registry()
  local tree={id='fixture:magic',label='Magic',skills={
    {id='ward',label='Ward',max_rank=2,action='fixture:ward'},
    {id='spark',label='Spark'}
  }}
  local provider=assert(skills.register(tree,{100},{points=2}))
  assert(provider.bind_action('fixture:ward',function() return true end))
  local ranks=std.new_project_rank_registry()
  local rank=assert(ranks.register({id='fixture:magic',label='Magic',visible=true},provider))
  local menu=assert(xui.new_project_rank_menu(ranks))
  return skills,provider,ranks,rank,menu
end

-- Only visible ranks are listed; copied cards and plans do not mutate state.
do
  local skills,provider,ranks,rank,menu=fixture()
  local other=assert(skills.register({id='fixture:hidden',label='Hidden',skills={{id='x',label='X'}}},{100},{points=1}))
  assert(ranks.register({id='fixture:hidden',label='Hidden',visible=false},other))
  local cards=assert(menu.cards())
  assert(#cards==1 and cards[1].id=='fixture:magic' and cards[1].label=='Magic')
  assert(cards[1].level==1 and cards[1].xp==0 and cards[1].points==2)
  cards[1].label='changed'; assert(menu.cards()[1].label=='Magic')
  local detail=assert(menu.select_rank('fixture:magic'))
  assert(detail.id=='fixture:magic' and detail.label=='Magic' and detail.points==2)
  local plan,ticket=menu.preview_purchase('ward')
  assert(plan and ticket and plan.tree_id=='fixture:magic' and plan.skill_id=='ward'
    and plan.rank==1 and plan.cost==1 and plan.points==1 and plan.action=='fixture:ward')
  local refreshed=assert(menu.details())
  assert(refreshed.points==2 and refreshed.skills[1].rank==0)
  refreshed.skills[1].rank=99
  assert(menu.details().skills[1].rank==0)
  plan.cost=999
  assert(menu.confirm(ticket))
  assert(provider.snapshot().skills.ranks.ward==1 and provider.snapshot().skills.points==1)
  refreshed=assert(menu.details())
  assert(refreshed.points==1 and refreshed.skills[1].rank==1)
  failed(menu.confirm(ticket))
  assert(provider.snapshot().skills.points==1)
  menu.close(); ranks.close(); skills.close()
end

-- An otherwise identical plan from a later story revision cannot consume
-- a confirmation issued before a rollback and recreation.
do
  local skills=std.new_skill_registry()
  local base=assert(skills.register({id='fixture:revision',label='Revision',skills={
    {id='ward',label='Ward'}
  }},{100},{points=1}))
  local revision=0
  local provider={snapshot=base.snapshot,describe_tree=base.describe_tree,unlock=base.unlock,
    preview_unlock=function(skill)
      local plan,issue=base.preview_unlock(skill)
      if plan then plan.revision=revision end
      return plan,issue
    end}
  local ranks=std.new_project_rank_registry()
  assert(ranks.register({id='fixture:revision',label='Revision',visible=true},provider))
  local menu=assert(xui.new_project_rank_menu(ranks))
  assert(menu.select_rank('fixture:revision'))
  local plan,ticket=menu.preview_purchase('ward')
  assert(plan and plan.revision==0 and ticket)
  revision=1 -- no cards refresh, and every other plan term is unchanged
  local result,issue=menu.confirm(ticket)
  assert(result==nil and issue.code=='project_rank_purchase_changed')
  assert(base.snapshot().skills.points==1 and base.snapshot().skills.ranks.ward==nil)
  local fresh,fresh_ticket=menu.preview_purchase('ward')
  assert(fresh and fresh.revision==1 and fresh_ticket and menu.confirm(fresh_ticket))
  assert(base.snapshot().skills.points==0 and base.snapshot().skills.ranks.ward==1)
  menu.close(); ranks.close(); skills.close()
end

-- A present revision is a bounded integer; omitted revisions remain valid.
for _,revision in ipairs({'bad',-1,1.5,9007199254740992}) do
  local skills=std.new_skill_registry()
  local base=assert(skills.register({id='fixture:invalid-revision',label='Revision',skills={{id='ward',label='Ward'}}},{100},{points=1}))
  local provider={snapshot=base.snapshot,describe_tree=base.describe_tree,unlock=base.unlock,
    preview_unlock=function(skill)
      local plan,issue=base.preview_unlock(skill)
      if plan then plan.revision=revision end
      return plan,issue
    end}
  local ranks=std.new_project_rank_registry()
  assert(ranks.register({id='fixture:invalid-revision',label='Revision',visible=true},provider))
  local menu=assert(xui.new_project_rank_menu(ranks))
  assert(menu.select_rank('fixture:invalid-revision'))
  local plan,issue=menu.preview_purchase('ward')
  assert(plan==nil and issue.code=='invalid_project_rank_menu_data')
  assert(base.snapshot().skills.points==1 and base.snapshot().skills.ranks.ward==nil)
  menu.close(); ranks.close(); skills.close()
end

-- Hidden or replaced ranks and selection changes invalidate a confirmation.
for _,case in ipairs({'hidden','replaced','selection','clear'}) do
  local skills,provider,ranks,rank,menu=fixture()
  local other=assert(skills.register({id='fixture:other',label='Other',skills={{id='x',label='X'}}},{100},{points=1}))
  assert(ranks.register({id='fixture:other',label='Other',visible=true},other))
  assert(menu.select_rank('fixture:magic'))
  local _,ticket=menu.preview_purchase('ward'); assert(ticket)
  if case=='hidden' then assert(rank.set_visible(false))
  elseif case=='replaced' then
    assert(rank.close())
    assert(ranks.register({id='fixture:magic',label='Magic',visible=true},provider))
  elseif case=='selection' then assert(menu.select_rank('fixture:other'))
  else menu.clear_selection() end
  failed(menu.confirm(ticket))
  failed(menu.confirm(ticket))
  assert(provider.snapshot().skills.points==2 and provider.snapshot().skills.ranks.ward==nil)
  menu.close(); ranks.close(); skills.close()
end

-- A refresh that removes the selected row clears its confirmation, even if
-- the row returns with the same purchase terms.
do
  local skills,provider,ranks,rank,menu=fixture()
  assert(menu.select_rank('fixture:magic'))
  local _,ticket=menu.preview_purchase('ward'); assert(ticket)
  assert(rank.set_visible(false))
  assert(#assert(menu.cards())==0)
  assert(rank.set_visible(true))
  assert(#assert(menu.cards())==1)
  local result,problem=menu.confirm(ticket)
  assert(result==nil and problem.code=='invalid_project_rank_menu_ticket')
  result,problem=menu.preview_purchase('ward')
  assert(result==nil and problem.code=='project_rank_menu_no_selection')
  assert(provider.snapshot().skills.points==2 and provider.snapshot().skills.ranks.ward==nil)
  assert(menu.select_rank('fixture:magic'))
  local _,fresh_ticket=menu.preview_purchase('ward')
  assert(menu.confirm(fresh_ticket))
  assert(provider.snapshot().skills.points==1 and provider.snapshot().skills.ranks.ward==1)
  menu.close(); ranks.close(); skills.close()
end

-- A different current rank/points invalidates the original preview.
do
  local skills,provider,ranks,rank,menu=fixture()
  assert(menu.select_rank('fixture:magic'))
  local _,ticket=menu.preview_purchase('ward'); assert(ticket)
  assert(provider.unlock('spark'))
  failed(menu.confirm(ticket))
  assert(provider.snapshot().skills.points==1 and provider.snapshot().skills.ranks.ward==nil)
  failed(menu.confirm(ticket))
  menu.close(); ranks.close(); skills.close()
end

-- Confirmation compares every term, not just the target skill and rank.
for _,field in ipairs({'tree_id','skill_id','rank','cost','points','action'}) do
  local skills=std.new_skill_registry()
  local base=assert(skills.register({id='fixture:terms',label='Terms',skills={
    {id='ward',label='Ward',action='fixture:ward'}
  }},{100},{points=2}))
  assert(base.bind_action('fixture:ward',function() return true end))
  local changed=false
  local provider={snapshot=base.snapshot,describe_tree=base.describe_tree,unlock=base.unlock,
    preview_unlock=function(skill)
      local plan,issue=base.preview_unlock(skill)
      if plan and changed then
        if field=='rank' or field=='cost' or field=='points' then plan[field]=plan[field]+1
        else plan[field]='fixture:changed' end
      end
      return plan,issue
    end}
  local ranks=std.new_project_rank_registry()
  assert(ranks.register({id='fixture:terms',label='Terms',visible=true},provider))
  local menu=assert(xui.new_project_rank_menu(ranks))
  assert(menu.select_rank('fixture:terms'))
  local _,ticket=menu.preview_purchase('ward'); assert(ticket)
  changed=true
  failed(menu.confirm(ticket)); failed(menu.confirm(ticket))
  assert(base.snapshot().skills.points==2 and base.snapshot().skills.ranks.ward==nil)
  menu.close(); ranks.close(); skills.close()
end

-- Failed callback is single-use, with no spend when the skill vetoes it.
do
  local skills,provider,ranks,rank,menu=fixture()
  local calls=0
  assert(provider.set_unlock_handler('ward',function()
    calls=calls+1
    return false
  end))
  assert(menu.select_rank('fixture:magic'))
  local _,ticket=menu.preview_purchase('ward'); assert(ticket)
  failed(menu.confirm(ticket)); failed(menu.confirm(ticket))
  assert(calls==1 and provider.snapshot().skills.points==2 and provider.snapshot().skills.ranks.ward==nil)
  menu.close(); ranks.close(); skills.close()
end

-- The ticket is consumed before entering an author callback, including reentry.
do
  local skills,provider,ranks,rank,menu=fixture()
  local ticket,inner,issue,calls=nil,nil,nil,0
  assert(provider.set_unlock_handler('ward',function()
    calls=calls+1
    inner,issue=menu.confirm(ticket)
    return true
  end))
  assert(menu.select_rank('fixture:magic'))
  local plan
  plan,ticket=menu.preview_purchase('ward')
  assert(plan and ticket and menu.confirm(ticket))
  failed(inner,issue)
  assert(calls==1 and provider.snapshot().skills.points==1 and provider.snapshot().skills.ranks.ward==1)
  menu.close(); ranks.close(); skills.close()
end

-- A project-owned button dispatches its registered named action only after
-- confirmation, and consumes each confirmation at most once.
do
  local skills=std.new_skill_registry()
  local tree={id='fixture:button',label='Button',skills={
    {id='second-wind',label='Second Wind',action='fixture:second-wind'}
  }}
  local provider=assert(skills.register(tree,{100},{points=1}))
  local calls=0
  assert(provider.bind_action('fixture:second-wind',function(event)
    assert(event.tree_id=='fixture:button' and event.skill_id=='second-wind'
      and event.action=='fixture:second-wind' and event.rank==1)
    calls=calls+1; return true
  end))
  local ranks=std.new_project_rank_registry()
  assert(ranks.register({id='fixture:button',label='Button',visible=true},provider))
  local button=assert(xui.new_project_purchase_button(ranks,{
    rank_id='fixture:button',skill_id='second-wind',action_id='fixture:second-wind'
  }))
  local plan,cancelled=button.open()
  assert(plan and cancelled and plan.action=='fixture:second-wind')
  assert(button.cancel(cancelled))
  failed(button.accept(cancelled))
  assert(calls==0 and provider.snapshot().skills.points==1)
  local _,stale=button.open(); assert(stale)
  local _,accepted=button.open(); assert(accepted)
  failed(button.accept(stale)); failed(button.accept({}))
  assert(calls==0 and provider.snapshot().skills.points==1)
  assert(button.accept(accepted))
  failed(button.accept(accepted))
  assert(calls==1 and provider.snapshot().skills.points==0
    and provider.snapshot().skills.ranks['second-wind']==1)
  assert(button.close()); failed(button.open()); failed(button.accept(accepted))
  assert(calls==1)
  ranks.close(); skills.close()
end

-- Teardown and mismatched named actions cannot spend points or invoke a handler.
for _,case in ipairs({'teardown','mismatch','failure'}) do
  local skills=std.new_skill_registry()
  local provider=assert(skills.register({id='fixture:button',label='Button',skills={
    {id='second-wind',label='Second Wind',action='fixture:second-wind'}
  }},{100},{points=1}))
  local calls=0
  assert(provider.bind_action('fixture:second-wind',function()
    calls=calls+1
    if case=='failure' then return false end
    return true
  end))
  local ranks=std.new_project_rank_registry()
  assert(ranks.register({id='fixture:button',label='Button',visible=true},provider))
  local button=assert(xui.new_project_purchase_button(ranks,{
    rank_id='fixture:button',skill_id='second-wind',
    action_id=case=='mismatch' and 'fixture:other' or 'fixture:second-wind'
  }))
  local plan,ticket=button.open()
  if case=='mismatch' then
    failed(plan,ticket)
  elseif case=='teardown' then
    assert(plan and ticket and button.close()); failed(button.accept(ticket))
  else
    assert(plan and ticket); failed(button.accept(ticket)); failed(button.accept(ticket))
  end
  assert(calls==(case=='failure' and 1 or 0) and provider.snapshot().skills.points==1
    and provider.snapshot().skills.ranks['second-wind']==nil)
  button.close(); ranks.close(); skills.close()
end

print('PASS project rank menu')
