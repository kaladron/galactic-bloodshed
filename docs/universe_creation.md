# Universe Creation and Stellar Cartography

## Overview

In **Galactic Bloodshed**, the galaxy is procedurally generated during the universe creation phase. This process establishes the galactic coordinate plane, synthesizes star systems, calculates planetary orbital dynamics and thermodynamic temperature gradients, models planetary terrain topologies, and deposits initial mineral and biological resources.

Understanding the mechanics of universe creation allows administrators to customize galaxy layouts and provides players with deep insight into stellar geography, solar radiation, and planetology.

```mermaid
flowchart TD
    Config["1. Galactic Parameters\nSpecify Star Count, Galaxy Radius, Seed"] --> Grid["2. 2D Spatial Collision Grid\nEnforce Minimum Interstellar Separation"]
    Grid --> Star["3. Stellar Core Synthesis\nGenerate Luminosity, Class & Position"]
    Star --> Orbit["4. Planetary Accretion & Orbit Placement\nCalculate Orbital Radii & Radiant Thermal Flux"]
    Orbit --> Class["5. Planetology & Atmosphere\nClassify Planetary Archetypes by Solar Distance"]
    Class --> Sectors["6. Cylindrical Sector Generation\nGenerate Surface Topography, Minerals & Biomes"]
    Sectors --> DB["7. Database Persistence & Deity Seeding\nSave World State & Seed Disembodied Deity (Player 1)"]
```

---

## 1. Galactic Coordinate Plane and Stellar Spacing

The galaxy is mapped across a two-dimensional continuous Cartesian coordinate plane:

- **Galactic Origin**: The galactic center is anchored at $(0, 0)$.
- **Galactic Span**: The coordinate space extends across $`[-U, +U] \times [-U, +U]`$, where the default half-width $U = 25\,000$ coordinate units (a total bounding area of $50\,000 \times 50\,000$ units).
- **Spatial Occupancy Grid**: To prevent stars from overlapping or clustering unrealistically close together, universe creation partitions the entire galaxy into a $100 \times 100$ collision grid. Each cell spans:

$$\text{Cell Size} = \frac{2 \times U}{100} = 500 \text{ coordinate units}$$

Each spatial grid cell permits at most one star system. Candidate star coordinates are sampled uniformly across the galactic disc; if the designated cell is already occupied, the generator re-rolls until an open sector is located.

---

## 2. Stellar Classification and Radiation Physics

Each generated star is assigned a name from historical astronomical catalogs, unique galactic coordinates $(x, y)$, and an intrinsic **stellar luminosity** rating $`L_\text{star}`$ ($`0.1 \le L_\text{star} \le 2.0`$).

### Heliocentric Orbital Distance
Planets orbit their parent star in concentric, coplanar tracks. Orbital distances $`d_\text{orbit}`$ increase outward from the primary:

$$d_\text{orbit} = d_\text{base} + n \cdot \Delta d + \text{jitter}$$

where $n \in [0, N-1]$ represents the orbital index of the planet, and jitter introduces natural orbital eccentricity.

### Orbital Radiant Flux and Temperature Gradients
Planetary surface climates are governed by radiant flux decaying according to the inverse-square law of distance:

$$T_{\text{radiant}} = \frac{L_{\text{star}} \times \lambda}{(d_{\text{orbit}} + d_0)^2}$$

where:
- $`\lambda = 1315.0`$ is the galactic solar radiant flux coefficient.
- $`d_0`$ is the inner stellar corona buffer distance.

Planetary equilibrium surface temperature $`T_{\text{surf}}`$ is computed by superimposing solar flux onto the cosmic thermal floor:

$$T_{\text{surf}} = \max\left(T_{\text{cosmic}}, T_{\text{radiant}} + T_{\text{ambient}}\right)$$

- **Cosmic Thermal Floor**: $`T_{\text{cosmic}} = -269^\circ\text{C}`$ ($\approx 4\text{ K}$, representing deep-space microwave background equilibrium).
- **Thermal Classification Zones**:
  Every orbital body first undergoes a $10\%$ random roll to form as a fragmented **Asteroid** regardless of distance. Remaining bodies are classified by surface temperature $`T_{\text{surf}}`$ across seven thermal bands:

| Thermal Zone | Temperature Range ($`T_{\text{surf}}`$) | Planetary Type Distribution |
| :--- | :--- | :--- |
| **1. Coronal Vaporization Zone** | $> 400^\circ\text{C}$ | $100\%$ Asteroid |
| **2. Scorched Inner Zone** | $101^\circ\text{C}$ to $400^\circ\text{C}$ | $60\%$ Airless (Mars), $40\%$ Desert |
| **3. Warm Sub-Tropical Zone** | $31^\circ\text{C}$ to $100^\circ\text{C}$ | $25\%$ Earth, $25\%$ Water, $30\%$ Forest, $10\%$ Desert, $10\%$ Airless (Mars) |
| **4. Temperate Goldilocks Zone** | $-9^\circ\text{C}$ to $30^\circ\text{C}$ | $45\%$ Earth, $25\%$ Water, $25\%$ Forest, $5\%$ Desert |
| **5. Sub-Zero Boreal Zone** | $-49^\circ\text{C}$ to $-10^\circ\text{C}$ | $30\%$ Desert, $30\%$ Iceball, $30\%$ Forest, $10\%$ Airless (Mars) |
| **6. Outer Jovian Zone** | $-99^\circ\text{C}$ to $-50^\circ\text{C}$ | $50\%$ Gas Giant, $30\%$ Iceball, $20\%$ Airless (Mars) |
| **7. Deep Cryogenic Zone** | $\le -100^\circ\text{C}$ | $80\%$ Iceball, $20\%$ Gas Giant |

---

## 3. Planetary Taxonomy and Topography

Each star system supports between 1 and 10 planets, classified into eight fundamental planetary archetypes based on temperature, mass, and atmospheric retention:

| Planetary Archetype | Typical Temperature Band | Common Surface Biomes | Strategic Suitability |
| :--- | :--- | :--- | :--- |
| **Earth** | Temperate ($10^\circ\text{C}$ to $25^\circ\text{C}$) | Oceans, Land, Mountain, Forest | Ideal general colonization and high agricultural capacity. |
| **Forest** | Mild ($5^\circ\text{C}$ to $20^\circ\text{C}$) | Vast Forests, Water, Plains | High biological growth and biomass reserves. |
| **Desert** | Hot ($35^\circ\text{C}$ to $70^\circ\text{C}$) | Sand Dunes, Rocky Canyons, Mountains | Abundant mineral extraction; limited food and water. |
| **Water** | Warm ($15^\circ\text{C}$ to $30^\circ\text{C}$) | Global Oceans, Archipelagos | Specialized aquatic habitability; limited dry landmass. |
| **Airless (Mars)** | Cold/Dry ($-50^\circ\text{C}$ to $0^\circ\text{C}$) | Barren Rock, Dust Plains, Craters | Low natural compatibility; requires domes and heavy mining infrastructure. |
| **Iceball** | Cryogenic ($-120^\circ\text{C}$ to $-30^\circ\text{C}$) | Glaciers, Ice Shelves, Frozen Mountains | Specialized cryogenic habitability; abundant water-ice volatiles. |
| **Gas Giant (Jovian)** | Frigid Outer System | High-Density Hydrogen/Helium Gas | Inhabitable only by specialized Jovian atmospheric floaters. |
| **Asteroid** | Varied Deep Space | Vacuum-Exposed Asteroid Regolith | **Non-habitable** for homeworlds; prime mining and listening outposts. |

---

## 4. Cylindrical Surface Sector Grids

Planets model their surface geography using two-dimensional toroidal-cylindrical coordinate grids:

- **Horizontal Cylindrical Wrapping**: The planetary surface wraps continuously from east to west. Moving off the eastern margin of the grid reappears at the western edge ($`x_{\text{wrapped}} = x \pmod W`$).
- **Polar Latitudinal Limits**: The northern and southern borders represent planetary poles and do not wrap ($0 \le y < H$).
- **Topological Biome Seeding**:
  - Mountain peaks, plains, oceanic basins, and forests are clustered using cellular growth algorithms.
  - Every non-Jovian world is seeded with structural **Plated** sectors representing stable geological bedrock suitable for starport foundations, industrial complexes, and planetary capitals.

---

## 5. Mineral Wealth and Ecological Deposits

Each surface sector is endowed with foundational economic metrics:

1. **Mineral Concentration** ($0$ to $100\%$): Determines the efficiency of automated mining rigs and industrial extraction.
2. **Fertility Rating** ($0$ to $100\%$): Dictates natural agricultural food yields and maximum population carrying capacity.
3. **Exploration Mask**: Initially hidden under planetary fog of war until explored by landed survey teams or orbital sensors.

---

## 6. The Disembodied Deity (Player 1)

During universe creation, `makeuniv` automatically seeds **Player 1 (`Deity`)** as a **disembodied administrative account** rather than a territorial civilization:

- **Universe Scope Origin (`/`)**: The Deity leader (Governor 1) begins at Universe scope (`/`) with home star system $0$ and home planet $0$.
- **Zero Territorial Footprint**: No home star, home planet, surface sectors, colonists, or Governmental Center flagship are allocated to Player 1. Every generated star system remains uninhabited and available for mortal colonization.
- **Fair Host Participation**: Decoupling the Deity role from mortal empires allows the game host to enroll and play a separate, balanced mortal civilization (starting at Player 2) while reserving Player 1 strictly for server administration.
- **Autonomous Machine Alignment**: Replicated Von Neumann probes (`v`) and Berserker warships (`V`) are unowned rather than assigned to Player 1 (Deity), while preserving their ancestral creator's progenitor lineage (generation-1 seed probes stay owned by their builder until replication; see [Autonomous Machine AI](von_neumann.md)).

---

## 7. Administration and Generation Utilities

Game operators initialize a new universe using the administrative generation tool (`makeuniv`). Generation initializes the database schema, constructs stars, planets, and sectors, and explicitly seeds Player 1 as a disembodied Deity at Universe scope (`/`).

### Interactive Mode (Default) vs. Non-Interactive Batch Mode (`-d`)

By default, `makeuniv` runs in **interactive mode**, prompting on standard input for any parameter not explicitly supplied via command-line flags:
1. Whether to autoload star names from `stars.json` (`[y/n]`, unless `-a` is passed).
2. Whether to autoload planet names from `planets.json` (`[y/n]`, unless `-b` is passed).
3. Total number of star systems (`[1-255]`, unless `-s` is passed).
4. Minimum number of planets per system (`[1-10]`, unless `-l` is passed).
5. Maximum number of planets per system (`[<min>-10]`, unless `-m` is passed).
6. Password for the Deity race (`Player 1`, unless `--deity-password` is passed; must be non-empty and contain no spaces).
7. Password for the Deity leader (`Governor 1`, unless `--deity-gov-password` is passed; must be non-empty and contain no spaces).

In **non-interactive batch mode (`-d`)**, `makeuniv` automatically applies default parameters (`128` stars, `1`–`10` planets per system, autoloaded star and planet names) without prompting, and **requires** `--deity-password` and `--deity-gov-password` on the command line (exiting with an error if either password is missing or contains spaces).

### Existing Databases and `--flush`

Before prompting for universe parameters, `makeuniv` checks whether the target database file or any SQLite sidecar files (`-wal`, `-shm`, `-journal`) already exist:
- In **interactive mode** without `--flush`, `makeuniv` prompts whether to flush (delete) the existing database and exits without modifying it if you decline or cancel.
- In **non-interactive mode (`-d`)** without `--flush`, `makeuniv` exits with an error leaving the existing database untouched.
- Passing **`--flush`** (or confirming the interactive prompt) removes the existing database file and its `-wal`, `-shm`, and `-journal` sidecars only **after** all arguments and prompts succeed, then creates a brand-new SQLite file with the current schema (resetting autoincrement counters and picking up any schema changes). Stop any running `GB` server before flushing so it does not keep writing to the unlinked file.

```bash
# Generate a universe interactively (prompts for unsupplied options and deity passwords)
./build/gb/makeuniv

# Generate a dense 50-star cluster interactively (prompts for remaining options and passwords)
./build/gb/makeuniv --db /var/games/gb/cluster.db -s 50

# Generate a non-interactive universe using default parameters and explicit deity passwords
./build/gb/makeuniv -D test.db -d -s 25 --deity-password secretpass --deity-gov-password secretgov
```

| Flag | Parameter | Default | Description |
| :--- | :--- | :--- | :--- |
| `-D`, `--database`, `--db` | `<filepath>` | `/var/lib/galactic-bloodshed/gb.db` | Target SQLite database file. |
| `--flush` | — | `false` | Delete any existing database file and SQLite sidecars (`-wal`, `-shm`, `-journal`) before generating a fresh database. |
| `-s` | `<integer>` | `128` | Number of star systems to place in the galaxy (1-255). |
| `-l` / `-m` | `<integer>` | `1` / `10` | Minimum and maximum planets permitted per star system (1-10). |
| `-d` | — | `false` | Non-interactive mode using defaults (requires `--deity-password` and `--deity-gov-password`). |
| `--deity-password` | `<password>` | — | Password for the Deity race (Player 1). Required in `-d` mode. |
| `--deity-gov-password` | `<password>` | — | Password for the Deity leader/governor. Required in `-d` mode. |
| `-a` | — | `false` | Autoload star names from `stars.json` without prompting. |
| `-b` | — | `false` | Autoload planet names from `planets.json` without prompting. |
| `-e` | `<integer>` | `0` | Percentage chance for stars to have no planets. |
| `-p`, `--print-planets` | — | `false` | Print generated planet maps and information. |
| `-w`, `--print-stars` | — | `false` | Print generated star system information. |
| `-v`, `--version` | — | — | Display binary version information and exit. |
| `-h`, `--help` | — | — | Display help message and exit. |

---

## See Also

- [Planets and Biomes Guide](planets.md) — Comprehensive technical reference on planetary environments, sector types, and habitability formulas.
- [Stellar Astronomy Guide](stars.md) — Mechanics of star system orbits, stellar gravity, and interstellar navigation.
- [Race Generation and Imperial Onboarding Guide](race_generation.md) — Player registration, racial archetypes, genetic customization, and homeworld allocation.
- [Server Administration and Operations](server_administration.md) — Starting `GB`, logging, `SIGHUP` rotation, session limits, and deity administration commands.
