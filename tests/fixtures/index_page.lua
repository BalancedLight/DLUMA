local mod=dluma.mod()
local mode=dluma.current_project()
local list=dluma.world.list_indexed
assert(type(list)=='function','copied index page API missing')
local previous
local function expect(code,...)
    local page,err=list(...)
    assert(not page and err.code==code, 'expected '..code..', got '..tostring(err and err.code))
    return err
end
if mode=='reload' or mode=='rebuild' then
    previous=assert(list('ExampleAI',nil,1))
    assert(previous.next_cursor and previous.items[1].name=='North')
end
mod:on_key('119',function(ctx)
    if mode=='paged' then
        local first=assert(list('ExampleAI',nil,1))
        assert(first.map_generation==17 and #first.items==1)
        assert(first.items[1].class_name=='ExampleAI')
        assert(first.items[1].name=='North' and first.items[1].object_id==100)
        assert(type(first.next_cursor)=='userdata')
        expect('invalid_argument','Other',first.next_cursor,1)
        first.items[1].name='Changed in Lua'
        local all=assert(list('ExampleAI'))
        assert(#all.items==3 and all.items[1].name=='North' and all.next_cursor==nil)
        local second=assert(list('ExampleAI',first.next_cursor,2))
        assert(#second.items==2 and second.next_cursor==nil)
        assert(second.items[1].name=='East' and second.items[1].object_id==102)
        assert(second.items[2].name=='South' and second.items[2].object_id==103)
    elseif mode=='exact_class' then
        for _,class in ipairs({'exampleai','Other','Example'}) do
            local empty=assert(list(class))
            assert(#empty.items==0 and not empty.next_cursor and empty.map_generation==17)
        end
    elseif mode=='reload' or mode=='rebuild' then
        assert(expect('world_index_stale','ExampleAI',previous.next_cursor,1).retryable)
        local current=assert(list('ExampleAI'))
        assert(current.map_generation==(mode=='reload' and 18 or 17))
        assert(previous.items[1].name=='North')
    elseif mode=='not_ready' or mode=='no_map' then
        assert(expect('world_index_not_ready','ExampleAI').retryable)
    elseif mode=='invalid' then
        for _,bad in ipairs({'',false,1,string.rep('x',96),'a\0b','a\nb'}) do
            expect('invalid_argument',bad)
        end
        for _,bad in ipairs({0,17,1.25,'2',false}) do
            expect('invalid_argument','ExampleAI',nil,bad)
        end
        expect('invalid_argument','ExampleAI',{},2)
    elseif mode=='blocked' then
        assert(expect('permission_denied','ExampleAI').permission=='world.query')
    elseif mode=='unavailable' or mode=='legacy' or mode=='short_host' then
        expect('host_adapter_unavailable','ExampleAI')
    elseif mode=='overflow' or mode=='bad_generation' or mode=='bad_class' or mode=='bad_name' then
        expect('invalid_host_result','ExampleAI')
    end
    dluma.log('info','fixture-ok')
end)
return mod
