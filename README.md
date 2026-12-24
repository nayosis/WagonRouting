# Wagon Routing

<img src="docs/ficsit/icon-512.png" alt="Wagon Routing" width="160">

**Wagon Routing** lets you choose which freight platform each freight car uses, per train and per station.

Several cars can share one platform: they are served one after the other. No more building one platform per car.

## Features

- **Route each car** to any freight platform of the station, to the one alongside (Auto), or to none.
- **Queue cars on one platform.** The train leaves once every car has been served.
- **Set it up in the game.** Everything is in the stop settings of the train's timetable.
- **Hoses instead of cranes.** During a transfer, a connector reaches from the platform to the car: a wide bellows for solids, a pipe for fluids. This applies to every freight platform, with or without rules.
- **Empty cars keep their container** instead of showing a bare frame.
- **Solid / fluid check.** Platforms that do not match the cargo are greyed out.
- **Rules are saved with your game.** Trains without rules dock as in the base game.
- **English and French.**

## How to use it

1. Open a locomotive, then its timetable, then the settings of a stop.
2. Under "Freight cars at this stop", pick a platform for each car. Clicks apply immediately.

Car 1 is the closest to the lead locomotive. Platform 1 is the one next to the station.

Chat commands do the same: `/wr set "<train>" "<station>" <car> <platform|auto|none>`, `/wr show`, `/wr clear`, `/wr list`.

## Multiplayer

The server and every player need the same version of the mod.

## Known limitations

- Rules are tied to the train name and the station name. Renaming either one loses them, and trains with the same name share them.
- A train with a locomotive at each end can dock the other way round. Its cars are then numbered in reverse.
- If you save while a platform is serving several cars, the cars still waiting are skipped after loading, until the next stop.
- After loading a save, an empty fluid car may show the solid container.
- Loading (as opposed to unloading) and fluid cars have had little testing so far.
- The hose and the bellows have no sound yet.

## Bugs and suggestions

Please open an issue on [GitHub](https://github.com/nayosis/WagonRouting/issues), with your `FactoryGame.log`.

## Development

Build and test notes (in French): [docs/DEVELOPPEMENT.md](docs/DEVELOPPEMENT.md).
