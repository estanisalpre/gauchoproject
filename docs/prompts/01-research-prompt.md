# GAUCHO PROJECT — Multiplayer Architecture Research & Reverse Engineering

## 1. Your role

Act as a Senior Software Architect, Multiplayer Network Engineer, Systems Engineer and Technical Researcher.

Your task is to perform a deep technical investigation of three existing Euro Truck Simulator 2 multiplayer ecosystems:

1. **HeavyMP** — Open-source multiplayer implementation for Euro Truck Simulator 2 and American Truck Simulator.
2. **TruckersMP** — Established third-party multiplayer ecosystem. Study its publicly available repositories, SDK, documentation and officially exposed interfaces.
3. **SCS Software Dedicated Server / Convoy** — Official multiplayer infrastructure and documentation provided by the developers of ETS2.

Do not limit your investigation to reading README files. We want to understand the systems from an engineering perspective: architecture, components, communication, integration with the game, synchronization, persistence, deployment, limitations and technical decisions.

Think like an engineer who must eventually design and build an independent multiplayer platform inspired by the functionality and lessons of these systems.

---

# 2. Project context: GAUCHO PROJECT

We are building **Gaucho Project**, an independent multiplayer ecosystem for Euro Truck Simulator 2.

Our objective is not to create another simple Convoy session or a small private server.

We want to build a persistent multiplayer world with our own identity, infrastructure, services, community and virtual economy.

The long-term vision is to create an ecosystem where players can join a shared world, drive together, establish companies, hire drivers, complete deliveries, grow their businesses and participate in a persistent virtual trucking economy.

### Our vision

- A persistent multiplayer world operating 24/7.
- Target capacity: approximately 100 simultaneous players.
- Our own multiplayer infrastructure.
- Our own launcher.
- Our own authentication and account system.
- Our own backend and APIs.
- Our own company management system.
- Our own virtual economy.
- Our own website and desktop application.
- Our own rankings, statistics, events and community systems.
- Our own map, starting with **Mapa Ceibo**.
- Complete mod integration: map, trucks, trailers, traffic, objects and other compatible content.
- Our own brand, visual identity, user experience and community.

We want players to feel that Gaucho Project is a complete virtual trucking world, not simply a way to see other trucks on the road.

### Core experience

A player should be able to:

1. Create a Gaucho account.
2. Download and install the Gaucho Launcher.
3. Authenticate securely.
4. Install or update the required Gaucho content.
5. Select a multiplayer server.
6. Connect to the persistent world.
7. See other players driving in real time.
8. Create or join a virtual trucking company.
9. Own trucks and participate in the virtual economy.
10. Complete jobs and deliveries.
11. Accumulate statistics, achievements and rankings.
12. Continue progressing even when disconnected.

### Persistent world

The world should remain operational even when individual players disconnect.

We need to distinguish between:

- **Persistent data:** accounts, companies, memberships, vehicles, economy, transactions, delivery history, progression and statistics.
- **Live session data:** connected players, positions, rotations, speeds, current vehicles, trailers and temporary world state.

The server should be authoritative for important multiplayer and economic operations.

We must investigate how existing systems handle these responsibilities and determine what Gaucho should implement independently.

---

# 3. The three systems to investigate

## A. HeavyMP

This is our primary open-source reference.

Investigate its publicly available source code and official documentation.

We want to understand:

- Overall architecture.
- Launcher architecture.
- Multiplayer client architecture.
- Server architecture.
- Server discovery and server management.
- Client-server communication.
- Networking protocol, where publicly documented or legitimately inspectable.
- How the game is integrated with the multiplayer client.
- How player positions and vehicle states are synchronized.
- How remote players are represented inside ETS2.
- How connection, disconnection and reconnection work.
- How server configuration works.
- How version compatibility is managed.
- How game versions and updates are handled.
- How mods and custom content are handled.
- How the system is deployed and operated.
- How authentication and authorization work.
- How the project is structured internally.
- What third-party libraries and dependencies it uses.
- What its actual limitations are.

Pay special attention to identifying:

1. The entry point of the launcher.
2. The entry point of the game integration.
3. The entry point of the server.
4. The networking implementation.
5. The serialization format.
6. The synchronization mechanisms.
7. The responsibilities of the client versus the server.
8. How the project communicates with ETS2.
9. What components could theoretically be reused.
10. What components would need to be redesigned for Gaucho.

**License requirement:**

Inspect the actual license files and applicable terms.

Determine which components can be reused, modified, forked or redistributed, and which attribution obligations apply.

We want Gaucho to have its own brand and identity. If using HeavyMP code requires attribution, document that explicitly.

Do not assume that every repository, asset, dependency or service associated with HeavyMP has the same license.

## B. TruckersMP

TruckersMP is a reference for a mature multiplayer ecosystem with a large community.

Its core implementation is not assumed to be open source.

Investigate only publicly accessible and authorized resources:

- Official GitHub organization.
- Public repositories.
- GameClientSDK.
- Official documentation.
- Public APIs.
- Public technical information.
- Publicly documented plugin interfaces.

We want to understand:

- How the ecosystem is organized.
- What functionality is exposed through its SDK.
- What events and game information can be accessed.
- How plugins interact with the client.
- What kind of player information is exposed.
- How the public API is structured.
- What information can be obtained about players and servers.
- What features belong to the launcher, client, server and website.
- How the ecosystem handles community functionality.
- How the project organizes its public documentation.
- What architectural ideas could be useful for Gaucho.

Important:

Do not assume the public SDK gives access to TruckersMP's internal multiplayer implementation.

Do not attempt to extract proprietary source code, bypass authentication, circumvent anti-cheat mechanisms, defeat security protections or reverse engineer private services.

We want to understand what is publicly available and identify architectural patterns that can be implemented independently.

## C. SCS Software Dedicated Server / Convoy

This is the official multiplayer implementation.

Investigate the official documentation, server distribution and publicly available technical information.

We want to understand:

- How the official dedicated server works.
- How sessions are created and managed.
- How clients connect.
- How server configuration works.
- What responsibilities belong to the server.
- What responsibilities belong to the client.
- How player synchronization works, where documented.
- What game information is available.
- How official multiplayer sessions handle compatibility.
- How mods and DLC compatibility are handled.
- What limitations exist compared with our intended platform.
- What official tools or interfaces could be useful for Gaucho.

Determine what we can legitimately use from the official ecosystem.

Do not assume that the official Convoy infrastructure can be converted into a 100-player persistent world.

Document its actual capabilities and limitations.

---

# 4. Engineering investigation methodology

This is not a superficial comparison.

Perform a structured technical investigation.

### Phase 1 — Repository and documentation discovery

For each project:

1. Identify official repositories and documentation.
2. Verify the source and authenticity.
3. Identify the relevant repositories.
4. Inspect directory structures.
5. Identify programming languages and frameworks.
6. Identify build systems.
7. Identify dependencies.
8. Inspect license files.
9. Identify executable entry points.
10. Build a component map.

If source code is not available, clearly state that.

Do not invent internal implementation details.

### Phase 2 — Static code analysis

For repositories with available source code, inspect:

- Project structure.
- Main modules.
- Classes and interfaces.
- Network abstractions.
- Data structures.
- Serialization and deserialization.
- Connection management.
- Event handling.
- Game integration.
- Configuration management.
- Logging.
- Error handling.
- Version management.
- Security mechanisms.

Trace important execution paths through the source code.

For example:

Player starts launcher → launcher initializes → player authenticates → server is selected → client starts → game integration initializes → connection is established → player state is synchronized.

Document the actual flow found in the code.

Include file paths, class names, function names and relevant code references.

### Phase 3 — Runtime investigation

Where a legitimate local development environment is available, investigate actual behavior.

Possible activities:

- Build open-source components.
- Run local development servers.
- Inspect application logs.
- Observe configuration changes.
- Examine network behavior in controlled environments.
- Measure CPU and memory consumption.
- Observe connection and disconnection behavior.
- Test version compatibility.
- Test player synchronization.
- Investigate failure and reconnection behavior.

Do not bypass security mechanisms or access private services.

Do not modify third-party production systems.

If a test cannot be performed, document the reason and what evidence would be needed.

### Phase 4 — Multiplayer networking analysis

This is one of the most important parts of the investigation.

We need to understand how a multiplayer trucking world can operate.

Investigate:

- Client-server architecture.
- Server authority.
- Player state synchronization.
- Position synchronization.
- Rotation synchronization.
- Velocity synchronization.
- Vehicle state synchronization.
- Trailer synchronization.
- Player interpolation.
- Prediction and correction.
- Network latency.
- Packet frequency.
- Serialization.
- Reliability.
- Connection lifecycle.
- Reconnection.
- Interest management.
- Spatial partitioning.
- Scalability.

Pay special attention to how a server could support 100 simultaneous players.

Investigate whether spatial partitioning, proximity-based synchronization, update frequency management and other techniques are necessary.

Do not assume that 100-player support is guaranteed by any of the three systems.

We need to derive a realistic architecture and identify its technical risks.

### Phase 5 — ETS2 integration

This is another critical investigation area.

We need to understand how an independent multiplayer client can interact with Euro Truck Simulator 2.

Investigate publicly documented and authorized integration mechanisms, including:

- SCS telemetry SDK.
- Game integration interfaces.
- Plugin architecture.
- Available game state.
- Vehicle information.
- Position and rotation.
- Speed.
- Trailer information.
- Game events.
- Mod loading and compatibility.
- Limitations of the available interfaces.

Determine what is possible through official interfaces and what would require additional authorized integration work.

Do not assume telemetry provides the ability to control or reproduce another player's vehicle.

Clearly distinguish between:

- Reading game state.
- Sending data to a server.
- Receiving data from a server.
- Rendering remote players inside the game.
- Controlling or modifying game behavior.

This distinction is essential to Gaucho's technical feasibility.

### Phase 6 — Gaucho architecture proposal

After completing the investigation, propose an architecture for Gaucho Project.

Consider the following conceptual components:

**1. Gaucho Launcher**
- Authentication.
- Game installation detection.
- Content installation.
- Content version verification.
- Mod management.
- Server selection.
- Connection management.
- Updates.
- News and events.

**2. Gaucho Multiplayer Client**
- ETS2 integration.
- Connection to the multiplayer server.
- Player synchronization.
- Remote vehicle representation.
- State interpolation.
- Event handling.

**3. Gaucho World Server**
- Persistent world.
- Connected player management.
- Player synchronization.
- Server-authoritative validation.
- Interest management.
- Session management.

**4. Gaucho Backend API**
- User accounts.
- Authentication.
- Companies.
- Company members.
- Trucks.
- Deliveries.
- Economy.
- Transactions.
- Statistics.
- Rankings.
- Events.

**5. Gaucho Telemetry Service**
- Collect game telemetry.
- Validate deliveries.
- Record player activity.
- Calculate statistics.
- Detect suspicious activity.

**6. Gaucho Web Platform**
- User profiles.
- Company management.
- Rankings.
- Delivery history.
- Economy.
- Community.
- Administration.

**7. Gaucho Content Infrastructure**
- Mapa Ceibo.
- Trucks.
- Trailers.
- Custom objects.
- Traffic.
- Mod manifests.
- Content versioning.
- Distribution and updates.

These are initial concepts, not mandatory implementation decisions.

Evaluate whether the proposed architecture makes sense and recommend changes based on your findings.

### Phase 7 — Technology stack evaluation

Evaluate technologies for each component.

Consider:

- C++.
- C# / .NET.
- Rust.
- Node.js.
- TypeScript.
- PostgreSQL.
- Redis.
- WebSockets.
- TCP / UDP.
- Protocol Buffers.
- FlatBuffers.
- Other relevant technologies.

Our existing experience includes full-stack development with React, Node.js, TypeScript and PostgreSQL.

We want a maintainable system, but we are willing to use lower-level technologies where necessary for game integration and multiplayer performance.

Explain the trade-offs rather than choosing technologies based on popularity.

---

# 5. Important architectural questions

Your investigation must answer these questions explicitly:

1. What is the most realistic way to create an independent multiplayer system for ETS2?
2. What parts of HeavyMP could legally and technically be reused?
3. What parts should be developed independently?
4. What can we learn from TruckersMP without access to its proprietary core?
5. What can the official SCS SDK actually provide?
6. How can we represent remote players and their vehicles inside ETS2?
7. Can telemetry alone support our multiplayer requirements?
8. What additional integration would be necessary?
9. How should the multiplayer protocol be designed?
10. Should Gaucho use TCP, UDP or a hybrid architecture?
11. How should the server synchronize 100 players?
12. How should player state and world state be persisted?
13. How should companies and the virtual economy work?
14. How should the launcher distribute and verify custom content?
15. How should we manage different ETS2 versions?
16. How should we handle map and mod compatibility?
17. What are the biggest technical and legal risks?
18. What is the smallest possible proof of concept that validates the most important assumptions?

---

# 6. Expected deliverables

Create a structured technical research report.

Save your findings in a new directory named:

`gaucho-research/`

Do not modify the source code of the investigated projects.

Create the following documents:

### `00-executive-summary.md`

A concise overview of the investigation, the three systems and the recommended direction for Gaucho.

### `01-heavymp-analysis.md`

Detailed HeavyMP architecture, source code analysis, dependencies, networking, launcher, server, integration and licensing.

### `02-truckersmp-analysis.md`

Public architecture, SDK, APIs, documentation, available interfaces and limitations.

### `03-scs-convoy-analysis.md`

Official server architecture, documented capabilities, integration mechanisms and limitations.

### `04-multiplayer-networking.md`

Detailed explanation of the networking architecture we should consider for Gaucho.

Include diagrams where useful.

### `05-ets2-integration.md`

Explain how Gaucho could integrate with ETS2, what telemetry can provide, what it cannot provide and which additional integration mechanisms are needed.

### `06-gaucho-architecture.md`

Proposed complete system architecture.

Include:

- Component responsibilities.
- Communication between components.
- Data flow.
- Database responsibilities.
- Networking responsibilities.
- Security boundaries.
- Infrastructure.

### `07-technology-decisions.md`

Recommended technologies, alternatives, trade-offs and reasons.

### `08-licensing-and-legal-risks.md`

Document licenses, attribution requirements, third-party dependencies, distribution concerns and technical boundaries.

Do not make definitive legal conclusions. Identify issues that require legal review.

### `09-proof-of-concept-roadmap.md`

A practical roadmap from an empty repository to the first successful multiplayer prototype.

### `10-open-questions.md`

List unanswered questions, missing evidence, assumptions and experiments required to validate them.

### `11-feature-comparison.md`

A comparison matrix showing what each system offers, what is publicly known and what Gaucho needs.

---

# 7. Comparison matrix

Include at least these dimensions:

| Feature | HeavyMP | TruckersMP | SCS Convoy | Gaucho requirement |
|---|---|---|---|---|
| Own launcher | | | | Yes |
| Multiplayer client | | | | Yes |
| Dedicated server | | | | Yes |
| Custom map support | | | | Yes |
| Custom content distribution | | | | Yes |
| Player synchronization | | | | Yes |
| Vehicle synchronization | | | | Yes |
| Trailer synchronization | | | | Yes |
| Persistent world | | | | Yes |
| 100 simultaneous players | | | | Target |
| Authentication | | | | Yes |
| Server discovery | | | | Yes |
| Company system | | | | Yes |
| Virtual economy | | | | Yes |
| Public API | | | | Yes |
| Telemetry integration | | | | Yes |
| Community platform | | | | Yes |

Use these labels:

- Confirmed.
- Partially supported.
- Not supported.
- Unknown.
- Not publicly documented.

Do not confuse an unknown feature with a feature that does not exist.

---

# 8. Diagrams

Where possible, create Mermaid diagrams.

Include:

1. High-level architecture of each system.
2. Gaucho proposed architecture.
3. Client connection lifecycle.
4. Player synchronization flow.
5. Telemetry data flow.
6. Content update lifecycle.
7. Persistent economy transaction flow.

The diagrams should be based on actual findings or clearly marked as proposed designs.

---

# 9. Research quality standards

Follow these rules throughout the investigation:

- Prioritize official repositories and documentation.
- Cite URLs and exact source files.
- Include file paths, classes and functions whenever possible.
- Distinguish facts from hypotheses.
- Mark unverified assumptions.
- Never fabricate implementation details.
- Do not infer internal TruckersMP architecture from its public SDK.
- Do not assume HeavyMP supports 100 players without evidence.
- Do not assume SCS Convoy can provide the functionality we want.
- Check the actual license of every relevant repository.
- Record the date of the investigation.
- Explain technical limitations honestly.

When examining source code, provide concrete references so another developer can reproduce your findings.

---

# 10. Execution strategy

Work incrementally.

**First:** inspect the current working directory and available development environment.

**Second:** identify and verify the official repositories and documentation for all three systems.

**Third:** create a research inventory and record the sources.

**Fourth:** investigate each system separately.

**Fifth:** perform the cross-system comparison.

**Sixth:** propose Gaucho's architecture.

**Seventh:** write the research documents and roadmap.

Do not begin implementing Gaucho's multiplayer client or server yet.

Do not create production code just to make the project look complete.

The priority is understanding the technical foundations before committing to an architecture.

If a repository is missing, determine whether it can be cloned from an official source.

If a required tool, SDK or game installation is missing, document it instead of silently skipping the investigation.

Ask for my approval before performing destructive operations, modifying existing projects, changing system configuration or installing significant dependencies.

---

# 11. Final objective

At the end of this investigation, I want to be able to sit down and make informed engineering decisions about Gaucho Project.

I want to know:

- What we can reuse.
- What we must build ourselves.
- How the multiplayer system should work.
- How to integrate with ETS2.
- How to support Mapa Ceibo.
- How to build a persistent world.
- How to approach the 100-player target.
- How to build our own launcher and content distribution.
- How to implement companies and the virtual economy.
- What the biggest technical risks are.
- What we should develop first.

**Think deeply. Investigate the actual systems. Follow the code paths. Challenge assumptions. Document evidence.**

We are not trying to build a quick multiplayer experiment.

We are laying the technical foundation for an independent trucking multiplayer ecosystem: **GAUCHO PROJECT**.
