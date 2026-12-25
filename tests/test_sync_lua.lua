local script_path = assert(arg[1])
local state_path = assert(os.getenv("STATE_FILE"))
local link_path = assert(os.getenv("SYNC_STATE_LINK"))
local target_path = assert(os.getenv("SYNC_STATE_TARGET"))
local comment = assert(os.getenv("COMMENT"))

package.preload["nixio"] = function()
  return {
    lstat = function(path)
      if path == link_path then
        return { type = "link" }
      end
      return { type = "reg" }
    end,
    open = function(path, mode, perm)
      return io.open(path, "w")
    end,
    mkdir = function(path, perm)
      local ok, reason, code = os.execute("mkdir -m 700 '" .. path .. "'")
      if type(ok) == "number" then
        return ok == 0
      end
      return ok == true and (code == nil or code == 0)
    end,
    getpid = function()
      return 12345
    end,
  }
end

local mod = assert(dofile(script_path))

assert(mod.config.PSK == nil, "PSK must not fall back to a default")
assert(mod.config.IP_FETCH_CMD == nil, "must not fetch public IP from external service")

assert(mod.validate_comment(comment))
assert(not mod.validate_comment('bad"quote'))
assert(not mod.validate_comment('line1\nline2'))
assert(not mod.validate_comment('line1\rline2'))

local cmd = mod.build_update_command("203.0.113.9")
assert(cmd:find('comment "' .. comment .. '"', 1, true), cmd)
local observed = mod.build_update_command("@client_ip@")
assert(observed:find("address @client_ip@", 1, true), observed)

local st = mod.read_last_state(state_path)
assert(st.last_ip == "203.0.113.5", tostring(st.last_ip))
assert(st.last_update_timestamp == 100, tostring(st.last_update_timestamp))

local missing = mod.read_last_state(state_path .. ".missing")
assert(missing.last_ip == nil and missing.last_update_timestamp == 0)

local bad_state = state_path .. ".bad"
local f = assert(io.open(bad_state, "w"))
f:write("198.51.100.1\nnotanumber\n")
f:close()
local bs = mod.read_last_state(bad_state)
assert(bs.last_ip == "198.51.100.1")
assert(bs.last_update_timestamp == 0)

assert(mod.write_new_state("198.51.100.2", 1234, state_path) == true)
local wst = mod.read_last_state(state_path)
assert(wst.last_ip == "198.51.100.2" and wst.last_update_timestamp == 1234)

assert(mod.write_new_state("198.51.100.3", 9999, link_path) == false)
local tf = assert(io.open(target_path, "r"))
local content = tf:read("*a")
tf:close()
assert(content == "original\n", content)

print("ok")
