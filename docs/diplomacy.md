# Diplomacy, Coalitions, and Power Blocks

## Overview

In **Galactic Bloodshed**, interstellar survival requires not only military might and industrial strength, but also strategic statecraft. Empires forge bilateral diplomatic relations, establish multilateral **Power Blocks** (coalitions), share conquered commodity plunder, coordinate joint orbital defense, and negotiate non-aggression treaties.

```mermaid
flowchart TD
    Statecraft["Interstellar Statecraft"] --> Stances["Bilateral Diplomatic Stances\nWar, Neutrality, Alliance & Pledges"]
    Statecraft --> Grants["Imperial Delegations & Grants\nJurisdictions, Fleets & Treasury Allocations"]
    Statecraft --> Gifts["Naval Technology Transfers\nAllied Ship Gifting & Intelligence Sharing"]
    Statecraft --> Blocs["Power Blocks & Coalitions\nMutual Defense & Coalition Victory Points"]
    Statecraft --> Comms["Galactic Communications & Intelligence\nTelegrams, Broadcasts & Universal Translation"]
```

---

## 1. Bilateral Diplomatic Stances and Treaties

Empires configure their official diplomatic posture toward foreign powers using the `declare` command:

```text
declare <race> <alliance|neutral|war> [<modifier>]
```

Diplomatic declarations are restricted to Imperial Leaders (Governor 1) and cost **1 Universe Action Point**. An empire cannot declare a stance on itself.

Empires can inspect mutual diplomatic standing and translation knowledge across all known civilizations (or from a specific empire's perspective) using `relations [<race>]` (alias `relation`), which is available at any scope and costs **0 Action Points**.

```mermaid
stateDiagram-v2
    [*] --> Neutral: Initial Contact
    Neutral --> Allied: Bilateral Alliance Declaration
    Allied --> Neutral: Renounce Alliance
    Neutral --> War: Formal Declaration of War
    War --> Neutral: Ceasefire & Peace Treaty
    Allied --> Pledged: Mutual Power Block Pledge
```

| Diplomatic Stance | Operational Rules & Engagement Doctrine | Strategic Implications |
| :--- | :--- | :--- |
| **Neutral** | Default diplomatic posture. Weapons do not fire automatically; market trade permitted. | Standard interstellar coexistence. |
| **Allied** | Mutual trust. Shared safe passage through minefields; combined plunder sharing on conquered worlds. | Coalition partnership, ship transfers, and joint naval operations. |
| **War** | Active hostilities. Automated Berserkers prioritize colonies; tactical counter-fire authorized. | Unrestricted fleet engagements and orbital bombardment. |
| **Pledged** | Deep political and military integration within a formal Power Block. | Shared coalition victory points and block hegemony. |

### Cryptological Intelligence from Declarations

Whenever an empire executes `declare`, foreign cryptographers analyze the official transmissions, gaining signals intelligence:

$$\text{Knowledge}_{\text{alien}\to\text{declarant}} = \min(\text{Knowledge} + \Delta_{\text{mod}}, 100\%)$$

- **Neutrality or War**: Increases foreign translation knowledge by $+30\%$.
- **Alliance**: Increases foreign translation knowledge by the optional $\text{modifier}$ (an integer from $30$ to $100$; defaults to $30\%$ if omitted, and rejects non-numeric or out-of-range values).

---

## 2. Imperial Delegations and Provincial Grants

Imperial Leaders (Governor 1) can delegate star systems, naval vessels, and imperial treasury funds to subordinate provincial governors using the `grant` command:

```text
grant <governor #> <star|ship|money> [<shiplist|amount>]
```

`grant` is restricted to Imperial Leaders and consumes **0 Action Points**. Subordinate governors cannot execute grants or reassign imperial jurisdictions.

| Grant Type | Syntax | Rules & Delegation Scope |
| :--- | :--- | :--- |
| **Star System** | `grant <gov> star` | Reassigns administrative jurisdiction of the current star system to the specified governor. The commanding officer must first be scoped to the star system (`cs /<star>`). |
| **Starships** | `grant <gov> ship <shiplist>` | Reassigns governor jurisdiction for all vessels matching `<shiplist>` authorized under the leader's command. |
| **Treasury Funds** | `grant <gov> money <amount>` | Transfers imperial credits between the leader's treasury and the provincial governor's treasury. Positive amounts deposit funds into the governor's account (clamped to available imperial funds). Negative amounts deduct funds from the governor back into the imperial treasury (clamped to the governor's balance). |

---

## 3. Naval Transfers to Mutual Allies

Empires can transfer starships directly to sovereign foreign powers using the `give` command:

```text
give <foreign_race> <ship_number>
```

Naval gifting represents a major technology transfer and is governed by strict diplomatic and military protocols:

```mermaid
flowchart TD
    Initiate["Execute: give <race> <ship>"] --> CheckLeader{"Is Commander\nImperial Leader?"}
    CheckLeader -->|No| RejectLeader["Rejected: Leaders Only"]
    CheckLeader -->|Yes| CheckGuest{"Is Recipient\nGuest Account?"}
    CheckGuest -->|Yes| RejectGuest["Rejected: Cannot Gift to Guests"]
    CheckGuest -->|No| CheckAlly{"Are Both Empires\nMutually Allied?"}
    CheckAlly -->|No| RejectAlly["Rejected: Mutual Alliance Required"]
    CheckAlly -->|Yes| CheckShip{"Ship Verification\n- Alive & Owned?\n- Not Spore Pod?\n- Zero Crew & Troops?\n- No Docked Ships?"}
    CheckShip -->|Fails Check| RejectShip["Rejected: Vessel Ineligible"]
    CheckShip -->|Passes Check| CheckAP{"Action Point Check\n- Deep Space: 5 Universe AP\n- Stellar/Orbit: 5 Star AP"}
    CheckAP -->|Insufficient| RejectAP["Rejected: Insufficient AP"]
    CheckAP -->|Deducted| Transfer["Transfer Completed\n- Owner updated to foreign leader\n- Star/Planet marked explored\n- Public transfer bulletin posted"]
```

### Transfer Prerequisites & Restrictions

1. **Leader Role**: Only the Imperial Leader (Governor 1) may gift naval vessels.
2. **Mutual Alliance Required**: Both the donor and recipient empires must have formally declared an alliance with each other (`declare <race> allied`). Unilateral alliances are insufficient.
3. **No Guest Recipients**: Vessels cannot be gifted to temporary guest accounts.
4. **Vessel Invariants**:
   - **Spore Pod Prohibition**: Biological spore pods cannot be transferred between empires.
   - **Uncrewed Vessels**: Starships must be completely evacuated ($0\text{ crew}$ and $0\text{ troops}$). Military personnel and colonists cannot be gifted or conscripted into foreign service.
   - **Empty Hangars**: Carriers and transport vessels cannot contain any loaded or docked parasite craft.
5. **Action Point Costs**:
   - Vessels located in interstellar deep space require **5 Universe Action Points**.
   - Vessels in stellar space or planetary orbit require **5 Star Action Points** in that star system.
6. **Automatic Astrogational Intelligence**: When transferred in orbit, the recipient empire immediately gains discovery and exploration status for that star system (and planet if in planetary orbit). Surface sector ownership is unaffected.
7. **Galactic Bulletin**: Every successful ship gift publishes an interstellar diplomatic bulletin to the galactic news feed.

### Astrogational Telemetry Transfers (`dump`)
Empires can share their explored star and planet survey records with another civilization using the `dump <race>` command ($1\text{ Star AP}$):
- Transfers exploration and colony awareness for every star system and planet currently known to the donor empire, and alerts the recipient empire via telegram.

---

## 4. Multilateral Power Blocks and Coalitions

Empires can band together to form formal geopolitical coalitions known as **Power Blocks**. Power blocks serve as galactic voting and score-sharing alliances that compete collectively for coalition victory.

```mermaid
flowchart TD
    subgraph Handshake["Two-Way Handshake Protocol"]
        Leader["Block Leader"] -->|"invite <race>"| Invited["Pending Invitation"]
        Candidate["Candidate Empire"] -->|"pledge <leader>"| Pledged["Active Pledge"]
        Invited & Pledged --> Member["Full Block Member"]
        Member -.->|"uninvite <race>"| DisbandLeader["Leader Ejection"]
        Member -.->|"unpledge <leader>"| DisbandMember["Voluntary Departure"]
    end

    subgraph Governance["Block Customization & Intelligence"]
        Leader -->|"name block <name>"| BlockName["Alliance Designation"]
        Leader -->|"motto <motto>"| BlockMotto["Public Coalition Motto"]
        Viewer["Observer"] -->|"block <leader>"| Roster["Member Roster & Intelligence"]
        Viewer -->|"block player <race>"| Status["Diplomatic Block Affiliations"]
    end
```

### Power Block Command Suite

| Command | Role | Description |
| :--- | :--- | :--- |
| `block` | All | Display the global standing report of all power blocks as of the last turn update. |
| `block <leader>` | All | Inspect the member roster and demographic/industrial intelligence for a specific block. |
| `block player <race>` | All | Query which blocks an empire leads, belongs to, has been invited to, or has pledged to. |
| `invite <race>` | Leader | Extend a formal invitation to a foreign empire to join your power block. |
| `uninvite <race>` | Leader | Rescind a pending invitation or expel an existing member from your block. |
| `pledge <leader>` | Sovereign | Ratify an invitation by pledging allegiance to a foreign alliance block. |
| `unpledge <leader>` | Member | Renounce your pledge and withdraw your empire from an alliance block. |
| `name block <name>` | Leader | Establish or rename your power block's official designation. |
| `motto <motto>` | Leader | Set or update your power block's public motto. |

### The Two-Way Handshake Protocol

Membership in a power block is strictly bilateral and requires concurrent mutual consent:
1. **Charter Leadership**: Every empire automatically founds and leads its own power block upon entering the galaxy. The founder is permanently considered a member of their own block.
2. **Mutual Consent Required**: A foreign empire becomes a full member of an alliance block if and only if **both** conditions are simultaneously satisfied:
   - The block leader has issued an invitation (`invite <race>`).
   - The candidate empire has pledged allegiance to that leader (`pledge <leader>`).
3. **Pending States**:
   - **Invited**: The leader has extended an offer, but the candidate has not yet pledged.
   - **Pledged**: The candidate has proclaimed allegiance, but the leader has not yet issued an invitation.
4. **Unilateral Termination & Immediate Power Recalculation**: Either party can dissolve membership instantly without confirmation from the other: the leader via `uninvite <race>` or the member via `unpledge <leader>`. Executing `invite`, `uninvite`, `pledge`, or `unpledge` immediately recomputes coalition power totals across all blocks and posts a diplomatic declaration bulletin.

### Non-Exclusive Membership & Multiple Allegiances

Unlike faction systems in traditional strategy games:
- Empires are **not restricted** to a single alliance block.
- An empire may simultaneously maintain membership in its own sovereign block while holding confirmed membership in multiple foreign power blocks, provided the two-way handshake is established with each block leader.
- The `block player <race>` report reveals an empire's complete web of block memberships, pending invitations, and active pledges.

### Power Block Politics vs. Bilateral Alliance Treaties

A critical strategic distinction exists between **Power Block Membership** and **Bilateral Diplomatic Alliances**:
- **Political Coalitions, Not Automatic Treaties**: Joining an alliance block is a political association and **does not automatically establish bilateral alliances** between members or with the leader.
- **Independent Alliance Declarations**: Empires within the same block remain bound by their individual bilateral diplomatic stances. To enable military cooperation, members must independently execute `declare <race> allied`.
- **Treaty-Gated Privileges**: Privileges such as safe transit through proximity minefields and equitable plunder distribution require formal mutual bilateral alliances (`declare <race> allied`), regardless of shared block membership.

### Star System Dominance & Coalition Victory Scoring

During each full turn update, the simulation engine calculates galactic dominance for each power block:

```mermaid
flowchart LR
    Scan["Evaluate Inhabited Star System"] --> Check{"Are All Inhabitants\nBlock Members?"}
    Check -->|"Yes (100% Exclusive)"| Own["System Count: +1\nScore: +10 Victory Points"]
    Check -->|"No (Foreign Colony Present)"| Contested["Contested System\n0 Victory Points Awarded"]
```

#### 1. System Exclusivity Requirement
A power block claims control of an inhabited star system if and only if **every inhabited planet in that system is colonized exclusively by members of the block**:

$$\text{System Inhabitants} \subseteq \text{Block Members}$$

If even a single world in the star system harbors a colony belonging to an unpledged foreign empire, the system is deemed contested and yields zero ownership credits to any block.

#### 2. Victory Point Calculation
Each exclusively controlled star system awards **$+10\text{ Victory Points}$** directly to the power block's cumulative score:

$$\text{Victory Points}_{\text{block}} = 10 \times \text{Systems Owned}$$

System ownership is non-cumulative across turns: total controlled systems are reset to zero at the beginning of each turn update and dynamically re-evaluated across the galaxy.

### Cryptographic Intelligence and Roster Estimation

When inspecting a power block roster via `block <leader>`, foreign demographic and economic statistics (population, troops, treasury, starships, planets, minerals, fuel, and munitions) are not shown as raw database values. Instead, they are filtered through your empire's cryptographic knowledge of that specific race:

$$\text{Reported Metric} = \operatorname{Estimate}(\text{Actual Metric}, \text{Translation Matrix Knowledge } \%)$$

Your knowledge percentage is determined by your bilateral translation matrix ($`\text{Translate}\%`$). As your cryptographers decipher a foreign empire's dialect, your intelligence estimates approach exact fidelity ($100\%$).

---

## 5. Galactic Communications and Universal Translation

Interstellar diplomacy relies on secure communication networks and cryptological translation:

```mermaid
flowchart LR
    Empire["Imperial Communications"] --> Direct["Private Telegrams\nEncrypted Messages to Foreign Leaders"]
    Empire --> Broadcast["Public Broadcasts\nGlobal Bulletins to Entire Galaxy"]
    Empire --> Trans{"Dominion Milestone Check\nControls >= 5% Non-Asteroid Planets?"}
    Trans -->|Yes| Universal["Universal Translation Achieved!\nAll Empires Decipher Ascendant Dialect"]
    Trans -->|No| Standard["Standard Encrypted Intelligence"]
```

### Communication Channels
- **Direct Telegrams (`send <race> [<governor>] <message>`)**: Bilateral transmissions sent to a foreign empire's leader (or a specific governor). Sending a telegram between mortal empires requires being scoped to a star, planet, or ship, costs $1\text{ Star AP}$, and increases the recipient's translation knowledge of the sender by $+2\%$ (clamped to $100\%$). Sending a message to oneself or to/from the **Deity** costs **$0\text{ AP}$** and is permitted from **any scope** (including Universe scope `/`) without requiring prior contact or translation knowledge.
- **Block & System Telegrams (`send block <block> <message>`, `send star <star> <message>`)**: Dispatches a telegram to the leader of every member empire in a power block or every empire inhabiting a target star system ($1\text{ Star AP}$ for mortals, $0\text{ AP}$ at any scope for the Deity), incrementing each recipient's translation knowledge of the sender by $+2\%$.
- **Live Paging (`page <race|block> [<governor>]`)**: Sends a real-time notification alerting an online player (or all online members of your alliance block) that you are seeking a live conference from your current star system ($1\text{ Star AP}$ for mortal-to-mortal pages). Paging to or from the **Deity** costs **$0\text{ AP}$** and works from any scope (reporting `"universe"` when sent from Universe scope).
- **Real-Time Chat & Presence (`broadcast`, `announce`, `think`, `who`)**:
  - `broadcast` (or `"`): Sends a real-time galaxy-wide message to all connected players who have not enabled `gag`.
  - `announce` (or `:`): Sends a real-time system-wide message to connected empires inhabiting the current star system (and the Deity).
  - `think` (or `=`): Sends an internal real-time message to other connected governors of your own empire.
  - `who`: Lists all currently connected players and governors (including the Deity, unless a governor has toggled `invisible`). When the **Deity** connects to or disconnects from the server, a galaxy-wide announcement is broadcast to all online players so empires know when the Deity is available for live communication.
- **Combat & Disaster Bulletins**: Automated intelligence bulletins alerting players to fleet battles, supernova collapses, and slave uprisings.

### Universal Translation Milestone
When an ascendant empire achieves control of at least **$5\%$ of all non-asteroid planets** in the galaxy (where controlling a planet requires owning strictly more than $50\%$ of its sectors):
- The empire triggers a galactic linguistic milestone: **Universal Translation**.
- All foreign empires across the galaxy decipher the ascendant empire's communications ($100\%$ translation matrix), signaling rising galactic hegemony.

---

## See Also
- [Governance, Capitals, and Imperial Administration](governance.md)
- [Imperial Economy, Planetary Stockpiles, and Technology Investment](economy.md)
- [Tactical Combat, Naval Gunnery, and Planetary Warfare](combat.md)
- [Turn Simulation Lifecycle and Scheduling](turn_cycle.md)
- [Covert Operations, Espionage, and Insurgency](covert_ops.md)
