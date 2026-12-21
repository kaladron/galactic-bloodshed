# Imperial Economy, Planetary Stockpiles, and Technology Investment

## Overview

The economic engine of **Galactic Bloodshed** operates across three interconnected levels: local planetary colonies, star system governor treasuries, and empire-wide scientific advancement. Colonies harvest raw commodities from planetary sectors, governors levy taxes to finance naval maintenance and research, and merchants trade commodities across the Interstellar Exchange.

```mermaid
flowchart TD
    subgraph Planetary ["Planetary Level"]
        Sectors["Planetary Sectors\nFarms, Mines, Wells"] -->|Harvest Production| Stockpiles["Colony Stockpiles\nFuel, Resources, Destruct, Crystals"]
        Stockpiles -->|Local Consumption| Construction["Ship & Facility Construction\nMobilization & Terraforming"]
        Stockpiles -->|Taxable Base| Popn["Colonist Population"]
    end

    subgraph Governance ["System Governance"]
        Popn -->|"Tax Rate (0-100%)"| Revenue["Tax Revenue"]
        Revenue -->|Deposited| Treasury["Governor Treasury\n(System Coffers)"]
        Treasury -->|Pay Maintenance| Maint["Fleet & Troop Upkeep\nShip Maintenance"]
        Treasury -->|Budget Funding| TechInv["Technology Investment"]
        Treasury -->|Market Orders| Market["Interstellar Commerce"]
    end

    subgraph Imperial ["Empire Level"]
        TechInv -->|Turn Update| Tech["Imperial Technology Rating\nUnlocks Advanced Hulls & Weapons"]
        Maint -->|Deficit Penalties| Morale["Imperial Morale"]
    end
```

---

## 1. Planetary Commodity Stockpiles

Every settled world maintains independent commodity stockpiles for each inhabiting empire:

- **Fuel**: Liquid hydrocarbons and refined propellant required for launching starships from planetary gravity wells, orbital maneuvers, and powering active weapon plants.
- **Resources**: Refined minerals and industrial metals consumed during ship construction, structural hull repairs, infrastructure plating, and automated defense installations.
- **Destructive Potential (Destruct)**: High-explosive kinetic ordnance and warhead charges consumed by naval batteries, planetary defense guns, and orbital bombardment sweeps.
- **Crystals**: Rare warp-active crystalline minerals essential for hyperspace jump drives, continuous energy beam optics, and advanced sensory equipment.

During each turn update, planetary mining and harvesting operations deposit newly extracted commodities directly into local colony stockpiles.

### Automated Inter-Colony Merchant Logistics (`route`, `order ... merchant`)
To move bulk commodities between owned worlds without paying Interstellar Exchange freight fees, empires can configure up to $4$ automated shipping route channels (`1` through `4`) on each colonized planet using `route` and assign landing-capable ships via `order #<ship> merchant <1..4>`:
- **Manifest Execution**: When an assigned merchant vessel arrives within landing range of a planet with an active route on its channel and an unowned or empire-owned touchdown sector, it lands, embarks (`load`) up to its remaining cargo hold capacity from the local colony stockpile, debarks (`unload`) designated cargo into the colony stockpile, and launches toward the route's next destination planet.
- For complete de-orbit propellant thresholds, non-crash safeguards, and hyperdrive jump rules, see [Interstellar Navigation, Propulsion, and Hyperspace Mechanics](navigation.md).

### Naval Scrapping and Capital Recycling (`scrap`)
Empires can decommission obsolete, damaged, or surplus naval hulls to recover vital industrial minerals using the `scrap` command (`scrap <ship>`):

$$\text{Reclaimed Mineral Stockpile} = \left\lfloor \frac{\text{Hull Construction Cost}}{2} \right\rfloor + \text{Stored Cargo Minerals}$$

- **Commodity & Personnel Recovery**: Decommissioning returns $100\%$ of carried propellant, destructive munitions, warp crystals, civilian crew, and military ground troops ($1\text{ Star AP}$ in stellar or planetary scope; $0\text{ AP}$ in deep space).
- **Stockpile Depositories**:
  - When decommissioned while landed on a planetary surface, all reclaimed minerals and commodities are deposited directly into local planetary colony stockpiles, while carried civilian crew return to the landing sector's civilian population and military troops return to the sector's troop garrison.
  - When decommissioned inside a carrier's hangar or while moored to another vessel, recovered assets are transferred to the host/moored vessel (clamped by cargo and joint berthing capacities). Unmoored vessels scuttled in open space yield no recoverable materials.
- For complete operational rules, multi-tier berthing, and hazardous waste constraints, see [Starships, Orbital Hierarchies, and Naval Mechanics](ships.md).

---

## 2. Taxation System and Revenue Generation

Colonists inhabiting planetary sectors generate financial revenue for the governor administering the host star system.

### Setting Tax Policies
Governors set taxation policies using the `tax` command:
- `tax`: Displays current active tax rate and target tax rate.
- `tax <rate>`: Adjusts the target tax rate ($0\%$ to $100\%$).

### Revenue Formula
Turn tax revenue scales with the active tax rate and total planetary population:

$$\text{Tax Revenue} = \left\lfloor \frac{\text{Tax Rate} \times \text{Population}}{500} \right\rfloor$$

All collected revenue is deposited directly into the treasury of the star system governor.

### Rate-Limiting Policy (+5% Max Increase)
To avoid economic shock and public unrest:
- **Tax Increases**: Capped at a maximum increase of **$+5\%$ per turn update** towards the target rate.
- **Tax Decreases**: Take effect **immediately** on the subsequent turn update.

### Socio-Economic Consequences of Taxation
While high taxation enriches the treasury, it places heavy burdens on the populace:
- **Metabolism & Birthrate Suppression**: Heavy tax rates depress living standards, reducing effective population growth and industrial vigor: $`\text{Metabolism}_{\text{effective}} = \text{Metabolism}_{\text{base}} \times \left(1 - \frac{\text{Tax Rate}}{100}\right)`$.
- **Insurgency Vulnerability**: Populous worlds under oppressive tax burdens experience rising civil unrest, dramatically increasing the success probability of hostile covert insurgency operations.

---

## 3. Technology Investment and Scientific Advancement

Scientific research is budgeted on individual planets and financed by the local system governor's treasury.

```mermaid
flowchart LR
    Budget["Planetary Budget\n(technology <funds>)"] --> Check{"Treasury Solvency\nGovernor Treasury >= Budget?"}
    Check -->|Yes| Deduct["Deduct Funding from Treasury\n& Record Research Expense"]
    Check -->|No| Fail["Insufficient Funds\nResearch Suspended (0 Tech)"]
    Deduct --> Formula["Research Calculation\nPopulation + Funding Scaling"]
    Formula --> Global["Advance Imperial Tech Rating\nUnlock New Blueprints & Breakthrus"]
```

### Investment Budgeting
Empires allocate research funding on a world using the `technology` command (`technology <money>`).

### Research Processing Lifecycle
During each full turn update:
1. **Treasury Solvency Check**: The star system governor's treasury must contain sufficient funds to cover the displaced investment budget. If the treasury lacks funds, research fails for that turn and zero scientific progress occurs.
2. **Fund Deduction**: The investment amount is deducted from the governor's treasury and logged under research expenditures.
3. **Research Output Formula**: Scientific breakthroughs scale logarithmically with financial funding and local planetary population ($`0.01 \times \log_{10}\left(\text{Investment} \times \frac{\text{Population}}{10{,}000} + 1\right)`$), in addition to the empire's passive intelligence gain ($`\text{IQ} / 100`$) each update.
4. **Imperial Discovery**: Generated research points are added directly to the empire's global technology rating, unlocking advanced vessel blueprints, energy weapon calibers, and planetary terraforming systems.

---

## 4. Governor Treasuries and Maintenance Accounting

Every star system is administered by an appointed governor who manages an independent financial treasury.

### Treasury Inflows and Outflows

| Accounting Category | Flow Direction | Description |
| :--- | :---: | :--- |
| **Planetary Taxes** | Inflow ($+$) | Revenue collected from civilian populations across system worlds. |
| **Market Sales** | Inflow ($+$) | Profits from selling surplus commodities on the Interstellar Exchange. |
| **Ship Maintenance** | Outflow ($-$) | Upkeep costs for standing naval vessels and active starships. |
| **Troop Maintenance** | Outflow ($-$) | Upkeep expenses for stationed ground armies ($10$ currency per troop unit per update). |
| **Technology Research** | Outflow ($-$) | Planetary research grants budgeted by the governor. |
| **Market Purchases** | Outflow ($-$) | Capital spent buying lots, including long-distance freight shipping fees. |

### Maintenance Deficits and Morale Collapse
If standing fleet and garrison maintenance obligations exceed available treasury reserves:

$$\text{Deficit} = \text{Total Maintenance} - \text{Governor Treasury}$$

$$\Delta \text{Morale} = -\left\lfloor \frac{\text{Deficit}}{10} \right\rfloor$$

When a deficit occurs, the governor's treasury is emptied to zero, and the resulting morale penalty immediately degrades imperial combat readiness and victory scores across the empire.

---

## 5. Interstellar Market and Freight Logistics

Empires trade surplus commodities with other star systems and foreign powers through the Interstellar Exchange (`sell` and `bid`).

### Market Lifecycle

```mermaid
flowchart TD
    List["1. Seller Lists Commodity Lot\nQuantity, Price, Origin Star & World"] --> Transit["2. One-Turn Delivery Transit\nLot Enters Active Market Roster"]
    Transit --> Bid["3. Buyers Place Bids\nTarget Destination World Selected"]
    Bid --> Clearance{"4. Turn Update Clearance\nBidder Funds >= Bid Price?"}
    Clearance -->|Yes| Success["Transfer Bid to Seller Treasury\nDeduct Freight Fee via Maintenance\nDeliver Goods to Destination Stockpile"]
    Clearance -->|No| Cancel["Bid Cleared\nLot Remains on Market"]
```

- **Starport Requirement**: Both `sell` and `bid` require an undamaged operational starport owned by the empire at the planet: a landed Space Port (`J`) or Government Center (`@`), or an orbital Habitat (`H`), Station (`S`), or God Ship (`!`).
- **Placing Bids (`bid [<lot> <bid>]`)**: Viewing open market lots (`bid` with no arguments) lists all lots and current high bids. Placing a bid (`bid <lot> <bid>`, costing $0\text{ AP}$ at planetary scope) requires a bid of at least $1$ on an unbid lot, or at least $\text{Current Bid} + \max(1, \lfloor \text{Current Bid} \times 10\% \rfloor)$ to outbid an existing offer, and cannot exceed the governor's available treasury. Whenever a new bid supersedes a previous high bidder, the outbid governor receives an immediate notification (delivered live to their active session or persisted as a telegram if offline).

### Freight Shipping Fees
Transporting bulky commodities across interstellar distances incurs freight costs based on the Euclidean distance between the origin and destination star systems, quantized down to $10{,}000$-unit increments ($`r_{\text{dist}} = \lfloor \text{Distance} / 10{,}000 \rfloor \times 10{,}000`$) with characteristic freight distance scale $`L_{\text{freight}} = 200{,}000`$:

$$\text{Distance} = \sqrt{(x_{\text{dest}} - x_{\text{origin}})^2 + (y_{\text{dest}} - y_{\text{origin}})^2}$$

$$\text{Freight Fee} = \operatorname{round}\left(\left(1 - e^{-r_{\text{dist}} / 200{,}000}\right) \times \text{Bid Price}\right)$$

The winning bidder pays the agreed lot price directly from their governor's treasury (transferred to the seller's governor), while the freight fee is charged through governor maintenance accounting (so any freight shortfall beyond remaining cash incurs the standard $1$-morale-per-$10$-deficit maintenance penalty).

### Direct Planetary Transfers (`transfer`)
Governors controlling a star system can also move supplies directly between planetary stockpiles on the same world using `transfer <player> <commodity> <amount>` (costing $1\text{ Star AP}$ at planetary scope; unavailable to guests or on planets enslaved by another empire). Valid commodity codes are resources (`r`), fuel (`f`), destruct (`d`), and crystals (`x`), and the amount must be a positive integer within the sender's current stockpile on that planet.

- **Dead-Drop Semantics**: Supplies may be transferred to any active race even if the recipient owns no sectors on the planet and has not explored the planet or its star system. The recipient is notified (live or via telegram) and the deposited supplies remain stored on that planet until retrieved, without marking the star or planet explored or inhabited. If the sender lacks the requested quantity, the command fails without deducting supplies or creating a stockpile entry for the recipient.

---

## 6. Central Authority and Imperial Anarchy

All economic taxation, budgetary research, and action point distribution require an active, operational **Government Center** designated as the empire's seat of power.

### Consequences of Anarchy
If an empire's seat of government is destroyed, lost, or unassigned:
- **Zero Tax Collection**: Planetary taxation ceases entirely across all colonies.
- **Suspended Research**: All technology investment orders are frozen with zero scientific advancement.
- **Action Point Collapse**: Action Point generation drops by $95\%$, paralyzing administrative and military operations until a new capital is established.

---

## See Also
- [Governance, Capitals, and Imperial Administration](governance.md)
- [Planetary Mechanics, Colonization, and Surface Topography](planets.md)
- [Planetary Simulation Engine and Sector Dynamics](planetary_simulation.md)
- [Species Biology, Ecology, and Racial Genetics](races.md)
- [Diplomacy, Coalitions, and Power Blocks](diplomacy.md)
- [Turn Simulation Lifecycle and Scheduling](turn_cycle.md)
- [Starships, Orbital Hierarchies, and Naval Mechanics](ships.md)
