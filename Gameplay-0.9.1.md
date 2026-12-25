# Rubble Rollback 0.9.1 gameplay check

The Tipper (Declasse D7700, Tipper #1) and the Toros were observed on game build 1.0.2.1 using VISE 0.9.10. The player controlled both vehicles. Measurements came from the game’s carrier slot, collision marker, vehicle transforms and attachment state.

## Before the fix

In 0.9.0, the Toros remained in the same native slot while moving 3.92 m forward. Its longitudinal coordinate in the truck’s frame went from −5.780 m to −1.859 m. The extended deck stayed at 17.5 degrees. The simplified attachment used the factory socket at −1.860 m even though the moving socket was at −5.306 m. The player also reported that an earlier backward load turned around.

## After the fix

VISE reloaded the ASI with SHA-256 `94A2B77B2BCF7FBED550127A0DE6FEE4FFE242108F320E7362B96F156C83DAEC`. Both callbacks registered. Automatic Hook and all four straps were confirmed with the Toros backed onto the fully extended Tipper, which was at 18.5 degrees. The first 0.7 seconds of Hook included 20.5 mm of settling. The player then operated four other rollback trucks.

| Measurement | Before the parked attachment | After the parked attachment |
| --- | ---: | ---: |
| Lateral offset from the bed marker | −0.006 m | −0.006 m |
| Longitudinal offset along the bed | −0.324 m | −0.322 m |
| Height normal to the bed | 0.530 m | 0.530 m |
| Car forward axis projected onto truck forward axis | −0.944 | −0.944 |

The attachment changed at 20:52:51 local time. The Toros stayed facing backwards. The separate measurement of the position change at this transition was approximately 2 mm. The log recorded `Carrier handoff using deck contact, truck=1284007e car=004400ee`. Offsets are rounded to the nearest millimetre.

Full simulation resumed at 20:55:32, 161 seconds later. The recorded deck offset and forward axis were the same at the end of the transition. The plugin selected the previously parked Tipper again and slot 0 cleared on Unhook.

## Loading a different bed

The next pickup used the same Toros on the already lowered Mule #42. The log identified the parked carrier as `06840211`, offered tap Hook and then confirmed automatic Hook in slot 0 with four strap pins. The live slot and vehicle IDs matched. The initial shift after Hook was 7.2 mm. Tap Hook was covered by the offline suite. This live sequence exercised automatic pickup.

The checks establish the behaviour of those trucks and this build. They do not measure every frame of animation or all changes of streaming state.
