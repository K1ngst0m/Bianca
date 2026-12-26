# Reading a scene in API 1.13

An extension can ask **who is here, what has happened, who spoke and what was selected** without reading game memory. The base player makes none of these queries. They never advance the clock, synthesize input, alter a message or write a save.

## Inspect a script without a dispatch table

Include `engine/events.hpp` and pass a decoded instruction to `fieldEvent(step)`. Use `std::get_if<Direction>(&event)`, for example, to handle every actor direction. The result owns its data. Keep `step.flow`, `step.target` and `step.predicate()` for branching. A typed request describes an instruction, with no guarantee that its target is present or that its effects have reached the screen.

`--coverage` counts sites with a typed reader, including tests and control flow. It checks actual operands and counts shared instructions once. `--unclassified` locates sites that yield `std::monostate`, including unknown routine selectors. These counts measure decoder coverage only. Use a live observation to check who acted, what changed and which route ran.

`--commands` includes clock control, camera mode, travel reset, screen blending, museum requests and credits. Read `scripts.clockRunning` separately from the current clock phase. The fiber's `ignoreYield` continues dispatch past a yielding instruction. `--resources` distinguishes cache requests, flushes and ignored hints. None of these queries load the requested resource.

## Gate a party line

The [example pack](../tools/party_example.hpp) has a conditional line and a fallback for the same location. Install it and join the supporting actor once. On a dedicated input edge, call this function with the stamp from the current callback.

```cpp
#include "engine/party_context.hpp"

bool openConversation(const bianca::Session &s, bianca::Stamp tick,
                      bianca::party::Party &team) {
    using namespace bianca;
    constexpr std::array gates{Flag::gate(Milestone::cleared, false)};
    const std::array rules{
        party::Condition{"route.open", gates, Character::bianca, Era::adulthood}
    };
    return party::beginAt(team, s, tick, rules);
}
```

The example requires Bianca in the active formation during adulthood before the clear flag. An unknown condition leaves its key absent. A stale tick, transition, command or dialogue blocks opening. The host chooses when to offer the action and how to display the page. The pack supplies its own text. The game supplies the language and location. See [the runnable tests](../tools/test_semantics.cpp) for installation, fallback, cancellation and synthetic fixtures.

## Read one observation

Call [Session](session.hpp) on the simulation thread with `const auto t = s.view().stamp`. Each method returns false and clears its output on failure. The capability bits advertise query support. The original `View::available` describes only the original view. Use a buffer per reader and copy any borrowed strings before returning from the callback. Keep caches local to one session. Discard actor indices and pending decisions across a restore or map change.

| Call | What it gives an extension |
| --- | --- |
| `s.story(t, story)` | [Story](story.hpp) owns the banks, regional directory, era and route. Compare optional booleans to `true` or `false` explicitly. |
| `s.field(t, field)` | [Field](field.hpp) maps formation to save records on local maps and the world map. Use `find(Character::bianca)` or `member(record)` after a reorder. |
| `s.scripts(t, scripts)` | [Scripts](scripts.hpp) links live entries, call stacks, objects and queued messages to the [scene program](program.hpp). |
| `s.stage(t, stage)` | [Stage](stage.hpp) reads movement, costumes and current formation. Pair with scripts to find the subject of an action. |
| `s.line(t, line)` | [Line](line.hpp) identifies a page and speaker evidence. Use `s.view().message` for the actual revealed words and progress. |
| `s.travel(t, atlas)` | [Travel](travel.hpp) reads discovered map markers, exploration cells and unlocked destinations in menu order. |
| `s.supplies(t, items)` | [Supplies](supplies.hpp) reads the party, reserve, worn gear, held items, bag and gold. |
| `s.screen(t, screen)` | [Screen](screen.hpp) separates the black or white transition from the independent color tint, including during map changes. |
| `s.rules(t, rules)` | [Rules](rules.hpp) owns a local snapshot of character, item and skill definitions. Read once after the tables load. |
| `s.recruitment(t, roster)` | [Recruitment](bestiary.hpp) includes the level bound, keeper and wagon gates and all occupied monster records, including those in storage. |
| `s.bestiary(t, book)` | [Bestiary](bestiary.hpp) owns monster definitions, encounter pools and the ordinary recruitment roll table for the loaded edition. |
| `s.growth(t, character, curve)` | [Growth](growth.hpp) supplies cumulative XP thresholds and single-stat growth rules by template. |
| `s.wild(t, atlas)` | [WildAtlas](wild.hpp) resolves random encounter pools by era, room, terrain and map layer. |
| `s.encounter(t, turn)` | [Encounter](encounter.hpp) describes the chooser, highlighted group or ally, submitted orders, executing action and queued effects. |

### Progress

`story.test(Milestone::fireRing)` checks a story gate. [Milestones](milestones.inc) also have stable text keys. Resolve them with `milestone(name)` and check the optional result before use. `milestoneName(bit)` returns an empty view for unnamed global flags. Inventory and the currently visible cutscene have separate lifetimes. `story.test({10, "sn", false})` checks that local bit 10 is clear. The ship and its port share the local bank. The active region can differ from the map prefix. `story.bit(bank, bit, slot)` exposes all eight bounded banks by number. Slot applies only to bank 1. Missing keys and conflicting spouse flags have no value. `story.entered(previous, flag)` detects a transition to the requested value only on adjacent observations in one generation.

For research, load [Scenarios](scenarios.hpp) once outside the tick. Supply four byte spans from the verified local disc in order, `DATA/EVENTFLAG/evflg0.dat` through `evflg3.dat`. The optional fifth byte span, passed separately as `load(volumes, labels)`, contains `flaglist.tbl` from the same edition. Iterate `entries()` and filter with `mentions(flag)`. Each entry owns a setup title, an optional localized label, an age code and a set list. Titles and labels use disc encodings. A setup records which bits it sets. It cannot establish every live predicate, the cause of a transition or the meaning of reserved bits. Keep derived catalogs local.

The route choice, wedding and later recruitment are separate. Use `story.route()` for the chosen branch, `story.spouse()` for the marriage flags, and `story.test(Milestone::spouseJoined)` for the later party event. Check the current formation separately. There is a brief interval where the choice is in progress and its identity is still unknown.

For the optional third proposal, `route()` returns `Route::debora` at engagement and `spouse()` follows at marriage. The two sisters share the household flags. The saved character record distinguishes them. Reading the household flags alone cannot identify the bride.

### Find the rule behind an interaction

Use a separate `Scripts` buffer per session. After a successful query, `scripts.running` lists scene, common, interaction and object fibers. `entry` selects the original script, `pc` points to the next instruction and `returns()` lists saved return offsets, outermost first. A nonzero `wait` delays the next dispatch. A single game tick can execute many instructions. A sampled program counter is not an execution log.

```cpp
#include "engine/scripts.hpp"

std::optional<unsigned> actorInConversation(const bianca::Session &s,
                                            bianca::Scripts &scripts) {
    if (!s.scripts(s.view().stamp, scripts))
        return {};
    auto owner = scripts.interaction();
    if (!owner)
        return {};
    return scripts.binding(*owner)->actor();
}
```

A script object belongs to the loaded scene. Its definition, variant, initial transform, optional shape name and entry selectors come from the local cast table. Its enabled bit and actor links come from separate live registries. An object can have no actor or several. Inspect `binding(index)->actors` for all matches. The single-actor helper rejects ambiguity. Use the script owner as interaction context. A narrator or another character can speak during the interaction.

The program owns its index. Reuse it only until the next query into that buffer. An exact image comparison detects replacement at the same address. The world can change even when the previous town name stays in the view. A pending local map change invalidates the query. The reader never installs a patch or executes a script.

### Dialogue and town services

Use `scripts.requests()` to separate queued messages, prefixes, service calls and yes/no prompts. A service takes three arguments. A truncated request makes the interpretation unavailable. The original words are still in `scripts.queue`. Use `scripts.dialogue` for requested panel coordinates, restricted mode, busy state and reply. Read the visible windows independently. The queue can already contain the following request while a page is visible.

[DialogueEvent](services.hpp) distinguishes a scripted page from a generated substitution, position, name input, notification or window control. `--dialogue` lists requests without printing local text. `--services` lists each service with scene and entry points. Filter by name with `--service`. Find shops and prize exchanges for an item with `--seller`.

Call `s.merchants(t, shops)` once per edition or after replacing a data source. `shops.stock(request)` uses the chapter and town in the request. A gold offer points to `rules.item(offer.item)->buy` when the item exists. Casino and medal exchanges include their own costs. `shops.room(map, era, living)` uses the current map prefix, the story era and the number of living members including reserves. A fixed group rate is charged only once. Unknown prefixes have no quote. A projected price or a queued service does not establish that a transaction took place.

### Match a companion topic

Use [party::responsesAt](party_context.hpp) once on a dedicated input edge to test several rules without running the command. The following example uses the synthetic hill scene in the tests. The scout can respond when the son's topic is eligible. The respondent assigned to a topic and the speaker of an authored line are independent.

```cpp
#include "engine/party_context.hpp"

bool openReply(const bianca::Session &game, bianca::Stamp tick,
               bianca::party::Party &team) {
    using namespace bianca;
    auto pool = party::responsesAt(game, tick);
    if (!pool || !pool->contains(game, "hill", 3, Character::son))
        return false;
    const std::array rules{party::Condition{"route.open", {}, Character::son}};
    return party::beginAt(team, game, tick, rules);
}
```

Keep the pool local to one session and observation. A missing pool indicates a blocked or unavailable preview. The `known` map contains only ranked options with an unambiguous respondent, a matching party definition and a dispatch target. A response can still qualify on the ordinary list after its contextual uses run out. A match means the game *could* choose it. The preview leaves the random stream, use counts and story untouched. On false, leave the native input path alone. For an actual selection or the displayed speaker, use the observations below.

### Native party responses

The original game has two separate steps for companion dialogue. One program offers reactions and another handles the player's choice. [Reactions](reactions.hpp) indexes both for one scene. Use `scripts.reactions()` on a running game or construct `Reactions table(program)` offline.

1. Inspect `scripts.conversation` for the game's current options. Contextual offers come first. Counts, previous uses and list membership can change when the game refreshes the command. Cached options can outlive their map. Never force a selection from a saved list.
2. Look up `table.find(option.key)`. Each offer identifies its instruction PC and model. Inspect the program at the offer to find its location in the producer. A dispatch key can have more than one offer or no known producer.
3. Read `scripts.selectedReaction()` during dispatch. The last selector can persist after dialogue closes. The query requires the active common entry as well as the key. Inspect `companion()` for a party definition or `guest()` for a guest without one. A conflicting assignment leaves the identity empty.
4. Visit `*reaction.target` to enumerate possible messages and follow-up actions. For the actual page and speaker use `s.line`. Multiple pages, another speaker or a choice can follow a single selection. Changing the response list or inserting a new party command is outside these read-only queries.

To preview the entire registration pass, call `scripts.refreshTopics(story, team)` at one stamp. Read `guards` in execution order, `attempts` for each offer and its eligibility result, and `writes` for projected changes to story banks. Only the copy sees those changes. A missing result means a required observation is absent or the route cannot be safely projected. A blocked refresh leaves the current offers intact. A scene without a registration script clears only the ordinary list when refreshed. Pass `pass->offers` to `history.preview` to rank the result.

Copy `*scripts.conversation` before exploring a change. `beginRefresh()` clears ordinary offers for a new registration pass and refuses after three uses. Pass `ReactionEvent::read(i)` results from the taken branch to `apply(event, supplies)` with matching samples. When filtering is active, the first matching active party member must be alive. Guests have a separate lookup. Costume aliases are folded for eligibility and `topic(model, index)`, while stored offers retain the original models. Each list holds up to 300 entries. Removing a key drops just its first occurrence per list. A new priority list resets the count and starts a timer. Call `advance(steps)` with movement-counter increments, not video frames. At 16 increments the priority list and use count expire. These operations edit a detached copy. They never run a script or choose the spoken response.

For the native random choice, include [topics.hpp](topics.hpp). Read `s.topics(t, history)`, `s.scripts(t, scripts)` and `s.supplies(t, team)` at the same observation. After registration, call `history.preview(*scripts.conversation, team)` on a valid list. A missing preview means incompatible inputs. An empty candidate list sends the game to its fallback. Keep the selection alive when reading `selection.pick(randomWord)`. A topic retains its key, archive slot, prior uses, character when known, local or shared scope and contextual status. Its character is the respondent requested by the script. A guest can have no character definition.

Topics with three uses are skipped. The game chooses the list with the lower minimum use count and favors contextual topics on a tie. It then chooses among equally used topics in archive order. Keys from 500 up share a scope across maps. During the eligibility pass a shared key also changes the lookup for later offers on the same list. Preserve offer order when experimenting. The preview leaves both history and the game's RNG untouched.

Use `scripts.conditions` for filtered controller input, travel and camera conditions. A button can be held while field input is locked. `Flow::jumpWhen` retries the same operation on failure. Party checks distinguish living humans, active monsters, wagon access and temporary guests. A test of the hero's pack follows the hero even after reordering the party.

Use `--bounds` to find temporary walls and floors, group translations, exit filtering and party gates. `scripts.landmarks.bounds` owns the extra quads in registration order. Their masks select collision passes 1 and 2. The first pass also requires `firstPass`. Keep these separate from `s.collision` map geometry. `allowsExit(label)` checks only the exclusion list, with case-sensitive substring matching. Enabling exit checks reloads map defaults. Party switches change one bit in each mask. `formationGate()` checks the full formation mask and busy latch. This does not establish control of the party.

`scripts.landmarks.contacts` lists named contact triangles in dispatch order. A script can ask whether a label occurs, whether a unit step moves closer to the first matching triangle, or whether a world exit leads to a given region. The direction test uses the simulation heading. For a scripted effect use `scripts.cueReady[channel]` on channels referenced by this scene. A cue waits on the enabled components of each track. Invalid lists and unreferenced channels have no value.

### Travel and exploration

For a return visit, inspect `atlas.pins` with `pin.matches(map)` and `pin.discovered`. A marker can cover several map variants. For a travel command check `atlas.stop(Destination::portSelmi)->unlocked` after a successful query. Unlocks are independent of map discovery and do not imply that a spell is currently usable. `atlas.menu` keeps the game's order and local name bytes. Filter it by `unlocked` to index destinations by menu selection. `atlas.revealed(realm, column, row)` reads exploration progress, independent of a map overlay or forced marker. Coordinates use a 16 by 16 grid.

### Following a scripted action

A waiting script can resume before every animation ends. Check the actual predicate with `evaluate`. The motion wait respects the secondary-track flag, the primary wait only needs movement to stop, and the animation wait checks the clip limit and the sum of active track values. `Choreography::playback` gives the latter observation even for a moving prop. A missing track or absent subject can leave a guard unresolved.

Read `ObjectEvent::controls()` for the facing, look and animation changes made together by a variant. In `Choreography`, `animationGate` is one permission. `animationAllowed` includes the other permissions and force override. `animationPending` records a request to update the model. `animationHeld` reads the applied track hold when a model exists. None of these implies the model is on screen.

`residentThroughObstacle` and `propThroughObstacle` in a binding describe separate exceptions to the interaction line check. They do not remove collision or guarantee that a conversation begins. Inspect them by object key even when no render actor is currently bound.

Look up a running fiber's PC with `scripts.program().at(f.pc)`. Pass that instruction to `Direction::read` or use `--actions` for scripted movement, path building, ground references, facing, watches, spins, animation, opacity and waits. A watch follows another actor. A turn to face someone uses the other actor once. `--object` includes both endpoints. `destination(from)` applies an axis mask to the preceding queued destination or, without one, the current position. For a fade, `value` is the target opacity and `duration` the decoded timer. For a jump, `value` is the signed vertical velocity after preset expansion. Preserve the opcode and mode when two variants share a direction. The current PC is a sample. Single-step commands can finish between samples.

`stage.resolve(cue.subject, scripts)` accepts an object, definition, formation rank or appearance selector from the same latch. It accounts for the horse and cart and checks the formation's requested appearance independently of the visible model. A fallen companion can have a different visible model. Ambiguous bindings fail. An exact costume takes precedence over a unique related appearance. Use the returned actor index with the matching field observation for party identity. An asset key is for appearance only and can be empty for a dynamic model or prop.

`enqueue-pose` queues a position and yaw. Its subject can also be a physical field slot, including the horse and wagon. Resolving the same number as a formation rank would skip those actors. Use `actor.poses[j]` with `actor.route[j]` for the queued rotation in radians, variant, remaining wait, original wait and elapsed steps. An enqueued destination may follow an earlier point. `turn-rate` takes degrees per tick. `actor.turnStep()` gives the scaled angular step unless positive `turnTiming` specifies a duration. `extraAnimationSteps` counts additional model advances.

For a resident, `binding(id)->motion` describes the first registered path controller of the enabled object. `path.at(t)` previews the curve and `next()` uses the impending tick counter, before collision and ground correction. A missing or malformed path does not invalidate the actor or its waits. Use `Choreography` for the live animation, tracked actor slot, spin, opacity and fade. Actor slots are local to a sample.

`ready()` implements the motion wait condition, including the secondary track when requested. While moving, a valid path provides a waypoint index and `destination()`. Absence of a path does not imply a collision. Identify collisions with the geometry query.

A field script can follow the current vehicle. `scripts.triggerPoint` samples the reference point actually tested for entry. `TriggerBox::read(step)` returns ordered bounds and a flag for an outside test. All six faces count as inside. `scripts.test(pc, story)` includes the inversion. A missing point cannot pass an outside test. These volumes trigger events and are independent of the movement collision mesh.

Use `--effects` for visual cues and `--sound` for track and sound effect requests. [SoundEvent](signals.hpp) retains the script selector. `scripts.music.resolve(request)` reads the local track table or the stored selection for a restore. A requested track, the saved selection and the playing stream can differ. Sound effects use their own group and selector. The extended play form carries reserved words that the game reads and discards. No audio data is returned.

`VisualEvent::read` decodes question and exclamation markers, emitter starts, attachments and stops. `--markers` selects just marker creation and removal. Relative starts sample an actor once. A follow command binds an existing emitter and supplies a local offset. Marker and emitter keys live in separate lists. Use slot order for repeated keys. `scripts.markers` reports live positions and identifies the resource when its table is available. `scripts.emitters` distinguishes an attachment from a unique stage actor match. Registration does not prove visibility.

`FocusEffect` starts a paired focus or releases it. `scripts.focusTween` gives the two points sampled at entry (ten units above the origins), the direction and the remaining radius and intensity changes. `stage.links` contains live source and target actor indices with their two offsets. `actor.preserveHeading` keeps the existing facing during formation updates. `actor.bodyMode` reports the registered collision mask when available. A deferred sound request sets `scripts.music.effectPending` until the game consumes it.

`scripts.effects` contains registered transform lists, including position, radians, scale, duration, interpolation mode and loop state. `active()` indexes the controller cursor. The wait condition checks enabled components independently of this list. A stored transform alone says nothing about current visibility.

Use `--camera` and [CameraEvent](camera.hpp) to distinguish actor-relative moves, paired shots and paths with multiple control points. `--object` also finds camera references. During a supported move, `eyePath` and `focusPath` expose separate progress, increment and Bezier controls. `at(t)` previews a path at normalized time including easing and the controller offset. It is an approximation for inspection. Read the live pose for the current tick. A missing path leaves a valid pose usable.

`scripts.camera` describes the field eye, focus and two motion flags at this latch. The script can wait for one track while the other continues. For the rendered projection use the presentation sample. Use `stage.resolve(subject, scripts)` to find a visible actor unambiguously. For the actual branch use `stage.test(step, scripts)`. Script comparisons use dispatch slots. In `stage.scriptSlot` an empty result means unavailable, while `-1` is a known absence. Two absent subjects compare equal in the script. Spatial checks instead fall back to actor zero. Neither rule establishes character identity. `stage.cast->wardrobe.model(id)` maps an appearance for this era and outfit before the formation lookup.

Actor volume tests use the live transform and visibility. The approach guard expands both actors' boxes according to their individual profiles and the scripted spacing. A prop proximity guard checks a separate set of search points and bank 6, even for props without a render actor. Its range is strictly less than 25 units in three dimensions.

### Check a local edition

Use `--audit` for a read-only pass over character lessons, initial loadouts, drops, enemy policies, regions, event battles, scene commands, direct destinations and message references. It reports counts and exits nonzero for broken references, unknown effects or unclassified instructions. Unregistered responses can be selected indirectly. This check neither plays the game nor validates the entire disc hash.

`--skill ID` prints the effect family, selector, resistance channel, MP cost, roll ranges, learning levels and possible enemy users. `--article ID` prints an item's effect, equipment bonuses, initial owners, enemy drops and users. Slots are zero-based. These are definitions, not a claim that the current actor can perform an action. Use `--item ID` separately to find script sites.

### Inspect a scene without a running game

Build the optional [scene query](../tools/scene_query.cpp) with the root project's disc dependencies. It reads a local ISO or CHD in memory. Use the verified original for the edition. The program digest identifies the executable only. No resource files are written.

```sh
cmake -S . -B build-tools -DCMAKE_BUILD_TYPE=Release
cmake --build build-tools --target scene-query
query() { build-tools/scene-query --disc "$DISC" "$@"; }
query --audit
query --skill 13
query --article 19
query --cast
query --resident bianca
query --speakers
query --speaker captain
query --progress
query --milestone biancaChosen
query --flag 0 633
query --map dob5 --variable 16
query --map cdf1a --object 75
query --map mhm1f1 --path 8908 9204
query --map cef3f5b --reaction 6
query --map cef3f5b --message 516479
query --coverage
query --unclassified
query --commands
query --resources
query --battles
query --battle 7
query --foe 229
query --item 232
query --inventory
query --treasure
query --roster
query --member 213
query --recovery
query --gold
query --services
query --service church
query --seller 1
query --map mak --dialogue
query --travel
query --camera
query --actions
query --markers
query --effects
query --awards
query --routines
query --routine lead-with-hero
query --wild
query --bounds
query --doors
query --screen
query --sound
query --destination world
query --actor 67
query --conditions
query --condition actors-touch
```

Set `DISC` to the local image first. The flag search finds readers and writers of a choice bit. The path search follows a possible route from the scene entry to the write. Reaction and message queries connect an offer to its dispatcher and a message. Item queries find script checks and changes. Actor queries list party offers for an exact model. Omit the filter to count decoded records. Matches go to standard output and totals to standard error. Exit codes are 0 for success, 1 for errors and 2 for no match.

Find scripted transfers and return points with `--destination`. Use `--travel` for the surrounding leader moves, controls, path and service requests. Scene names are normalized to lowercase. A transfer is a request. While one is pending the next one is ignored. Compare `view.map`, `view.loading` and `atlas.leader->pending` to distinguish the active scene from its requested replacement. Other exits, such as door contacts, need not be script instructions.

`atlas.remembered` is the destination selected by the last stop command, independent of menu order, the unlock bits and the return point. `TravelEvent::phase()` translates a script clock request into the simulation phase. A field with a valid leader and formation exposes `atlas.trail`. Its 64 history points can be seeded by event commands. `target(rank)` reads the controller target for an occupied follower slot, starting at rank one. Use the field pose for the actual position.

`atlas.returnPoint()` prefers a pending one-use override, then the regular target after consumption. Missing or invalid override data leaves the result unknown. `leader->next()` checks both the route cursor and the running bit. An exhausted path can still contain all its points. The control release bit covers one script lock only. Read the input owner before offering controls. For offline path planning set `Itinerary::world` for a world script. Its cylindrical projection is approximate. Use the live itinerary for exact positions.

`Instruction::scalar` reproduces the VM's truncation of a signed word through binary32 before it becomes a coordinate. This matters at trigger boundaries. Use `operands` when exact on-disc bits are required.

When an event temporarily reorders the party, use `FormationEvent::read` and `items.arrange(event, era)` to preview it by save record. Family scenes prioritize the hero, spouse, children and other human companions, including fallen members. In childhood the cub also joins that group. The people-first variant sorts living humans ahead of fallen ones. Active count depends on wagon ownership, the minimum requested by the script and any solo override. `items.savedOrder` is available only when the saved list is still a permutation of the party. Use the next sample to confirm the change.

Follow a character change with `RosterEvent::read`. Use `--member` for direct model references. A resident joins by scene object instead. Find these with `--roster` or follow the object from its definition with `--object`. The order can be deferred and a full party can decline a request. Verify the outcome on the next formation snapshot. The inventory query also lists whole-record transfers and discards, which have no single item ID.

For a proposed heal, pass `*Recovery::read(i)` (after checking availability) and a formation rank to `items.preview`. It projects HP and MP without mutating the party. A partial recovery sets a fraction of the maximum and can reduce a member's current value. Rest skips fallen members. Revival skips living members. Script effects on flags and any revival fee are separate. For a wallet change `GoldEvent::after` takes the raw wallet, its cap and the state of global flag 3. An odd balance normally rounds up when halved and rounds down when masked.

Use `--conditions` for the list of names, instruction forms and counts in your own edition. Select a name with `--condition` to see its use sites and possible callers. On a live session read `instruction.predicate().source` to see which data is required. With all four snapshots from the same tick, `bianca::evaluate(pc, scripts, story, &stage, &items)` checks the guard at that moment. Check for an empty optional before testing the boolean. An answer to a choice can still be pending.

A nonzero `fiber.wait` is a timer. At a `waitUntil` instruction a false result means the operation would retry at the same offset. A true result permits the operation, which may itself start a battle or request another service. A `jumpWhen` retries too, but transfers to a target on success. Some waits have additional conditions.

- `message-ready` checks queued pages and the applicable message or input lock. `windows-closed` also inspects active windows. A command can still own the screen after printing finishes.
- `battle-start-ready` checks a scripted fight's entry conditions. `transition-clear` waits for the main screen transition to clear, including the hold phase. Older queries can still use `battle-idle` for this condition. Report victory only from the battle result.

Read `ScreenChange::read(i)` to classify a request and pass it to the matching controller's `requested` method. `next()` previews a single controller update. A held white or black screen stays covered until release. A tint can keep its previous RGB while its opacity changes. Fractional steps can leave a final update after the requested duration. Sample the actual controller to confirm completion. Use `view.display.visible` for submitted black fades, since simulation and presentation can differ.
- `wait-input` respects the requested input sample. Holding a button need not produce a new press.
- `travel-ready` can stay false after a mode change until control returns. The live reader leaves the transition latch intact.
- An absent actor or an invalid window table can leave a wait unresolved. Observation cannot clear a cue, advance a timer or consume the input.

Offsets are decimal within a single program. Each entry gives offset, owner and channel. A scene can have several owners for a shared routine. A branch marked `take` needs the condition to hold, while `skip` takes the other side. [RouteSearch](branches.hpp) tracks calls, returns, writes and tests of flags, object presence and signed counters. An assignment or exact equality establishes a counter value. Additions wrap at 32 bits. Live inputs such as party size, battle results and museum choices clear stale values. A wait can observe a new value. This is a shortest structural example within those constraints. Other fibers, item checks, random choices and player input can make it infeasible. Search exhaustion reports a limit separately. Confirm timing and availability with a real replay.

Call `Program::load` with one unrelocated ACST member from a verified local map or world chain. It checks the object table, bounded operands, entry points and direct branch destinations. Invalid or unsupported data clears the result. Both readers use the same decoder.

- Iterate `entries()` for global selectors and object events. Use `visit(entry.pc, callback)` to collect possible dependencies including shared subroutines and both sides of conditions. It visits each reachable offset at most once. This is a conservative graph, not a prediction of the player's route.
- For each instruction, `flag()` separates tests from set, clear and toggle operations. Banks 0, 1 and 2 represent global, selected regional and temporary state. Use `scripts.test(pc, story)` with the same stamp to evaluate a supported flag, enable bit, reply, register comparison or selector. Unknown tests have no value. The 64 signed variables are separate from the bit banks.
- `variable(slot)` identifies writes, comparisons and message reads. Slot zero covers single results. A collectible selection returns the first message, an optional follow-up and a completion bit in slots 0 through 2. Use `after(previous)` to propagate constants or `test(current)` to check a signed comparison. On `dob5`, variable 16 is initialized, overwritten with the battle turn count and tested against 16. Both outcomes remain possible from the entry.
- `objectEvent()` separates presence checks, enabling at the default position or specified coordinates, placement relative to a subject, mode selection and disabling. The enable bit alone does not guarantee a visible actor. Scope `--object` to one map to see these operations and direct choreography references. A formation or model selector can name a different object after a party change.
- `message()` identifies an enqueue instruction. Pair its ID with the same scene's MSDA directory. The live `queue` contains pending entries and can include a choice sentinel. Use `s.line` for the displayed page. Shared string storage can make the ID ambiguous.
- `flow`, `target` and `next` describe control flow. Other operands retain their numeric values. Use `scalar(i)` for floats and `literal` for the owned string. Unknown instructions on other discs can lack an effect decoder. Zero padding is indistinguishable from a stop instruction outside reachable paths.

Use `--progress` for a global flag index. `--milestone NAME` lists the sites
and the IDs of each setup containing the flag. A map filter narrows the
instruction counts. Tests and writes count direct script instructions.
Separate columns show container claims, locks, lineup selection, shared
routine writes and track requests or waits. Pins, tracks and Zoom stops
have independent identifiers. A numbered pin can be in a different realm.

For example, `--milestone waterRing` includes the container that can award
the ring. Registering a container does not claim it. `--flag 0 9527` shows
the request and wait sites for that track. A wait may test or clear its
pending bit. Use `FlagLinks::read(step, &scripts.music)` and iterate the
result's `entries()` for live track remapping. Omitting the table uses the
stock mapping. Links describe potential uses, not execution counts.

Use `current.changes(previous, visitor)` for actual changes between two
consecutive story snapshots from one session. It visits every changed
bank, slot and bit with the resulting value, including local banks outside
the active region. It returns false across generations, skipped ticks or
region table changes. Changes entirely within a tick remain invisible.
Use `story.entered` to check just one gate. A bypassed scene can have its
flag set already.

### People and words

To find dialogue across costumes, run `--speakers` to list credit keys and counts. Use `--speaker captain` to get scene, message and page identifiers. Cross-reference a result with `--map NAME --message ID`. A shared title can cover several people. This search indexes the local text directory, including messages without a direct script reference.

For a live extension, construct [Voices](voices.hpp) once per verified language and resource set. Use `local::messages` in [scene_data.hpp](../tools/scene_data.hpp) on each unpacked scene. Pass true for English trailer support only. Call `learn(scene, id, pageText)` on page zero before looking up credits. Only local label spellings are retained. Call `credit(session, line)` at the current latch. Blank means unavailable. A credit reflects the local script even if another edition attributes that page differently. A plural credit like `twins` cannot select a single participant.

Use `SpeakerHeader::parse(page, language)` for a borrowed view of the original label, anonymous marker or name token. For a known source, scene and page, use `SpeakerHeader::read`. It separates a sample notice from dialogue and marks page-specific evidence as inferred. The live reader resolves hero, child, spouse and sabrecat tokens through the matching record. Both possible marriage flags at once leave the spouse unknown. A sabrecat can change character definitions as it grows.

Use `--cast` to count resident definitions by role, then `--resident bianca` to locate costume variants, scenes and object entries. This counts potential appearances even when a story gate currently hides the actor. A resident role and a speaker credit are independent evidence.

[Resident](appearance.hpp) resolves a scene definition to its field model. For a guest selector, `scripts.resident(object)` uses the saved cast at this tick. It describes what would spawn now. For an existing actor use `stage.resolve` and `appearance()`. `monsterModel()` gives the asset family number, independent of the current enemy slot. Keep the script definition, current model and saved character when identifying a unique subject. Multiple villagers can share the same role.

A character definition, an adventure record, a field slot and a model ID answer different questions. A cart and horse occupy slots without consuming people. A unique resident in the interaction sequence can be engaging or engaged. `field.contact()` returns null on ambiguity. Attachment identifies scene membership only. `movement(a, b, index)` compares adjacent poses and animation selectors, including scripted travel. Stillness alone cannot identify a wall, an idle state or a menu. Other animation and task numbers remain native values.

Use the source, message ID and zero-based page together. The source can be scenario, system, battle or generated. Generated notices have no reusable script ID. The original cursor can still be showing one result while the next one is pending. A label, a unique roster name, a child name placeholder, a verified scene rule and an anonymous contact are distinct attribution bases. A contact is a candidate. Narration can have a contact without an identified speaker. Do not use the voice tag as an identity or reveal a hidden name to the player.

A fixed party member can be identified through the current edition's template when a transferred log uses another language. `Attribution::templateName` keeps the script label distinct from the saved name. Arabic compact cells are expanded only for identity comparison. Hero and child template names are never used for that fallback. Conflicting matches remain unattributed. When two messages share the same payload or one is a suffix of another, the cursor cannot prove which was requested. The reader declines the ambiguous page.

[Speakers](line.hpp) can bind a verified character to one disc, map and page. Its lookup first checks the originating session and stamp, then checks the host rule and finally the observed identity. It never changes the original script. Unknown or ambiguous speakers stay unresolved. Verify new rules in the actual edition.

### Battle

Feed each successful encounter sample to one `Round` per session. While an action is playing, `round.choice(t, turn.playing->source)` retrieves an observed order if available. A missing tick invalidates playback history. Starting in the middle of an action cannot recover an earlier selection. Use `turn.command(s.view())` to inspect a focused panel when the edition exposes windows. Use the existing input path for commands and cancellation.

Keep these observations separate.

1. A cursor highlights a possible target. Cancelling can discard it.
2. An order can name an enemy group or an ally. Some modes choose a target automatically. An offensive spell group requires observing the choice transition.
3. A playing action has a source and execution code. Effects have individual sources and destinations. Combatants 0 through 3 are allies. Subtract 4 from an enemy index to look up the corresponding native enemy slot. A consumed or missing destination can be empty.
4. An effect value is a native parameter. Use [Combat](battle.hpp) for observed HP changes and rewards. A text announcement can come much later. Never derive the selected target or attacker from lost HP.

### Random encounters

Use `--wild` to locate script switches. At a live stamp, `atlas.state.allowed()` checks the master and script switches together. `atlas.current` resolves the controller's room or ground tag including an override. The last selected pool can still belong to a previous step. Use `atlas.room(era, key)` or `atlas.world(era, layer, tile)` to query alternatives and `book.region(zone.pool)` for enemy choices. A zone is a candidate, not proof of movement or combat.

For an ordinary walking check, pass a caller-supplied random word to `atlas.next(first)`. Inspect the reason before using `test`. If present, `test->draws()` counts the original random draws and `test->check(first, second)` replays the unmodified step comparison, including the minimum step count. The first draw can set the divisor or be the roll itself. This helper never advances the generator. It does not apply player rate overrides, schedule an encounter or model forced battles.

### Enemies and encounters

Use `turn.defense(index)` to query a [resistance profile](resistance.hpp) in that same frame. A copied fighter takes its grades from the copied character, then uses the enemy rate curve. The original record and the copy can have different chances. The reader scans equipment without rebuilding the game's scratch list. A missing reference invalidates just that defense profile.

Use `article.bonuses` for multi-stat gear. On each active profile, `physical` includes equipment, copied stats, temporary modifiers and the current guard factor. For tactical comparisons call `source.estimate(target, Strike{skillId, scale})`. An ordinary attack uses the default strike. A score can be negative. The planner does not roll damage or write back depleted stat modifiers. Read the action log separately for an actual hit.

For a [physical damage roll](damage.hpp), pass `turn.hits.roll(source, target, hit, words)` the profiles at **resolution**, the execution code, scale and critical eligibility for this hit, and a span of caller-supplied random words. The result includes damage, critical, impairment miss, target protection, focus consumption and the exact number of draws. Advance the caller's span by `consumed` for the next hit. A short span returns no result. Use `carrier.attack(rules)` and `turn.hits.reserve(attack, target, words)` for the reserve intervention during random magic. These formulas leave target selection, evasion checks and later HP limits to the enclosing action. Never substitute a later snapshot for the source state or infer the selected slot from the amount.

Call `skill.check(*defense)` or `article.check(*defense)` for the native effect rate. Use `use.channel()` and `use.empowered()` to distinguish a stronger variant from a different channel. The legacy `affinity()` keeps the packed byte. No check is returned for an unknown channel or the neutral random branch. `check->passes(randomWord)` evaluates the skill roll from a supplied word without consuming a draw. The rate is an intermediate result. Target eligibility, damage, prevention and the message displayed are separate observations.

Include [effects.hpp](effects.hpp) and call `resolve(turn.hits, definition, target, words)` with a skill or item and a defense profile. For a physical sacrifice pass the attacker's profile as the last argument. Read `effect` to interpret `amount` as a magnitude or success flag. The recipient selects the native range in each direction. Equipment can add vulnerability or reduce damage after percentage resistance. Permanent stat items require a party record. Missing data returns no roll, distinct from a successful calculation of zero. Only call this for an actual effect dispatch. A skill definition alone does not authorize its use, schedule a summon or select a target.

Read the bestiary once per loaded edition. `turn.opponent(fighter.index)` uses the combined combatant index. It returns the initial definition, current form, HP, MP and copy status. Invalid or absent entries stay empty. Match a group by `fighter.group`. A selected group may have multiple live members.

- `book.monster(foe.current)` gives the current form's base stats, six AI slots, base rewards, loot and possible recruit. The original name can persist through a phase change. HP in the definition can differ from both current HP and starting HP. AI slots have a separate command space.
- Use the definition at `foe.dropSource()` with `dropDenominator(foe.copied)` for the ordinary item roll. The base numerator is one. The separate drop-rate option can adjust the result.
- `book.recruitDenominator(id, owned)` returns the denominator of a normal join roll for zero, one or two prior recruits. Missing entries include scripted recruits. Neither a nonempty denominator nor a permissive region establishes eligibility. Progress, level, the defeated enemy, storage and party rules also matter.
- Use `--battles` to list fixed fights with their launch counts. `--battle ID` and `--foe ID` show scene entry points by event number or opening opponent. `step.battle()` identifies a scripted request. The first two setups select the arena dynamically. A zero-quantity parameter does not add a monster. The local battle member has 43 setups, 50 groups and 66 starting enemies. Scene scripts request 42 distinct setups at 58 sites per edition.
- `turn.event` reports the original setup, round counter and current phase ID when the selected record matches the loaded directory. If available, `book.events.find(turn.event->id)` describes the opening formation. The phase ID can change. New arrivals or transformations can change the active enemies independently. An uninitialized directory leaves `book.events` empty.
- `book.region(*turn.region)` gives the pool metadata when the index is available. The ten slots retain their weights, quantity parameter and monster IDs. A special entry can require night. Fixed encounters can keep the previous area's index. Inspect the live opponents to know which monsters appeared.

### Enemy decisions and special effects

Each monster has six decision slots. Resolve a slot with `auto plan = enemyPlan(monster.actions[i])`. `rules.definition(plan)` follows spells, abilities and item use to the same local definitions as player orders. Two policies can choose the same spell with different target logic. A gesture can refer to a message that looks like a spell, with no actual cast. Check `plan.kind` before using the ID.

In playback, `action.policy` is the enemy decision recorded by the game when it agrees with the execution kind and relevant ID. It can be unavailable during overrides, transformations or interrupted actions. Do not use it to forecast a move. An executed order and its queue can differ, for example when an attack misses. For random magic, `randomCue(entry.result)` identifies the specific phase, including announcements, transformation, a reserve attack or the return to the wagon. A cue alone does not establish damage.

### Recruitment and reward decisions

Use `book.check(roster, monsterId, regionId)` to explain the first unmet gate for an ordinary candidate. A roll needs an eligible area, a wagon, fewer than 200 stored companions, a capped hero level within seven of the area level or higher, and both story gates. The keeper conversation and wagon purchase are separate events. The game counts prior recruits by character template across storage and the formation. A third copy is the limit. The optional scripted branch skips area, level and story checks and still requires a valid rate entry. Use it only for a known scripted candidate. A roll describes the unmodified game before rate options and battle-specific suppression.

Read `turn.settlement` during the initial reward display. It can span many ticks. Its item and character IDs are the actual decisions, including rate options. The two monster sources can differ. An absent offer can still have a candidate. A defeated candidate can leave the active fighter list. On a new encounter the previous tally is hidden even if its values still reside in memory. To count victories once, use `combat.victory`. To confirm item receipt or acceptance of a companion, check the later inventory or storage change.

### Item ownership and party checks

`items.test(step)` can distinguish zero HP, a conscious member at or below a quarter of maximum HP, full HP, any deficit and a conscious injured member. MP conditions distinguish empty, full and below full. A party-wide knockout test considers active slots only. A full personal inventory uses the final slot, independently of the bag. Some story checks always include the reserve even when the wagon cannot be reached.

Use `--treasure` and [Treasure](treasure.hpp) for search rewards, including empty, conditional and trapped props. `--object` finds the registration and `--item` includes item offers. The same object may be registered more than once. `--flag` lists explicit flag commands only. For the live registration inspect `scripts.binding(id)->prop` on the enabled prop, then `prop->treasure`. The optional `monster()` maps a trap number to its encounter opponent. `depleted(story)` tests the global collection bit, independent of the access check. A registration alone never proves a transfer.

`prop->check(story, items)` reports the lock result at one stamp. Conditional offers use a second global flag. Ordinary doors can distinguish no key, the wrong key and a matching key. Field keys may be available through a wagon override (`keysFromReserve`) even if an ordinary inventory condition excludes those carriers. Neither check proves proximity or reachability.

Use `DoorEvent::read` with `scripts.searchPoints` for opening, blocking and open-state tests. Each entry separates its registration row, object key, type, active and blocked bits, opening and closing queues, and area-relative open bit. `nearby` tests only the three-dimensional search radius. Supply the current player position for player-relative requests. Direct state changes use a radius of 20. Animated opening on `cfout` extends the radius from 25 to 100. Blocking and the legacy search predicates keep the ordinary radius. A nearby door can still be locked, hidden or busy.

Look up a carrier by save record with `items.member(record)`. Use `stats.items` and `equipped` in parallel. `wearing(Gear::weapon)` returns an item ID. Use `rules.item(id)` to look up its definition. A carrier can also hold unequipped copies. The first `active` members are the active formation. Remaining members can be present and temporarily inaccessible.

- `items.count(id)` counts the literal items in every hand and in the bag. Pass false to exclude reserves. `inBag(id)` and `carrier.count(id)` count one location.
- `ItemEvent::read(step)` distinguishes checks, award requests, removals and additions to the bag. A request can precede a choice. Check the next inventory observation to verify the result.
- `scripts.test(pc, story, &items)` evaluates the native possession rules, including reserve access and the one-way substitution of item 233 for 232. A carrier-only check ignores the bag. Other guards distinguish party presence from being alive, active size from total size, and the script phase from the continuous clock. All inputs must come from one latch. No guard simulation advances the scene.

### Scene effects and shared calls

`AmbientCue::read` identifies light pulses, position and direction of point
sources, timed sources, particle presets and seasonal transitions. Query
`scripts.atmosphere` for the four live channels, remaining signed timer,
requested and active states. `canStart` checks controller gates only. A free
gate cannot guarantee that an asset is available. On a copy, `Light::advance`
returns the intensity applied before decay. `Seasons::advance` follows the
two rises and falls and returns true on the single resource switch.

`Routine::menuPage` identifies modal requests. `Routine::writes` exposes
the direct story bits set inside the departure and story resume calls.
The flag query includes these calls. A bit can already have cleared again at
the next input boundary. Capturing progress copies a temporary record in
memory and does not guarantee a card write. `markInterlude` records a
one-byte request. Its downstream effect is unconfirmed.

### Field model effects

Use `ModelCue::read` or `scene-query --effects` for a signed half turn,
a prop contact, a material tint or an attached resource. Resolve the subject
with the same stamped scripts and stage. The prop operand is a definition,
while `contactStep` expects a resolved prop slot. Check `Stage::cues` for the
actual actors and attachments. A request can fail if the resource is absent,
the contact is occupied or no tint slot is free. `Tint::advance()` previews
one material update on a copy using the remaining duration. A zero timer
can still have an applied tint.

### Formation and travel requests

`FieldCommand` decodes the requests. `Scripts::tuning` samples the live
controller. A request for transport needs a suitable field model before
travel mode 20 can start. A formation reset is consumed on entry to mode 23.
The route bit and field hold have independent masks. `applyControl` preserves
all unrelated bits. A party space change converts positions through the
previous and new transforms. Check each actor's `transformSpace`.
`variantKey` replaces the final map variant digit. Mode 2 selects suffix 3.
Field gravity is bounded to [0, 0.6] and reset separately.

`followers(origin, count)` predicts the return of the non-leaders to the
captured leader position. Within radius 12 each moves from the approaching
mask to the appearing mask and gains 0.2 opacity per step up to 1. The field
offset tends toward zero separately. Its wait can finish before the opacity
transition. Only active masks expose a live return.

### Items on screen

Use `ItemDisplay::read` or `scene-query --inventory` to separate a displayed
article, a member's equipped weapon and a name substitution from an actual
inventory change. Resolve `article` against the same party and edition rules.
The offset is relative to the selected actor. A deferred request may precede
the model and the chime can be suppressed. `holderNameSource` searches in
party order and falls back to the leader. This does not identify the speaker.
For staged movement, distinguish a queued model turn or rate request from
the rate sampled on the live animation node. Launch presets and paired motion
vectors retain their own vertical terms.

### Scripted party interludes

Use `Routine::read(step)` for shared scene calls and `routine.name()` for their query names. An unknown selector returns no result. To preview a reorder, pass `routine.order(items, &story)` the inventory and story snapshots from the same step. The result holds record IDs and the active count. Moving the cub to the rear first shortens the roster, which can reduce the active count twice. The family lineup uses the route flag even if the family is currently absent.

`items.scene` holds the separate scene backup, clock phase, reserve lock, remembered monster records and the hero's retained equipment. These buffers can outlive a scene. Their contents alone do not identify an upcoming restore. `Routine::retainedGear(hero)` selects worn items in inventory order. Restoring them clears the hero's inventory first. `Routine::retainedMonsters(items)` selects up to three companions in roster order. `routine.status(items, rank)` previews the status mask for the front-row affliction or roster-wide clear.

### Levels and scripted awards

Pass `carrier.character` to `s.growth`. A successful lookup with `!curve.available()` means the template has no natural growth table. Check the character's level limit before using `threshold(level)` or `remaining(level, cap, xp)`. The seven attributes use different starting values and correction bounds. `curve.gain(level, Attribute::strength, carrier.strength, draw)` uses the current level **before** promotion. It returns the nominal growth, the reference value and the proposed increase before the final storage cap. Advance a private draw sequence only when `usesDraw()` is true.

`--awards` finds script grants of casino coins, strength and levels plus direct record restoration. `supplies.recipient(award)` resolves a party member when present. A restore uses the persistent record number even outside the party and resets both vitals and status. `supplies.after(award)` previews the capped scalar target. It does not perform a level-up, teach skills or overwrite a record.

### Character, equipment and skill definitions

`items.museum` describes the local souvenir catalog and exhibit floors. Inspect `carriedKinds`, `displayed(item)` and `collectionComplete` separately. `assess()` computes the score and projected rank without updating the save. The stored rating still controls special visitor checks until the game performs an appraisal. Invalid or missing exhibition data leaves the rest of the inventory usable.

Keep one `Rules` per loaded edition and asset profile. For offline queries call `rules.load(cpra, impr)` with the first two members of the verified battle data chain. For live queries the session checks the installed table pointers before copying. Values own the names in the local encoding. Keep them private.

- `rules.character(identity.character)` uses the character definition ID. The returned template has initial stats, experience, level cap, loadout and level/skill pairs. Level 100 markers remain intact. Learning can also require a story event. A template name cannot replace a player's chosen name.
- `rules.item(id)` has the local labels, prices, slot, equipment mask, consumption bit, targeting and effect. `character.equipmentMaskIncludes(item)` tests only the normal bit mask. Fixed guest loadouts can include gear outside that mask.
- `rules.skill(id)` has the field and battle availability bits, MP parameter, targeting, effect and seven raw parameters. Special actions can spend a variable amount of MP. Slot zero in both directories is a sentinel.
- Compare `rules.definition(order)`, `rules.definition(action)` and `impact(effect)`. The first two resolve the skill or item. Each queued effect reports an independent result. Automatic targeting can affect more than one participant. A dodge can carry a nonzero value without any HP loss. Unknown codes remain available in the original observation.

## Checks and coverage

- Each supported edition has 153,139 field script instruction sites that
  decode to a typed event, including shared code and the world map.
  Check a different image with `scene-query --coverage`. This count excludes
  unused VM handlers and does not prove that each branch ran.


Run the [core tests](README.md) without a disc. For a private replay set `BIANCA_SEMANTICS` to a new path alongside `BIANCA_TRACE` on the current probe or driver. [The trace writer](../tools/session_semantics.hpp) emits one tick header and optional numeric story, actor, scripts, fiber, cue, options, reaction, line, turn, opponent, action and effect records. A scripts row gives the enabled state, interaction object, unique actor, running count and queue length. A fiber row gives kind, index, entry, PC, wait, depth, opcode and guard result. A cue row gives PC, opcode, subject kind and ID, resolved actor, motion readiness, formation slot and path length. Options give count, uses and context flag. Reaction gives selected key, model, party definition and dispatch target. Opponent gives index, original and current form, HP, MP, copy status and area. A policy row gives the acting enemy and decision number. Settlement lists experience, gold, selected item and recruit, their candidate definitions and the scripted join marker. A missing row indicates an unavailable observation. Keep captures private.

- A comparison against the Japanese combat routines covered 87,450 planning scores, 203,088 physical rolls and 3,716 reserve attacks. It also covered 99,192 item and 408,884 skill calculations, including controlled stat, equipment and status changes. Magnitudes and draw counts matched. Checks used the same inputs on isolated state copies. This is calculation coverage, independent of the turn queue and the resulting animation.
- All four verified discs have identical setup volumes. The English directory labels differ. The 339 recipes contain 57,534 references to 331 distinct scoped flags. Four recipes have no directory label.
- A Japanese port-to-church replay matched the prior input and observation stream, progression trace, card and final state byte for byte over 23,880 steps plus the terminal latch. All 12,637 latches with text resolved to a page. This includes generated notices and unnamed dialogue.
- Each of the four local libraries decoded 550 scene programs, 4,776 entries and 10,612 objects. All 37,851 direct destinations landed on instruction boundaries. The 25,900 message references each had a matching local directory ID. The 371 observed instruction forms do not cover unused handlers.
- On the 23,881-sample Japanese replay, scripts were available on 14,823 field samples. The remaining 231 field samples were three map changes. The interaction owner matched the independent contact on all 2,959 comparable dialogue samples. Events, progress, card and final state matched the baseline byte for byte.
- All four editions supplied 83 populated character definitions, 534 progression pairs, 119 skills and 259 item IDs. Across 278 retained samples the core numeric fields agreed with the disc tables. Static definition coverage does not imply execution of every ability. In the sampled battle branches healing, damage and defense reduction results agreed with their definitions. A dodge had result 7875 before the avoidance message appeared.
- Per edition, 471 programs dispatch native party responses. The 11,962 registrations reach 11,150 keys and 13,775 distinct scene/message pairs. Another 664 dispatch keys have no direct registration. Six Japanese samples exercised childhood, adulthood, mixed lists, the world map and the wagon. In a mixed-list branch, five choices led to the son and his name placeholder independently agreed. The event stream, progress, card and final state matched the prior reader.
- Direct disc queries across the four editions found the same three references to global bit 633 and the same 34-step example path to its write.
- A stage trace resolved 2,145 motion wait samples in that replay. All were waiting on a busy track. The retained field samples also include a wagon and fallen party members.
- Across 271 field, world and battle samples the reader found 1,220 party entries. All 2,806 worn items agreed with their slots in the local definitions. Seven other samples had no active scene.
- All four discs had 244 monster definitions and 85 area rows. A read of 71 battle samples found 100 opponents across 39 initial definitions. Five samples retained the initial group while the boss changed form twice. Ordinary attacks and magic matched the baseline turn, effect, event, progress and card streams over 720 and 760 samples.
- The same Japanese save branched to either proposal and to a refusal. The alternate route reached the wedding, the marriage flag and the later recruitment event through normal input. The 130 named gates have live observations. Other bits retain their numeric identities.
- Eight Japanese command branches cover switching enemy groups, cancellation, healing, offensive magic, guard, item use and escape. The two group choices selected groups 0 and 1 and resolved to slots 5 and 7 in the combined combatant table.
- Sampled PC output and state bytes matched the earlier build in Japanese, Chinese, English and Arabic. The captain was checked in three editions and the church service in Japanese and Arabic. Detailed turn playback and inferred scene-specific identities have the strongest coverage in Japanese. A shared reader does not prove full translation or scene coverage.

- All 1,464 decision slots per disc map to 137 distinct policies. Of these, 92 select skills and six use items. On one real encounter the spell decision matched the executing spell for 232 samples and the ordinary attack matched for 124. Its final state, events and progress matched a run without the new queries. This checks the mapping separately from playback coverage.
- An offline page audit used each edition's local directories, then replaced the roster with one from another language. Both runs resolved the same party identities. Unique pages numbered 24,499 in Japanese, 24,499 in English, 24,495 in Chinese and 24,422 in Arabic. Four Chinese and 77 Arabic pages shared payloads or suffixes. These are directory checks, separate from live scene playback.
