return function(natives)
	local provided = {}
	local Mods = {}

	function Mods.provide(api)
		if type(api) ~= "table" then
			error("Courage.Mods: provide expects a table", 2)
		end
		local owner = natives.activeModId()
		if owner == "" then
			error("Courage.Mods: provide must be called while the mod loads or from its own callbacks", 2)
		end
		provided[owner] = api
		return api
	end

	function Mods.isLoaded(id)
		return type(id) == "string" and (provided[id] ~= nil or natives.isLoaded(id))
	end

	function Mods.find(id)
		if not Mods.isLoaded(id) then
			return nil
		end
		return provided[id]
	end

	function Mods.use(id)
		if type(id) ~= "string" then
			error("Courage.Mods: use expects a mod id", 2)
		end
		local owner = natives.activeModId()
		if owner ~= "" and not natives.dependsOn(owner, id) then
			error(("Courage.Mods: %s must list %s in its dependencies to use it"):format(owner, id), 2)
		end
		local api = Mods.find(id)
		if api == nil then
			error(("Courage.Mods: %s is not loaded or provides no API"):format(id), 2)
		end
		return api
	end

	return table.freeze(Mods)
end
