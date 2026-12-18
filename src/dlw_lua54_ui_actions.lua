-- One router per Lua state. The producer owns control identity and focus.
local context = ...
local call, id = context.skill_call, context.id
local read_status, subscribe = context.ui_action_status, context.ui_action_subscribe
local bindings = {}
local xui = {}

local function failure(code, message, screen)
  return context.error_of(code, message, 'xui.actions', nil, screen, code == 'not_ready')
end

local function valid_control(control)
  if id(control, false) then return true end
  if type(control) ~= 'string' or #control > 383 or control:sub(1, 1) ~= '/'
      or control:sub(-1) == '/' or control:find('//', 1, true) then return false end
  for segment in control:gmatch('[^/]+') do
    if not id(segment, false) then return false end
  end
  return true
end

local function positive_integer(value)
  return context.bounded_integer(value, 1, 9007199254740991)
end

local function subscription_error(reason)
  if reason == 'unsupported' then return 'unsupported_capability' end
  if reason == 'not_ready' then return 'not_ready' end
  return 'ui_action_host_error'
end

function xui.action_status(screen)
  if not (id(screen, false) or id(screen, true)) then
    return failure('invalid_argument', 'expected an exact screen identifier')
  end
  if not read_status then return {available=false, reason='unsupported'} end
  local ok, generation, reason = call(read_status, screen)
  if ok and positive_integer(generation) then
    return {available=true, generation=generation}
  end
  if ok and generation == nil and (reason == 'unsupported' or reason == 'not_ready') then
    return {available=false, reason=reason}
  end
  return failure('ui_action_host_error', 'could not read the screen owner generation', screen)
end

function xui.bind_action(screen, control, action, callback)
  if not valid_control(control) or not id(action, true) or type(callback) ~= 'function' then
    return failure('invalid_argument', 'expected an exact control, a namespaced action and a callback')
  end
  local status, issue = xui.action_status(screen)
  if not status then return nil, issue end
  if not status.available then
    return failure(subscription_error(status.reason), 'screen activation events are unavailable', screen)
  end

  local key = screen .. '#' .. control
  local previous = bindings[key]
  if previous and previous.closed then
    -- Setup can fail after the host has installed a listener. Retry a
    -- pending removal even if the caller never received a binding handle.
    local removed, problem = previous.close()
    if not removed then return nil, problem end
  end
  if bindings[key] then
    return failure('ui_action_already_bound', 'this control already has a binding', screen)
  end
  local generation, last_serial = status.generation, 0
  local mod = context.current_mod()
  local entry = {closed=false}
  local closing, ready = false, false
  local unsubscribe, unload_token
  local function close()
    entry.closed = true
    callback = nil
    if closing then return true end
    closing = true
    if unsubscribe then
      local remove = unsubscribe
      unsubscribe = nil
      local ok, result, problem = call(remove)
      if not ok or result == false or problem ~= nil then
        unsubscribe = remove
        closing = false
        return failure('ui_action_host_error', 'could not unsubscribe the control', screen)
      end
    end
    if unload_token then
      local token = unload_token
      unload_token = nil
      local ok, removed = call(mod.off, mod, token)
      if not ok or not removed then
        unload_token = token
        closing = false
        return failure('ui_action_host_error', 'could not remove the unload listener', screen)
      end
    end
    closing = false
    if bindings[key] == entry then bindings[key] = nil end
    return true
  end

  local function activated(source_screen, source_control, owner, serial)
    if entry.closed or not ready or source_screen ~= screen or source_control ~= control
        or owner ~= generation or not positive_integer(serial) or serial <= last_serial then
      return false
    end
    local current, problem = xui.action_status(screen)
    if not current then return nil, problem end
    if not current.available or entry.closed or serial <= last_serial then return false end
    if current.generation ~= generation then
      close()
      return false
    end
    -- Consume before user code can re-enter, throw or retire the binding.
    last_serial = serial
    local ok = call(callback, action, {
      screen=screen, control=control, generation=generation, serial=serial,
    })
    if not ok then return failure('ui_action_callback_failed', 'UI action callback failed', screen) end
    return true
  end

  entry.close = close
  bindings[key] = entry
  local ok, remove, reason = call(subscribe, screen, control, generation, activated, close)
  if not ok or type(remove) ~= 'function' then
    close()
    return failure(subscription_error(ok and reason), 'could not subscribe the authored control', screen)
  end
  unsubscribe = remove
  if not entry.closed and mod then
    local registered
    registered, unload_token, issue = call(mod.on_map_unload, mod, close)
    if not registered or not unload_token then
      unload_token = nil
      close()
      if registered and issue then return nil, issue end
      return failure('ui_action_host_error', 'could not subscribe to map unload', screen)
    end
  end
  if entry.closed then
    close()
    return failure('not_ready', 'screen retired during subscription', screen)
  end
  ready = true
  return {close=close}
end

return xui
