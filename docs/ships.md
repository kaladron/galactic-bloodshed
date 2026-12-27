# Starships, Orbital Hierarchies, and Naval Mechanics

## Overview

Starships in **Galactic Bloodshed** represent an empire's primary instruments of interstellar exploration, orbital transport, colonization, planetary bombardment, and space warfare. Vessels range from unmanned sensor probes and atmospheric terraformers to massive carrier flagships, mobile factory ships, and crystal-mounted dreadnoughts.

This guide details naval operations, orbital reference frames, carrier docking hierarchies, environmental hazards (radiation, supernovae), hull maintenance, and turn update mechanics.

---

## 1. Orbital Reference Frames and Spatial Positioning

A vessel in Galactic Bloodshed operates within one of four spatial reference frames:

```mermaid
flowchart TD
    Univ["Universe Scope (Deep Space)\nInterstellar Coordinates"] --> Star["Star System Orbit\nHeliocentric System Position"]
    Star --> Plan["Planetary Orbit / Surface\nOrbital Track or Surface Sector Grid"]
    Plan --> Carrier["Carrier Hangars\nDocked Inside Host Ship or Station"]
    Star --> Carrier
    Univ --> Carrier
```

| Reference Frame | Operational Context | Navigation & Orders |
| :--- | :--- | :--- |
| **Universe Scope** | Deep space between star systems | Long-range interstellar transit, hyperspace jump routes, deep space sensor reconnaissance |
| **Star System Orbit** | In orbit around a star | Interplanetary patrols, space mirror positioning, system defense, system interception |
| **Planetary Scope** | In low orbit around a world or landed on the planetary surface | Planetary bombardment, cargo loading/unloading, ground troop deployment, surface mining |
| **Carrier Hangars** | Docked inside a host carrier or space station | Parasite craft transport, carrier protection, hangar bay maintenance |

### Ship Command Target Selectors
Commands that operate on starships (`order`, `launch`, `land`, `dock`, `undock`, `load`, `unload`, `dump`, `scrap`, `mount`, `dismount`, `fire`, `bombard`, `cew`, `detonate`) accept two selector forms:
- **Explicit Ship Number (`#123` or `123`)**: Resolves a single ship by its unique galactic registry number regardless of current scope, verifying ownership and governor jurisdiction.
- **Ship-Type Character List (`dBC` or `*`)**: Iterates over all alive, authorized vessels matching the specified hull letters within the player's current spatial scope (or `*` for all ship classes at the current scope).

---

## 2. Vessel Docking States and Fleet Ownership

Every vessel is in **exactly one** of four mutually exclusive physical states at any time (even when a carrier holding berthed craft is itself landed on a planet, the carrier is **Landed** and the craft inside its hangar are **Berthed**):

| State | Physical Position | Reference Frame | Typical Entry / Exit Commands |
| :--- | :--- | :--- | :--- |
| **Spaceborne** | Free-flying or orbiting, unattached to any surface or hull | Universe, star orbit, or planetary orbit | Entered via `launch` or `undock`; exited via `land` or `dock` |
| **Landed** | Resting on a planetary surface sector | Planetary scope | Entered via `land <ship> <x,y>` (or deploying from a landed carrier); exited via `launch` (or loading into a landed carrier) |
| **Berthed** | Stowed inside another vessel's or station's internal hangar | Carrier's internal ship scope | Entered via `land <craft> <carrier>`; exited via `launch` (or deploying onto a surface when the carrier is landed) |
| **Moored** | Tethered ship-to-ship in open space or orbit | Same external frame as before mooring | Entered via `dock <ship1> <ship2>`; exited via `undock` or `launch` on either vessel |

Only **Spaceborne** vessels can execute independent flight, hyperdrive jumps, navigation orders, mirror aiming, or mine detonation. A **Moored** vessel remains in its surrounding orbital or deep-space frame, but does not count as free-flying/spaceborne while the tether holds.

Capital vessels and space stations (such as Fleet Carriers, Mobile Factories, and Orbital Stations) are equipped with internal hangar bays capable of berthing smaller parasite craft (such as Fighters, Shuttles, and Probes).

### Carrier Hangars vs. Ship-to-Ship Mooring
Naval operations distinguish between two forms of ship-to-ship connection:

1. **Carrier Hangar Berthing (`land <craft> <carrier>`)**:
   - **Internal Stature**: The smaller vessel lands inside the host vessel's internal hangars, transitioning to the internal ship reference frame.
   - **Displacement & Propulsion**: The carrier absorbs the parasite vessel's physical size into its active hangar usage ($`\Delta \text{Hangar} = \text{Size}_{\text{craft}}`$) and incorporates the parasite's entire mass into its operational displacement.
   - **Movement & Command**: Carried craft do not consume propellant during travel; they move alongside the host carrier and operate under the carrier's commanding empire and governor.
   - **Recursive Ownership Synchronization**: Whenever a carrier is captured, gifted, or reassigned to another governor, ownership and governor assignment propagate **recursively** to all nested parasite craft across arbitrary hangar nesting depths.
   - **Debarkation**: Carried craft launch back into the parent carrier's orbital scope via `launch <craft>`.
   - **Destruction Cascade**: If a carrier is destroyed or scuttled, all parasite vessels berthed in its hangars are eliminated in the explosion.

2. **Ship-to-Ship Mooring (`dock <ship1> <ship2>`)**:
   - **Tethered Alignment**: Two spaceborne vessels in the same orbital reference frame (deep space, star orbit, or planetary orbit) link airlocks or tractor moorings for boarding assaults or inter-ship logistics.
   - **Frame Preservation**: Neither ship enters the other's hangar; both retain their external orbital coordinates and independent displacement profiles.
   - **Symmetrical Decoupling**: Executing `undock` or `launch` on either vessel decouples the tether symmetrically, leaving both vessels intact in their orbital reference frame without destruction cascades.

### Carrier Hierarchy and Nested Ships
Large structures such as Orbital Stations, Habitats, Mobile Factories, and Fleet Carriers can transport parasite craft provided sufficient hangar volume is available:

- **Hangar Capacity Invariant**:
  $$\sum \text{Size}_{\text{docked craft}} \le \text{Maximum Hangar Capacity}$$
- **Displacement Nesting**: When a parasite vessel is berthed, its entire physical displacement (including its own structural hull, fuel reserves, carried resources, and onboard crew) contributes recursively to the parent carrier's operational mass.
- **Hierarchical Launching**: A parasite vessel berthed inside a carrier cannot launch into independent orbit while its host carrier is itself berthed or immobilized inside a higher-tier facility; the parent vessel must launch or deploy first before subsidiary parasite craft can debark.

### Ship Construction and Autoloading Mechanics (`build`)
Starships and orbital structures are constructed through three distinct manufacturing pipelines depending on scope:

1. **Planetary Surface Construction (`build <type> <x,y> [count]`)**:
   - **Sector Preconditions**: The target sector $(x, y)$ must be owned by the empire, contain at least one civilian colonist, and not be nuclear wasteland. Only one automated Quarry (`q`) may operate on any given sector.
   - **Planetary Detoxification**: Constructing a Toxic Waste Container (`w`) on a planet automatically extracts up to $20\%$ atmospheric toxicity from the planetary environment and seals it inside the container's payload bay.
   - **Autoloading Demographic Synchronization**: When governor autoloading (`toggle autoload`) is enabled, newly constructed vessels automatically draw up to their maximum crew capacity from the construction sector's civilian population and draw fuel from the planetary stockpile. If autoloading evacuates the last civilian and troop from the sector, the sector is automatically abandoned and planetary population/sector counts are updated synchronously.

2. **Mobile Factory Production (`build [count]`)**:
   - **Pre-Programmed Assembly**: Landed, online Mobile Factories (`F`) manufacture ships matching their locked blueprint specifications using planetary resource stockpiles, deploying completed hulls directly onto the factory's surface sector.

3. **Shipboard Construction (`build <type> [count]`)**:
   - **Hangar Assembly**: Carriers, Habitats, and Orbital Stations assemble smaller vessels directly inside their internal hangars ($`\Delta \text{Hangar} = \text{Size}_{\text{ship}}`$) using onboard resource stores.
   - **External Orbital Deployment**: Spaceborne Shuttles and Cargo ships construct large orbital structures (such as Space Stations, Habitats, and Orbital Mirrors) directly into the surrounding orbital reference frame without consuming internal hangar capacity.

### Custom Ship Design and Factory Programming (`make` and `modify`)
Mobile Factories (`F`) can be programmed to manufacture custom-engineered starships tailored to an empire's tactical doctrine:

- **Factory Offline Requirement & Activation Cost**: A factory's design specifications can only be altered while the factory is **offline** (`order <factory> off`). Activating a factory (`order <factory> on`) permanently locks its blueprint (an online factory cannot be powered back down) and consumes $`2 \times \text{Cost}_{\text{blueprint}}`$ mineral resources from the colony stockpile when landed on a planet, or $`4 \times \text{Cost}_{\text{blueprint}}`$ mineral resources from the host Habitat's cargo bay while expanding the factory's occupied hangar volume to $`1 + \lfloor 0.2 \times \text{Size}_{\text{blueprint}} \rfloor`$.
- **Selecting a Base Hull (`make <type>`)**: Issuing `make <type>` loads the baseline hull specifications for the target ship class into the factory's design buffer. Ground-only units without engines (Mech AFVs `R`) require a planetary surface factory and cannot be configured, activated, or built inside a Habitat or other non-landable carrier.
- **Customizing Hull Specifications (`modify <attribute> [value]`)**: Commanders can customize hull attributes on modifiable templates:
  - **Structural & Storage Capacities**: `armor` ($0\text{--}100$), `crew`, `cargo`, `fuel`, `destruct`, and `hangar` capacity (each $0\text{--}10{,}000$).
  - **Propulsion Systems**: Sublight `speed` rating ($0\text{--}9$), `hyperdrive` toggle, and crystal drive `mount` toggle.
  - **Kinetic Gun Batteries**: `primary` and `secondary` batteries can be configured for weapon `caliber` (`light`, `medium`, or `heavy`) and gun count (`strength`, $0\text{--}10{,}000$).
  - **Directed Energy & Confined Energy Weapons**: Standard combat `laser` toggle, plus Confined Energy Weapon (`cew`) `strength` ($0\text{--}10{,}000$) and optimal targeting `range` ($0\text{--}10{,}000$).
- **Technological Complexity Scaling**: Customizing a hull beyond its baseline template increases its **Design Complexity**. An empire can only program designs whose complexity does not exceed its current technological level ($`\text{Tech}_{\text{empire}} \ge \text{Complexity}`$).
- **Resource Cost Ceiling**: Each structural upgrade, weapon battery, and speed enhancement increases the hull's construction cost. A factory blueprint cannot exceed the architectural manufacturing ceiling of $65,535$ resource units per vessel.

### In-Service Vessel Retrofitting (`upgrade`)
Active starships whose hull templates permit field modification (excluding factories) can be retrofitted in service at ship scope (`upgrade <characteristic> [value]`):

- **Undamaged Hull Precondition**: A vessel cannot be retrofitted while sustaining hull damage ($\text{Damage} > 0\%$). All structural damage must be repaired before field upgrades can proceed.
- **Monotonic Attribute Scaling**: Unlike offline factory blueprints, in-service upgrades are strictly increasing: an attribute (`crew`, `cargo`, `hangar`, `fuel`, `destruct`, `armor`, `speed`, `primary`, `secondary`, or `cew`) can only be raised above its current value, and weapon calibers cannot be downgraded to a smaller bore. Downgrades and no-op requests (already at or above the requested level) are rejected without charging resources or Action Points.
- **Automatic Weapon Battery Activation**: When an unarmed vessel is retrofitted with a primary or secondary kinetic gun battery, fire control automatically switches the ship's active weapon selector to the newly installed battery.
- **Retrofit Resource Cost & Deity Exemptions**: Field retrofitting consumes twice the incremental construction cost delta, drawing first from the vessel's onboard mineral cargo bay and then from the local planetary stockpile (when landed) or the host carrier's cargo hold (when berthed in an owned carrier's hangar), with a minimum expenditure of $1$ resource unit for mortal empires:
  $$\text{Retrofit Cost} = \max\Big(1,\; 2 \times (\text{Cost}_{\text{upgraded}} - \text{Cost}_{\text{current}})\Big)$$
  Deity empires bypass technological complexity checks and resource cost deductions when upgrading vessels.
- **Carrier Hangar & Displacement Synchronization**: Expanding crew berths, cargo bays, fuel tanks, munitions magazines, or hangar volume increases the vessel's physical size ($`\text{Size}_{\text{ship}}`$) and structural base mass ($\text{Base Mass}$). If the vessel is berthed inside a carrier or station hangar, the retrofit is rejected if the expanded hull size would exceed the host carrier's remaining hangar capacity; otherwise, the host carrier's occupied hangar volume and total operational mass are updated synchronously.

### Cargo and Personnel Logistics (`load` and `unload`)
Landed vessels, moored vessels, and carrier-berthed craft transfer raw materials (`r`), propellant (`f`), munitions (`d`), warp crystals (`x`), civilian crew (`c`), and military troops (`m`) using `load` and `unload`:

$$\text{Transferred Amount} = \min\Big(\text{Requested Amount},\; \text{Available Source Stock},\; \text{Destination Remaining Capacity}\Big)$$

- **Symmetric Transfer Semantics**: `unload` is the exact directional inverse of `load`. Omitting the numeric amount on either command automatically transfers the maximum stock allowed by the source inventory and destination capacity.
- **Planetary Surface Logistics**:
  - **Colony Stockpiles vs. Surface Sectors**: Minerals, propellant, munitions, and crystals are exchanged with the empire's planetary stockpile, whereas civilian crew and military troops embark from and disembark onto the specific surface sector $[x, y]$ where the ship is landed.
  - **Colonization & Sector Abandonment**: Unloading crew or troops onto an unowned sector claims the sector for the ship's empire. Loading the last remaining civilian and troop off an owned sector automatically abandons the sector back to unowned status.
  - **Hostile Sector Disembarkation**: Unloading crew or troops onto a sector owned by a foreign empire consumes $1$ Star AP and triggers an immediate amphibious ground assault; see [Orbital Disembarkation Assaults](combat.md) for combat resolution and capture rules.
- **Atomic Mass Conservation**: Transferring commodities decrements mass from the donor and increments mass on the recipient instantaneously by the exact physical displacement of the transferred commodity:
  - **Refined Minerals**: $\pm 0.10 \text{ mass units per unit}$
  - **Destructive Munitions**: $\pm 0.15 \text{ mass units per unit}$
  - **Liquid Propellant**: $\pm 0.05 \text{ mass units per unit}$
  - **Living Crew & Troops**: $`\pm M_{\text{race}}`$ $\text{mass units per individual}$
  - **Warp Crystals**: $0.0 \text{ mass units}$
- **Berthing & Cargo Clamping**: Transfers strictly respect the recipient ship's physical volume limits (maximum resource, fuel, destruct, and crew capacities). Any excess requested beyond available capacity remains at the source, preventing commodity destruction or silent cargo loss.
- **Automatic Crystal Mounting and Disarming**: Loading warp crystals (`x`) onto a hyperdrive-capable vessel that does not yet have a crystal mounted automatically mounts the first crystal into the drive core. Conversely, unloading crystals beyond the vessel's unmounted crystal reserves automatically dismounts the drive crystal and deactivates any active hyperdrive or combat laser.
- **Shuttle Hull-Strapping**: Light personnel shuttles (`s`) operating outside carrier hangars can strap mineral resources directly to their external hull beyond their internal cargo bay ($25$ resource units). An overloaded shuttle cannot launch or land inside a carrier until excess cargo is jettisoned or unloaded.
- **Audio-Vibratory-Physio-Molecular Transporters (`[`)**: Landed, operational transporter devices automatically beam all loaded cargo (minerals, fuel, destruct, crystals, civilian crew, and military troops) instantaneously to their configured receiving transporter, notifying foreign recipients via imperial telegram.

### Vessel Decommissioning and Material Reclamation (`scrap`)
When starships become obsolete, structurally compromised, or surplus to imperial fleet requirements, commanders can decommission them using the `scrap` command (`scrap <ship>`):

$$\text{Reclaimed Mineral Resources} = \left\lfloor \frac{\text{Base Hull Construction Cost}}{2} \right\rfloor + \text{Stored Cargo Resources}$$

- **Action Point Cost**: Decommissioning a vessel in stellar or planetary scope costs $1\text{ Star AP}$, whereas scuttling a vessel in interstellar deep space costs $0\text{ AP}$.
- **Full Commodity & Personnel Conservation**: Decommissioning recovers $100\%$ of carried propellant reserves, destructive munitions, warp crystals, living civilian crew, and military ground troops.
- **Salvage Disposition by Reference Frame**:
  - **Carrier Hangars**: Reclaimed minerals, propellant, munitions, crystals, and personnel are transferred directly into the host carrier's inventory (with crew and troops clamped to the host carrier's remaining joint berthing capacity $`\text{Max Crew} - (\text{Crew} + \text{Troops})`$). The parasite craft is dismantled, immediately freeing its hangar volume ($`\Delta \text{Hangar} = -\text{Size}_{\text{craft}}`$) and reducing the host carrier's operational displacement.
  - **Moored Alongside Vessel**: Salvaged materials and personnel are transferred into the moored partner vessel's inventory, respecting the partner's cargo and joint berthing capacity ceilings.
  - **Landed on Planetary Surface**: Salvaged minerals, propellant, munitions, and crystals are deposited into local planetary colony stockpiles. Carried civilian crew return to the landing sector's civilian population, and carried military troops return to the landing sector's troop garrison, updating planetary demographic totals synchronously.
  - **Unmoored Deep Space**: Scuttling an unmoored vessel in space permanently loses all hull materials, cargo, and carried personnel to the void.
- **Ecological Containment Hazards**: Dismantling a **Toxic Waste Canister** on a planetary surface immediately ruptures containment seals, releasing all trapped toxicity points directly back into the world's biosphere.

### Dynamic Operational Mass and Displacement Metrics
A vessel's total displacement includes its baseline structure, stored consumables, carried populations, and any docked parasite craft:

$$\text{Mass}_{\text{total}} = \text{Base Hull Mass} + (\text{Fuel} \times 0.05) + (\text{Resources} \times 0.10) + (\text{Destruct} \times 0.15) + (\text{Crew} + \text{Troops}) \times M_{\text{race}} + \sum \text{Mass}_{\text{docked}}$$

where $`M_{\text{race}}`$ is the physical body mass per individual colonist or soldier of the carried species.

#### Base Hull Mass
Empty hull mass depends on defensive armor plating, chassis volume, internal hangar bays, and kinetic gun mounts:

$$\text{Base Hull Mass} = 1.0 + \text{Armor} \times 1.0 + \text{Hull Volume} \times 0.2 + \text{Hangar Capacity} \times 0.1 + 0.2 \times \Big(N_{\text{primary}} \times K_{\text{primary}} + N_{\text{secondary}} \times K_{\text{secondary}}\Big)$$

where $N$ is the number of operational gun mounts and $K$ is the caliber mass multiplier ($1$ for Light Guns, $2$ for Medium Guns, $3$ for Heavy Guns, and $0$ for Unarmed).

#### Displacement Sizing
A ship's physical displacement profile determines its target signature in tactical combat and maximum internal capacity:

$$\text{Displacement Size} = \left\lfloor 1.0 + 0.1 \times (N_{\text{primary}} + N_{\text{secondary}}) + 0.01 \times \text{Crew Capacity} + 0.02 \times \text{Resource Capacity} + 0.01 \times \text{Fuel Capacity} + 0.02 \times \text{Destruct Capacity} + \text{Hangar Capacity} \right\rfloor$$

#### Joint Berthing Capacity and Crew Compartments
A critical structural invariant of starship architecture is that **civilian crew and military ground troops share the exact same physical living quarters**:

$$\text{Civilian Crew} + \text{Military Troops} \le \text{Maximum Berthing Capacity}$$

- **Trade-Off**: Embarking planetary assault troops directly displaces civilian crew berths. If civilian crew drops below the operational requirement for active gun mounts ($1\text{ crew per gun}$) or damage control, the vessel's combat and repair readiness suffers.
- **Dynamic Casualty Mass Updates**: When combat fire or radiation sickness inflicts casualties, the ship's operational displacement drops instantaneously:

$$\Delta \text{Mass} = -(\Delta \text{Crew} + \Delta \text{Troops}) \times M_{\text{race}}$$

#### Strategic Warp Crystals and Drive Racks (`mount` and `dismount`)
Strategic warp crystals are required to power faster-than-light hyperspace jump drives, direct-fire combat lasers, and crystal-focused energy weapons:
- **Zero Displacement**: Warp crystals possess zero physical mass, allowing ships to carry strategic reserves without incurring propulsion penalties.
- **Drive Racks (`mount` and `dismount`)**: Jump-capable warships and crystal-equipped vessels possess internal drive racks. Issuing `mount <ship>` installs an onboard crystal into the drive core so hyperdrives can be charged or combat lasers activated. Issuing `dismount <ship>` removes the crystal back into general shipboard crystal storage, safely discharging any accumulated hyperdrive charge and powering down active combat lasers.
- **Shatter & Overload Risks**: Executing long-range hyperspace jumps or drawing excessive power for combat lasers and Confined Energy Weapons stresses the crystal matrix, carrying risks of crystal fracture or catastrophic core overload.

---

## 3. Planetary and Stellar Exploration

An empire expands its galactic awareness through exploration-capable starships.

### Exploration Criteria
A starship can survey star systems and map planetary biospheres if it meets either of the following requirements:
1. **Living Crew**: Any starship carrying living colonists or crew members ($\text{Colonists} > 0$).
2. **Dedicated Sensor Probes**: Automated reconnaissance probes specially engineered for unmanned exploration and deep space telemetry.

Uncrewed freighters, unmanned cargo pods, and empty hulls cannot map worlds or discover star systems.

### Discovery Mechanics
- **Star Systems**: Entering a star system with an exploration-capable vessel surveys the system for the empire, revealing all orbited planets, orbital distances, and stellar classifications.
- **Planetary Biospheres**: Establishing planetary orbit or landing on a world surveys the planet, uncovering surface terrain composition, atmospheric toxicity, temperature, and colony presence.

---

## 4. Naval Turn Lifecycle

During each simulation segment and turn update, all active vessels in the galaxy are processed through sequential naval subsystems:

```mermaid
flowchart TD
    Start["Turn Simulation Phase"] --> Rad["1. Radiation & Mobility Evaluation"]
    Rad --> Nova["2. Supernova Blast Hazards"]
    Nova --> Factory["3. Mobile Factory Tech Upgrades"]
    Factory --> Move["4. Propulsion & Course Navigation"]
    Move --> CarrierSync["5. Hangar Ownership Synchronization"]
    CarrierSync --> Explore["6. Stellar & Planetary Exploration"]
    Explore --> Census["7. Galactic Census & Power Scores"]
    Census --> Bombard["8. Orbital Bombardment Staging"]
    Bombard --> Repair["9. Hull Repair & Resource Consumption"]
    Repair --> Special["10. Special Systems (Mirrors, Habitats, Mines)"]
```

### 1. Structural Damage, Peak-Dose Radiation, and Crew Attrition
Hulls endure environmental hazards and weapon fire with strict physical damage boundaries:
- **Structural Integrity and Instant Destruction**: Hull damage is bounded strictly within $[0\%, 100\%]$. When cumulative structural damage reaches or exceeds $100\%$, the vessel suffers catastrophic structural failure and is instantaneously destroyed and removed from active naval registries.
- **Peak-Dose Radiation Model**: Vessels exposed to nuclear detonations, stellar flares, or toxic fallout accumulate radiation using peak-dose semantics: minor subsequent radiation exposures never overwrite or dilute higher historical contamination levels.
- **Guidance and Propulsion Immobilization**: Severe radiation fries avionics and incapacitates helm crews. During movement segments, contaminated ships face an immobilization risk directly proportional to radiation severity:

$$P(\text{Immobilized}) = \frac{\text{Radiation Level}}{100}$$

- **Radiation Sickness & Crew Attrition**: During full turn updates, lethal radiation sickness claims $20\%$ of living crew and carried military troops:

$$\text{Crew}_{\text{new}} = \left\lfloor \text{Crew}_{\text{old}} \times 0.80 \right\rfloor, \quad \text{Troops}_{\text{new}} = \left\lfloor \text{Troops}_{\text{old}} \times 0.80 \right\rfloor$$

- **Natural Decontamination**: Radiation dissipates gradually over time during update passes by a uniform random reduction between $0$ and $\min(\text{Radiation}, \text{Base Decontamination Rate})$.

### 2. Supernova Blast Waves
Vessels caught in a star system undergoing a nova collapse suffer extreme radiant heat and physical shockwave damage:

$$\Delta \text{Damage} = \left\lfloor \frac{5 \times \text{Nova Stage}}{(\text{Effective Armor} + 1) \times S} \right\rfloor$$

where $S$ is the number of simulation segments per update pass. If cumulative structural damage reaches or exceeds $100\%$, the vessel is destroyed by the blast.

### 3. Mobile Factory Technology Upgrades
Offline Mobile Factories automatically modernize their internal manufacturing tooling to match the owning empire's current imperial technology level ($`\text{Tech}_{\text{factory}} \leftarrow \text{Tech}_{\text{empire}}`$). Powering down a factory allows it to absorb the latest technological breakthroughs before resuming production.

### 4. Hull Maintenance and Resource Consumption
Damaged vessels ($\text{Damage} > 0$) attempt structural repairs during turn updates:
- **Free Station Maintenance**: Orbital repair stations and vessels docked with them perform hull repairs without consuming stored resources.
- **Crew Repair Scaling**: The effective repair output scales with available crew staffing: $`r_{\text{crew}} = \frac{\text{Current Crew}}{\text{Maximum Crew Capacity}}`$, yielding maximum repair potential $`\text{Max Repair} = \text{Base Repair Rate} \times r_{\text{crew}}`$.
- **Resource Cost**: Repairing hull damage consumes refined minerals: $\text{Resource Cost} = \left\lfloor 0.005 \times \text{Max Repair} \times \text{Ship Construction Cost} \right\rfloor$.
- **Partial Maintenance**: If stored resources are insufficient to cover full maintenance, all available resources are expended for proportional partial repairs: $\text{Damage Repaired} = \left\lfloor \text{Max Repair} \times \left(\frac{\text{Stored Resources}}{\text{Resource Cost}}\right) \right\rfloor$. Unmanned sensor probes safely bypass crewed maintenance formulas.

### 5. Atmospheric Propellant Harvesting (Gas Giant Skimming)
Gas giant planets function as natural, limitless propellant refueling hubs for orbital naval forces. During each turn update, vessels stationed in low orbit around a gas giant world automatically scoop volatile atmospheric hydrogen to replenish fuel tanks:

| Vessel Class | Turn Update Fuel Harvested | Strategic Operational Role |
| :--- | :---: | :--- |
| **Tanker (`t`)** | **$+100.0\text{ fuel}$** | Deep-space mobile filling station; harvests high-volume fuel loads for fleet replenishment. |
| **Habitat (`H`)** | **$+200.0\text{ fuel}$** | Giant orbital biome; harvests massive fuel volumes to sustain population life support and synthesis. |
| **Space Station (`S`)** | **$+100.0\text{ fuel}$** | Orbital defense and staging depot; maintains permanent fuel stockpiles for passing warships. |
| **Standard Starships** | **$+5.0\text{ fuel}$** | Scout craft, transports, and combatants maintain basic maneuvering reserves without tanker support. |

Harvested fuel increases the vessel's operational mass dynamically ($+0.05\text{ mass per fuel unit}$), automatically updating launch thrust and hyperjump requirements.

---

## 5. Specialized Naval Equipment and Planetary Geoengineering

Certain starship classes are equipped with advanced scientific, industrial, or biological subsystems that alter planetary environments, manufacture munitions, or incubate populations during turn updates.

### Space Mirrors and Solar Redirection
Space Mirrors (`+`) are massive orbital reflector arrays capable of heating planetary biospheres, damaging enemy vessels with focused thermal beams, or destabilizing stars during full turn updates:
- **Aiming and Intensity**: Aiming a space mirror (`order <ship> aim <target>`) consumes $0.3$ maneuvering fuel while **preserving** the mirror's currently configured beam intensity. Beam intensity is adjusted within $[0, 100]$ via `order <ship> intensity <0..100>`. The mirror must be in the same star system as its target to take effect.
- **Planetary Thermal Modification**: When aimed at a planet in the same star system, the mirror focuses stellar energy into the target world's atmosphere to raise surface temperature (cooling requires dust canisters `g`, as mirror intensity is non-negative). Within planetary orbit range ($\text{Range} \le 50$), effective intensity equals $\text{Intensity}$; beyond $\text{Range} > 50$, it attenuates inversely with distance ($`I_{\text{effective}} = \lfloor 50 \times \text{Intensity} / \text{Range} \rfloor`$). Hull damage reduces mirror efficiency via stochastic rounding:
  $$\Delta T = \operatorname{round}\!\left(\left(1 - 0.01 \times \text{Damage}\right) \times I_{\text{effective}}\right)$$
- **Thermal Beam Weapon (Aimed at Ship)**: When aimed at a vessel in the same star system, maximum hull damage is $`\text{Max Damage} = \operatorname{round}\!\left(\frac{2}{\max(1, \text{Target Body Size})} \times \frac{\text{Intensity}}{\text{Range}/50 + 1}\right)`$, and actual damage applied is drawn uniformly from $[0, \text{Max Damage}]$.
- **Stellar Destabilization (Aimed at Star)**: When aimed at its non-nova host star, a space mirror reflects concentrated radiation back into the stellar core, increasing stellar instability by $0$ or $1$ per turn update (capped at $100\%$, pushing the star into runaway drift above $20\%$ toward nova past $100\%$). Stars already undergoing a nova are unaffected.

### Atmosphere Processors
Atmosphere Processors (`Y`) perform large-scale planetary geoengineering by converting ambient gases into breathable atmosphere:
- **Atmospheric Modification**: Landed, crewed, online processors consume $3.0$ fuel per turn update (automatically shutting down if fuel drops below $3.0$, dispatching an out-of-fuel telegram on the first shortage) and shift each atmospheric gas toward the owner's racial preference scaled by $`\frac{50}{50 + N_{\text{sectors}}} \times r_{\text{crew}}`$. Uncrewed processors remain idle without burning fuel.
- **Safety Clamping**: Planetary atmospheric concentrations and toxicity ratings are strictly bounded within $[0\%, 100\%]$ to prevent ecological collapse or unphysical gas densities.

### Orbital Habitats and Population Incubators
Orbital Habitats (`H`) function as residential space colonies and industrial hubs:
- **Fuel-to-Resource Synthesis**: When switched online (`order <habitat> on`; non-factory ships cannot be activated while berthed inside another carrier's hangar), manned habitats convert propellant into mineral resources at $20.0$ fuel per resource unit:
  $$\Delta \text{Resources} = \min\left(\left\lfloor \frac{\text{Fuel} \times r_{\text{crew}} \times (1 - 0.01 \times \text{Damage})}{20} \right\rfloor,\; \text{Available Resource Capacity}\right)$$
  and automatically trigger any active (non-irradiated) Weapon Plants (`W`) docked inside their hangar bay to manufacture destructive ordnance directly into the Habitat's munitions magazine.
- **Population Reproduction**: Crewed habitats reproduce civilian colonists at the owning species' racial birthrate ($\Delta \text{Population} = \operatorname{round}(\text{Population} \times \text{Birthrate})$), dynamically increasing vessel displacement by $`\Delta \text{Population} \times M_{\text{race}}`$.

### Weapon Plants and Munitions Manufacturing
Weapon Plants (`W`) convert raw industrial resources and propellant into destructive ordnance on planetary surfaces or inside Habitat hangars:
- **Munitions Synthesis**: Each turn update, operational weapon plants produce new destructive ordnance scaled by crew staffing and hull efficiency, capped at $`\lfloor \text{Tech}_{\text{empire}} / 2 \rfloor`$:
  $$\Delta \text{Destruct} = \min\Big(\operatorname{round}(\text{Available Batches} \times r_{\text{crew}} \times \eta_{\text{hull}}),\; \lfloor \text{Tech}_{\text{empire}} / 2 \rfloor,\; \text{Stored Resources},\; \lfloor \text{Stored Fuel} \rfloor\Big)$$
- **Resource Depletion**: Each unit of destructive ordnance produced consumes $1$ resource unit and $1.0$ fuel unit, dynamically adjusting vessel mass.

### Biological Spore Pods and Climate Modifiers
- **Spore Pods (`p`)**: Bio-seeding craft grown by mesomorphic races. In star orbit, a pod warms by $`\operatorname{round}(T_{\text{star}} / S)`$ per segment until reaching its thermal germination threshold ($18$), when it bursts and attempts to seed a random planet in the system ($25\%$ spore germination probability). In planetary orbit, a pod deteriorates by $\operatorname{round}(1 / S)$ until reaching its orbital decay limit ($4$).
- **Dust Canisters (`g`) and Greenhouse Gases (`h`)**: Launching a dust or greenhouse canister from a planet (or from a carrier in planetary orbit) consumes the canister and adds a persistent atmospheric effect to the planet for $80$ full updates. Each active greenhouse effect shifts surface temperature by $+10^\circ$ and each active dust effect shifts it by $-10^\circ$, with the combined canister delta clamped to $[-100^\circ, +100^\circ]$ and composed independently with orbital space mirrors.

---

## 6. Naval Weapon Systems, Battery Calibers, and Tactical Fire Control

Starships engage in tactical naval combat through modular kinetic gun batteries, directed-energy beam weapons, and stored destructive munitions.

### Dual Battery Architecture

Warships support up to two distinct weapon installations: a **Primary Battery** and a **Secondary Battery**. Each battery operates with independent mount capacity (gun count) and an assigned weapon **Caliber** (Light, Medium, or Heavy). A battery with zero functional guns is always uncalibrated (None), and an uncalibrated mount cannot hold functional guns:

```mermaid
flowchart LR
    Ship["Naval Vessel\nOperational Combat Mode"] --> Switch{"Active Battery Mode"}
    Switch -->|"PRIMARY"| Prim["Primary Battery\nOperational Mounts & Caliber"]
    Switch -->|"SECONDARY"| Sec["Secondary Battery\nOperational Mounts & Caliber"]
    Switch -->|"NONE"| Off["Weapons Standby / Offline\nActive Firepower = 0"]
```

### Weapon Calibers and Caliber Multipliers

Gun calibers dictate engagement tracking precision, structural damage scaling, critical hit vulnerability, and physical displacement weight:

| Caliber Designation | Caliber Multiplier ($K$) | Relative 50% Tracking Range ($c \propto 1/K$) | Displacement Mass | Tactical Characteristics & Fleet Role | Ammo Profile |
| :--- | :---: | :---: | :---: | :--- | :--- |
| **None / Unarmed** | $0$ | N/A | $0.0$ mass / gun | Unarmed battery mount or depleted weapon slot. | 0 destruct / round |
| **Light Guns** | $1$ | **$3.0\times$** (High precision) | $0.2$ mass / gun | High tracking precision against agile strike craft and missiles; rapid point defense. | 1 destruct / round |
| **Medium Guns** | $2$ | **$1.5\times$** (Moderate precision) | $0.4$ mass / gun | General-purpose fleet battery; balanced tracking and damage for destroyers and cruisers. | 1 destruct / round |
| **Heavy Guns** | $3$ | **$1.0\times$** (Close-range / large targets) | $0.6$ mass / gun | Heavy capital ship spinal mounts and siege cannons; massive kinetic impact against armored hulls. | 1 destruct / round |

### Active Battery Selection and Standby Modes

During combat encounters, a vessel's tactical fire control directs kinetic broadsides through the currently selected active battery:
- **Primary Battery**: Fire control is routed through the primary battery mount.
- **Secondary Battery**: Fire control is routed through the secondary battery mount.
- **Standby / Disarmed**: All kinetic batteries remain offline with zero offensive output (essential for unarmed transports, stealth vessels, or factories during retooling).
- **Empty Battery Fallback**: If the currently selected battery contains zero operational guns (either built without guns or reduced to zero by combat damage), tactical fire control treats the weapon system as offline—the ship cannot fire kinetic ordnance or retaliate.

Captains select the active battery using the `order` command:
```text
order <ship> primary [<salvo | max>]    # Activates primary battery (optional salvo cap)
order <ship> secondary [<salvo | max>]  # Activates secondary battery (optional salvo cap)
order <ship> none                       # Places kinetic weapons on standby
```

### Automated Retaliation and Salvo Limits

Warships can be integrated into automated fleet defense networks using standing retaliation orders:
- **Retaliation Toggle (`order <ship> retaliate on|off`)**: Enables or disables automated defensive counter-fire when struck by hostile fire.
- **Salvo Cap (`order <ship> salvo <guns | max>`)**: Regulates ammunition expenditure by capping the maximum number of guns fired per defensive volley (values above the active battery's operational gun count are clamped with a warning; `max` sets each ship to its full active battery without warnings).
- **Laser Retaliation (`order <ship> laser on <strength>`)**: Configures the vessel to return fire using combat lasers instead of kinetic guns (consuming $2.0\text{ fuel per strength point}$, requiring an operational propulsion crystal).

#### Retaliation Gating and Firepower Resolution
Defensive kinetic counter-fire resolves automatically before subsequent tactical commands:
1. **Operational Readiness**: The ship must be active and operational. Ships immobilized by radiation sickness cannot return fire.
2. **Mobility Prerequisite**: The ship must have a positive base propulsion speed ($> 0$), or be landed on a planetary surface. Unlanded orbital platforms and space stations in deep space cannot retaliate.
3. **Crew Staffing Constraint**: Standard warships require $1$ living crew member per active gun. Automated AI warships (such as Berserkers) and specialized strike craft (Fighters and Armored Fighting Vehicles) are exempt from this staffing limit.
4. **Effective Firepower**:
   $$\text{Defensive Counter-Fire} = \min\Big(\text{Programmed Salvo Limit}, \text{Active Battery Gun Count}, \text{Effective Crew Staffing}, \text{Stored Destruct Ammo}\Big)$$

### Combat Collateral Damage and Battery Depletion

Penetrating hostile fire inflicts critical subsystem damage and collateral casualties:
- **Collateral Probability**: For every hit that penetrates defensive armor, each carried colonist, troop, primary gun, and secondary gun faces an independent casualty risk:
  $$P(\text{Casualty or Gun Loss}) = \frac{\text{Inflicted Damage Percentage}}{100}$$
- **Battery Depletion & Caliber Degradation**: When collateral damage destroys the last remaining gun in a battery, its count reaches zero and its caliber automatically degrades to None. If the depleted battery was the active battery, the ship immediately loses its ability to return fire until repaired at a shipyard or switched to an alternate functional battery.

### Directed Energy Weapons and Munitions

In addition to kinetic gun batteries, vessels can mount specialized energy projection systems:
- **Combat Lasers**: Direct-fire optical beam weapons providing instantaneous, armor-piercing point defense and short-range interception.
- **Concentrated Energy Weapons (CEW)**: High-yield particle and plasma projectors with dedicated beam ratings and tunable focus ranges.
- **Destructive Munitions (Destruct)**: Physical kinetic warheads and explosive ordnance stored in cargo bays, consumed proportionally with each kinetic battery salvo and planetary bombardment strike.

### Naval Batteries vs. Planetary Defense Installations

A critical distinction in empire defense architectures is the separation between mobile naval systems and fixed planetary installations:
- **Naval Batteries**: Mobile ship-mounted weapon systems utilizing active battery switching and vessel-stored destruct munitions.
- **Planetary Defense Batteries**: Ground-based surface defensive installations permanently mounted across planetary sectors, defending colonies from landing assaults and returning retaliatory fire during orbital bombardment runs.

---

## 7. Point Defense, Interception, and Autonomous Combat

Planetary and naval engagements feature autonomous defensive networks, interceptor batteries, and automated orbital bombardment systems.

```mermaid
flowchart TD
    Target["Incoming Threat / Target Detected"] --> Type{"Engagement Type"}
    Type -->|"Hostile Missile or Mine"| ABM["Anti-Ballistic Missile (ABM)\nScan for unallied ordnance & intercept"]
    Type -->|Naval Intruder| Mine["Proximity Mine\nDetonate on unallied ships entering range"]
    Type -->|Orbital Bombardment| PDNCheck{"Are Planetary Defense\nNetworks (PDNs) Present?"}
    PDNCheck -->|Yes| Cancel["Bombardment Deterred\nCancel strike & alert commanding governor"]
    PDNCheck -->|No| Bombard["Berserker Orbital Strike\nPrioritize war targets & saturation bomb surface"]
```

### Planetary Defense Networks (PDNs) and Bombardment Deterrence
Planetary Defense Networks (PDNs) are specialized heavy defense installations stationed on planetary surfaces:
- **Strategic Deterrence**: The presence of any landed, active, online, unallied PDN on a planet blocks orbital bombardment, diverts incoming hostile missiles onto the PDN, and acts as an absolute strategic deterrent against automated Berserker saturation bombing. Automated bombardment runs are immediately aborted upon detecting active foreign surface PDNs.

### Autonomous Berserker Saturation Bombardment
Automated Berserker warships orbiting foreign planets execute tactical saturation bombardment against surface colonies:
- **Targeting Priority**:
  1. Active colonies belonging to empires with which the ship's empire is **at war**.
  2. Colonies belonging to a **specifically programmed target species**.
  3. Any unallied foreign colony on the planetary surface.
- **Bombardment Firepower**: Effective orbital strike power is determined by operational gun mounts, structural damage, and available destructive ordnance: $\text{Strike Power} = \min\left(\left\lfloor \text{Template Gun Mounts} \times \frac{100 - \text{Damage}}{100} \right\rfloor, \text{Stored Destruct Ammo}\right)$.
- **Sector Devastation & Retaliation**: The bombardment converts target sectors into nuclear wasteland, reduces planetary population, and expends destruct ammo. Defending surface batteries return retaliatory ground fire, and automated alert bulletins are dispatched to the planetary governors of all affected empires.

### Proximity Minefields
Proximity Mines are stationary spatial munitions deployed in star systems or planetary orbits:
- **Autonomous Detonation**: Mines continuously monitor local space for moving vessels. When an unallied vessel enters triggering range, the mine detonates its full destructive payload.
- **Alliance Safety**: Allied and coalition fleets sharing friendly diplomatic relations safely navigate through friendly minefields without triggering detonations.

### Anti-Ballistic Missile (ABM) Interception
ABM platforms provide automated point defense against incoming space-to-space ordnance:
- **Threat Identification**: ABM batteries continuously scan local orbital tracks for incoming missiles and drifting mines belonging to hostile or unallied empires.
- **Precision Interception**: Upon detecting hostile ordnance, the ABM fires interceptor rounds to neutralize the threat before it reaches target vessels, while sparing friendly missiles and allied torpedoes.

---

## 8. Imperial Power and the Galactic Census

During turn updates, active ships report their operational readiness to Imperial Intelligence and the Galactic Census:
- **Empire Power Ratings**: Active starships contribute directly to an empire's global strength rating based on hull count, propellant reserves, mineral stockpiles, carried destructive ordnance, colonist populations, and military troop strength.
- **Demographic Distribution**: Census reports aggregate vessel counts and carried populations across deep space corridors and localized star systems, reflecting imperial expansion across the galaxy.

---

## See Also
- [Ship Classes and Construction Catalog](ship_types.md)
- [Tactical Combat, Naval Gunnery, and Planetary Warfare](combat.md)
- [Interstellar Navigation, Propulsion, and Hyperspace Mechanics](navigation.md)
- [Stellar Mechanics, Spectral Classes, and Nova Lifecycles](stars.md)
- [Planetary Mechanics, Colonization, and Surface Topography](planets.md)
- [Planetary Simulation Engine and Sector Dynamics](planetary_simulation.md)
- [Governance, Capitals, and Imperial Administration](governance.md)
- [Imperial Economy, Planetary Stockpiles, and Technology Investment](economy.md)
- [Turn Simulation Lifecycle and Scheduling](turn_cycle.md)
- [Autonomous Machine AI, Von Neumann Probes, and Berserker Warships](von_neumann.md)
