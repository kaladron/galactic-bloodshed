# Ship Classes, Technical Specifications, and Construction Catalog

## Overview

In **Galactic Bloodshed**, an empire's starfleet encompasses 47 distinct vessel and installation classes, ranging from light exploratory probes and planetary terraformers to massive fleet carriers, mobile factories, orbital fortresses, and ground defense fortifications.

Each vessel class is defined by standard baseline characteristics:
- **Classification Letter**: A unique single-character symbol identifying the vessel on tactical maps, system sensor sweeps, and order rosters.
- **Technology Requirement**: The minimum imperial scientific technology level ($\text{tech}$) required to design and manufacture baseline vessels of that class.
- **Construction Cost**: The base currency expenditure required to commission the hull.
- **Builder Capabilities & Shipyard Requirements**: Where the vessel can be constructed (planetary surface, mobile orbital factories, habitat bays, warship hangars).
- **Physical Specifications**: Structural hull armor, impulse engine throttle, propellant capacity, resource cargo hold, destructive munition storage, crew complement, and kinetic/laser gun batteries.
- **Operational Capabilities**: Atmospheric landing, hyperjump drives, warp crystal mounting, starport trade hubs, self/fleet repair, and economic maintenance costs.

---

## 1. Classification & Fleet Summary

```mermaid
flowchart TD
    Fleet["Starfleet & Installations (47 Classes)"] --> Explore["Exploration & Colonization\nSpore Pod (p), Shuttle (s), Explorer (e), Probe (:)"]
    Fleet --> Combat["Warships & Ordnance\nFighter (f), Destroyer (d), Cruiser (C), Interceptor (I),\nBattleship (B), Dreadnaught (D), Carrier (X), Mine (+), Missile (^)"]
    Fleet --> Logistics["Logistics & Assault\nCargo Ship (c), Tanker (t), Lander (L)"]
    Fleet --> Orbital["Orbital Stations & Bastions\nHabitat (H), Station (S), OAP (O), Space Port (J),\nSpace Mirror (M), AVPM ([), Mind Control Laser* (l)"]
    Fleet --> Surface["Planetary Facilities & Defense\nFactory (F), Weapons Plant (W), Gov Center (@), Quarry (q),\nDome (Y), Bunker (b), GRL (G), PDN (P), ABM (&), AFV (R)"]
    Fleet --> Geo["Geoengineering, Science & Autonomous AI\nTerraform (T), Atm. Processor (a), Canisters (g, h, w), Plow (K),\nTelescopes (=, \\), T-R Beam* (-), VN (v), Berserker (V)"]
```

*(Classes marked with `*` are unimplemented 1989 design stubs retained in the ship catalog.)*

---

## 2. Reconnaissance, Exploration & Colonization

These vessels form the vanguard of imperial expansion, establishing initial orbital presence and mapping uncharted star systems.

| Class | Letter | Tech Req | Cost | Armor | Speed | Fuel | Cargo | Destruct | Crew | Guns | Laser Mount | Capabilities |
| :--- | :---: | :---: | :---: | :---: | :---: | :---: | :---: | :---: | :---: | :---: | :---: | :--- |
| **Spore Pod** | `p` | 0 | 1 | 0 | 2 | 20 | 0 | 0 | 1 | 0 | No | Land, Repair, No Maint |
| **Shuttle** | `s` | 10 | 2 | 0 | 4 | 20 | 25 | 2 | 10 | 1 (L) | No | Land, Mod, Maint |
| **Explorer** | `e` | 40 | 2 | 1 | 6 | 35 | 10 | 15 | 5 | 5 (M) | Yes | Land, Hyper, Crystal, Mod, Maint |
| **Space Probe** | `:` | 150 | 10 | 0 | 9 | 20 | 0 | 0 | 0 | 0 | No | Land, Unmanned, Built in Warships/Stations |

### Tactical Notes
- **Spore Pod (`p`)**: Inexpensive, self-repairing colony seed craft. Requires zero technology and incurs no maintenance. Ideal for early-game expansion and depositing pioneer populations on habitable worlds.
- **Shuttle (`s`)**: Light, general-purpose utility craft for ferrying initial colonists and small resource packages between orbital stations and planetary surfaces.
- **Explorer (`e`)**: Premier long-range interstellar scout. Equipped with hyperjump drives, crystal mounting racks, and high sub-light speed to rapidly survey distant systems.
- **Space Probe (`:`)**: Fast, automated robotic reconnaissance vehicle. Uncrewed yet exploration-capable; built inside warship hangars or space stations for deep space telemetry sweeps.

---

## 3. Warships and Fleet Combatants

The primary combat arm of the navy, ranging from swarm strike craft to super-capital battle line flagships.

| Class | Letter | Tech Req | Cost | Armor | Speed | Fuel | Cargo | Destruct | Crew | Guns | Caliber | Laser Mount | Capabilities |
| :--- | :---: | :---: | :---: | :---: | :---: | :---: | :---: | :---: | :---: | :---: | :---: | :---: | :--- |
| **Fighter Group** | `f` | 100 | 1 | 2 | 9 | 10 | 0 | 40 | 1 | 20 | M / L | Yes | Hyper, Crystal, CEW, Mod, Maint |
| **Destroyer** | `d` | 100 | 5 | 3 | 6 | 80 | 110 | 120 | 15 | 15 | M / M | Yes | Hyper, Crystal, CEW, Mod, Maint |
| **Cruiser** | `C` | 150 | 10 | 5 | 6 | 120 | 165 | 300 | 20 | 20 | H / M | Yes | Hyper, Crystal, CEW, Mod, Maint |
| **Interceptor** | `I` | 150 | 15 | 3 | 6 | 200 | 110 | 120 | 20 | 20 | M / M | Yes | Hyper, Crystal, CEW, Mod, Maint |
| **Battleship** | `B` | 200 | 20 | 7 | 6 | 200 | 235 | 400 | 30 | 30 | H / M | Yes | Hyper, Crystal, CEW, Mod, Maint |
| **Dreadnaught** | `D` | 300 | 40 | 10 | 6 | 500 | 500 | 500 | 60 | 60 | H / M | Yes | Hyper, Crystal, CEW, Mod, Maint |
| **Carrier** | `X` | 250 | 30 | 5 | 4 | 1000 | 600 | 800 | 30 | 30 | H / M | Yes | 200 Hangar, Hyper, Crystal, Repair, Maint |
| **Space Mine** | `+` | 50 | 30 | 1 | 2 | 20 | 0 | 25 | 0 | 0 | — | No | Switch, Proximity Detonation, No Maint |
| **Missile** | `^` | 50 | 5 | 0 | 6 | 5 | 0 | 10 | 0 | 0 | — | No | Switch, Guided Kinetic Ordnance, No Maint |

### Tactical Notes
- **Gun Calibers**: Heavy ($H=3$), Medium ($M=2$), Light ($L=1$). Combat damage scales directly with gun caliber and active battery power.
- **Fighter Group (`f`)**: Fast, carrier-borne strike craft with high sub-light velocity ($9$) and heavy concentrated firepower relative to hull displacement.
- **Carrier (`X`)**: Mobile naval base boasting a $200$-capacity parasite craft hangar. Carries extensive fuel/ammo reserves and provides fleet repair capabilities.
- **Battleship (`B`) & Dreadnaught (`D`)**: Heavy armored battle line vessels designed for fleet-to-fleet slugfests and planetary siege operations.
- **Space Mine (`+`)**: Deployable perimeter area-denial munition that triggers on unallied ships entering proximity.

---

## 4. Logistics, Cargo & Planetary Assault

Logistical vessels sustain distant colonies, supply combat fleets with fuel and ammunition, and spearhead surface invasions.

| Class | Letter | Tech Req | Cost | Armor | Speed | Fuel | Cargo | Destruct | Crew | Guns | Capabilities |
| :--- | :---: | :---: | :---: | :---: | :---: | :---: | :---: | :---: | :---: | :---: | :--- |
| **Cargo Ship** | `c` | 100 | 10 | 2 | 4 | 1000 | 1000 | 1000 | 100 | 10 (L) | Land, Hyper, Crystal, Mod, Maint |
| **Tanker** | `t` | 100 | 10 | 2 | 4 | 5000 | 200 | 200 | 10 | 10 (L) | Land, Hyper, Crystal, Mod, Maint |
| **Lander** | `L` | 150 | 50 | 7 | 2 | 100 | 100 | 200 | 500 | 10 (H) | Land, Hyper, Crystal, 500 Troops, Mod, Maint |

### Tactical Notes
- **Cargo Ship (`c`)**: Standard bulk freighter carrying $1000$ mineral resources for planetary development and shipyard construction.
- **Tanker (`t`)**: Dedicated liquid propellant transport holding up to $5000$ fuel units for fleet refueling and deep-space staging depots.
- **Lander (`L`)**: Heavily armored planetary assault transport capable of landing $500$ ground soldiers directly onto enemy sectors under heavy defensive fire.

---

## 5. Space Stations & Orbital Bastions

Large orbital structures acting as regional command centers, industrial shipyards, trade hubs, and planetary defenses.

| Class | Letter | Tech Req | Cost | Armor | Speed | Fuel | Cargo | Destruct | Crew | Guns | Capabilities |
| :--- | :---: | :---: | :---: | :---: | :---: | :---: | :---: | :---: | :---: | :---: | :--- |
| **Habitat** | `H` | 100 | 50 | 3 | 4 | 2000 | 5000 | 500 | 2000 | 20 (M/L) | Starport, Repair, Switch, 2000 Popn, Shipyard |
| **Station** | `S` | 100 | 10 | 1 | 4 | 2000 | 5000 | 250 | 50 | 20 (M) | Starport, Repair, Defense Depot |
| **Ob Asst Pltfrm** | `O` | 200 | 40 | 5 | 4 | 2000 | 1400 | 1000 | 200 | 50 (H/M) | Hyper, Crystal, CEW, Laser Mount, Repair |
| **Space Port** | `J` | 0 | 50 | 3 | 0 | 0 | 0 | 0 | 100 | 0 | Starport, Trade & Commerce Hub, Maint |
| **Space Mirror** | `M` | 100 | 100 | 0 | 2 | 20 | 200 | 10 | 5 | 1 (L) | Focused Solar Beam / Terraforming |
| **Mind Control Lsr** | `l` | 350 | 50 | 1 | 4 | 100 | 25 | 0 | 2 | 0 | *Unimplemented 1989 design stub* |
| **AVPM Transporter** | `[` | 200 | 300 | 0 | 0 | 1000 | 1000 | 1000 | 100 | 0 | Switch, Matter Transporter |

### Tactical Notes
- **Habitat (`H`)**: Massive space colony housing up to $2000$ colonists in orbit. Acts as an operational starport and internal shipyard capable of manufacturing factories, orbital stations, and support craft. Automatically scoops $+200.0\text{ fuel}$ per update when orbiting gas giants.
- **Space Port (`J`)**: Essential planetary infrastructure for market bidding, merchant shipping, commodity trading, and off-world exports.
- **Space Mirror (`M`)**: Orbiting solar reflector array operating within its current star system. When aimed at a planet with configured intensity $\in [0, 100]$, it redirects stellar energy to raise atmospheric temperature ($`\Delta T = \text{round}\!\left((1 - 0.01 \times \text{Damage}) \times I_{\text{effective}}\right)`$). It can also be aimed at hostile vessels in the same system as a thermal weapon or aimed at its host star to increase stellar instability toward nova collapse.
- **Orbital Assault Platform (`O`)**: Formidable heavy fortress armed with $50$ heavy guns and concentrated energy weapons. Stationed in planetary orbit, it enables the `enslave` command and projects an orbital intimidation aura that gives a $50\%$ chance to suppress slave revolts and halves master-sector destruction when revolts occur.

---

## 6. Planetary Facilities & Surface Fortifications

Fixed surface installations constructed on planetary sectors to govern populations, extract resources, fabricate weapons, and repel ground invasions.

| Class | Letter | Tech Req | Cost | Armor | Cargo | Fuel | Crew | Guns | Capabilities |
| :--- | :---: | :---: | :---: | :---: | :---: | :---: | :---: | :---: | :--- |
| **Factory** | `F` | 0 | 20 | 0 | 50 | 0 | 20 | 0 | Ship Construction Shipyard, Switch, Repair |
| **Weapons Plant** | `W` | 0 | 20 | 5 | 500 | 500 | 20 | 0 | Munitions Fabrication, Ammo Depot |
| **Govrnmnt. Center** | `@` | 0 | 500 | 20 | 500 | 1000 | 10 | 10 (L) | Imperial Capital, Starport, Governance, 20 Armor |
| **Quarry** | `q` | 0 | 10 | 1 | 0 | 200 | 50 | 0 | Automated Mineral Extraction |
| **Dome** | `Y` | 10 | 10 | 1 | 100 | 0 | 20 | 0 | Consumes resources to upgrade sector efficiency toward 100% |
| **Bunker** | `b` | 10 | 100 | 15 | 100 | 100 | 100 | 0 | Heavy Ground Fortification, 100 Troops, 20 Hangar |
| **Gamma Ray Laser** | `G` | 100 | 30 | 3 | 50 | 0 | 40 | 20 (L) | Surface-to-Orbit Defensive Battery, Radiation Mode |
| **Planet Def Net** | `P` | 200 | 100 | 10 | 50 | 0 | 50 | 20 (H) | Automated Orbital Defense Shield / Berserker Deterrent |
| **ABM Battery** | `&` | 100 | 50 | 5 | 5 | 0 | 5 | 5 (L) | Anti-Ballistic Missile Interception |
| **Mech AFV** | `R` | 50 | 20 | 2 | 5 | 20 | 1 | 2 (L) | Armored Fighting Vehicle for Ground Assault |

### Tactical Notes
- **Government Center (`@`)**: Administrative capital of a world. Required to establish governors, collect taxation, and coordinate sector development. Boasts heavy $20$ armor.
- **Factory (`F`) & Weapons Plant (`W`)**: Industrial foundation of naval power. Factories build and repair vessels; Weapons Plants manufacture destruct crystals and missiles.
- **Planet Defense Net (`P`)**: Critical late-game defense network. Protects surface colonies and acts as an absolute strategic deterrent against automated Berserker orbital strikes.
- **ABM Battery (`&`)**: Intercepts incoming hostile space missiles and proximity mines before impact.

---

## 7. Geoengineering & Environmental Modification

Specialized terraforming equipment used to alter planetary atmospheres, adjust temperatures, and convert hostile wastelands into thriving biospheres.

| Class | Letter | Tech Req | Cost | Speed | Fuel | Cargo | Crew | Capabilities & Environmental Effects |
| :--- | :---: | :---: | :---: | :---: | :---: | :---: | :---: | :--- |
| **Terraform Device** | `T` | 50 | 20 | 4 | 200 | 40 | 20 | General planetary terraforming & sector conditioning |
| **Atmosph Processor** | `a` | 80 | 20 | 0 | 200 | 0 | 10 | Shifts 8 atmospheric gas percentages toward racial preferences |
| **Dust Canister** | `g` | 40 | 10 | 1 | 1 | 0 | 0 | Atmospheric aerosol release to lower global temperatures |
| **Greenhouse Gases** | `h` | 40 | 10 | 1 | 1 | 0 | 0 | Injects greenhouse agents to increase global temperatures |
| **Tox Waste Canistr** | `w` | 0 | 5 | 4 | 20 | 0 | 0 | Purges 20 planet toxicity on build; injects contaminants on detonation |
| **Space Plow** | `K` | 5 | 10 | 0 | 200 | 0 | 10 | Cultivates surface sectors to raise agricultural fertility toward 100% |

### Tactical Notes
- **Spore Pod (`p`)**: Specialized biological seeder. In planetary orbit, the pod gradually warms over simulation segments until it initiates orbital descent, detonating on the surface to seed an alien meta-colony while consuming the pod chassis.
- **Dust Canister (`g`)**: Deployed into the upper atmosphere to release dense particulate screens that reflect stellar radiation, lowering surface temperature ($\Delta T < 0$, clamped to a $-100^{\circ}\text{C}$ maximum shift). The aerosol cloud slowly dissipates over turn updates.
- **Greenhouse Gases (`h`)**: Injects infrared-trapping gases into planetary atmospheres, raising surface temperatures ($\Delta T > 0$, clamped to a $+100^{\circ}\text{C}$ maximum shift) to warm frozen biospheres toward habitable equilibrium.
- **Toxic Waste Canister (`w`)**: Ecological containment hull automatically constructed by planetary shipyards when surface toxicity exceeds the governor's configured threshold, trapping $20$ toxicity points for orbital disposal or hostile deployment.

---

## 8. Scientific & Optical Instruments

| Class | Letter | Tech Req | Cost | Speed | Fuel | Crew | Operational Function |
| :--- | :---: | :---: | :---: | :---: | :---: | :---: | :--- |
| **Space Telescope** | `=` | 50 | 20 | 4 | 20 | 2 | Long-range orbital astronomy and sector reconnaissance |
| **Ground Telescope** | `\\` | 5 | 2 | 0 | 0 | 2 | Surface astronomical observatory |
| **T-R Beam** | `-` | 200 | 20 | 2 | 1000 | 5 | *Unimplemented 1989 Tractor-Repulsor stub* |

---

## 9. Autonomous Machine AI & Berserkers

Autonomous self-replicating robotic units and automated combat machines.

| Class | Letter | Tech Req | Cost | Armor | Speed | Fuel | Destruct | Guns | Operational Role |
| :--- | :---: | :---: | :---: | :---: | :---: | :---: | :---: | :---: | :--- |
| **V.Neumann Machine** | `v` | 80 | 100 | 1 | 4 | 50 | 0 | 0 | Autonomous robotic surface miner & self-replicator |
| **Berserker** | `V` | 999 | 100 | 15 | 6 | 1000 | 500 | 40 (H/M) | Automated planetary saturation bombardment warship |
| **Bers Cntrl Center** | `;` | 9999 | 3 | 10 | 0 | 0 | 50 | 0 | *Unimplemented Berserker command center stub (not player-buildable)* |
| **Bers Autofac** | `Z` | 9999 | 8 | 10 | 0 | 1000 | 1000 | 0 | *Unimplemented Berserker autofactory stub (not player-buildable)* |
| **GODSHIP** | `!` | 9999 | 10 | 100 | 9 | 20000 | 20000 | 1000 | Omnipotent deity administrative vessel |

### Tactical Notes
- **Von Neumann Machine (`v`)**: Unmanned self-replicating exploration probe. Navigates autonomously to uninhabited star systems, enters planetary orbit, lands on mineral-rich surface sectors, extracts resources and fuel, roams adjacent sectors, and fabricates replica probes to seed subsequent star systems.
- **Berserker War Machine (`V`)**: Heavy automated combat vessel. Navigates toward target star systems based on programmed target lists, scans for defensive Planet Defense Nets (PDNs), and conducts automated orbital saturation strikes against alien surface colonies.

---

## 10. Construction Locations & Shipyard Hierarchy

Vessels can only be constructed in facilities equipped with matching shipyard tiers:

```mermaid
flowchart TD
    Build["Build Command (build)"] --> Location{"Construction Venue"}
    Location -->|"Planetary Sector"| Surface["Planetary Surface\nOwned populated sector"]
    Location -->|"Factory (F)"| Factory["Factory Production Line\nStandard sublight & FTL hulls"]
    Location -->|"Orbital Builders (s, c, S, O)"| Orbital["Orbital Superstructures\nCarriers, Stations, Habitats, OAPs & Mirrors"]
    Location -->|"Habitat Bay (H)"| Hab["Habitat Bay\nSuperstructures, Plants, Factories & Probes"]
    Location -->|"Ship Hangar"| Warship["Warship / Station Hangar\nSpace Probes (:)"]
```

| Construction Venue | Eligible Ship Classes Built Here |
| :--- | :--- |
| **Planetary Surface** | Spore Pods (`p`), Government Centers (`@`), Factories (`F`), Weapons Plants (`W`), Terraform Devices (`T`), Space Probes (`:`), Quarries (`q`), Domes (`Y`), Space Plows (`K`), Space Ports (`J`), Ground Telescopes (`\\`), Atmosphere Processors (`a`), Canisters (`g`, `h`, `w`), AVPM Transporters (`[`), ABM Batteries (`&`), Gamma Ray Lasers (`G`), Planet Defense Nets (`P`), Bunkers (`b`), Von Neumann Machines (`v`). |
| **Factory (`F`)** | Shuttles (`s`), Fighter Groups (`f`), Destroyers (`d`), Cruisers (`C`), Interceptors (`I`), Battleships (`B`), Dreadnaughts (`D`), Explorers (`e`), Cargo Ships (`c`), Tankers (`t`), Landers (`L`), Mech AFVs (`R`), Space Telescopes (`=`), Space Mines (`+`), Missiles (`^`). |
| **Orbital Builders (`s`, `c`, `S`, `O`)** | Carriers (`X`), Habitats (`H`), Stations (`S`), Orbital Assault Platforms (`O`), Space Mirrors (`M`) *(Shuttles `s` and Cargo Ships `c` construct outside in space; Stations `S` and OAPs `O` construct inside their hangars)*. |
| **Habitat (`H`)** | Carriers (`X`), Habitats (`H`), Stations (`S`), Orbital Assault Platforms (`O`), Space Mirrors (`M`), Government Centers (`@`), Factories (`F`), Weapons Plants (`W`), Terraform Devices (`T`), Space Probes (`:`). |
| **Ship Hangars (`f`, `d`, `C`, `I`, `B`, `D`, `t`, `X`, `S`, `O`, `H`)** | Space Probes (`:`). |

---

## See Also

- [Starships, Orbital Hierarchies, and Naval Mechanics](ships.md)
- [Tactical Combat, Naval Gunnery, and Planetary Warfare](combat.md)
- [Interstellar Navigation, Propulsion, and Hyperspace Mechanics](navigation.md)
- [Geoengineering, Terraforming, and Ecological Warfare](geoengineering.md)
- [Stellar Mechanics, Spectral Classes, and Nova Lifecycles](stars.md)
- [Planetary Mechanics, Colonization, and Surface Topography](planets.md)
- [Planetary Simulation Engine and Sector Dynamics](planetary_simulation.md)
- [Governance, Capitals, and Imperial Administration](governance.md)
- [Imperial Economy, Planetary Stockpiles, and Technology Investment](economy.md)
- [Turn Simulation Lifecycle and Scheduling](turn_cycle.md)
- [Autonomous Machine AI, Von Neumann Probes, and Berserker Warships](von_neumann.md)
