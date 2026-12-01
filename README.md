# Turing Point

A first-person, multiplayer action RPG set in the infrastructure left behind after the collapse of 2050. The playable build starts at Transit Exchange. Open the director with **Tab** or the controller **Menu** button, inspect your Guardian and equipped weapons in **Armory**, then select **Developer > Destination Picker > Last Dispatch** to launch the story. Approach the marked street relay and interact to start the mission.

## Run the game

For a staged Windows build, open `Saved/StagedBuilds/Windows/turingpoint.exe`. Keep the executable alongside its `Engine` and `turingpoint` folders.

Use Unreal Engine 5.8, the Visual Studio components in `.vsconfig`, and Git LFS for the binary assets. Run `git lfs pull` after cloning. From the project directory in PowerShell, build the editor target and launch the game.

```powershell
$engine = 'C:\Program Files\Epic Games\UE_5.8\Engine'
$project = (Resolve-Path turingpoint.uproject).Path
& "$engine\Build\BatchFiles\Build.bat" turingpointEditor Win64 Development "-Project=$project"
& "$engine\Binaries\Win64\UnrealEditor.exe" $project -game
```

| Action | Keyboard and mouse | Controller |
| --- | --- | --- |
| Move / look | WASD / mouse | Left / right stick |
| Sprint / crouch or slide | Shift / Ctrl | Left stick click / B |
| Jump, airborne jump or mantle | Space | A |
| Fire / aim | Left / right mouse | Right / left trigger |
| Reload / change weapon | R / 1–3 or wheel | X / Y |
| Melee / grenade | V / G | Right stick click / left bumper |
| Class ability / ultimate | Q / X | Right bumper / D-pad up |
| Interact / director | E / Tab | D-pad right / Menu |

Every class starts with melee and grenade. Class abilities unlock at 100 active-class XP and ultimates at 250. The director provides character selection, inventory, storage, loadouts, contracts, crafting, fireteams, destinations and display settings. Visit the archivist at Transit Exchange to make narrative choices. Salvage caches and relay interactions advance contracts across destinations.

For survival, open **Developer > Destination Picker**, select **Boreal Outpost** and launch. Up to three Guardians can hold the 200 m × 200 m Arctic station. Six buildings have two ground entrances and an exterior ramp to the roof. Cross the service lane on the bridge between signals and the power house, or move at ground level through freight gantries, cargo stacks and plowed snowbanks. Every fourth enemy is an XR-04 drone. Small drones close quickly and fire rapid, light shots. Medium drones have balanced speed, firepower and armor. Large drones move and fire slowly, hit harder and can absorb more hits to the hull and rotors. Destroy one rotor to limit its flight and a second to bring it down. Clear the Revenants and drones to start a six-second regroup. Waves continue until you leave.

## Weather

Open the director with **Tab** or **Menu**, then select **Developer → Weather** to change the sky during a solo or listen-host session. Everyone in the instance sees the host's selection. Each destination starts with its own forecast.

| Preset | Default destinations | Effects |
| --- | --- | --- |
| Sunny | Transit Exchange, Continuity Vault raid | Blue sky, warm sun and thin high clouds |
| Cloudy | Last Dispatch, Cold Archive | Rolling cloud banks and cool, diffuse daylight |
| Windy | Cut the Feed, Switchyard Control | Fast cloud bands, windblown dust streaks and gusting wind |
| Rain | Floodplain Survey | Slanted rain, low clouds, mist and a steady patter |
| Storm | Grid Restart | Driving rain and distant lightning that lights the scene, followed by thunder |
| Snow | Boreal Outpost | Drifting flakes, pale overcast sky, ice haze and a light wind |

Append `?Weather=Storm` to an expedition map URL to override its initial forecast. The host console also accepts `SetWeather Snow` and the other preset names.

The sky, particle material and audio assets are in `Content/Operations/Weather`. To regenerate them, run the editor's PythonScript commandlet with `Tools/Art/build_weather.py` and the PythonScriptPlugin and EditorScriptingUtilities plugins enabled.

## Network play

Use the director to host a listen hub or find an advertised LAN destination with an open seat. Invite nearby players through the fireteam menu. The leader selects the destination and difficulty. When the whole instance travels together, the group reforms after reconnecting. A dedicated hub can send one fireteam to another running instance while other players stay in the hub.

Run a dedicated instance and a remote client from separate PowerShell windows with the same `$engine` and `$project` values as above.

```powershell
& "$engine\Binaries\Win64\UnrealEditor.exe" $project '/Game/Operations/Transit?Activity=Hub' -server -log -port=7777
& "$engine\Binaries\Win64\UnrealEditor.exe" $project 127.0.0.1:7777 -game -windowed
```

Activity IDs are `Hub`, `Story`, `Patrol`, `PublicEvent`, `Strike`, `Dungeon`, `Raid`, `TeamPvP` and `Survival`. A survival server loads `/Game/Operations/ArcticOutpost` directly. Difficulty ranges from 1 to 4. To route a fireteam to a separate strike server, launch that server on port 7778 with the map option `?Activity=Strike?Difficulty=2`, and add its reachable address to the hub's Game.ini.

```ini
[/Script/turingpoint.TPExpeditionMode]
+InstanceRoutes=(Activity="Strike",Difficulty=2,Address="127.0.0.1:7778")
```

The included online subsystem uses LAN discovery. The default server profile backend writes to `Saved/TPProfiles`. Clients retain a local sign-in key per host and seat in GameUserSettings.ini. Use distinct `-TPUserIndex=1`, `-TPUserIndex=2`, etc. for multiple clients using one OS account. For local routed instances, use the same hostname for each port and a shared profile directory. Set `LocalProfileDirectory` in `[/Script/turingpoint.TPProgressionComponent]` to change the directory. `ITPProfileStore` is the adapter for another backend. To package a standalone server executable, build the `turingpointServer` target using an Unreal distribution with server-target support.

## Boreal Outpost field kit

Open `Art/Source/Boreal/BorealFieldKit.blend` in Blender 5.3 to edit or append the six props. Each object is marked for the Asset Browser and has a ground-level pivot. In Unreal, drag the static meshes from `/Game/Operations/Boreal/FieldKit` into a level at unit scale. The insulated cases stack at 142 cm intervals.

To export edits from the saved Blender library and update its Unreal assets, run the following from the project root. To regenerate the Blender library from the modeling scripts, append `-- --rebuild` to the Blender command.

```powershell
blender --background --python-exit-code 1 --python Art/Source/Boreal/library.py
& "$engine\Binaries\Win64\UnrealEditor-Cmd.exe" $project /Engine/Maps/Entry -run=PythonScript "-script=$((Resolve-Path Tools/Art/import_boreal.py).Path)" '-EnablePlugins=PythonScriptPlugin,EditorScriptingUtilities' -unattended -NullRHI
```

The saved survival level references these meshes directly. Its placement recipe and navigation bake instructions are in `Tools/Art/build_arctic_outpost.py`.

## Visual and weapon benchmarks

To visit **DC-07 Desert Data Center**, open the Continuity Vault benchmark at `/Game/Benchmarks/ContinuityVault/ContinuityVault` in the editor and press Play. Walk with WASD and look with the mouse. From the service yard, follow the drainage wash to the sand ramp through the broken wall. The first rack aisle is accessible on foot. You can also launch the staged map directly.

```powershell
& '.\Saved\StagedBuilds\Windows\turingpoint.exe' '/Game/Benchmarks/ContinuityVault/ContinuityVault'
```

[DC-07 service yard](Art/Source/ContinuityVault/ContinuityVault-InGame.png) · [Inside the server aisle](Art/Source/ContinuityVault/ContinuityVault-ServerAisle.png)

The **Arc Lance** occupies the third weapon slot. Equip it in Transit Exchange to inspect the animated field discharge, handling and recharge audio. The Pulse Carbine and Scattercaster use placeholder assets. Detailed playable environments and further production weapons each require explicit approval of the corresponding benchmark. [Arc Lance in first person](Art/Source/ArcLance/ArcLance-InGame.png) · [Arc Lance side view](Art/Source/ArcLance/ArcLance.jpg)

Source scenes, review renders, 1K PBR textures and original audio live in `Art/Source`. Unreal assets live in `Content/Benchmarks`. To rebuild the libraries, run `Art/Source/surfaces_and_sound.py` with Python, NumPy and Pillow, run Blender in background mode with `--python Art/Source/benchmarks.py`, then run the editor's PythonScript commandlet with `Tools/Art/import_benchmarks.py`. Enable PythonScriptPlugin and EditorScriptingUtilities and set `Interchange.FeatureFlags.Import.FBX=0` for the legacy FBX import options used by the script.

To rebuild DC-07 on its own, build the editor target first, then run these commands from the project directory with Blender 5.3 on your path. The surface bake writes to `Saved/ArtExchange/DC07`. The Blender scene includes the packed textures.

```powershell
python Art/Source/ContinuityVault/surfaces.py
blender --background --python-exit-code 1 --python Art/Source/ContinuityVault/desert_exchange.py -- --render-review
& "$engine\Binaries\Win64\UnrealEditor-Cmd.exe" $project /Engine/Maps/Entry -run=PythonScript "-script=$((Resolve-Path Tools/Art/import_dc07.py).Path)" '-EnablePlugins=PythonScriptPlugin,EditorScriptingUtilities' '-ini:Engine:[ConsoleVariables]:Interchange.FeatureFlags.Import.FBX=0' -unattended -NullRHI
```

## Verification

Run the `TuringPoint` group in Unreal's Session Frontend automation panel, or run the suites unattended.

```powershell
& "$engine\Binaries\Win64\UnrealEditor-Cmd.exe" $project /Engine/Maps/Entry -unattended -NullRHI -NoSound '-ExecCmds=Automation RunTests TuringPoint' '-TestExit=Automation Test Queue Empty'
```

To exercise the director in a rendered viewport, launch the default map with `-game -unattended "-ExecCmds=Automation RunTests TuringPoint.Expedition.FieldDirector" "-TestExit=Automation Test Queue Empty"`. Add `-TPFieldScreenshots` to save the HUD and director under `Saved/Screenshots`. From a solo client, `-TPDiscoveryPort=<game port>` also tests discovery of a dedicated test hub and reconnects after launching Last Dispatch. Give the client and server the same test beacon port with `-ini:Engine:[LANSession]:LanAnnouncePort=18794`.

To check player control, run `TuringPoint.Expedition.TravelControl` in a standalone Transit game and `TuringPoint.Benchmarks.VaultControl` in a standalone Continuity Vault game. Both tests send movement input through the game viewport. The Vault test also walks the character through the breach and into the rack aisle. Add `-TPVaultScreenshot` to capture both views.

To verify benchmark scale, LODs, materials, review lighting and separation from the playable map, run the asset check.

```powershell
& "$engine\Binaries\Win64\UnrealEditor-Cmd.exe" $project -run=PythonScript "-script=$((Resolve-Path Tools/Art/verify_benchmarks.py).Path)" '-EnablePlugins=PythonScriptPlugin,EditorScriptingUtilities' -unattended -NullRHI
```
