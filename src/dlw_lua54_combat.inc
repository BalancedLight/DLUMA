/* The combat service owns all gameplay authority. This facade copies Lua
 * values and opaque handles and never converts them into native pointers. */
static int combat_gate(lua_State *L, DlumaHelperScript *s, const char *capability)
{
    if (!s || !dluma_helper_check_gate(L,s,0,DLUMA_LUA54_PERMISSION_COMBAT_WRITE,
                                      capability,"combat.write")) return 0;
    if (s->scope == DLUMA_LUA54_SCOPE_GLOBAL) {
        dluma_helper_push_error(L,"scope_denied","combat requires a project or map owner",
                                capability,"combat.write",NULL,0);
        return 0;
    }
    if (!s->map_generation || s->map_scope_closed || !s->map[0]) {
        dluma_helper_push_error(L,"not_ready","combat requires an active map",
                                capability,"combat.write",NULL,1);
        return 0;
    }
    return 1;
}
static float combat_number(lua_State *L, int table, const char *name, int optional)
{
    lua_Number n;
    lua_getfield(L,table,name);
    if (optional && lua_isnil(L,-1)) { lua_pop(L,1); return 0; }
    n=luaL_checknumber(L,-1);
    lua_pop(L,1);
    if (!isfinite(n) || n > 3.402823466e38 || n < -3.402823466e38)
        luaL_error(L,"%s must be a finite float",name);
    return (float)n;
}
static uint64_t combat_impact_id(lua_State *L,int table)
{
    lua_Integer n;
    lua_getfield(L,table,"impact_id");
    if (lua_isnil(L,-1)) { lua_pop(L,1); return 0; }
    n=luaL_checkinteger(L,-1);
    lua_pop(L,1);
    if (n < 0) luaL_error(L,"impact_id must be non-negative");
    return (uint64_t)n;
}
static DlumaVec3 combat_vec(lua_State *L,int table,const char *name)
{
    DlumaVec3 value;
    lua_getfield(L,table,name);
    luaL_checktype(L,-1,LUA_TTABLE);
    int index=lua_absindex(L,-1);
    value.x=combat_number(L,index,"x",0);
    value.y=combat_number(L,index,"y",0);
    value.z=combat_number(L,index,"z",0);
    lua_pop(L,1);
    return value;
}
static int combat_result(lua_State *L,DlumaDamageResult *r)
{
    lua_newtable(L);
    lua_pushinteger(L,r->affected); lua_setfield(L,-2,"affected");
    lua_pushinteger(L,r->blocked); lua_setfield(L,-2,"blocked");
    lua_pushinteger(L,r->failed); lua_setfield(L,-2,"failed");
    lua_pushinteger(L,r->uncertain); lua_setfield(L,-2,"uncertain");
    dluma_helper_make_readonly(L);
    return 1;
}
static int combat_deal_damage(lua_State *L)
{
    DlumaHelperScript *s=dluma_helper_from_upvalue(L,1);
    DlumaDealDamageRequest req={0};
    DlumaDamageResult result={0};
    DlumaLua54Error err={0};
    DlumaHelperObject *target;
    if (!combat_gate(L,s,"combat.deal_damage")) return 2;
    luaL_checktype(L,1,LUA_TTABLE);
    lua_getfield(L,1,"target");
    target=dluma_helper_check_object(L,-1);
    if (target->script != s || target->map_lifetime != s->game_timer_lifetime ||
        target->object.owner_id != s->owner_id || target->object.map_generation != s->map_generation ||
        !target->object.handle_id) {
        lua_pop(L,1);
        return dluma_helper_push_error(L,"stale_object_handle","target is not owned by this active map",
                                        "combat.deal_damage","combat.write",NULL,0);
    }
    req.target.owner_id=target->object.owner_id;
    req.target.handle_id=target->object.handle_id;
    req.target.generation=target->object.map_generation;
    req.target.kind=1U;
    lua_pop(L,1);
    req.struct_size=sizeof(req); req.struct_version=1;
    req.direction=combat_vec(L,1,"direction");
    req.health_damage=combat_number(L,1,"health_damage",0);
    req.physics_damage=combat_number(L,1,"physics_damage",0);
    req.impact_id=combat_impact_id(L,1);
    result.struct_size=sizeof(result); result.struct_version=1;
    err.struct_size=sizeof(err);
    if (!dluma_helper_host_api_invoke(s,16001U,&req,sizeof(req),&result,sizeof(result),&err))
        return dluma_helper_push_host_error(L,&err,"unsupported_capability","combat service is unavailable",
                                            "combat.deal_damage","combat.write",NULL);
    if (result.struct_size<sizeof(result) || result.struct_version!=1U)
        return dluma_helper_push_error(L,"invalid_host_snapshot","invalid combat result",
                                        "combat.deal_damage","combat.write",NULL,0);
    return combat_result(L,&result);
}
static int combat_radial_damage(lua_State *L)
{
    DlumaHelperScript *s=dluma_helper_from_upvalue(L,1);
    DlumaRadialDamageRequest req={0};
    DlumaDamageResult result={0};
    DlumaLua54Error err={0};
    if (!combat_gate(L,s,"combat.radial_damage")) return 2;
    luaL_checktype(L,1,LUA_TTABLE);
    req.struct_size=sizeof(req); req.struct_version=1;
    req.origin=combat_vec(L,1,"origin");
    req.radius=combat_number(L,1,"radius",0);
    req.health_damage=combat_number(L,1,"health_damage",0);
    req.physics_damage=combat_number(L,1,"physics_damage",0);
    req.edge_health_damage=combat_number(L,1,"edge_health_damage",0);
    req.edge_physics_damage=combat_number(L,1,"edge_physics_damage",0);
    req.knockdown_radius=combat_number(L,1,"knockdown_radius",0);
    req.impact_id=combat_impact_id(L,1);
    result.struct_size=sizeof(result); result.struct_version=1;
    err.struct_size=sizeof(err);
    if (!dluma_helper_host_api_invoke(s,16002U,&req,sizeof(req),&result,sizeof(result),&err))
        return dluma_helper_push_host_error(L,&err,"unsupported_capability","combat service is unavailable",
                                            "combat.radial_damage","combat.write",NULL);
    if (result.struct_size<sizeof(result) || result.struct_version!=1U)
        return dluma_helper_push_error(L,"invalid_host_snapshot","invalid combat result",
                                        "combat.radial_damage","combat.write",NULL,0);
    return combat_result(L,&result);
}
static int combat_cancel(DlumaHelperScript *s,DlumaHelperCallback *callback)
{
    DlumaTokenRequest request={0};
    DlumaBoolResult result={0};
    DlumaLua54Error err={0};
    if (!callback->combat_token) return 1;
    request.struct_size=sizeof(request); request.struct_version=1; request.token=callback->combat_token;
    result.struct_size=sizeof(result); result.struct_version=1;
    err.struct_size=sizeof(err);
    if (!dluma_helper_host_api_invoke(s,1006U,&request,sizeof(request),&result,sizeof(result),&err))
        return 0;
    callback->combat_token=0;
    return 1;
}
static int combat_subscribe(lua_State *L)
{
    DlumaHelperScript *s=dluma_helper_from_upvalue(L,1);
    DlumaEventSubscribeRequest req={0};
    DlumaTokenResult result={0};
    DlumaLua54Error err={0};
    size_t length=0;
    const char *name;
    unsigned i;
    if (!combat_gate(L,s,"combat.projectile_impact")) return 2;
    name=luaL_checklstring(L,1,&length);
    luaL_checktype(L,2,LUA_TFUNCTION);
    if (!length || length>96 || memchr(name,0,length) || !dluma_helper_valid_utf8(name,length))
        return luaL_error(L,"projectile name must be 1..96 UTF-8 bytes without NUL");
    if (s->callback_count >= s->max_callbacks || s->callback_count >= DLUMA_HELPER_MAX_CALLBACKS)
        return dluma_helper_push_error(L,"callback_limit","callback limit reached",
                                        "combat.projectile_impact","combat.write",NULL,0);
    for (i=0;i<DLUMA_HELPER_MAX_CALLBACKS && s->callbacks[i].active;++i) {}
    if (i==DLUMA_HELPER_MAX_CALLBACKS)
        return dluma_helper_push_error(L,"callback_limit","callback limit reached",
                                        "combat.projectile_impact","combat.write",NULL,0);
    uint32_t id=dluma_helper_allocate_callback_token();
    req.struct_size=sizeof(req); req.struct_version=1;
    req.name.data=name; req.name.size=length; req.callback_id=id;
    result.struct_size=sizeof(result); result.struct_version=1;
    err.struct_size=sizeof(err);
    if (!dluma_helper_host_api_invoke(s,16003U,&req,sizeof(req),&result,sizeof(result),&err))
        return dluma_helper_push_host_error(L,&err,"unsupported_capability","impact events are unavailable",
                                            "combat.projectile_impact","combat.write",name);
    if (result.struct_size<sizeof(result) || result.struct_version!=1U || !result.token)
        return dluma_helper_push_error(L,"invalid_host_snapshot","invalid impact subscription",
                                        "combat.projectile_impact","combat.write",name,0);
    DlumaHelperCallback *entry=&s->callbacks[i];
    memset(entry,0,sizeof(*entry));
    entry->token=id; entry->kind=DLUMA_LUA54_EVENT_PROJECTILE_IMPACT;
    entry->combat_token=result.token; entry->combat_generation=s->map_generation;
    dluma_helper_copy(entry->key,sizeof(entry->key),name);
    lua_pushvalue(L,2);
    entry->ref=luaL_ref(L,LUA_REGISTRYINDEX);
    entry->active=1;
    ++s->callback_count;
    lua_pushinteger(L,id);
    return 1;
}
static void combat_retire(DlumaHelperScript *s)
{
    for (unsigned i=0;i<DLUMA_HELPER_MAX_CALLBACKS;++i) {
        DlumaHelperCallback *c=&s->callbacks[i];
        if (!c->active || c->kind!=DLUMA_LUA54_EVENT_PROJECTILE_IMPACT) continue;
        /* The owner is revoking the map. Even if host cancellation fails, the
         * old callback must not be eligible under the next generation. */
        (void)combat_cancel(s,c);
        luaL_unref(s->state,LUA_REGISTRYINDEX,c->ref);
        memset(c,0,sizeof(*c));
        if (s->callback_count) --s->callback_count;
    }
}
static void combat_push_vec(lua_State *L,const DlumaVec3 *p)
{
    lua_newtable(L);
    lua_pushnumber(L,p->x); lua_setfield(L,-2,"x");
    lua_pushnumber(L,p->y); lua_setfield(L,-2,"y");
    lua_pushnumber(L,p->z); lua_setfield(L,-2,"z");
    dluma_helper_make_readonly(L);
}
static int combat_dispatch(DlumaHelperScript *s,const DlumaLua54ProjectileImpactEvent *event)
{
    const DlumaProjectileImpact *p=event->impact;
    if (!p || p->struct_size<sizeof(*p) || p->struct_version!=1U ||
        !p->impact_id || p->impact_id>INT64_MAX || p->map_generation!=s->map_generation ||
        !event->callback_id || !event->token || event->base.map_generation!=s->map_generation ||
        !p->projectile.data || !p->projectile.size || p->projectile.size>96 ||
        memchr(p->projectile.data,0,(size_t)p->projectile.size) ||
        !dluma_helper_valid_utf8(p->projectile.data,(size_t)p->projectile.size) ||
        !isfinite(p->position.x) || !isfinite(p->position.y) || !isfinite(p->position.z) ||
        !isfinite(p->direction.x) || !isfinite(p->direction.y) || !isfinite(p->direction.z)) return 0;
    for (unsigned i=0;i<DLUMA_HELPER_MAX_CALLBACKS;++i) {
        DlumaHelperCallback *c=&s->callbacks[i];
        if (!c->active || c->kind!=DLUMA_LUA54_EVENT_PROJECTILE_IMPACT ||
            c->token!=event->callback_id || c->combat_token!=event->token ||
            c->combat_generation!=s->map_generation || strlen(c->key)!=p->projectile.size ||
            memcmp(c->key,p->projectile.data,(size_t)p->projectile.size)) continue;
        if (p->target.handle_id && (p->target.owner_id!=s->owner_id ||
            p->target.generation!=s->map_generation || p->target.kind!=1U)) return 0;
        if (!dluma_helper_pump_budget_can_dispatch(s,"on_projectile_impact")) return 0;
        lua_State *L=s->state;
        lua_rawgeti(L,LUA_REGISTRYINDEX,c->ref);
        if (!lua_isfunction(L,-1)) { lua_pop(L,1); return 0; }
        dluma_helper_push_context(L,s,DLUMA_LUA54_UPDATE_PAUSE_UNKNOWN);
        lua_newtable(L);
        lua_pushinteger(L,(lua_Integer)p->impact_id); lua_setfield(L,-2,"impact_id");
        lua_pushinteger(L,p->map_generation); lua_setfield(L,-2,"map_generation");
        lua_pushlstring(L,p->projectile.data,(size_t)p->projectile.size); lua_setfield(L,-2,"projectile");
        combat_push_vec(L,&p->position); lua_setfield(L,-2,"position");
        combat_push_vec(L,&p->direction); lua_setfield(L,-2,"direction");
        if (p->target.handle_id) {
            DlumaHelperObject *target=lua_newuserdatauv(L,sizeof(*target),0);
            memset(target,0,sizeof(*target));
            target->script=s; target->map_lifetime=s->game_timer_lifetime;
            target->object.struct_size=sizeof(target->object);
            target->object.owner_id=p->target.owner_id; target->object.handle_id=p->target.handle_id;
            target->object.map_generation=p->target.generation;
            luaL_getmetatable(L,DLUMA_HELPER_OBJECT_METATABLE); lua_setmetatable(L,-2);
            lua_setfield(L,-2,"target");
        }
        dluma_helper_make_readonly(L);
        ++s->active_callbacks; dluma_helper_begin_budget(s);
        int result=dluma_helper_pcall(L,2,0);
        --s->active_callbacks;
        return dluma_helper_finish_protected(s,result,"on_projectile_impact");
    }
    return 0;
}
