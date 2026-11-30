# Turing Point game design

## Game vision and setting

The world should feel like a plausible extension of modern civilization rather than a distant, unfamiliar science-fiction universe.

Established direction:

- Human civilization collapsed in 2050.
- The environment combines recognizable modern infrastructure with advanced futuristic technology.
- Cities, highways, data centers, industrial facilities, military installations and residential areas remain in varying states of decay.
- Technology is advanced but weathered, damaged, abandoned or repurposed.
- The visual atmosphere emphasizes realism, environmental storytelling and technological dystopia.
- Unlike Destiny, the world should feel grounded in a recognizable version of Earth.

I'd avoid making everything uniformly destroyed. Having pristine automated facilities alongside deteriorating human settlements would create an interesting visual contrast.

## Architecture

- **Engine:** Unreal Engine 5, with C++ for core gameplay logic. Try to only use Blueprints as absolutely needed.
- **Architecture:** Modular, data-driven systems using native Unreal features, including Gameplay Ability System and Enhanced Input.
- **Multiplayer:** Server-authoritative networking with dedicated servers, instanced destinations and persistent player progression.

## Player controller

- **Movement:** Destiny-style first-person movement with walking, sprinting, crouching, sliding, double jumping and aerial control.
- **Camera:** Responsive first-person camera with aim-down-sights, configurable FOV, recoil and subtle movement effects.
- **Traversal:** Momentum-based movement, mantling and configurable class-specific jumping mechanics.
- **Class architecture:** Extensible, data-driven class system supporting unique movement mechanics, traversal capabilities, passive traits and active abilities without modifying the core player controller.

## Combat

- **Gunplay:** Responsive Destiny-style shooting with hitscan and projectile support, recoil, accuracy, critical hits, damage falloff and aim assistance.
- **Abilities:** Extensible ability system supporting melee attacks, grenades, class-specific abilities, ultimate abilities, cooldowns and status effects.
- **Damage system:** Unified, data-driven combat framework supporting health, shields, damage types, resistances, buffs, debuffs and interactions between weapons, abilities and enemies.

## Weapons

- **Weapon architecture:** Extensible, data-driven weapon system supporting multiple weapon archetypes, firing modes, ammunition types, reload mechanics and configurable attributes.
- **Equipment:** Support multiple weapon slots, weapon swapping, rarity tiers, randomized rolls, perks, attachments and upgrades.
- **Modularity:** Separate weapon behavior, statistics, models, animations, audio and visual effects, allowing new weapons to be introduced without modifying core combat logic.

## Enemies

- **Enemy architecture:** Extensible, data-driven system supporting distinct factions, enemy archetypes, combat roles, attributes, abilities and difficulty tiers.
- **Enemy AI:** Dynamic behaviors supporting perception, navigation, targeting, cover, flanking, coordinated attacks and adaptive combat.
- **Boss architecture:** Support configurable boss encounters with multiple combat phases, unique mechanics, weak points, reinforcement spawning and encounter-specific objectives.

## World design

- **World architecture:** Modular, instanced destinations supporting open exploration, social hubs, mission areas, public events and seamless traversal within each destination.
- **Environment:** Realistic, weathered futuristic environments featuring abandoned cities, industrial complexes, data centers, military facilities and reclaimed infrastructure from the 2050 collapse.
- **World systems:** Extensible systems for dynamic encounters, enemy spawning, environmental hazards, interactive objects, resource gathering, checkpoints and fast travel.

## Progression

- **Character progression:** Extensible system supporting experience, character levels, equipment power levels, class progression and unlockable abilities.
- **Loot and rewards:** Data-driven loot tables supporting randomized drops, rarity tiers, weapon and armor rolls, activity-specific rewards and configurable drop rates.
- **Inventory and economy:** Persistent inventory supporting equipment loadouts, storage, currencies, vendors, crafting, dismantling and equipment upgrades.

## Game modes

- **PvE activities:** Support story missions, open-world patrols, public events, cooperative strikes, dungeons and multi-stage raids.
- **PvP activities:** Extensible framework supporting competitive multiplayer, team-based objectives, configurable rulesets and matchmaking.
- **Activity architecture:** Modular, data-driven system supporting instancing, player limits, objectives, difficulty modifiers, checkpoints, completion conditions and activity-specific rewards without modifying core gameplay systems.

## Support for Multiplayer

- **Networking:** Server-authoritative dedicated servers supporting replicated movement, combat, abilities, inventory and world state.
- **Session management:** Extensible systems supporting matchmaking, parties, fireteams, shared social hubs, instanced destinations and cooperative activities.
- **Persistence:** Backend-independent architecture supporting player profiles, character progression, equipment, inventory and cross-session data persistence.

## Asset generation

- **Asset creation:** Generate original 3D models (use Blender as needed), PBR textures, materials, animations, audio and visual effects consistent with the realistic, worn-down futuristic setting.
- **Asset architecture:** Organize reusable assets into modular libraries for environments, props, weapons, characters, enemies and effects, separating source assets from Unreal-ready assets.
- **Optimization:** Ensure consistent scale, collision geometry, LODs, texture budgets, material reuse and Nanite compatibility where appropriate.

## Level production pipeline

- **Grayboxing:** Construct and maintain all playable levels exclusively using primitive geometry and placeholder assets, prioritizing gameplay flow, spatial layout, traversal and combat encounters.
- **Visual benchmark:** Develop a separate, production-quality sample environment dedicated to establishing and iterating on the game's visual identity, lighting, materials, textures and asset quality.
- **Mandatory approval gate:** All playable levels must remain grayboxed until I explicitly approve the visual benchmark. Do not begin detailed environment production, decorative asset placement or visual polishing of playable levels without my explicit authorization.

## Weapon production pipeline

- **Weapon prototypes:** Create a maximum of 10 functional placeholder weapons representing distinct weapon archetypes, using simple generated models or existing Unreal Engine assets. Prioritize gunplay and mechanical validation over visual fidelity.
- **Weapon benchmark:** Create one production-quality weapon to establish the visual design language, modeling quality, materials, textures, animations, audio and visual effects for future weapons.
- **Mandatory approval gate:** All other weapons must remain placeholders until I explicitly approve the benchmark weapon. Do not begin production-quality development of additional weapons without my explicit authorization.

## User interface and experience

- **HUD:** Modular interface supporting health, shields, ammunition, ability cooldowns, radar, crosshairs, objectives and combat feedback.
- **Menus:** Extensible interfaces for character management, inventory, equipment, class configuration, destination selection, matchmaking and settings.
- **UI architecture:** Reusable, data-driven UMG widgets with gameplay logic separated from presentation, supporting responsive layouts, accessibility and keyboard, mouse and controller navigation.

## Quest and narrative systems

- **Quest architecture:** Data-driven framework supporting main campaigns, side quests, repeatable assignments, branching objectives and prerequisite conditions.
- **Narrative systems:** Extensible support for NPC dialogue, cinematics, environmental storytelling, collectible lore and faction interactions.
- **Quest progression:** Persistent objective tracking, quest chains, completion conditions and configurable rewards, integrated with world events and multiplayer activities.

## Animation

- **Animation architecture:** Modular animation systems supporting locomotion, weapon handling, reloading, melee attacks, abilities, enemy behaviors and contextual interactions.

## Mission and encounter design

- **Encounter architecture:** Reusable, data-driven framework supporting enemy waves, boss encounters, objective sequences, puzzles and environmental interactions.
- **Mission scripting:** Configurable triggers, spawn conditions, encounter phases, checkpoints, failure conditions and completion criteria.
- **Difficulty scaling:** Support configurable enemy composition, player-count scaling, combat modifiers and reward scaling without requiring separate implementations for each difficulty level.
