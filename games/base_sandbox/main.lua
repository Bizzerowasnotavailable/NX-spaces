-- NX-spaces base sandbox game logic.
-- This script runs on the simulation thread in a small Lua sandbox.
-- Collect all 12 gold coins, then step on the goal zone on top of the tower.

local coins = {
    "coin_01", "coin_02", "coin_03", "coin_04", "coin_05", "coin_06",
    "coin_07", "coin_08", "coin_09", "coin_10", "coin_11", "coin_12",
}

local total = #coins
local score = 0
local lampOn = true
local beaconShowing = false

local function resetCoins()
    for _, name in ipairs(coins) do
        world.set_visible(name, true)
    end
    score = 0
    world.set_visible("beacon", false)
    beaconShowing = false
end

function on_start()
    lampOn = true
    resetCoins()
    world.set_color("lamp_switch", 1.0, 0.82, 0.30)
    game.log("base_sandbox: collect 12 gold cubes, then step on the tower goal pad")
    game.log("base_sandbox: press A near the lamp to toggle it, X to respawn")
end

function on_update(dt)
    for _, name in ipairs(coins) do
        if world.is_visible(name) and world.distance(name) < 1.35 then
            world.set_visible(name, false)
            score = score + 1
            game.log(string.format("collected %s (%d/%d)", name, score, total))
            if score == total and not beaconShowing then
                world.set_color("beacon", 0.35, 1.0, 0.55)
                world.set_visible("beacon", true)
                beaconShowing = true
                game.log("all coins collected! Climb the tower and enter the goal zone")
            end
        end
    end
end

function on_interact(name)
    if name == "lamp_switch" then
        lampOn = not lampOn
        if lampOn then
            world.set_color("lamp_switch", 1.0, 0.82, 0.30)
            game.log("lamp is on")
        else
            world.set_color("lamp_switch", 0.22, 0.34, 0.56)
            game.log("lamp is off")
        end
    end
end

function on_enter_zone(name)
    if name == "goal" then
        if score >= total then
            game.log("goal reached with every coin! Starting a new coin run")
            resetCoins()
        else
            game.log(string.format("goal pad: %d coins still missing", total - score))
        end
    end
end
