# Interstellar Navigation, Propulsion, and Hyperspace Mechanics

## Overview

In **Galactic Bloodshed**, naval movement and logistics operate across nested spatial coordinate frames ranging from local planetary orbits and heliocentric star systems to interstellar deep space. Navigation encompasses sub-light impulse maneuvers, planetary gravity well launches and descents, parasite carrier transport, and faster-than-light (FTL) hyperspace jumps.

```mermaid
flowchart TD
    Nav["Naval Navigation Modes"] --> Impulse["Sub-Light Impulse Thrusters\nTactical Orbital Maneuvers & System Cruising"]
    Nav --> Grav["Gravity Well Operations\nPlanetary Surface Launch & Orbital Insertion"]
    Nav --> Carrier["Carrier Parasite Transport\nDocked Transport inside Flagship Hangars"]
    Nav --> FTL["Hyperspace Jump Drives\nCrystal-Mounted Interstellar FTL Transit"]
    Nav --> Optics["Tractor-Repulsor Beams\nGravitational Towing & Course Correction"]
```

---

## 1. Spatial Reference Frames and Orbital Hierarchy

Starships maneuver across four hierarchical reference frames:

```mermaid
flowchart TD
    Univ["Universe Scope (Deep Space)\nInterstellar Cartesian Grid [0, MaxX] x [0, MaxY]"] --> Star["Star System Scope\nHeliocentric Orbital Trajectory & System Position"]
    Star --> Plan["Planetary Scope\nLow Orbital Track or Surface Sector Grid"]
    Plan --> Carrier["Carrier Hangars\nParasite Docking inside Host Warship / Station"]
    Star --> Carrier
    Univ --> Carrier
```

| Reference Frame | Coordinate System | Navigational Scope & Permitted Actions |
| :--- | :--- | :--- |
| **Universe Scope** | Global Cartesian $(X, Y)$ | Interstellar deep-space transits, hyperspace jump corridors, deep-space sensor reconnaissance. |
| **Star System Scope** | Heliocentric coordinates $(x, y)$ | Interplanetary cruising between worlds, orbital patrol staging, solar space mirror alignment. |
| **Planetary Scope** | Low orbit track or surface grid $[x, y]$ | Orbital bombardment runs, ground troop deployments, resource ferrying, surface landings. |
| **Carrier Hangars** | Host ship hangar capacity | Fuel-free parasite transportation, fighter staging, automated probe deployment. |

> [!TIP]
> **Planetary Orbital Entrainment**: Planets move along heliocentric orbits according to Kepler's Third Law ($T^2 \propto r^3$) during each full turn update. Starships stationed in low planetary orbit are automatically shifted along the orbit with the planet, maintaining orbital lock without expending propellant. See [Planetary Mechanics](planets.md) for Keplerian formulas.

---

## 2. Dynamic Vessel Displacement and Mass Physics

Fuel consumption, launch thrust requirements, and hyperjump energy demands scale with a vessel's **total operational mass** ($`M_{\text{total}}`$):

$$\text{Mass}_{\text{total}} = \text{Base Hull Mass} + (\text{Fuel} \times 0.05) + (\text{Resources} \times 0.10) + (\text{Destruct} \times 0.15) + (\text{Crew} + \text{Troops}) \times M_{\text{race}} + \sum \text{Mass}_{\text{docked}}$$

```mermaid
flowchart LR
    Chassis["Base Hull Mass"] --> Sum["Total Operational Displacement\n(M_total)"]
    Cargo["Refined Minerals (0.10/unit) & Munitions (0.15/unit)"] --> Sum
    FuelTank["Propellant Reserves\n(0.05/unit)"] --> Sum
    Personnel["Living Colonists & Soldiers\n(Crew + Troops) * M_race"] --> Sum
    Hangars["Docked Parasite Craft\nSum of Docked Vessels"] --> Sum
    Sum --> Burn["Propellant Consumption\n& Gravity Well Lift Costs"]
```

- **Cargo & Munitions Weight**: Refined minerals add $0.10$ mass units per unit, and destructive munitions add $0.15$ mass units per unit.
- **Propellant Weight**: Liquid fuel reserves contribute $0.05$ mass units per fuel unit.
- **Living Biomass**: Colonist crew and carried soldiers contribute mass based on their biological species weight ($`M_{\text{race}}`$).
- **Single-Hull Mass vs. Fleet Nesting**: A vessel's standalone displacement (excluding docked parasite craft) constitutes its local operational mass. Docked craft carried inside internal hangar bays contribute their entire mass recursively to the carrier flagship.
- **Warp Crystals**: Strategic warp crystals carried in storage or mounted in drive cores possess zero displacement mass.

---

## 3. Sub-Light Impulse Propulsion and Tactical Maneuvers

During discrete movement segments, active vessels traverse tactical space using chemical, ion, or fusion thrusters:

### Impulse Engine Throttle ($0$ to $9$)
Vessels cruise at discrete engine speeds from $0$ (stationary) to $9$ (maximum sub-light velocity):
- Ordering `order <ships> speed <0..9>` accepts integer speed factors from `0` through `9` and rejects out-of-range values; if a vessel's hull maximum speed is lower than the requested value, the ship's speed is clamped to its hull maximum with a warning. Use `order <ships> speed max` to set each selected ship directly to its maximum rated speed without warnings.
- Slower vessels resolve movement earlier in the turn sequence, allowing faster interceptors and fighters to adjust trajectories.
- Setting course vectors $(dx, dy)$ with the `course` command directs the vessel along a continuous trajectory across planetary orbits or interplanetary space.

### Propellant Expenditure and Deep-Space Stranding
Impulse thrusters consume fuel during each movement segment proportional to engine speed, evasive maneuver state, and total vessel displacement:

$$\text{Fuel Burn}_{\text{segment}} = \frac{\text{EvadeMultiplier} \times \text{Speed} \times \text{Mass}_{\text{total}} \times 0.02}{\text{Segments}}, \quad \text{EvadeMultiplier} = \begin{cases} 0.5 & \text{normal cruise} \\ 1.0 & \text{evasive maneuvers (`evade`)} \end{cases}$$

- **Normal Cruise vs. Evasive Maneuvers (`evade`)**: During standard straight-line cruise, impulse thrusters burn fuel at half the maximum thruster rate ($\text{EvadeMultiplier} = 0.5$, historically written as $`0.5 \times (1 + \mathbb{I}_{\text{evade}})`$). Enabling evasive maneuvers (`order <ship> evade on`) doubles propellant consumption to the full $1.0\times$ base rate ($\text{EvadeMultiplier} = 1.0$) to power continuous jinking thrusters.
- **Deep-Space Stranding & Vessel Loss**: When a vessel lacks the propellant required for its next sub-light movement segment, it halts and transmits an out-of-fuel alert. If the vessel is stranded in interstellar deep space and is either a low-cost hull ($\text{Build Cost} \le 50$, such as an uncrewed space probe or light craft) or an automated Von Neumann machine or Berserker, it is permanently lost in deep space and destroyed. Higher-value capital vessels ($\text{Build Cost} > 50$) in deep space, as well as any vessel that exhausts its fuel within a star system or planetary orbit, survive intact and drift awaiting refueling or towing.

### Vessel Pursuit and Sensor Tracking (`destination #<ship>`)
A spaceborne vessel can be ordered to shadow and follow another target vessel (`order #<ship> dest #<target>`) provided:
1. The pursuing vessel is active and the target vessel is alive and not berthed inside a carrier hangar.
2. The target vessel belongs to the same empire, an allied empire, or lies within sensor tracking range:

$$R_{\text{track}} = 4.0 \times \log_{10}(\lfloor \text{Tech} + 1 \rfloor) \times \text{SystemSize}$$

---

## 4. Planetary Gravity Wells, Launch, and Landing

Transitioning between planetary surfaces and orbital tracks requires overcoming planetary gravity:

```mermaid
flowchart TD
    Surface["Landed on Planetary Surface"] --> Launch{"Execute Launch Command (launch / lift)\nFuel Reserves >= Escape Velocity Cost?"}
    Launch -->|Yes| LowOrbit["Ascend to Planetary Low Orbit\nDeduct Propellant & Clear Surface Grid"]
    Launch -->|No| Grounded["Insufficient Fuel\nVessel Remains Grounded"]
    
    LowOrbit --> Land{"Execute Land Command (land)\nTarget Surface Sector Bearing Room?"}
    Land -->|Yes| Touchdown["Descend & Touch Down on Sector\nDeduct Controlled De-Orbit Fuel"]
    Land -->|No| Abort["Sector Full or Invalid\nVessel Remains in Orbit"]
```

### Surface Lift-Off and Escape Velocity
Launching a vessel from a planetary surface into low orbit requires expending escape propellant proportional to the world's surface gravity ($g$) and total vessel displacement ($`M_{\text{total}}`$):

$$\text{Launch Fuel Cost} = \text{Gravity} \times \text{Mass}_{\text{total}} \times 0.18$$

- **Pre-Launch Fuel & AP Verification**: Fuel sufficiency ($`\text{Fuel}_{\text{ship}} \ge \text{Launch Fuel Cost}`$) is verified before deducting $1\text{ Star AP}$ or altering the vessel's surface coordinates. A vessel without sufficient escape propellant remains safely grounded on its sector with its action points intact.
- **Orbital Insertion Jitter**: Upon liftoff, the vessel ascends into low planetary orbit with a continuous randomized coordinate offset $\Delta x, \Delta y \in [-2.5, +2.5)$ ($`\pm D_{\text{land}} / 4`$, where $`D_{\text{land}} = 10.0`$) relative to the planet's center and marks the planet as explored.
- **Atmospheric Canister Deployment**: Launching a **Dust Canister** (`g`) or **Greenhouse Gas Canister** (`h`) from a planet surface or from a carrier in planetary orbit consumes the canister ship and records an active atmospheric effect on the planet lasting $80$ full turn updates. Canisters berthed inside a landed carrier deploy onto the planet surface unlaunched; canisters cannot be launched from carriers in star orbit or deep space.

### Planetary Landing Operations
Vessels equipped with atmospheric landing gear (`Land` capability) and maneuvering thrusters ($\text{Max Speed} > 0$) within landing range ($D \le 10.0$) can descend from low orbit to touch down on a specific surface sector $[x, y]$:
- **Pre-Descent Validation**: Orbital range ($D \le 10.0$) and sector coordinate bounds ($`0 \le x < X_{\max}, 0 \le y < Y_{\max}`$) are validated prior to deducting $1\text{ Star AP}$.
- **Controlled De-Orbit Burn**: Touchdown requires firing deceleration thrusters proportional to local surface gravity and total ship mass:

$$\text{Landing Fuel Cost} = \text{Gravity} \times \text{Mass}_{\text{total}} \times 0.0145$$

- **Hostile Surface Defense Fire**: Before touchdown, any enemy empire at war with the ship's owner that possesses planetary population, surface defense guns, and destructive munitions fires a defensive salvo of strength $\min(\text{Guns}, \text{Destruct})$ at the descending vessel. If the ship is destroyed during descent, the landing aborts.
- **Crash Landing & Impact Detonation**: A surviving vessel crashes on the target sector if either:
  1. **Propellant Exhaustion**: $`\text{Fuel}_{\text{ship}} < \text{Landing Fuel Cost}`$, or
  2. **Structural Failure**: The vessel is damaged ($\text{Damage}\% > 0$) and rolls $`d_{100} \le \text{Damage}\%`$ on $1\text{--}100$.
  When a vessel crashes, it is destroyed on impact and its onboard munitions detonate on the target sector with heavy-caliber bombardment force equivalent to $\text{round}(\text{Destruct} / 3)$, devastating surrounding surface sectors.
- **Gas Giant Hazards**: Gas giant worlds possess no solid surface; vessels cannot land on gas giants, though orbiting vessels can safely skim gas giant upper atmospheres to harvest free propellant during turn updates.

### Carrier Recovery, Surface Mothership Loading, and Mooring
Beyond planetary touchdowns, naval flight operations encompass berthing into host carriers and spaceborne mooring:

1. **Carrier Recovery (`land <craft> <#carrier>`)**:
   - Parasite craft maneuver into the internal hangar bay of an orbital carrier or station in the same orbital reference frame (planetary orbit, star orbit, or interstellar deep space).
   - **Prerequisites**: The parasite craft must be powered down (`off`), both ships must share the same orbital scope, and the carrier must have sufficient remaining hangar volume.
   - Proximity approach propellant depends on spatial separation and vessel displacement:

$$\text{Approach Fuel Cost} = 0.05 + \text{Distance} \times 0.025 \times \sqrt{\text{Mass}_{\text{craft}}}$$

   - Once berthed, the parasite craft enters the internal carrier scope, contributes its physical mass to the carrier, and consumes zero fuel during host transit.

2. **Planetary Surface Mothership Loading (`land <craft> <#mothership>`)**:
   - Surface vehicles (such as ground tanks, exploration buggies, and uncrewed probes) can be loaded into a landed mothership or mobile factory located in the **exact same surface sector**.
   - **Prerequisites**: The parasite craft must be powered down (`off`), the mothership must be landed in the identical sector, and the mothership must have sufficient remaining hangar volume.
   - **Fuel Cost**: Consumes $0.0\text{ propellant}$ (transferred via ground gantry cranes).

3. **Spaceborne Mooring (`dock <ship1> <ship2>`)**:
   - Symmetrically tethers two spaceborne vessels within docking range ($D \le 10.0$) in the same orbital frame for boarding assaults or cargo transfer.
   - Costs $0\text{ AP}$ in interstellar deep space and $1\text{ Star AP}$ in stellar or planetary orbit, burning maneuvering propellant:
     $$\text{Docking Fuel Cost} = 0.05 + 0.05 \times D \times \sqrt{\text{Mass}_{\text{ship}}}$$
   - Neither ship enters the other's hangar; both retain independent displacement and external orbital coordinates.
   - Decoupling (`undock` or `launch`) cleanly detaches both vessels without hazard.

4. **Hierarchical Debarkation Order (`launch`)**:
   - A parasite craft berthed inside a carrier cannot launch into independent orbit while its parent carrier is berthed inside a higher-tier vessel. The host carrier must launch or deploy first before subsidiary craft can debark.
   - Surface-only installations and ground vehicles without engines (speed rating $0$, such as Planetary Defense Networks, Space Ports, Government Centers, Factories, and Mech AFVs) can be deployed onto a planetary surface from a **landed** carrier, but cannot launch into space from an orbiting carrier.

---

## 5. Trip Planning, Propellant Projections, and the Flight Simulator

The `fuel` command (`fuel <ship> <destination>`) provides navigational projections for prospective interstellar voyages, orbital hops, and surface landings.

### The Rocket Equation Dilemma in Galactic Bloodshed
Navigators face a fundamental trade-off: **propellant has mass** ($0.05\text{ mass/unit}$). Loading excess fuel increases ship displacement, which escalates fuel burn during every sub-light movement segment and inflates surface escape costs:

```mermaid
flowchart TD
    AddFuel["Load Additional Fuel Tanks"] --> MassUp["Total Vessel Mass Increases (+0.05 / unit)"]
    MassUp --> BurnUp["Sub-Light Cruise Burn Increases\n(Speed * Distance * Mass / 1000)"]
    MassUp --> LaunchUp["Escape Velocity Cost Escalates\n(Gravity * Mass * 0.18)"]
    BurnUp --> NeedMore["Requires Even More Propellant!"]
    LaunchUp --> NeedMore
```

### Multi-Stage Flight Simulation
When issuing `fuel <ship> <destination>`, the flight computer executes a multi-segment simulation without altering the ship's current operational state:
1. **Lift-Off Stage**: If currently landed, calculates the required surface launch propellant ($`\text{Gravity} \times \text{Mass}_{\text{total}} \times 0.18`$, accounting for carried crew and troop mass $`M_{\text{race}}`$). If the vessel's fuel reserves are insufficient to overcome planetary gravity, the flight computer immediately aborts the simulation and warns that the ship cannot launch from the planet.
2. **Sub-Light Cruising Stage**: Simulates segment-by-segment thrust, tracking propellant depletion, mass reduction over time, and time-to-destination across continuous Cartesian coordinates.
3. **Deceleration & Insertion Stage**: Evaluates the deceleration required to match destination orbital velocity or system coordinates.
4. **Landing Stage**: If the destination is a planetary surface, computes the final descent propellant cost.
5. **Optimal Fuel Recommendation**: Computes the minimum necessary fuel load required to complete the journey, contrasting it against the vessel's current reserves to warn commanders of impending deep-space stranding.

---

## 6. Faster-Than-Light (FTL) Hyperspace Jump Drives

Interstellar travel between distant star systems is accomplished via crystal-powered **Hyperspace Jump Drives**.

```mermaid
flowchart TD
    Prep["1. FTL Requirements Check\nTech >= 50.0, Crystal Mounted & Hull Jump-Capable"] --> Charge["2. Pre-Charge Hyperdrive\nAccumulate Required Energy Charge"]
    Charge --> JumpOrder["3. Jump Order Issued (jump <X> <Y>)\nDesignate Interstellar Coordinates"]
    JumpOrder --> FuelCheck{"Fuel Reserves >= Jump Requirement?"}
    FuelCheck -->|Yes| FTLTransit["4. Execute Hyperspace Jump\nInstantaneous Transit across Interstellar Space"]
    FuelCheck -->|No| JumpFail["Insufficient Propellant\nJump Drive Shuts Down"]
    FTLTransit --> Arrive["5. Deep Space Arrival\nDrop out of Hyperspace at Destination Coordinates"]
```

### Hyperspace Capabilities and Prerequisites
A starship can execute FTL jumps only if it satisfies all of the following requirements:
1. **Technological Breakthrough**: The owning empire has achieved **Technology Level $50.0+$** (Hyperdrive Discovery).
2. **Jump-Capable Chassis**: The hull class supports hyperjump engines (e.g. Explorers, Destroyers, Cruisers, Battleships, Dreadnaughts, Carriers, Orbital Assault Platforms).
3. **Mounted Warp Crystal**: The vessel must have an active warp crystal mounted in its drive core.
4. **Pre-Charged Drive**: The hyperdrive must be pre-charged and primed before jump initiation.

### Jump Propellant Calculation and Drive Charging
The fuel required to open a hyperspace conduit scales with the Euclidean distance to the destination star ($`D_{\text{jump}}`$), the vessel's technology-scaled jump distance factor ($`D_{\text{fac}} = 200 \times (\text{Tech} + 100)`$), and the square root of total vessel mass:

$$D_{\text{jump}} = \sqrt{(X_{\text{dest}} - X_{\text{origin}})^2 + (Y_{\text{dest}} - Y_{\text{origin}})^2}$$

- **Crystal-Mounted Long-Range Jumps ($`D_{\text{jump}} > D_{\text{fac}}`$ with a mounted crystal)**:

$$\text{Jump Fuel Cost} = 5.0 \times \sqrt{\text{Mass}_{\text{total}}} \times \left(\frac{D_{\text{jump}}}{D_{\text{fac}}}\right)$$

- **Short-Range or Unmounted Jumps ($`D_{\text{jump}} \le D_{\text{fac}}`$ or without a mounted crystal)**:

$$\text{Jump Fuel Cost} = 5.0 \times \sqrt{\text{Mass}_{\text{total}}} \times \left(\frac{D_{\text{jump}}}{D_{\text{fac}}}\right)^2$$

- **Capacitor Charge Cycle**: Hyperspace jumps execute during full turn updates once the drive capacitor reaches the readiness threshold of $1$. Engaging jump orders (`order <ship> jump on`) on a crystal-mounted vessel immediately sets its capacitor charge to $1$ so it jumps on the next full turn update; an unmounted hyperdrive starts at $0$ charge, accumulates $+1$ charge on the first turn update, and jumps on the following turn update.

---

## 7. Astrogation Utilities: Astrometric Distance and Map Centering

### Astrometric Distance Calculation (`distance` / `dist`)
The `distance` command (`distance <from> <to>`) evaluates the Euclidean spatial separation between any two astrometric objects across continuous coordinate space:

- **Stars**: Measured using heliocentric global coordinates $`(X_s, Y_s)`$.
- **Planets**: Measured using absolute system coordinates $`X_p = X_s + x_p`$, $`Y_p = Y_s + y_p`$.
- **Ships**: Measured using the vessel's continuous universe position $(X, Y)$.
- **Security & Sensor Invisibility**: Probing distances to or from foreign vessels is strictly prohibited (`"Nice try."`), preventing players from triangulating enemy fleet movements in sensor shadow.
- **Euclidean Separation**:

$$D = \sqrt{(X_{\text{to}} - X_{\text{from}})^2 + (Y_{\text{to}} - Y_{\text{from}})^2}$$

### Map Centering (`center`)
The `center` command (`center [<star|planet>]`) resets the commander's global navigational map viewport to center on the designated explored star system or planet (or the current scope when omitted). Subsequent tactical displays and sector maps align with the targeted coordinates $`(X_s, Y_s)`$ (and the planet's system coordinates when targeting a planet). Attempting to center the map viewport on an unexplored star or planet (for mortal empires), a ship (`#ship`), or the unscoped universe root is rejected without changing the current centerpoint.

---

## 8. Automated Merchant Shipping Routes (`route`) and Surface AFV Maneuvers (`walk`)

### Automated Planetary Shipping Routes (`route`)
Each colonized planet supports up to $4$ independent automated merchant shipping route channels (`1` through `4`) per empire:
- **Landing-Capable Hull Requirement (`order #<ship> merchant <off|1..4>`)**: Only vessels equipped with planetary landing gear (`Land` capability) may be assigned to a merchant route (`1` through `4`, or `off` to disable); orbital-only hulls (such as Carriers, Habitats, Space Stations, and Orbital Assault Platforms) are rejected.
- **Activation, Explored Destinations, & Touchdown Sectors (`route <1..4> ...`)**: Route destinations (`route <1..4> <planet>`) must reference a star system and planet already explored by the empire, and landing coordinates (`route <1..4> land <x,y>`) must lie within the local planet's surface grid ($`0 \le x < X_{\max}, 0 \le y < Y_{\max}`$).
- **Safe De-Orbit & Lift-Off Safeguards (Zero Crash-Landings)**: When a merchant ship arrives within landing distance ($D \le 10.0$) of a planet whose corresponding route channel is active and whose landing sector $[x, y]$ is owned by the empire or unowned:
  1. If onboard fuel is below the controlled landing cost ($`\text{Fuel}_{\text{ship}} < \text{Gravity} \times \text{Mass}_{\text{total}} \times 0.0145`$), the vessel **aborts descent in low orbit** and clears its destination rather than crash-landing.
  2. Upon touchdown, automated cargo loading (`load`) runs before unloading (`unload`), transferring Fuel (`f`), Destruct (`d`), Resources (`r`), and Crystals (`x`) up to available ship hold capacity and colony reserves.
  3. If the route specifies a next-stop planet and remaining fuel covers surface liftoff ($`\text{Fuel}_{\text{ship}} \ge \text{Gravity} \times \text{Mass}_{\text{total}} \times 0.18`$), the ship launches to low orbit, sets its planet destination, and—when jumping to another star system on a hyperdrive-equipped hull—engages hyperdrive jump orders (capacitor charge $1$ if a warp crystal is mounted, $0$ otherwise). If fuel is insufficient to launch, the ship remains safely landed on the sector until refueled.

### Armored Fighting Vehicle (AFV) Surface Movement (`walk`)
Landed **Armored Fighting Vehicles** (`R`) traverse adjacent planetary surface sectors directly using the `walk <ship> <direction>` command (`1` Star AP, $1.0\text{ Fuel}$ per sector step):
1. **Terrain & Precondition Checks**: The AFV must be landed, crewed ($\text{Crew} > 0$), carry at least $1.0\text{ Fuel}$, and move onto a valid adjacent sector whose terrain condition is compatible with the owning race.
2. **AFV-vs-AFV Surface Duels**: If the destination sector contains non-allied landed AFVs with active retaliation strength, each defending AFV fires a conventional gun salvo at the advancing AFV and the advancing AFV retaliates using its pre-damage gun strength until one side is destroyed or exhausts its ammunition.
3. **Mechanized Assault on Sector Population**: If the advancing AFV survives any defending AFVs and the sector is owned by a foreign empire that does not share a **mutual bilateral alliance** with the AFV's owner, the AFV engages the defending civilians and troops in repeated mechanized ground combat rounds until either the sector population is wiped out (clearing sector ownership and synchronizing planetary demographics) or the AFV loses its offensive capability.
4. **Occupation**: Once the destination sector is friendly, mutually allied, or cleared of hostile ownership, the AFV advances onto the new coordinates and expends $1.0\text{ Fuel}$.

---

## See Also
- [Starships, Orbital Hierarchies, and Naval Mechanics](ships.md)
- [Ship Classes and Construction Catalog](ship_types.md)
- [Stellar Mechanics, Spectral Classes, and Nova Lifecycles](stars.md)
- [Planetary Mechanics, Colonization, and Surface Topography](planets.md)
- [Planetary Simulation Engine and Sector Dynamics](planetary_simulation.md)
- [Imperial Economy, Planetary Stockpiles, and Technology Investment](economy.md)
- [Tactical Combat, Naval Gunnery, and Planetary Warfare](combat.md)
- [Turn Simulation Lifecycle and Scheduling](turn_cycle.md)
