# How multiplayer works with the mod

The original multiplayer code has two weak points: orders are slow even on a perfect connection, and a single lost message stops the game for everyone. The mod improves both without changing the rules of the game, so players with and without the mod can play together.

[How the original game works](GameEngine.md#multiplayer) explains turns, messages and checksums. This page builds on that.

**On this page:** [In short](#in-short) · [Shorter turns](#shorter-turns) · [Lost messages](#lost-messages) · [Less traffic](#less-traffic) · [The same camera for all](#the-same-camera-for-all) · [Menus and other programs](#menus-and-other-programs) · [Out-of-sync games](#out-of-sync-games) · [Rules for changes](#rules-for-changes)

## In short

| | Original game | With the mod |
|---|---|---|
| Time from an order until the unit moves, on a good connection | About 0.4 seconds | About 0.1 seconds or less |
| Start of a match | Everything jerks for about 16 seconds | Smooth after 3–5 seconds, sometimes about 10 on a very bad connection |
| A message gets lost | Everyone waits for more than half a second | The message is sent again right away |
| Someone switches to another program | The others may have to wait | The match continues normally |
| Someone opens a menu | That player sees a still picture, but the match continues | The battlefield keeps moving behind the menu |
| Players with larger screens | See more of the map | Can be limited to the same view |

**Who needs the mod?**

- The player who creates the game (the host) needs it for faster orders.
- It works best if everyone has it.
- The limit for the view only applies to players who have the mod.

In Expanding Fronts, the mod doesn't change turns or messages, because Expanding Fronts has its own solution for both. It only keeps the match running [while a player is in another program](#menus-and-other-programs).

## Joining a game

In the original, a player who joins can wait forever on the loading screen if the host's game doesn't answer, for example because it hangs or has just closed. [How the game works](GameEngine.md#joining-a-game) explains why. Up to version 2.1.6, only Esc helped.

With the mod, the wait ends after 30 seconds. The game itself uses the same limit when you join through another program. The player is back in the menu, reads "Unable to join game." and can try again. If the host's PC no longer reacts at all, leaving takes about 5 more seconds, because DirectPlay waits for an answer.

Only the player who joins needs the mod for this.

## Shorter turns

Setting: `FastTurns`, on by default

The host's PC decides how long a turn is. The original never makes a turn shorter than 270 ms. The mod replaces that calculation on the host's PC (`0x447FC0` in Clone Campaigns). It measures how long the messages of the other players take and makes the turns just long enough for them.

| | Length of a turn on a good connection |
|---|---:|
| Original | 270 ms or more |
| The host has the mod, some players don't | 54 ms |
| Everyone has the mod | 27 ms |

On a slow connection, the turns are longer. The mod adjusts them all the time.

**The start of a match.** Every match starts with turns of 900 ms, because all PCs have to use the same length and nobody has measured the connection yet. After one or two of these turns, the mod on the host's PC estimates the right length. The change takes effect two turns later.

- If everyone has the mod, one confirmed message is enough for the estimate.
- A player without the mod can't catch up as quickly after a lost message. The mod is more careful then.
- A lost message can make the connection look much slower than it is. The mod only accepts a long estimate if several turns confirm it.

Two problems had to be solved:

**The game would run too fast.** Every turn contains one step more than its length suggests. That is hardly noticeable in a long turn, but with short turns the game would run up to 60% too fast. The host therefore waits before it ends a turn, so that the game keeps the original speed.

**Waiting for the screen costs time.** Normally, the game waits until the monitor has shown a picture. At 60 Hz this takes up to 17 ms, and new messages have to wait too. In multiplayer games with short turns, the mod skips this wait.

## Lost messages

The original waits for the usual time plus half a second before it repeats a message. The mod handles this in three ways:

1. **It repeats messages earlier.** It measures how long the other PCs usually need to confirm a message. If a confirmation is late, it sends the message again right away.
2. **It doesn't always wait for the confirmation.** If a player is far away, waiting takes too long. The mod then sends an unconfirmed message again after 30 ms. If the connection has just lost something, it sends up to three copies within 75 ms.
3. **It asks for missing messages.** Players without the mod can't do any of this. If one of their messages is late, the mod asks for it.

The original game understands all of this. It ignores messages that it already has.

This works with and without `FastTurns`.

## Less traffic

The original confirms every message with a separate packet. With short turns, half of all packets would be confirmations.

Every PC sends a message in every turn anyway, and 7 of its 24 bytes are unused. If two players both have the mod, their PCs put the confirmations into these unused bytes. One confirmation also covers all earlier messages, so it doesn't matter if one gets lost. A checksum protects the bytes, because the original can leave anything in them.

This cuts the number of packets in half on a local network, and by more than half on a connection that loses messages.

Players without the mod, or with version 2.1.0 or older, still get separate confirmations.

## The same camera for all

Settings: [`Camera` and `CameraForAll`](Settings.md#the-same-camera-for-all-players), off by default

The game shows one pixel of the map for each pixel of its resolution. A player at 3840×2160 therefore sees about ten times as much of the map as a player at 1366×768. With these settings, the host chooses a screen size, and nobody sees more of the map than a player with that screen.

How the PCs agree on it:

1. A few seconds after the start, the host's mod sends a normal chat message: "Same camera for all players: 1366x768 (SWGB Modern)". The other mods only follow it when it comes from the host. (Up to version 2.1.6, any player could type it.)
2. The mods of the other players recognize the message and set the limit.
3. They answer with a message that the host's mod doesn't display.
4. The host's mod tells everyone who hasn't answered.

Chat is a good way to do this. It works in every version of the game, it isn't part of the simulation, and players without the mod can read what was agreed on.

Each mod then calculates its own zoom. Screens have different shapes, so everyone gets the same **number of map pixels**, not the same rectangle. For example, with a limit of 1366×768, a player at 2560×1440 plays at a zoom of about 207%, if the interface isn't enlarged.

## Menus and other programs

**Menus.** A multiplayer game never stops for a menu. The original only stops *drawing* the battlefield on the PC of the player who opened it. The units still move, and everything is in its new place when the menu closes. The other players notice nothing, and the match stays in sync. The mod [keeps drawing](HowItWorks.md#menus-over-the-battlefield), so you can watch the battle behind the menu.

**Another program.** In the original, a player's game slows down to about 16 steps per second when they switch to another program. Each turn needs at least one step, so short turns get much longer, and everyone waits. The match stays in sync, but it is slow for all players. The mod keeps multiplayer games running at full speed in the background (`0x425E93`) and also keeps drawing them.

Up to version 2.1.6.1, the mod didn't do this in Expanding Fronts. We measured matches between two players on one PC while the second player did something else. The table shows how many seconds passed in the game for each real second, at the speed "Fast":

| Player 2 | Clone Campaigns with the mod | Expanding Fronts, mod 2.1.6.1 | Expanding Fronts, mod now |
|---|---|---|---|
| is playing | 2.22 | 1.83 | 1.84 |
| has the game menu open | 2.22 | 1.83 | 1.84 |
| is in another program | 2.22 | **0.57** | 1.84 |

In Expanding Fronts, one turn took about 800 ms instead of 40 in the slow case. The checksums of both worlds were equal in all of these matches.

## Out-of-sync games

A match goes out of sync when two PCs calculate different results. The usual reason is that the players have different game files. The launcher's *Multiplayer check...* turns the program and the data files into a short code. If the codes are the same, the files are the same.

Two bugs in the games can cause it even with identical files. The mod fixes both, but a player without the mod can still trigger them.

### Gungans

While a random map is created, the game places the ground under finished buildings. For Gungans, that ground is shallow water. The bug: each PC places the ground under **its own player's** buildings right away, but not under the buildings of others that it can't see yet.

The map generator looks at the same ground when it places fish. The Gungan player's PC finds water next to the command center and puts a fish there. The other PCs find land and don't. From then on, all following fish are different too, and the match is out of sync before it has begun.

The mod waits until the map is finished before it places the ground (`0x557C10` and `0x5C9DF0`). This produces the same map as on the other PCs, so it works even if they don't have the mod.

### Expanding Fronts

The first answer to the question "may this unit attack that one?" can be wrong. See [Why network games lost sync](ExpandingFronts.md#why-network-games-lost-sync).

### Shorter turns on bad connections

This was a bug in the mod, in versions 2.1.2 to 2.1.4. After the start of a match, the host sometimes changed the turn length twice in quick succession. The game can [only remember one upcoming change](GameEngine.md#turns) and ignores the next one (`0x4479A0`). If messages to a player were delayed at that moment, both changes arrived together, and that player continued with a different turn length than the others.

Since version 2.1.5, the host waits until all players have started using the last change before it sends a new one. The turn number in each player's messages shows how far that player is. Only the host needs the new version for this.

### Finding the cause

The game itself doesn't say what was different. With *Write a log file* turned on, the mod records:

- the checksums of all players
- the last orders and when they were carried out
- the last random numbers and which part of the program asked for them
- the exact position of every unit

If two players send their logs, [a script](Development.md#network-games) finds the first step in which their worlds were different.

## Rules for changes

If you want to change the code, these rules keep matches in sync:

- **Never change what a step calculates.** Every PC must get the same result, including PCs without the mod.
- **Never draw a random number during the simulation.** All PCs share the same sequence.
- **Only read the engine's data outside a step.** Drawing, logging and measuring are safe as long as they don't write anything.
- **Test with different settings.** `tools/test/multiplayer.py` plays matches between copies of the game with every option on and off, and compares their worlds.
