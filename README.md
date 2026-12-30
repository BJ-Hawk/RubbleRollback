# RubbleRollback

Turn a rollback truck into a working car carrier in **GTA VI**. Slide the bed down to the road, drive a car on nose-first or backwards, then raise the bed and haul it away. The game handles Hook, Unhook and the four tie-downs.

**[Download the latest release](https://github.com/BJ-Hawk/RubbleRollback/releases/latest)** · [Find a truck](#find-a-truck) · [Controls](#load-and-unload) · [Build from source](#build-from-source)

![Five rollback trucks with lowered beds, with a yellow Toros loaded backwards on the centre truck](docs/lineup.png)

## Install

You need Windows x64, **GTA VI build 1.0.2.1** (Legacy or Vodka Native) and **[VISE](https://github.com/letilav0/VISE)** with its matching game profile and native map. RubbleRollback 0.9.5 was built with the VISE 0.9.10 SDK. The plugin checks the game build at startup.

1. Close the game and get the plugin ZIP from [Releases](https://github.com/BJ-Hawk/RubbleRollback/releases/latest). GitHub’s automatic *Source code* archives are for developers.
2. Extract **`plugins/RubbleRollback.asi`** into the VISE `plugins` folder. Keep only one active copy. If upgrading, save the previous copy outside that folder.
3. Start the game. Search `vise.log` for `RubbleRollback |`, check the loaded version and look for `Carrier handoff ready`.

To uninstall, close the game and remove the ASI. Stow any deployed beds before using VISE’s **Reload Eligible Plugins**. A reload also affects other eligible plugins.

## Find a truck

Open **F4 → Vehicle Menu → Vehicle Spawner → Factory Versions** in VISE. Select the numbered row even if the preview shows a different body. Turn off **Delete Previous Spawned Vehicle** before spawning the car you plan to carry.

| Manufacturer and model in VISE | Factory version | Bed |
| --- | --- | --- |
| Declasse D7700 | **Tipper #1** | Short |
| Maibatsu Mule | **Mule #42** | Short |
| ’80 Interstate Yankee | **Yankee (1980) #3** | Short |
| JoBuilt Rubble | **Rubble #1** | Long |
| Cartright Biff | **Biff #4** | Long |

The fitted bed determines support. The plugin checks the moving deck, mounting point and collision geometry on each truck. It also recognises the medium rollback part, though we haven’t found a stock factory version with it. Fixed flatbeds, landscaping bodies, box trucks and tow booms keep their normal controls.

## Load and unload

| Action | Controller | Keyboard |
| --- | --- | --- |
| Lower the bed from the cab | Left stick down | Num 5 |
| Raise the bed from the cab | Left stick up | Num 8 |
| Pause bed movement | Centre the stick | Release the key |
| Hook if automatic pickup misses | Tap D-pad right once | Tap the key shown for **Hook** |
| Release the load | Use the game’s **Unhook** prompt | Use the game’s **Unhook** prompt |

These are the default controls. Follow the in-game prompts if you’ve changed your bindings. The bed uses the game’s articulated arm action. After hotwiring, let the stick return to centre or release the arm keys before operating the bed.

1. **Park on level ground.** Leave room behind the truck. With the engine running, lower the bed until the rear edge reaches the road.
2. **Drive or reverse slowly up the middle.** Automatic Hook tries to secure the car as it crosses the pickup point. If it misses, stop on the deck for half a second. When **Hook** appears, tap once and release. Holding D-pad right can open character switching.
3. **Check for Unhook.** Look for the straps, exit the car and return to the truck. Raise the bed before driving away. The bed stays where you leave it, even when the truck moves.
4. **To unload**, stop the truck, lower the bed, use **Unhook** and drive off. Automatic pickup waits until the car leaves the deck. You can still tap **Hook** to secure it again.

You can move a stopped truck’s bed empty or loaded and pause it partway. A loose car can roll off. For several trucks parked side by side, operate each bed from its cab once. After that, drive onto whichever lowered bed you want to use.

## Hydraulic sound

The pump starts when the bed moves. Its pitch follows the arm control and the load, and a short valve release plays when you stop. Holding the control at either limit keeps the pump quiet. Both sounds are embedded in the ASI.

The plugin uses Windows XAudio2 and the default playback device. The game's effects slider does not control this sound. To adjust it, create `plugins\RubbleRollback.ini` beside the ASI with the following lines and restart the game.

```ini
[Audio]
HydraulicsVolume=60
```

The range is 0–100. The default is 60. Use 0 to mute the pump. On the first bed movement, `vise.log` reports `Hydraulic pump audio ready` if playback opens. The bed controls remain available if audio is unavailable.

## Troubleshooting

| Symptom | What to check |
| --- | --- |
| No bed prompt | Check the numbered variant, start the engine, come to a stop, close menus and let the stick return to centre. |
| No automatic Hook | Approach straight and slowly. Stop on the deck for the tap prompt. A bed with another car in its native slot is occupied. |
| A load moves when you look away | Check `vise.log` for `Carrier handoff ready` and `Carrier handoff using deck contact`. If a car was already displaced by an older build, unhook it and load it again. |
| A callback or signature check fails | Check the game and VISE versions. The plugin leaves the affected native behaviour alone when it cannot verify the layout. |

For a [bug report](https://github.com/BJ-Hawk/RubbleRollback/issues), include your game and VISE versions, the truck variant, the direction you loaded the car and the relevant `RubbleRollback |` log lines. Remove private paths before posting.

## Build from source

Use Visual Studio 2022 with **Desktop development with C++** and a Windows SDK. Extract the [VISE 0.9.10 Developer SDK](https://github.com/letilav0/VISE/releases/download/v0.9.10/VISE-Developer-SDK-0.9.10-windows-x64.zip) and locate the `include` folder containing `vise_game.hpp`. The [same headers](https://github.com/letilav0/VISE/tree/331c34c436040ece900668ce9da5e3d89cd6210f/sdk/include) are pinned in CI.

From an **x64 Developer PowerShell** in the project root, run

```powershell
.\build.ps1 -SdkInclude 'C:\path\to\the\SDK\include'
```

The build produces `build\RubbleRollback.asi` and runs eight offline test suites. They cover controller and keyboard actions, bed travel, tie-downs, loading and unloading, switching trucks, parked attachments, hydraulic audio and the compiled plugin’s lifecycle. The mock host deliberately tries unsupported game images and missing callbacks. No running game is needed.

Use `.\build\hydraulics.exe --preview cycle.wav` to render an empty lowering stroke followed by a loaded lift. Use `.\build\hydraulics.exe --silent-device` to check XAudio2 at zero gain. Neither command changes system volume.

To rebuild, test and package the release, use `.\package.ps1` with the same argument. It checks the extracted files, loads the packaged ASI in the test host and writes the ZIP and `SHA256SUMS.txt` under `releases\`.

## Release history

- **0.9.5** fixes the “unsupported game image” startup error on Vodka Native. Legacy support and the existing code signature checks are unchanged.
- **0.9.4** keeps bed controls and prompts inactive during vehicle entry and hotwiring. Only the game’s articulated arm action moves the bed.
- **0.9.3** adds a speed-sensitive hydraulic pump and a short pressure release to the existing rollback beds. The cylinder poses and handling are unchanged.
- **0.9.2** focuses on rollback carriers. Removed the mesh-ramp controls and door handling. The pickup, tie-down and parked-load behaviour from 0.9.1 is retained.
- **0.9.1** kept the car’s position and direction when the game simplified a parked truck’s physics. It also let Hook follow a car onto another previously operated carrier. See the [in-game Tipper and Mule measurements](Gameplay-0.9.1.md).
- **0.9.0** switched to identifying the fitted equipment and its mounting position, allowing multiple trucks to keep independent bed positions.

## License

Copyright © 2026 BJ-Hawk. The plugin source and build scripts are released under [GNU GPL version 3 only](LICENSE) (`GPL-3.0-only`). See [third-party notices](THIRD-PARTY-NOTICES.md) for the VISE SDK. The screenshot and game assets are outside the plugin code license.

RubbleRollback is an independent fan project. It includes no game files.
