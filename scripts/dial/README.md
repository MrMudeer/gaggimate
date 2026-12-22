# Round display

The 480 px layer is centred on both the 480 px T-RGB and 466 px AMOLED panels. Layout positions are measured from the centre. The radius of the smaller panel is 233 px. Menu tiles follow a radius of 229 px, with a 10 px gap between adjacent controls. The temperature and pressure ticks start at a radius of 228 px and stay fixed when swiping between Brew and Steam. Moving controls fit inside a radius of 202 px.

[Geometry.h](../../src/display/ui/default/dial/Geometry.h) defines the outlines for both LVGL and touch. The renderer uses a scanline mask to curve the outer edges without an extra framebuffer. The hit test checks each touch against the same outline. The empty corners, gauge marks and gaps between controls stay inactive. Keep partial redraw bounds in [BaristaUI.cpp](../../src/display/ui/default/BaristaUI.cpp) in sync with layout edits.

## Navigation

- Pull down from the silver handle on idle **Brew** to open **Menu**. Start in the top 80 display pixels. Swipe up from Menu to return to Brew. The handle below Standby is outside its touch target. Tapping either handle does nothing.
- Swipe up from the rest of Brew to enter **Steam** and down from Steam to return. The top edge of Brew is reserved for Menu. On **Finished**, an upward swipe starts steaming for the recorded shot.
- For network details and hotspot setup, use **Menu → Machine → Open Wi-Fi**.

[Swipe.h](../../src/display/ui/default/dial/Swipe.h) locks the route on touch-down. A move of more than 12 px in either direction cancels the tap. Release needs 72 px of vertical travel and a vertical distance at least 1.4 times the horizontal one. Short or diagonal drags settle back. Pressing the physical switch during a moving gesture cancels it without starting a flush.

[Motion.cpp](../../src/display/ui/default/dial/Motion.cpp) keeps two RGB565 images only while the pages move. At 466 px they require 868,624 bytes of external RAM together. If this would leave less than 512 KiB free, or either allocation fails, drags render the original faces directly. Tap and dial transitions use the previous frame on single-buffer direct displays and take 230 ms. Warnings, dispensing, live shots and flushing bypass the animation. A drag never sends a mode change until it commits.

[MenuSheet.h](../../src/display/ui/default/dial/MenuSheet.h) positions Menu above Brew. A single handle follows the bottom edge of the menu. Exposed Brew rows keep their original coordinates. The only shading is a 16 px shadow at the moving edge. The redraw covers the taller of the previous and current menu positions plus the shadow, so reversing the pull restores each uncovered Brew row. The same geometry handles swiping back, tapping Brew and selecting it with the dial.

## Taring the scale

On idle **Brew**, tap the live number under **Scale** once. The digits turn blue while touched. Releasing over the number tares the scale that supplied the reading. The display waits for the next measurement. A tap on the scale or clock beside the profile switches between weight and time targets.

A dash, a disconnected scale, an estimate, a long press and a swipe must never trigger a manual tare. If the source changes or Bluetooth reconnects during the tap, lift and tap the new reading. The button for queued milk stays separate from the number. The normal start-of-shot tare is unchanged.

## Working on the display

Use the [desktop simulator](../../sim/README.md) with SDL2. From the firmware root, run the following commands.

~~~sh
pio run -e display-sim
GAGGIMATE_SIM_AMOLED=1 ./.pio/build/display-sim/program
~~~

The mouse acts as a finger. Use the left and right arrows or the wheel to turn the dial and Space to press it. State persists under the simulator's working directory. Run the binary from an empty temporary folder for a clean setup.

- On idle Brew, press `4` to place the simulated cup. Click the numeric weight once and wait for 0.0 g. Press `5` for 18.0 g, then `3` to lift the cup and check the negative reading. Switch to a time target using the scale icon beside the profile. Verify that the numeric weight still tares with a tap. Press `0` to disconnect and return to the large temperature.
- Tap both former header positions on Brew, then pull down from the centre of the top edge. Just below the bar should be the scale and charge, when connected. Check that only one handle moves and that the recipe, gauges and Brew button stay fixed until the menu covers them.
- Pull a short distance, reverse, then release over Brew. Repeat starting below the header. Neither should open Menu. Drag up from Standby on the Menu screen and verify the machine returns to Brew without entering standby.
- Tap Machine, open Wi-Fi, go back, then try the same route with the dial. Check that a press held through a transition cannot select the next page.
- Swipe up over Brew. A short drag must return to the original screen without starting a shot. A full vertical swipe must change modes only after release.
- Tap the Steam + and − buttons, then turn the dial. Check the target changes one degree at a time while the live reading remains separate. Drag down starting over a temperature button. The target must remain unchanged.
- Hold Space on idle Brew to test release-to-stop flushing. A drag interrupted by a press should cancel without starting a shot or a flush.
- Tap at the outer edges of all four tiles. The black seams should do nothing. A tap outside the lower curves of Brew should leave the machine idle.
- Stop a short simulated extraction. If history discards it, check that the result offers only Done. Press the dial to return to Brew. A recorded shot should still offer rating and steaming.
- Check the four menu tiles, Standby, wake, Wi-Fi, profile settings, setup, shot review, standalone steaming and steaming after a shot.
- Check long names, three-digit temperatures and both time and weight targets. Verify the header when the scale is disconnected, connected without a reading, or reporting a low charge.

Run the native layout, gesture and rotation tests with the other offline tests, then build the display.

~~~sh
pio test -e native -i test_ota_loadtest
pio run -e display
~~~

The separate OTA load test needs a running test server. The desktop simulator cannot measure display bus performance on the machine.

## Assets

The generated C files are included in the tree. Regeneration is only needed after changing the symbols, type sizes, weights or glyph coverage.

- Run `node scripts/dial/icons.cjs` with `@resvg/resvg-js` 2.6.2 available. Symbols use a 32-unit view box and even-width 4-bit alpha masks tinted by LVGL.
- Run `python3 scripts/dial/fonts.py /path/to/Inter.ttf` with fontTools installed and `lv_font_conv` 1.5.3 on PATH. Use the [Inter variable font](https://github.com/google/fonts/tree/main/ofl/inter) with optical size and weight axes. The script verifies the source file and uses tabular numerals for measurements. See [Inter's license](../../src/display/ui/default/dial/Inter-OFL.txt).

Keep private machine settings, network details, catalogues and shot data out of generated assets.
