# Handoff: walking on moving ships, and autopilot

## Salvage window and ship previews, 2026-12-16

Worldserver d6b626e37160, Dev EsteriaShips.lua 916499b1191d. The existing Dev executable
9289a89ef23b already supports RetailModelFit. No schema or client asset changes. Rollback
copies are bin/worldserver.pre-wreck-20261216 and G:/housing-build/wreck-20261216/rollback.

- The helm and salvage labels flank the Ship and Shipyard icons. Drag the spyglass to test both edges.
- Shipwright and Ship share one Model frame implementation. Eight legacy models resolve from
  CreatureModelData and four from staged Retail file IDs. The two Vrykul entries share the same
  model path. The isolated client loaded and fitted all 12 via the preview update handler. Check
  framing visually, drag to rotate, scroll to zoom and reopen both windows in game.
- Salvage reserves the nearest eligible wreck. The server chooses rewards once, accepts stable
  slot numbers for the current window and awards salvage credit on the first successful take.
  Closing, death, logout or the two-minute timeout forfeits the remainder. Changing maps does
  not interrupt looting. The world thread despawns the wreck on its original map.
- Test sea and spilled-cargo wrecks with two captains, full inventory, Loot all and partial looting.
  Check that only the winner sees the contents, gold and items are credited once, and closing
  early shows the sinking message and removes the wreck. No gameplay sign-off yet.

## Deck interactions, 2026-12-16

Live worldserver b5c1236a2f45, Dev Wow.exe 9289a89ef23b and EsteriaShips.lua 5969e8a8393f.
No new database updates. Previous binary is bin/worldserver.pre-deckuse-20261216.
Dev rollback files are in G:/housing-build/deckuse-20261216/rollback.

- Saved pieces feed movement collision through Foundation under the hull GUID. Models without
  collision faces use oriented bounds. Preview slot zero stays non-solid. Try walking into a
  barrel, jumping onto a crate, then rotating and rescaling it on a moving deck.
- Walk the deck and right-click a piece to select its Shipyard slot. The captain's treasure
  chest opens Cargo outside the editor. Shift-right-click it to edit. Empty deck clicks should
  no longer board. The helm button remains available. Check each case on a multi-level hull.
- Swim within 40 yards of your own or a group member's ship and right-click the hull. Verify
  landing on the deck with seat -1 and no interruption to the driver. Check an unrelated swimmer
  and a swimmer outside the range cannot use this action.
- Step ashore and move 10 yards from the ship origin. Check the captain-only minimap and map
  markers, rotating minimap, distant edge clamping, another map and packing. Aboard or inside
  10 yards the marker should clear. Test the Shipyard gear icon after dragging the controls.
- In-game checks above remain pending. Ship collision needs the updated client and addon.

## Mooring and vessel names, 2026-12-16

Worldserver 555c2bda4f5f and Dev Wow.exe 2d19c1e2465c. Install both addons together,
EsteriaHousing/Editor.lua 7e31e9145443 and EsteriaShips/EsteriaShips.lua 7570d47adecb.
The existing Shipyard asset archive is unchanged. Rollback copies are in
G:/housing-build/mooring-20261216/rollback and bin/worldserver.pre-mooring-20261216.
Migration rev_1797429073848255200.sql adds seamless_ship_berth and seamless_ship_name.
Packing clears the berth. Names and furniture are per character and hull.

In-game checks on two clients remain open.

- Place a chair near a plank seam, sail under autopilot, turn manually and cross a boundary.
  Compare the chair feet with the seam from both clients. The render callback now follows
  the final hull transform, with the art scale removed because placements are already in yards.
- Use /shipyard, search Catalog, click a design and place it. Under On deck select a piece,
  move, rotate and remove it. Check the shared tile browser in ordinary Housing as well.
- Exit Vehicle, walk ashore, wait over five seconds and teleport away. The observer should
  still see the ship and furniture. Log out and verify disappearance. Log back in and verify
  the same map, position, heading and furniture without forcing the captain into a seat.
  Click the hull to board as captain. Pack via whistle from the same and another map.
  A packed ship must stay packed after relog. Existing combat and sinking rules still apply.
- Use Ship > Rename alongside the vessel. Confirm both unit portraits and tooltips refresh
  and another ship of the same model is unaffected. A blank name restores the hull default.

## Previous Shipyard deployment, 2026-12-16

Docker Live (housing-stage) runs worldserver 8c254b35cd4e. Server.log confirmed 10161 boundary
tiles, 10 catalog pieces and zero saved global fits on first boot. Port 8085 returned the world
challenge. Rollback binary is env/dist/bin/worldserver.pre-shipyard-20261216.
The live characters database has seamless_ship_fit and seamless_ship_decor from
rev_1797427178030990200.sql. Preserve these tables on rollback.

Dev runs Wow.exe d8757ffaf3da, EsteriaShips.lua 21e792cbd11b and Shipyard.MPQ e272633ed513
(filename ends in Shipyard.MPQ). Rollback files are in G:/housing-build/shipyard-20261216/rollback.
Observers need the client, addon and assets too. The server sends local transforms when the ship
becomes visible or changes. Pieces are visual only. To extend the set, update the IDs in
src/Shipyard.inc and tools/shipyard_assets.py and verify model dependencies before distribution.

### In-game acceptance still needed

- Sail past an eligible wreck. Check the glow within 40 yards and click Salvage. Test a locked wreck.
- On the Forsaken Frigate toggle Autopilot at least six times. Walk while it steers, retake the
  helm and accelerate after each cycle. Verify the hull stays level from both clients.
- Aboard your own ship, open /shipyard. Cycle the design, choose Pick position on deck, rotate
  with the wheel, left-click and save. Check move, scale, remove and right-click cancel. The cap
  is 24 pieces per character per hull. Check from a second client during turns and boundary
  crossings, after packing and resummoning, and after relogging. Verify another hull is independent.
- As administrator, choose Global fittings. Switch between helm and dismount using the position
  row. Check stance and heading, save and verify on a second captain of that hull. Test reset.

## Local implementation checkpoint, 2026-12-16

Built and deployed on 2026-12-16. Docker housing-stage runs worldserver ec9e4710a0b6
(rollback bin/worldserver.pre-deck-20261216, 3ab208f8236e). Ready log, 10161 boundary tiles and
a world challenge on forwarded port 8085 verified. Dev Wow.exe a11e6fc278fd and EsteriaShips installed
and hash-checked. Isolated Vulkan startup reached glue with Foundation. No in-game test yet.
The original design below is preserved for context. The implementation differs in a few places.

- All 12 player hulls are included. Pirate boarding is excluded. Retail collision counts were 426, 538, 0,
  1314 and 0 triangles in ARTS order. The first six legacy craft each have only a 12-triangle box.
  Five hulls use native M2 collision. The other seven use upward faces extracted from the first visible skin.
  Those surfaces omit walls and rigging. Check railings, steps, mast bases and the waterline in game.
- Run `python tools/ship_decks.py PATH_TO_WOWDECOMP` from the module with NumPy, the Dev archives and
  Retail CASC available after changing hull geometry or scale. Keep both generated ShipDecks.inl files together.
  The server uses measured triangles for local position checks and exposed landing points.
  The Foundation extension reuses its visibility pass and adds the ship GUIDs after the house facets.
- Vehicle deck support is opt-in. A seat exit moves the rider in hull coordinates with seat -1.
  Deck walkers travel with a manually steered crew at boundaries. A captain who leaves the ship has
  a five-second grace period before despawn. Existing combat and movement checks remain enabled.
- In the Ship window choose Autopilot while steering forward. Take the helm returns the owner to seat 0.
  Autopilot checks 120-yard legs at two-yard intervals and stops before shallow water or map boundaries,
  on combat, loss of the captain or helm takeover. It does not navigate around obstacles.
- Static checks passed for three client and five server translation units, Lua 5.1 syntax, matching fallback
  faces and exposed landing heights on all hulls. The repository-wide server style check has existing failures.

### Next verification

Launch the updated Dev client against Live.
Use two clients to check a stationary walker, turning and jumping, a passenger leaving a nested seat at speed,
reclaiming the helm, deck cargo access, and a manually steered sea crossing. Test falling overboard, logout,
sinking, despawn and autopilot stops. Check remote animations, movement corrections and anticheat reports.
Also test ordinary vehicle seats, gameobject transports and house skirts for regressions.

## Original handoff, 2026-12-16

## What the user asked for

- Captains and passengers can walk around a moving ship.
- The user chose **real model collision**: you stand on the ship's own 3D model, not on a flat invisible plane.
- **Autopilot**: the captain sets the ship to keep sailing straight, steps away from the helm and walks the deck. This needs deck walking first.

## How the ship game works today

- Ships are creature vehicles summoned per captain.
  - The code is in `src/SeamlessShips.{h,cpp}` and `src/SeamlessOcean.cpp`.
  - The creature IDs are 9610001-12. They use stable GUIDs and are carried across sea-map handoffs by `Map::SeamlessTransfer`.
- Players can only be aboard in a seat: the helm, a passenger seat, a cannon, or a galleon deck seat (deck vehicles 9610026/27).
- Ship models are Retail M2s loaded natively. The display IDs are 3630001-5 and the FileDataIDs are listed in `tools/stage_ships.py` ARTS.

## Client side (wowdecomp)

The client already has almost everything needed.

1. **Collision hook.** `CMap::GetFacets` (`WoW/Source/WorldClient/Map.cpp` ~5070) calls `CMap::s_extraFacets(box, facets)`.
   - This is a single function pointer, and **Foundation already uses it** (`Extensions/Foundation/src/Foundation.cpp:509`).
   - A new extension must save the previous pointer and call it first, then add its own triangles.
2. **Ship collision triangles.** `CM2Model::GetCollisionFacets(box, worldMatrix, facets)` (`Engine/Source/Model2/M2Model.cpp:5161`) returns the collision triangles of an M2 inside a box.
   - Call it on the ship unit's model with the unit's world matrix, which includes the display scale of 0.55/0.6.
   - Copy the triangles in the way Foundation's `ExtraFacets` does.
3. **Attaching to the ship.** Set each added triangle's `facetIds` entry to the **ship's GUID**. Foundation sets these to 0.
   - `CMovement_C` takes the transport GUID from the triangle you stand on (`Object/Movement.cpp` ~3932/3950/4171).
   - `CGUnit_C::IsTransport()` already returns true, and `CMovement_C::SetTransport` (~816-870) already handles unit/vehicle transport GUIDs via `MovementGetTransportMtxX`.
   - So standing on the hull should attach the player to the ship and carry them with it.
4. **Which ships.** Only add triangles for ship creatures: entries 9610001-9610012, and pirates 9610050/51 if you want to be able to board them. Look them up in visible objects the way Foundation's `Update()` does.

**Check first:** confirm the five Retail ship M2s actually contain collision triangles. Read `m_collisionIndices` (MD20 header 0xD8) from each FDID with `stage_ships.py`'s `casc()` and `chunks()`.
- If one has none or only a crude box, ship a hand-made collision mesh beside the model, as Foundation does with its `.foundation` files.
- Also check that the decks are flat enough: `IsSurfaceTooSteep` is about 50°.

## Server side (EsteriaWoW)

`WorldSession::HandleMoverRelocation` (`src/server/game/Handlers/MovementHandler.cpp` ~430-470) only accepts `MOVEMENTFLAG_ONTRANSPORT` for GameObject transports. For any other GUID it drops the flag. A player walking on a creature ship would then be stored and broadcast in world coordinates, and be left behind whenever they stand still, because the client sends no packets then.

What's needed:

- **Accept creature ships as transports.** In that handler, or through a script hook, accept a player-ship creature GUID.
  - Keep `movementInfo.transport` (GUID plus local offset).
  - Record the player in a per-ship "deck walkers" list.
- **Carry deck walkers.** When the ship moves (the same place `Vehicle::RelocatePassengers` runs for seated passengers), relocate each walker to ship position plus rotated offset, so grids, visibility and range checks stay correct.
- **Broadcast with the transport.** Other clients need the GUID and offset in movement packets so they draw the walker riding the ship. Check that the anticheat module (`AnticheatSetUnderACKmount` and others) doesn't flag them.
- **Sea-map handoffs.** `SeamlessTransfer` must take deck walkers along with seated passengers, at the same offsets.
- **Edge cases:**
  - falling off: the client clears the transport and the server must drop the walker
  - despawn or sink: drop the walkers and let them fall into the sea
  - logout while aboard
- **The hold's reach check.** `ReachableShip` in SeamlessShips.cpp already accepts being within 40 yards. Deck walkers should also count as aboard.

## Autopilot (after deck walking works)

- Add a helm action: a spell or button in the Ship window, sent as addon command `autopilot`.
  - The captain leaves the helm seat.
  - The server keeps the ship moving at its current heading and speed: point-to-point `MovePoint` a few hundred yards ahead, renewed regularly, as the pirate AI steers.
- Stop when someone takes the helm, when the ship would run aground (the liquid-depth check, as in `RollPirate`), when it's hit, or on a sea-map boundary, unless the handoff can carry an autopilot ship.
- While the captain isn't seated the server controls the ship. Make sure `SeamlessDrivenShip`-based logic (stats, pirate rolls, radar) still treats the captain as sailing.

## State when this was written

- On Live (`housing-stage`, binary sha256 3ab208f8…):
  - the ship game
  - the Shipwright and Ship windows, plus minimap pins (addon `EsteriaShips`)
  - sea wrecks
  - stowing Esteria Inventory items and the reach fix
- Rollback binaries are in `bin/`: `worldserver.pre-ships`, `.pre-shipui`, `.pre-seawrecks`, `.pre-cargofix`.
- Nothing is committed: SeamlessShips.* and the SQL/tools in EsteriaWoW, and `Addons/EsteriaShips` in wowdecomp.
- **Not tested in game:** the preview sizes (shrunk with SetModelScale, `HULL_LENGTH` in EsteriaShips.lua), the cargo fix, stowing digital items, the Ship button.
