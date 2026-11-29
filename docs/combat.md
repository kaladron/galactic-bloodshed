# Tactical Combat, Naval Gunnery, and Planetary Warfare

## Overview

Warfare in **Galactic Bloodshed** spans high-velocity deep-space skirmishes, heliocentric fleet engagements, surface-to-orbit defense barrages, ground invasions, and devastating orbital bombardments. Combat operations range from automated perimeter defense nets and interceptor screens to coordinated multi-ship fleet battles and planetary sieges.

```mermaid
flowchart TD
    Combat["Combat Scenarios in Galactic Bloodshed"] --> Naval["Naval Fleet Combat\nKinetic Batteries, Lasers, CEWs & Missiles"]
    Combat --> Defensive["Automated Defense Networks\nRetaliation Fire, Escort Screening & ABMs"]
    Combat --> SurfaceOrbit["Planetary Surface Defense\nGround Batteries Firing on Orbiting Fleets"]
    Combat --> GroundWar["Planetary Invasions\nAssault Landers, Mech AFVs & Bunker Assaults"]
    Combat --> Siege["Orbital Bombardment\nSaturation Strikes & PDN Strategic Deterrence"]
```

---

## 1. Naval Weapon Systems and Battery Calibers

Starships mount a diverse array of kinetic guns, directed-energy beam weapons, and deployable space ordnance:

```mermaid
flowchart LR
    Weapons["Naval Weapon Suite"] --> Kinetic["Kinetic Batteries\nLight, Medium & Heavy Guns\nConsumes Destruct Ammo"]
    Weapons --> Beams["Directed-Energy Weapons\nOptical Lasers & CEW Plasma\nConsumes Fuel Propellant"]
    Weapons --> Ordnance["Guided Space Ordnance\nMissiles, Mines & ABM Batteries"]
```

### Kinetic Gun Calibers and Caliber Multipliers
Kinetic batteries fire high-velocity physical warheads stored in ship cargo holds. Each gun installation belongs to one of three caliber tiers, characterized by an integer caliber multiplier $K$:

| Caliber Designation | Caliber Multiplier ($K$) | Relative 50% Tracking Range ($c \propto 1/K$) | Displacement Mass | Kinetic Damage ($D \propto K$) | Optimal Fleet Role |
| :--- | :---: | :---: | :---: | :--- | :--- |
| **Light Guns** | $1$ | **$3.0\times$** (High precision) | $0.2$ / gun | Standard ($1\times$) | Anti-fighter screening, missile point defense, agile escorts. |
| **Medium Guns** | $2$ | **$1.5\times$** (Moderate precision) | $0.4$ / gun | Double ($2\times$) | Destroyer and cruiser line engagements, balanced broadsides. |
| **Heavy Guns** | $3$ | **$1.0\times$** (Close-range / large targets) | $0.6$ / gun | Triple ($3\times$) | Battleship spinal cannons, planetary siege batteries, dreadnoughts. |

All kinetic guns consume $1$ unit of stored destructive ordnance (`destruct`) per gun discharged in a volley.

### Directed-Energy Weapons (`fire` and `cew`)
Energy weapons draw power directly from the ship's fuel reserves ($2.0\text{ fuel per strength point}$) and require an operational crystal mounted in the drive core:
- **Combat Lasers**: Direct-fire optical beams delivering instantaneous, high-precision strikes. When equipped with optical focus lenses (`order <ship> focus`), lasers achieve enhanced pinpoint armor penetration.
- **Confined Energy Weapons (`cew <ship> <target> [<strength>]`)**: High-yield plasma and charged particle projectors that fire tunable beam discharges at a calibrated optimal targeting range. Unlike standard kinetic batteries or lasers that engage any target up to maximum range, a CEW strike requires the target to lie at the ship's calibrated focus distance and can target either spaceborne vessels or planetary surface sectors (`<x,y>`).
- **Crystal Overload Explosions**: Firing a crystal-mounted laser or CEW at strengths exceeding the hull's safe operating envelope ($\lfloor (1 - \text{Damage}/100) \times \text{Tech} / 4 \rfloor$) risks overheating and shattering the focus crystal. A crystal overload destroys the mounted crystal and can trigger a catastrophic internal core explosion that inflicts severe structural damage or destroys the firing ship outright.
- **Radiative Firing Mode**: Ships and mines configured to fire in radiative mode (`order <ship> radiative`, toggled back via `order <ship> explosive`) direct ionizing radiation into target hulls, disabling operational computers and inflicting severe radiation sickness on enemy crews without destroying the ship chassis.

### Guided Ordnance and Area Denial (`detonate`)
- **Guided Missiles (`^`)**: Self-propelled kinetic warheads that close with target ships at point-blank range ($`D_{\text{effective}} = 0`$) before detonating their destructive payload.
- **Proximity and Command-Detonated Space Mines (`!`)**: Area-denial munitions that either detonate autonomously when unallied vessels enter proximity or are triggered manually via `detonate <mine>` ($0\text{ AP}$). Upon detonation, a mine expends its full destructive payload against all vessels in the surrounding system or orbital track using radial blast attenuation ($`D_{\text{effective}} = D^2 / 200`$). If detonated in low planetary orbit, the blast also irradiates and devastates underlying planetary surface sectors.
- **Anti-Ballistic Missiles (ABM `&`)**: Point defense platforms that track and intercept incoming hostile missiles and mines before impact.

---

## 2. Engagement Dynamics, Ballistics, and Damage Resolution

During combat encounters, tactical fire control calculates hit probabilities, armor mitigation, and critical system damage:

```mermaid
flowchart TD
    Fire["Fire Order Executed (fire / cew)"] --> Range{"Distance <= Maximum Weapon Range?"}
    Range -->|No| Miss["Out of Range\nAttack Aborted"]
    Range -->|Yes| Prob["Calculate Hit Probability\nTech Ratio, Target Evasion & Displacement Size"]
    Prob --> Armor["Armor Mitigation & Penetration\nAbsorb Kinetic / Energy Yield"]
    Armor --> Critical["Critical Hit Evaluation\nSystem Damage: Weapons, Engines, Cargo or Hangar"]
    Critical --> Retal["Defending Ship & Escorts Check Retaliation"]
```

### Effective Distance and Weapon Range
Both the attacking and target vessels must be located within the same star system (in stellar orbit or planetary orbit/surface; vessels in interstellar deep space or berthed inside a carrier hangar cannot fire or be targeted by naval batteries). Action Points ($1\text{ Star AP}$ per firing ship) are deducted only when a valid attack executes.

Attacks succeed only if the target is within the maximum effective range of the active weapon system:

$$D = \sqrt{(x_{\text{target}} - x_{\text{attacker}})^2 + (y_{\text{target}} - y_{\text{attacker}})^2}$$

Maximum kinetic weapon range scales logarithmically with imperial scientific technology:

$$R_{\text{max}} = \frac{1}{2}\log_{10}(\text{Technology} + 2) \times \text{System Scale}$$

Targets positioned beyond $`R_{\text{max}}`$ cannot be engaged by kinetic batteries.

### Hit Probability and Combat Multipliers
The probability of scoring hits depends on relative scientific technology, attacker gunnery precision, target evasion throttling, target physical displacement size, and the weapon caliber multiplier $K$:
- **Effective 50% Hit Factor**: The tracking baseline where fire control achieves a $50\%$ hit probability scales inversely with caliber:
  $$c = \frac{a \times b}{K}$$
  where $a$ scales with fire control technology and target displacement profile ($`a \propto \text{Target Size}^{1/3}`$), and $b$ accounts for relative speeds and evasive maneuvering. Light guns ($K = 1$) maintain high tracking precision over longer effective baselines, while heavy spinal mounts ($K = 3$) require closer range or larger targets to ensure hits.
- Higher imperial technology provides superior fire control computers, increasing penetration odds.
- Small strike craft (such as Fighters and Shuttles) utilize agile thrusters to evade incoming heavy gun fire.
- Massive dreadnoughts and space stations present large target profiles, absorbing higher proportions of volleys.

### Critical System Hits, Structural Damage, and Collateral Attrition
Volleys penetrating defensive hull armor inflict structural destruction and internal subsystem devastation:
- **Structural Rupture**: Inflicts direct percentage damage scaled by penetrating hits and caliber multiplier $K$:
  $$\text{Damage} \propto \frac{\text{Base Weapon Damage} \times K \times \text{Penetrating Hits}}{\text{Target Hull Volume}}$$
  Accumulating $\text{Damage} \ge 100\%$ destroys the vessel.
- **Critical Subsystem Hits**: Penetrating heavy caliber rounds lower effective internal compartment protection, substantially increasing the odds of disabling hyperspace jump drives, rupturing fuel tanks, or destroying docked parasite craft.
- **Collateral Subsystem & Personnel Casualties**: Every penetrating hit inflicts collateral damage across living personnel and mounted gun batteries with probability:
  $$P(\text{Casualty or Gun Loss}) = \frac{\text{Inflicted Damage Percentage}}{100}$$
  Each carried colonist, troop, primary gun, and secondary gun is evaluated independently.
- **Battery Depletion & Caliber Reset**: When collateral damage destroys the last remaining gun in a battery, its count reaches zero and its caliber automatically resets to None. If the depleted battery was the ship's active battery, offensive kinetic fire and kinetic retaliation are immediately disabled until repaired.
- **Laser Safe-Power Clamping**: When a vessel armed with defensive laser fire sustains structural damage, its programmed laser retaliation strength is automatically clamped to the ship's maximum safe operating threshold ($\lfloor (1 - \text{Damage}/100) \times \text{Tech} / 4 \rfloor$) so damaged emitters do not overload.

---

## 3. Automated Retaliation and Escort Defense Networks

Warships can be integrated into automated fleet defense grids to ensure instantaneous counter-fire:

```mermaid
flowchart TD
    Attacker["Hostile Vessel Fires on Target Ship"] --> DefCheck{"Target Damaged & Retaliation Enabled?"}
    DefCheck -->|Yes| SelfRetal["Target Counter-Fires Immediately\nBased on Programmed Salvo Limit"]
    DefCheck -->|No| EscortCheck
    SelfRetal --> EscortCheck{"Allied Escort Ships Stationed with Protect Orders?"}
    EscortCheck -->|Yes| EscortRetal["Escort Warships Unleash Broadside Volleys\nSimultaneous Counter-Fire against Attacker"]
    EscortCheck -->|No| EndCombat["Engagement Concluded"]
    EscortRetal --> EndCombat
```

### Automated Retaliation and Salvo Limits
Captains program automated counter-fire using standing tactical orders:
- `order <ship> retaliate on|off`: Arms or disarms automated defensive counter-fire when struck by hostile fire.
- `order <ship> salvo <guns | max>`: Sets a ceiling on the number of guns fired per defensive volley (values above the active battery's operational gun count are clamped with a warning; `max` sets each ship to its full active battery without warnings).
- `order <ship> laser on <strength>`: Arms directed-energy retaliation using combat lasers and fuel reserves.

#### Retaliation Prerequisites and Firepower
When attacked, a defending warship evaluates automated counter-fire immediately before subsequent commands resolve:
1. **Operational Readiness**: The ship must be active and operational. Ships immobilized by radiation sickness cannot return fire.
2. **Mobility Prerequisite**: The ship must have a positive base propulsion speed ($> 0$), or be landed on a planetary surface. Unlanded orbital platforms and space stations in deep space cannot retaliate.
3. **Crew Staffing Constraint**: For standard warships, retaliation firepower cannot exceed living crew ($1$ crew member required per active gun). Strike craft (Fighters, AFVs) and robotic warships (Berserkers) are specifically exempt from this limit.
4. **Effective Kinetic Retaliation**:
   $$\text{Defensive Counter-Fire} = \min\Big(\text{Programmed Salvo Limit}, \text{Active Battery Gun Count}, \text{Effective Crew Staffing}, \text{Stored Destruct Ammo}\Big)$$
5. **Effective Directed-Energy Retaliation**:
   $$\text{Laser Counter-Fire} = \min\left(\text{Programmed Laser Strength}, \left\lfloor \frac{\text{Stored Fuel}}{2} \right\rfloor\right)$$
   Laser retaliation requires an operational focus crystal mounted in the propulsion drive.

When struck, the vessel immediately returns fire before subsequent tactical orders are executed.

### Escort Screening and Fleet Protection
Allied warships stationed in the same planetary or stellar orbit can be assigned to protect critical flagships, freighters, or carriers using `order <ship> protect <flagship>`:
- When the protected vessel sustains hostile fire, all active escort warships in the orbital sector immediately unleash coordinated broadside counter-volleys against the attacking vessel.
- Armored Fighting Vehicles (AFVs) on planetary surfaces are immune to naval escort retaliation.

---

## 4. Planetary Surface Defense, Ground Warfare, and Boarding Actions

Planetary defenses combine fixed surface batteries, mechanized ground forces, surface maneuvers, and amphibious boarding operations:

### Surface-to-Orbit Defense Batteries
Planets convert sector mobilization points into up to $20$ heavy surface gun batteries:

$$N_{\text{guns}} = \min\left(20, \left\lfloor \frac{\text{Total Mobilization Points}}{1000} \right\rfloor\right)$$

- **Defend Command**: Planetary governors command surface batteries to fire on enemy warships in orbit or intercept incoming assault landers during descent (`defend <planet> <target_ship>`).
- Surface batteries consume destructive ordnance from local colony stockpiles and fire medium-caliber volleys at point-blank range.

### Ground Movement and Maneuver Costs
Ground populations maneuver across adjacent planetary sectors using `move` (for civilians) and `deploy` (for military troops).
- **Directional Paths**: Movement commands accept multi-step compass paths (`h`, `j`, `k`, `l`, `y`, `u`, `b`, `n`) traversing toroidal east/west seams and polar boundaries.
- **Population Quantities**: Omitting the quantity moves the entire sector population. Passing a negative number $-N$ moves all but $N$ personnel.
- **Action Point (AP) Costs**: Tactical maneuver costs scale logarithmically with group size (using base movement cost multiplier $`K_{\text{move}} = 1`$), with an additional surcharge for assaulting foreign-occupied sectors:
  - **Civilian Movement (`move`)**:
    $$\text{AP} = K_{\text{move}} \times \left(\lfloor \ln(1 + \text{Personnel}) \rfloor + \text{Assault}\right) + 1$$
  - **Military Deployment (`deploy`)**:
    $$\text{AP} = K_{\text{move}} \times \left(\lfloor \log_{10}(1 + \text{Troops}) \rfloor + \text{Assault}\right) + 1$$
  where $\text{Assault} = 1$ when entering an enemy-occupied sector, and $0$ when traversing friendly or unowned territory.
- **Colonization and Abandonment**: Moving population into an unowned sector immediately colonizes it, claiming territory and adding mobilization points. Vacating all personnel from an origin sector abandons it, resetting sector ownership to neutral ($0$) and updating planetary records atomically.

### Ground Assault Resolution
When entering an enemy sector, troops or armed civilians execute a ground assault:
- **Mechanized Perimeter Defense**: Defending Armored Fighting Vehicles (AFVs `R`) in the target sector automatically open fire on advancing unallied forces before ground engagement resolves, expending up to $`\max(0, \lfloor \log_{10}(\text{Strength}_{\text{def}} + 1) \rfloor - 1)`$ units of destructive ordnance per exchange:
  - **AFV Combat Strength**:
    $$\text{Strength}_{\text{mech}} = 3.0 \times \text{Tech}_{\text{ship}} \times S_{\text{retal}} \times \frac{\text{Armor} + 1}{100} \times \frac{100 - \text{Damage}}{100} \times (1.0 + \text{Compatibility}_{\text{mech\_owner}}) \times M(\Delta \text{Morale})$$
  - **Ground Garrison Combat Strength against AFVs**:
    $$\text{Strength}_{\text{garrison}} = \frac{10 \times \text{Troops} \times \text{Fighters} + \text{Civilians}}{100} \times \frac{\text{Tech}_{\text{garrison}}}{100} \times (1.0 + \text{Compatibility}_{\text{garrison}}) \times (1.0 + \text{Defense}_{\text{terrain}}) \times M(\Delta \text{Morale})$$
    where $`M(\Delta \text{Morale}) = 0.5 + \frac{\arctan(\Delta \text{Morale} / 10{,}000)}{\pi}`$ is the arctangent morale multiplier.
  - Surviving ground troops immediately counter-attack the AFV; if the AFV exhausts its destructive ammunition ($`S_{\text{retal}} = 0`$), its defensive firepower drops to zero and counter-attacking troops can inflict up to $100\%$ structural damage.
- **Ground Assault Combat Strength Factors**: Attacker and defender combat strengths in sector-to-sector or landing assaults evaluate personnel count, military fighter ratings ($10\times$ civilian weight), environmental terrain compatibility, sector defensive fortification factors, and morale differentials:
  $$\text{Strength}_{\text{atk}} = \text{Personnel} \times \text{Fighters}_{\text{atk}} \times (\text{Military} \text{ ? } 10 : 1) \times (1.0 + \text{Compatibility}_{\text{atk}}) \times (1.0 + \text{Defense}_{\text{atk}}) \times M(\text{Morale}_{\text{atk}} - \text{Morale}_{\text{def}})$$
  $$\text{Strength}_{\text{def}} = (\text{Civilians}_{\text{def}} + 10 \times \text{Troops}_{\text{def}}) \times \text{Fighters}_{\text{def}} \times (1.0 + \text{Compatibility}_{\text{def}}) \times (1.0 + \text{Defense}_{\text{def}}) \times M(\text{Morale}_{\text{def}} - \text{Morale}_{\text{atk}})$$
- **Assault Victory**: If defending forces are eliminated and at least one attacker survives (or Metamorph attackers absorb fallen defenders), the attacker captures the sector.
- **Metamorph Flesh Absorption**: Species with the Metamorph genetic trait absorb fallen alien corpses:
  - Victorious metamorph attackers absorb random casualties as new citizens ($`\text{Absorbed} \in [0, \text{Defenders}_{\text{killed}}]`$).
  - Defending metamorphs that successfully repel an invasion absorb fallen attackers into their population.
- **Mutual Annihilation**: If all attacking personnel and all defending personnel perish in the exchange (and zero Metamorphs are absorbed), the sector becomes unowned wilderness.
- **Assault Repulse**: If defenders survive, surviving attackers retreat to their origin sector with reciprocal morale adjustments.

### Orbital Disembarkation Assaults (`unload`)
When a landed starship unloads civilian personnel (`c`) or military troops (`m`) onto a sector controlled by a foreign empire (`unload <ship> c|m <amount>`), the operation consumes $1$ Star AP and launches an immediate amphibious ground assault against the defending sector garrison:
- **Landing Craft Cover Bonus**: The landing craft's hull armor plating and structural integrity ($1.0 - \text{Damage}/100$) provide protective cover for the disembarking troops, pitted against the defender's terrain defense multiplier and environmental terrain affinity.
- **Diplomatic & Linguistic Contact**: Both empires gain $+5\%$ mutual translation knowledge (up to $100\%$).
- **Sector Capture, Mutual Annihilation & Biomass Absorption**: If all defenders are eliminated and at least one attacker (or absorbed Metamorph) survives, the disembarking force captures the sector; if both sides suffer total annihilation, the sector reverts to unowned wilderness. Planetary demographic summaries resynchronize atomically.
- **Repulsed Disembarkation**: If the defending garrison holds the sector, surviving attackers retreat back aboard the landing craft (restoring ship crew and troop mass), while defending Metamorphs absorb fallen attackers.

### Amphibious Boarding Operations and Ship Capture
Landed starships are vulnerable to boarding operations executed from the host sector via the `capture` command (`capture <ship> [<boarders>] [civilians|military]`):

```mermaid
flowchart TD
    Capture["Boarding Order Issued (capture)"] --> Valid{"Landed on Controlled Sector &\nPlanet Not Enslaved?"}
    Valid -->|No| Reject["Operation Rejected"]
    Valid -->|Yes| CrewCheck{"Does Target Ship Have Living Crew?"}
    
    CrewCheck -->|Yes| CrewCombat["Hand-to-Hand Hull Combat\nAttacker Boarding Strength vs Ship Defense Strength"]
    CrewCombat --> Damage["Mutual Casualties & Collateral Ship Damage\n(Risk of Hull Breach / Destruction)"]
    Damage --> Breached{"All Defending Crew Eliminated?"}
    Breached -->|No| Retreat["Boarders Repulsed\nSurvivors Return to Sector"]
    Breached -->|Yes| TakeShip
    
    CrewCheck -->|No| BoobyCheck{"Ship Rigged with Destruct Ammo?"}
    BoobyCheck -->|Yes| BoobyTrap["Booby Trap Detonation!\nBlast Casualties & Hull Damage"]
    BoobyCheck -->|No| TakeShip["Ship Captured!\nOwnership Transferred to Conqueror"]
    BoobyTrap --> HullIntact{"Ship Survives Blast?"}
    HullIntact -->|Yes| TakeShip
    HullIntact -->|No| ShipDestroyed["Ship Destroyed in Detonation"]
    
    TakeShip --> CrewTransfer["Boarders Crew the Ship up to Capacity\nExcess Boarders Return to Sector Surface"]
```

#### Boarding Combat Resolution
1. **Prerequisites**: Target ship must be landed on a planet sector owned by the boarding player. Boarding is prohibited on worlds enslaved by foreign empires.
2. **Boarding Strength**:
   $$\text{Strength}_{\text{atk}} = \text{Boarders} \times (\text{Military} \text{ ? } (\text{Fighters} \times 10) : 1) \times 0.01 \times \text{Tech}_{\text{atk}} \times (\text{Preference}_{\text{terrain}} + 0.01) \times (\text{Defense}_{\text{terrain}} + 1.0) \times M(\text{Morale}_{\text{atk}} - \text{Morale}_{\text{def}})$$
3. **Ship Defensive Strength**: Defending crew leverage internal ship bulkheads, armor plating, and ship systems:
   $$\text{Strength}_{\text{def}} = (\text{Crew}_{\text{civ}} + \text{Crew}_{\text{mil}} \times 10 \times \text{Fighters}_{\text{def}}) \times 0.01 \times \text{Tech}_{\text{def}} \times (\text{Armor}_{\text{eff}} + 0.01) \times 0.01 \times (100 - \text{Damage}) \times M(\text{Morale}_{\text{def}} - \text{Morale}_{\text{atk}})$$
4. **Casualties and Collateral Hull Damage**: Both boarding parties and defending crews suffer proportional casualties. Internal firefights inflict up to $25\%$ collateral structural damage on the vessel, risking hull destruction if damage reaches $100\%$.
5. **Booby Traps on Crewless Vessels**: Unmanned robot craft or abandoned vessels storing destructive munitions trigger internal anti-tamper booby traps, rolling a uniform random explosion severity in $[0, 10 \times \text{Destruct}]$ capped at $100\%$:
   $$\text{Explosion Severity} = \min(100, \operatorname{Uniform}(0, 10 \times \text{Destruct}))$$
   Each boarder faces a percentage chance equal to the explosion severity of being killed in the blast, and the vessel sustains equal structural damage.
6. **Vessel Seizure, Mutual Annihilation & Crew Integration**:
   - If defending crew is eliminated, the hull survives, and at least one boarder survives, the vessel transfers to the conqueror. If all defending crew and all boarders perish in the firefight or booby-trap blast, the uncrewed vessel remains with its original owner.
   - Surviving boarders crew the ship up to operational berthing capacity, with excess personnel returning to the planetary sector.
   - Planetary population totals and sector garrison counts decrement accurately to reflect personnel transferred into space and casualties sustained.
   - All docked parasite craft at any hangar nesting depth transfer recursively to the new owner and governor.

### Spaceborne Boarding Assaults (`assault`)
Warships operating in deep space, star orbit, or planetary orbit can execute spaceborne boarding assaults against hostile vessels within docking range ($D \le 10.0$) via `assault <ship> <target> [<boarders>] [civ|mil]`:
- **Maneuvering Fuel & Action Point Cost**: Executing an assault consumes $1$ Action Point (universe AP in deep space, star AP in orbit) and burns maneuvering propellant:
  $$\text{Fuel Burn} = 0.05 + 0.05 \times D \times \sqrt{\text{Mass}_{\text{attacker}}}$$
- **Defensive Fire Phase**: Before boarding airlocks link, the target vessel fires an automated defensive volley against the approaching attacker using either its active kinetic gun battery (if loaded with destructive ordnance) or its armed combat lasers (if equipped with a mounted crystal and propellant). If either ship is destroyed during defensive fire, the boarding operation terminates immediately.
- **Moored Vessel Decoupling**: If the target ship is spaceborne-moored alongside a partner vessel, the assault automatically decouples the mooring tether before boarding combat begins. (Landed ships and parasite craft inside carrier hangars cannot be space-assaulted.)
- **Boarding Combat & Booby Traps**: Boarding parties fight defending crews with proportional casualties and collateral hull damage (up to $25\%$ structural damage per side). If both the defending crew and all boarding personnel perish, the uncrewed target vessel remains with its original owner. Unmanned robot craft rigged with destructive ordnance detonate internal booby traps against the boarding ship:
  $$\text{Booby Trap Damage} = \min(100, \operatorname{Uniform}(0, 10 \times \text{Destruct}))$$
  inflicting direct hull damage on the attacking vessel.

---

## 5. Orbital Bombardment and Strategic Deterrence

Warships stationed in planetary orbit can execute tactical orbital bombardment against enemy surface colonies:

```mermaid
flowchart TD
    Ship["Warship in Low Planetary Orbit"] --> PDNCheck{"Are Hostile Point Defense\nNetworks (PDNs) Active on Planet?"}
    PDNCheck -->|Yes| Abort["BOMBARDMENT DETERRED!\nPDN Shields Abort Strike & Alert Defending Empire"]
    PDNCheck -->|No| Strike["Execute Orbital Bombardment\nTarget Hostile Sectors & Military Bases"]
    
    Strike --> Devastate["Sector Devastation\nPopulations Eliminated & Land Turned to Wasteland"]
    Strike --> RetalFire["Defending Surface Batteries Return Retaliatory Ground Fire"]
```

### Orbital Bombardment Firepower and Blast Geometry
Effective orbital bombardment power (`bombard <ship> [<x,y> [<strength>]]`) is bounded by the ship's maximum retaliation strength (either active gun battery count or armed laser strength, clamped by stored destructive ordnance or half of stored fuel) and costs $1$ Star AP per firing ship:
- **Blast Radius**: A bombardment strike of strength $S$ affects all planetary sectors within cylindrical Euclidean distance (east-west wrapping with bounded polar latitude):
  $$r = 0.4 \times S$$
  If target coordinates `<x,y>` are omitted, a random sector on the planet is targeted.
- **Distance-Attenuated Sector Damage Factor**: Each sector at distance $d \le r$ from ground zero sustains a blast intensity factor:
  $$\text{Factor}(d) = \frac{0.3 \times S \times K}{d + 1}$$
  where $K \in \{1, 2, 3\}$ is the active gun caliber multiplier ($K = 1$ for armed combat lasers).
- **Landed Armored Fighting Vehicles (AFVs)**: Landed AFVs (`R`) can bombard only adjacent sectors ($\max(|dx|, |dy|) \le 1$), bypass Planetary Defense Network deterrence, and are immune to surface-to-orbit gun and orbital fleet retaliation.

### Surface Devastation, Nuclear Fallout, and Retaliation
- **Civilian & Entrenched Troop Casualties**: Civilian populations draw bombardment casualties uniformly from $\left[0, \left\lfloor \frac{\text{Factor}(d)}{10} \times P_{\text{civ}} \right\rfloor\right]$, halved on plated sectors and clamped to $P_{\text{civ}}$. Entrenched military troops are sheltered from bombardment casualties unless the local blast intensity exceeds five times the sector's natural terrain defense bonus:
  $$\text{Factor}(d) > 5.0 \times \text{Defense}_{\text{terrain}}$$
  Above that threshold, troop casualties are drawn uniformly from $\left[0, \left\lfloor \frac{\text{Factor}(d)}{20} \times P_{\text{mil}} \right\rfloor\right]$, halved on plated sectors and clamped to $P_{\text{mil}}$.
- **Terraforming Stripping**: High-intensity blasts ($\text{Factor}(d) \ge 5.0$) have a $1$-in-$11$ chance of stripping surface terraforming or plating back to the sector's underlying geological type if a random roll ($[0, 6]$) equals or exceeds $`\text{Defense}_{\text{terrain}}`$.
- **Wasteland Conversion & Fallout**: Sectors where $\operatorname{round}(\text{Factor}(d))$ exceeds terrain fortification times a random roll ($[0, 10]$) are converted into radioactive wasteland (`%`), eliminating civilian populations and increasing planetary atmospheric toxicity:
  $$\Delta \text{Toxicity} = (100 - \text{Toxicity}) \times \frac{N_{\text{destroyed}}}{N_{\text{total\_sectors}}}$$
- **Surface-to-Orbit & Orbital Protector Retaliation**: Whenever an orbital bombardment destroys one or more sectors ($`N_{\text{destroyed}} > 0`$) on an unenslaved planet, every empire whose sectors were devastated immediately fires its planetary surface defense batteries ($\min(\text{Guns}, \text{Destruct})$) back at the bombarding vessel, followed by counter-fire from all active ships in orbit configured with planetary protection orders (`order <ship> protect`).

### Planetary Defense Networks (PDNs) and Strategic Deterrence
Planetary Defense Networks (PDNs `P`) are heavy defensive grid installations stationed on planetary surfaces:
- The presence of any landed, active, online, unallied PDN on a world blocks orbital bombardment from spaceborne warships (`Target has planetary defense networks`) without deducting Action Points, diverts incoming hostile missiles onto the PDN, and acts as an **absolute strategic deterrent** against automated Berserker saturation strikes.

---

## See Also
- [Starships, Orbital Hierarchies, and Naval Mechanics](ships.md)
- [Ship Classes and Construction Catalog](ship_types.md)
- [Planetary Mechanics, Colonization, and Surface Topography](planets.md)
- [Planetary Simulation Engine and Sector Dynamics](planetary_simulation.md)
- [Governance, Capitals, and Imperial Administration](governance.md)
- [Autonomous Machine AI, Von Neumann Probes, and Berserker Warships](von_neumann.md)
- [Turn Simulation Lifecycle and Scheduling](turn_cycle.md)
