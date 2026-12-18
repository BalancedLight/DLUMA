-- Interactive inventory owned by this example process.
dluma = {hud={}, _source_fingerprint=function() return 1 end}
local api = assert(loadfile("src/dlw_lua54_stdlib.lua"))()
local inventory = assert(api.std.new_owned_secondary_inventory("example-session"))
local owner = assert(inventory.new_owner())
local slot = assert(owner.controller(4))
local checkpoint

local function show()
  local state = assert(inventory.snapshot())
  print("revision " .. state.revision)
  for index = 1, 4 do
    local item = state.slots[index]
    if item then
      print(("slot %d %s %s %d %s"):format(index, item.id, item.instance_id, item.quantity, item.payload or ""))
    else
      print("slot " .. index .. " empty")
    end
  end
  local ids = {}
  for instance in pairs(state.backpack) do ids[#ids + 1] = instance end
  table.sort(ids)
  for _, instance in ipairs(ids) do
    local item = state.backpack[instance]
    print(("backpack %s %s %d %s"):format(item.id, instance, item.quantity, item.payload or ""))
  end
end

local function command(line)
  local words = {}
  for word in line:gmatch("%S+") do words[#words + 1] = word end
  local op, a, b, c = words[1], words[2], words[3], words[4]
  if not op or op:sub(1, 1) == "#" then return true end
  if op == "quit" then return false end
  if op == "inspect" then show(); return true end
  local value, problem, changed
  if op == "give" then value, problem = inventory.give(a, tonumber(b), c)
  elseif op == "equip" then value, problem = inventory.equip(tonumber(a), b)
  elseif op == "move" then value, problem = inventory.move(tonumber(a), tonumber(b))
  elseif op == "drop" or op == "unequip" then
    value, problem = inventory[op](tonumber(a))
    if value then
      print(("%s ok %s %s %d"):format(op, value.id, value.instance_id, value.quantity))
      return true
    end
  elseif op == "use" then
    value, problem = inventory.use(tonumber(a))
    if value then
      print(("used %s %s %d %s"):format(value.id, value.instance_id, value.remaining, tostring(value.consumed)))
      return true
    end
  elseif op == "claim" then value, problem = slot.claim(a, {use_policy=b or "stock"})
  elseif op == "upgrade" then value, problem = slot.replace(a)
  elseif op == "release" then value, problem = slot.release()
  elseif op == "checkpoint" then
    value, problem = inventory.checkpoint(a)
    if value then
      local slot_token, slot_problem = slot.capture_checkpoint(a)
      if not slot_token then
        checkpoint = nil
        value, problem = nil, slot_problem
      else
        checkpoint = {id=a, inventory=value, slot=slot_token}
        print("checkpoint " .. a)
        return true
      end
    end
  elseif op == "continue" then
    local saved = checkpoint
    if not saved or saved.id ~= a then
      print("error unknown_checkpoint")
      return true
    end
    value, problem, changed = inventory.continue_from(saved and saved.inventory, tonumber(b))
    if value then
      local restored, restore_problem = slot.restore_checkpoint(saved.slot, tonumber(b))
      if not restored then value, problem = nil, restore_problem
      else print("continued " .. tostring(changed)); return true end
    end
  else
    print("error unknown_command")
    return true
  end
  if value then print(op .. " ok " .. tostring(value))
  else print("error " .. tostring(problem and problem.code or "unknown")) end
  return true
end

for line in io.lines() do
  if not command(line) then break end
end
assert(owner.close())
