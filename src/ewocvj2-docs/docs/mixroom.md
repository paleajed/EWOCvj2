---
sidebar_position: 1
title: Mix room
slug: /

---

![](https://www.ewocprojects.com/build/img/mixroom.png) 

# Mix room

### 

### Layer stacks

Along the top of the screen are the monitor lists of layers that constitute the main program video mix structure. There are two layer stack lists, one on the left (called deck A) and one on the right (deck B). These two constitute separate stacks of layers, which afterwards are combined into one A+B video preview/output, like a DJ combining two songs into one mix.

The first layer of each stack, which lays on the bottom of that stack is positioned on the left of the list. Each following layer is put on top (over) the combination of layers below it, using a certain mixmode or wipe (see 4. Mixmode/wipe) that prescribes the method of combination.

Each layer is made up of a video source (video, image, webcam input, source plugin or NDI source), its mixmode, and the video effects that are used to change certain video characteristics (see 19. Effects box). The image viewed in the layer list monitors is the result after all effects have been applied on the video source.

When a new project is started, there are two rectangles displayed in the layer stacks one on the left and one on the right; they are empty layers (transparent) that serve as a starting point for the project.  Hovering the mouse over a layer monitor will select that layer as the current layer and its settings will be displayed in an overlay "HUD". This selection by hovering is the default behaviour but you can set this to require a left mouseclick in the preferences window.   Right clicking a certain layer monitor views accesses its layer menu.

It is possible to reorder layers. Two possible operations, moving or swapping. To move a layer, left click + drag it (make sure not to click on the pan box) and anywhere between or just next to another layer monitor box and drop it there. A light blue box will appear signifying you are correctly aiming between and not onto another layer(s). To swap left click + drag and drop a layer in the middle of another layer monitor box. Those two layers will be swapped. Moving and swapping can be done between A and B deck or inside one off the two decks. One important detail: when swapping, the settings of the layers mixmode/wipe will not be swapped also. But when moving a layer, the layers mixmode/wipe WILL be moved together with it. To swap with mixmode/wipe change do two moves instead.

Every layer has its own clip queue, its a list of videos and/or layer elements that are played in succession.  When one video reaches its end, the next will play. When the last video plays, the first will play again after it. Drag a video or layer from anywhere in the program over a layer monitor, and its clip queue will roll open downwards. Drop the new clip in an empty clip slot or replace an other clip with it (by dropping it on a clip in the queue) or insert it between two other clips in the queue. Use the mousewheel to scroll the clip queue up or down. You can drag’n’drop between clip queues also. When finished setting up clip queues left click anywhere in the screen to cancel queue setup. Also open any layer's clip queue by doubleclicking a layer monitor.

There always is an empty space at the right of the scroll stack.  This empty area can be rightclicked to get creation options for an additional layer (at the end) and content can also be dragged intothis empty area.

### 

### Layer overlay HUD

The layer overlay heads-up-display shows:

- Video/image file name or source plugin name

- Video source category: HAP (hap encoded video), CPU (non-hap encoded video), IMAGE (image file), SOURCE (FFGL or ISF source plugin, or compute generator) or NDI (NDI input)

- "+" button: creates a new transparent layer right after this layer; the first layer has a "+" button on the left too, to create a layer at the very start

- "x" button: deletes the layer

- "K" button toggle: when turned on (green) the masks of this layer are preserved when new content is loaded 

- "E" toggle: when turned on (green) the effects of this layer are preserved when new content is loaded

- "M" toggle: mutes (temporarily disables) this layer

- "S" toggle: soloes the layer  - mutes all other layers

- "B" toggle: turns on beatmatch switching for queue clips - choose the interval length in beats/bars from the menu that pops up

- "TRIANGLE" button: opens/closes the clip queue of this layer

- "SQUARE" handle in the center: left click + drag pans the layer image around.  Double left mouseclicking the handle recenters the layer image.  Holding SHIFT when panning constricts the pan movement to one axis.  Rightclick menu allows "locking" pan and zoom: pan and zoom will stay the same when new content is opened in the layer.

- Mousewheel zooms in/out of the layer image centered on the monitor center

### 

### Layer menu

- “Connect live”: in this menu will display all possible live input sources (eg. a webcam). Clicking one will connect the source to the layer, displaying it. One same source can be opened in any number of layers. 

- “Open media into layer stack”: will open up a file browser that allows you to open any number of video/image files or layer files into that layer.  When multiple files are selected, you are dropped into the "ordering" list display.  It lists all file paths to be opened accompanied by a thumbnail preview image.  You can drag entries in this list up and down to change the order in which files are added; each additional file will end up in a new layer to the right (remember: higher up the layer stack) of the previous one.  Click "APPLY ORDER" to confirm the order and open the files.  Clicking right mousebutton here cancels the open operation. 

- "Open media into queue": will open up a file browser that allows you to open any number of video/image files or layer files into the clip queue of that layer.  Layer ordening options are presented (see previous paragraph).

- "Insert media before": will open up a file browser that allows you to open any number of video/image files or layer files BEFORE that layer. Layer ordening options are presented (see two paragraphs higher

- "Use source plugin": opens a submenu with all installed FFGL and ISF source plugins and the compute generators (see the "Compute generators" page).  Choose one and that plugin will be set as layer video source.  Each plugin has its own unique set of parameters.

- "Select NDI source": pops up a submenu with all available NDI sources if and when there are any.  Choose an input source as video sourcefor the layer.

- "Toggle NDI output": toggles NDI output on/off for this layer.

- "Aspect ratio": pops up a three-option submenu for aspect ratio of layer image: 
  
  - "Same as output" stretches the image to the monitor bounds
  
  - "Original inside" preserves the original aspect ratio and fits the image inside the layer monitor bound
  
  - "Original outside" preserves the original aspect ratio and fits the image to just totally cover the layer monitor, possibly stretching beyond it in one axis.  The aspect ratio of the layer monitor is a standard 16:9.

- "Duplicate layer": duplicates the layer (with all settings) into a new layer to the right of it.

- "Clone layer": clones the layer (with all settings) into a new layer to the right of it.  Layers that are cloned always have the same frame number displayed and have identical speed values all the way.  Other settings can be changed after the clone is made.

- "Save layer": opens a file browser to save the layer as a layer file on disk.  A layer file includes all control settings and also the layers effects settings.  Default location is the "elements" folder inside the current project folder.

- "New deck": totally erases the content of a layer stack (either deck A or B).

- "Open deck": opens a file browser to open a deck file from disk. Default location is the "elements" folder inside the current project folder.

- "Save deck": opens a file browser to save the current deck as a deck file to disk. Default location is the "elements" folder inside the current project folder.

- "New mix": totally erases all layers.

- "Open mix": opens a file browser to open a mix file from disk. Default location is the "elements" folder inside the current project folder.

- "Save mix": opens a file browser to save the current mix as a mix file to disk. Default location is the "elements" folder inside the current project folder.

- "View fullscreen": shows the layer full screen, mouse buttons and Esc exit.

- "Show on display": pops up a submenu with all available external displays (do note display devices are not hotpluggable during program execution; you will need to cennect them before running the program).  The layer image will be shown full screen on this device.

- "Record and replace": waits for the video/animated image to reach a loop start or end, then starts recording this layer's output to a HAP encoded file in the "recordings" folder inside the current project folder.  When the whole loop is recorded, the recording will replace the entire layer in-place.  This allows recording of performance-hungry layer effects/settings into a new "flattened" video loop.

- "HAP encode on-the-fly": is shown when the current video source is a non-HAP encoded video.  It starts HAP encoding of the layer video *while* the video keeps on playing.  The video is replaced with the HAP encoded version in-place when the encoding is finished.  HAP versions get "_hap" appended to their path and are placed in the same folder as the original video.  When video stashing is on (see Preferences), the original video will be moved to the stashing directory.

- "Mapping": enters the mapping layer assignment adn editing view (see Projection mapping to the left).

### 

### Scene toggle boxes

On the left of each layer stack there are four square boxes labelled 1 through 4. They allow you to select the current scene that plays in the deck (A or B). A scene is a separate set of layers (stack/list) with all its settings preserved when switching. All layers in non-active scenes continue playing (forward, reverse, bounce) in the background like they were, so synchronization is always kept between scenes. Video loading/decompressing is not done on the non-active layers, so they wont strain your system.  Keep SHIFT pressed while switching to switch both decks at once.

Main MIDI deck
The MIDI control in EWOCvj 2 is split in two separate parts. First, you can learn individual MIDI commands to
certain parameters (see 19. Effect box). Second is the main MIDI control deck and individual MIDI control deck
settings on the layers. A bit more difficult to explain, a main MIDI control deck is a set of MIDI controls assigned to
the main controls of a layer (see 18. Main layer controls), like play speed, play on/off, next frame,... There are four of
these sets, labelled A, B, C and D and clicking the main MIDI control deck box will switch between them (or switch
them of) for ALL layers of the deck (A or B, thats the layer deck I mean, not the MIDI deck). Individual layer MIDI
control deck settings can be done, allowing for instance one layer to follow other/no controls after this. Right-clicking
either main MIDI control deck box will allow you to choose “Tune MIDI deck”, opening a new window that allows
setting up the current MIDI control deck (so A, B, C or D). So FIRST you set up a certain MIDI control deck here, 

### 

### Current layer

When hovering the mouse over any of the six displayed layer monitors, this specific layer will become the current layer, visualized by a white rectangle around the image. Non-selected layers have a red border.  Main controls and all effects plus parameters for the current layer will be displayed. This hovering is the default behaviour but can be set to leftmouseclicking in the preferences window.

### 

### Layer scroll bar

This bar shows the displayed layer numbers and allows scrolling of the layer list when there are more than the displayable three layers in any of the decks A or B. The grey area of the bar displays the layer numbers of the three layers currently displayed and black areas mean space occupied by non-displayed layers. Leftclickdrag the grey area of the scrollbar into the black area and the list of layers will be scrolled left or right one by one. Take care, the bar moves in steps (no continuous movement) so you’ll have to move at least the length of one layer before the bar will be seen moving.  You can also leftclick the the black areas to scroll one layer in that direction.  A hidden featue is that you can drag content into the black areas without letting go of the left mouse button.  Wait a moment and the scrollbar will advance in that direction (to place layers further down the list.

### 

### Clip queues

These are used to set up a list/queue of videos/layer files that are loaded into a layer one after the other, each playing once, adding played clips back to the end of the queue, resulting in a looping playback cycle.

The layer overlay HUD has a "downwards triangle" shaped control at the bottom left that, when clicked, opens/closes the clip queue.  There is alwways an empty slot at the end of the queue, allowing adding clips.  You can also drag content over a layer, which will also temporarily open the queue for insertion.

When the clip queue is open, you can either drag content (layer files, videos, other clips) into the clip boxes, or insert them between boxes (mouse over box edge: lightbluepurple box appears).  Rightmouse on a clip box opens a menu that allows loading (multiple) content media into clips from disk (filebrowser opens) or delete the clip.  Clips can also be dragged around like other content. Dragging and d^^ropping on an empty area also deletes the clip.  Click on an empty area outside the clip queue, and all clip queues will close.  Multiple clip queues can be open at the same time.

Do note, you can load normal videos into the queue, but after having been played once, they will reappear at the end of the queue as layer files, so with all their settings included.

### 

### Mixmode/wipe

Clicking the box labeled "Mix" will open a two choice menu. Either choose a mixmode or a wipe that will be used to control the way the layer will be combined with the lower layers in the stack. A mixmode will mainly be a mathematical blendmode that constitutes the math that mixes two images. Normal mixing is called “Mix”. When in
Mix mode there will be an extra slider called “Factor”: it allows you to locally crossfade between the layer and its lower layers. The other math options I will not explain here, something to try out to get to know them really.

The other mixmodes have a “Factor” slider too:

- **Fade modes** (Alpha over, Multiply, Screen, Add, Difference, Darken only, Lighten only): the slider fades from the lower layers only (left), through the full mixmode (middle), to this layer only (right). Default: middle.
- **Amount modes** (all other mixmodes, keys and Displacement included): the slider sets how much of the mixmode is applied, from none (left, lower layers unaffected) to full (right). Default: full. Switching from such a mode to any other mixmode or wipe puts the slider back in the middle.

One option is COLORKEY, which allows you to substitute a certain color in the image by the image of the lower layers. When COLORKEY is set, extra controls will appear next to the mixmode box. “Color” will allow you to set the color substituted. Use the color hue wheel (with saturation/lightness triangle) to choose a color or move the mouse over any spot in the window (any) to "eyedrop" the color of that pixel and leftclick to select the color under the mousepointer. This allows selecting from eg.
layer monitors. “Tolerance” allows setting how close a color must be to the chosen signature color to be replaced.  "Feather" allows fast or slow fading from the original image to the replaced image. Then theres switch “D”, which reverses the direction of the substitution (so a color in the bottom layers is substituted by the current layer instead of the other way around) and “I”, for inverse, which substitutes everything except the selected color.
Then, “Displacement” setting will use the layer video to spatially “displace” the bottom layers image.

When wipes are selected you will have a selection of shape-steered wipes with associated directions that can here be used to do shape compositions instead of mathematical mixes. Use the “Factor” slider next to the mixmode/wipe box to travel the wipe between none and full.

Classic wipes (first in the list):

- CROSSFADE: Back to the default crossfade mixing.
- CLASSIC: A line travels over the image, showing part of deck A on one side and part of deck B on the other.
- PULL/PUSH: A line travels over the image, pulling in deck A, pushing out deck B.
- SQUASHED: A line travels over the image, squashing the deck images in the available space on either side.
- ELLIPSE: A growing/shrinking ellipse is shown, revealing one deck image, the other deck image on its outside.
  Select ellipse center by leftclickdragging on the respective deck monitors.
- RECTANGLE: A growing/shrinking rectangle is shown, revealing one deck image, the other deck image on its outside. Select rectangle center by leftclickdragging on the respective deck monitors.
- ZOOMED RECTANGLE: A growing/shrinking rectangle is shown, one deck image zoomed full size inside, the other deck image on its outside. Select rectangle center by leftclickdragging on the respective deck monitors.
- CLOCK: A line through the monitor center rotates, revealing deck B.
- DOUBLE CLOCK: Two perpendicular lines through the monitor center rotate, revealing deck B.
- BARS: Multiple bars horizontal or vertical do a multiple CLASSIC wipe (see above). Set bar divisions by leftclickdragging on the respective deck monitors.
- PATTERN: Multiple boxes horizontal and vertical do a multiple CLASSIC wipe (see above). Set pattern divisions by leftclickdragging on the respective deck monitors.
- REPEL: shows one source in a centered circle, "repelling" the other source that surrounds it.

Then there's ISF wipes/transitions further down the list.  For the moment I'll leave them up to you to discover.

### 

### Layer transitions

Normally, loading something into a layer replaces what was in it at once.  With a layer transition the old content is *wiped* away and the new content wiped in, using any of the wipes of the mixmode/wipe list, and only when the wipe has finished the new content really takes the place of the old.  Every layer has its own transition setting.

**Setting it up.**  Two controls sit right under the "+ Add effect" box of the current layer:

- "Transition": click it to choose "NONE" (no transition: loading replaces at once, the default behaviour) or one of the wipes: the CROSSFADE, the classic wipes with their direction submenus, and the ISF wipes (see "Mixmode/wipe").  The menu is the same as the wipe menu, with "NONE" added on top.

- "Time": how long the wipe takes, from 0 to 8 seconds (default 1 second).  Leftdrag changes it, doubleclicking allows numeric entry.  A time of (almost) zero is the same as NONE.

- Square "E" button (shown left of "Transition" when a wipe is chosen, off by default): turns on the parameters of the chosen wipe, which are drawn in rows under the Transition line, like the parameters of an ISF wipe on the mix monitors (the PROGRESS parameter is driven by the wipe time and is not shown).  The button only appears for wipes that have parameters: ISF wipes with parameters besides PROGRESS, and the built-in wipes that use a position or count: "Pos X" and "Pos Y" for ellipse, rectangle, zoomed rectangle, dot and repel, and "Count X" and/or "Count Y" (the number of bars or cells) for bars (only the one along its direction) and pattern.  The other wipes (classic, push/pull, squashed, clock, double clock and crossfade) have none.  The values you set are remembered, used by the wipe and saved with the layer.  When there is not enough room under the line, the effect stack above it is scrolled up while the parameters are shown.

Both can also be set with OSC (see the OSC control page: `transition/type`, `transition/dir` and `transition/time` of a layer).

**What triggers a transition.**  Any load into the layer: from the layer menu, by dragging in video, image, layer file or source, from the shortcut shelf (doubleclick or MIDI/OSC/timecode launch), from bins, by the clip queue, and through OSC or the timecode table.  This covers videos, images, layer files, source plugins and compute generators, live inputs and NDI sources, and also whole decks and mixes: when a deck or mix is loaded, all of its layers wipe at the same time, and the new deck or mix is swapped in when the last wipe has finished.  The old content goes on playing during the wipe.  The new content is wiped in as soon as it can deliver a picture: a video or image after its first frame has been decoded, a webcam or NDI source after its frames start to arrive (the old content stays visible until then).

**Keep buttons.**  The "K" (keep masks) and "E" (keep effects) buttons keep working as before.  When one is on, the new content uses the very same effects and masks as the old: they stay on the old layer during the wipe (so the wipe result gets the effects, and a loopstation line that automates an effect parameter just keeps on running) and move to the new layer when the wipe is over.  When they are off, a deck, mix or layer file brings its own effects and masks along, which apply to the new content during the wipe, while other content (a video, a source...) simply has none during the wipe.  When a layer file is loaded with a keep button on, the effects or masks of the layer are kept (as for any other load) and when it is off, the ones in the layer file are used.

**Saved with the content.**  The transition of a layer is stored in layer files, decks, mixes and projects.  When you load a layer, deck or mix file that has a transition stored in it, that transition is used for the wipe instead of the one of the layer that is loaded into.

**Loading again during a wipe.**  A new load while a wipe is running restarts it: the wipe starts over, from the original old content to the newest content that was loaded.

**Clip queues.**  When a layer has a transition, the next clip of its queue starts wiping in a little before the current clip ends (the transition time before the end), so the wipe is over when the clip ends and the old clip does not freeze.  If the clip is shorter than the transition time, the wipe time is shortened to what is left of the clip.

**Clones.**  Every layer in a set of clones wipes separately, each with its own effects and masks.  The transition type, direction and time are shared though: setting them on any layer of a set of clones sets them for all layers in the set (also through OSC).

**Masks.**  When you are editing a mask stream, content you load into one of its layers wipes too, but the masks that belong to a structure only wipe when you load into the stream that is the top structure you are editing.

**When there is no transition.**  A transition is skipped (the new content takes over at once) when the transition is NONE or the time is (almost) zero, when loading several files at once through the file requester ("Open media into layer stack", and the clones of that layer also change at once), when switching scenes, and when opening a project.  Loading into the empty layer that a new project starts with also needs no wipe, as there is no old content to wipe away.

### 

### Main layer controls

When selecting a current layer, its main layer controls will be displayed. The “Speed” slider allows setting a slower or faster video playback speed. The little white line inside the slider box signifies normal speed (x1.0). Rightclick menu on the speed slider allows "locking" speed: speed will stay the same when new content is opened in the layer.  Then theres five buttons starting with `“<”` and ending with “>”. They are respectively: first, move one frame backward (also triggered by left cursor key), second play/pause video backward, third play/pause video bounce, which means it plays the video from start to end and then from end to start and so on, fourth normal play/stop video (also triggered by spacebar) and fifth move one frame forward (also triggered by right cursor key).  Fifth, a square, stops the video and displays the layer as transparent.  Sixth, "LP" sets if the video continuously loops or not.  Then, a toggle that goes from "A" to "B" to "C" to "D" to "off".  It chooses the general MIDI sheet for that layer (see "General MIDI"). 

Second row is the video position/loop bar. Its length is the current video length, the position of the (moving) white line the video position. Leftclicking on the bar will set current video position there. Leftclickdragging allows video/audio scrubbing. (Is your scrubbing not fluid? Read "Video formats and VJ’Ing");  You can select a part of the video duration as "loop" to only display a part  of a video.  Rightclicking the bar allows to set the current position as loop start (shortcut "L" key) or end (shortcut "P" key); the selected loop is shown as the green part of the bar.  Also, when holding CTRL, you can drag the loop ends or the loop body with leftmouse drag.  The rightmouse menu also handles loop length matching (this interacts with loopstation loop lengths also):

- "Copy loop duration": stores the duration of the loop on an internal clipboard.

- "Paste duration (speed)": changes the layer speed so the duration of the current loop matches the value stored on the internal clipboard (if possible).

- "Paste duration (loop length)": changes theloop length so the duration of the current loop matches the value stored on the internal clipboard (if possible).

The rightmouse menu also has an option for doing beatmatching of layer playback (full loop).  You can set the number of beats/bars layer playback will sync to.

Then there is an option for MIDI learning a control that scrubs the video.

Third row has the opacity slider, changing the opacity of the current layer.  

Fourth row, if anything is displayed on it, shows either "Volume" to set the audio volume when playing a video with audio and/or "Upscale", which appears when a video is smaller than the set project resolution (see "Preferences") and does a simple Lanczos upscaling operation on it.  Also "Sharpness" then sets the sharpness of the upscaling.

### 

### Effects box

Contains all information/controls of the effects list assigned to the current layer.  Effects change certain visual aspects of video clips in very different possible ways. Effects are applied in a list, each next effect changing the image already changed by the previous effects. First effect displayed on top off the list.  On the bottom of the list (which starts out empty) there is a “+Add effect” box. Click it and an effect choice menu will pop up, first displaying two options: "EFFECT" and "STYLE" respectively displaying effects and AI styles (see "Style room" page).  Clicking one of the two displays a list of available options.   The effects list first alphabetically lists the "native" effects and then alphabetically adds all plugin effects (of which there are a lot supplied with the installer).  EWOCvj2 supports two types of extension plugin standards: ISF and FFGL(2.0+).  Any amount of those can be added and used by the user himself.

Put your own ISF/FFGL effects in the following locations:

|         | ISF                    | FFGL                                  |
| ------- | ---------------------- | ------------------------------------- |
| Windows | %ProgramData%/ISF      | %ProgramData%/FFGL                    |
| macOS   | ~/Library/Graphics/ISF | ~/Library/Graphics/FreeFrame Plug-Ins |
| Linux   | ~/.ewocvj2/ISF         | ~/.ewocvj2/FFGL                       |

Choose an effect to add it to the effect list.  For styles, see "Style room".  Hover your mouse pointer on the border of an added effect item
and an “Insert effect” box will pop up allowing inserting a new effect somewhere in the list. 

Click on the name of an added effect to get a menu allowing to change the effect type.  Click the small "x" to delete an effect.  Click the small "E" to go and edit the mask of that effect (see "Masks").  When a mask is applied a small "M" will appear allowing to toggle the effect mask on/off.  Just left of the effect name there are two boxes: the left one being a small dry/wet slider allowing per-effect crossfading between the non-effected image and its effected counterpart, the right one being a simple on/off switch. Most effects have one or more parameters, that change the effect's, well, “effect”.  Click a parameter with leftmouse and drag anywhere to change the value.  Double-click the parameter to enter a numerical keyboard edit mode.  Right-click to assign a MIDI control to the parameter, reset to the default value, enter parameter/button curve automation edit mode, copy the curve automation of the parameter/button or paste the curve in the clipboard into this element's automation (see "Curve automation editor").

A list of available effects plus parameters will be added to the documentation later on, for now, experiment! All effects in EWOCvj are being
calculated on the GPU.

#### LUT effect

The "LUT" effect applies 3D colour lookup tables (LUTs) to the layer: colour grading looks, film emulations, or any LUT made in your grading software.  It has these parameters:

- "LUT1" and "LUT2": option boxes, click one to pick a LUT from the list of available LUTs.  "(none)" is the identity LUT (no colour change).

- "INTENSITY1" and "INTENSITY2": how strongly LUT1 and LUT2 are applied, from 0 (the original colours) to 1 (the full LUT).

- "CROSSFADE": fades from LUT1 (0) to LUT2 (1), so you can morph between two looks, or fade a single LUT in by leaving one of the two on "(none)".  Like any parameter it can be MIDI-controlled or animated with curve automation.

EWOCvj2 comes with a set of example LUTs (black and white, sepia, teal and orange, ...).  Both .cube files (1D LUTs are not supported) and Hald CLUT images (png/jpg/tif with "hald" in the file name) are supported.  Put your own LUTs in the following locations (subfolders are fine; the LUT list is made when the program starts, so restart it after adding LUTs):

|         | LUTs                   |
| ------- | ---------------------- |
| Windows | %ProgramData%/LUT      |
| macOS   | ~/Library/Graphics/LUT |
| Linux   | ~/.ewocvj2/LUT         |

The same LUTs can be used to calibrate an output display, see "Set output LUT" in "Main menus".

On the left of the effects box there is a toggle box that toggles between two separate effectcategory streams:

- "Layer mode": normal effect stream applied onto the layer image.

- "Stream mode": a compound effect stream, applied on the resulting image of all previous layers combined together up to and including this layer.

This box will be colored green when stream effects are on as a reminder.  Also when layer effects are on and there are stream effects in place, the box will be colored red, again, as a reminder.  When stream effects are in place and you're in the stream effect  view, the current layer image will show the compound after stream effects (instead of only the layer after layer effects). 

### Masks

Layer images can be masked (a greyscale image spatially controlling the layer opacity), as can the application of each individual effect.  Masks are really mask streams, consisting of the same elements that make up a layer stack.  So mask streams can contain multiple video/image/source plugin/NDI layers with their own settings and effects. They can even have *their own masks*, making masks infinitely nestable.

Layer mask triggers:

- Start masking a layer by clicking the "EM" box on the left of the controls/effects block.  The layer stack of its deck will be replaced by the mask stream of the layer, initially consisting of single white SOLID COLOR source ISF plugin.  Videos can be loaded, source plugins set, layers added, effects assigned...  When masks are applied, a green "M" box will appear above the "EM" button, allowing to turn on/off the mask.

- Start masking effect application by clicking the blue "E" button in an effect name box.  When masks are applied, a green "M" box will appear on the effect name box, allowing to turn on/off the mask.

Mask layers will appear in greyscale instead of color because they set levels of transparency.

A mask travels with its layer: shifting or scaling the layer shifts and scales its mask too.  A clone of a layer used in that layer's own mask stream therefore always fits the layer image, however the layer is shifted or scaled.  (With a "Mirror" effect on the layer, the mask stays in place on the screen instead.)

On the far right of the mask stream stack (position 3) you can preview the resulting masked video.

Go up one level in the nested mask hierarchy (or return to normal layer stack view) by clicking the left-pointing triangle box under the "EM" button.

### 

### Shortcut shelf

Empty on startup. Videos or layer files can be dragged on here from anywhere to create four banks of shortcut media.  The media can be dragged anywhere.  Launch a content file in a layer by either dragging  the content file to a layer monitor, or double leftmouse clicking a shelf item to launch it in the  current  layer/deck or in the mix.  When dragging a layer over from the layer stack, you get the option to insert it either as a layer file (with all settings) or as a plain video or image.  Rightclicking an item allows setting a new shelf, saving a shelf as a separate file, opening a shelf file.  Also an option to open media into the shelf.  A file browser will open.  You can then order the files (see above) before adding them sequentially into the shelf, starting from the item that was hovered when initiating the menu.  Also when hovering an item, its name (see "Bins room") will be shwon for reference.

Every shelf element has three tiny buttons on the left.  One of these is always selected.  They set the launchtype of the element:

- "Restart": every time the element is triggered, its contents are played back from the start.

- "Continue": the triggered content, when overwritten by, for example, a trigger of another element on the same layer(s), will have its playback position remembered, and at subsequent launches, it will continue on from the position where it was overwritten.

- "Catch up": the triggered content, when overwritten by, for example, a trigger of another element on the same layer(s), will have its playback position remembered, and, although not displayed, it will keep running in the background.  At subsequent launches, it will continue on from the position it is at if it had been running all along.

**Choosing the thumbnail frame.**  For videos, multi-frame images (such as animated gifs) and layer files, the mousewheel walks through the content of the hovered element, right on its thumbnail: each notch moves a 32nd of the content forward or back (wrapping around at the ends), and the thumbnail shows that frame.  Use it to preview what is in the element, or to give it a more telling thumbnail.  The first notch starts from the frame the thumbnail currently stands at, and the chosen frame is saved with the shelf.  While you walk, the content is also shown larger in a popup next to the mouse pointer (the pointer at its bottom left for shelf A, bottom right for shelf B), which disappears as soon as the pointer leaves the element.  Elements with a single frame, and deck and mix elements, are left alone.

The rightclick menu of a shelf element also has "Quantize launch", with the same interval choices as beatmatching (half beat, beat, half bar, bar, two bars, four bars, or off).  When set, launching the element (doubleclick, MIDI, OSC or dragging it to a layer or deck) waits for the next multiple of that interval on the beat - Ableton Link when that is on in the preferences, otherwise the beat detected from the audio input - and starts then.  Triggering the element again while it waits changes nothing.  If no tempo is known the launch starts at once.  While hovering an element with a quantize setting, the setting ("1/2 beats", "1 bar", "2 bars"...) shows over the bottom of its thumbnail, nothing is shown when it is off.  The setting is saved with the shelf.

**Fast triggering of decks and mixes.**  Deck and mix elements are prepared in the background as soon as they are in the shelf (for instance when a project is opened), so that triggering them, also from MIDI, OSC or the timecode table, is quick.  This is done for all four banks of both shelves, the banks on screen first, so elements of banks that are not selected can be triggered just as fast.  Besides reading the file and checking the videos it uses, this includes the first frame of every video layer, which is kept in memory (uncompressed, so a 4K layer takes about 33 Mb; HAP videos take less) and shown the moment you trigger the element, until the video itself has opened.  For elements with the "Continue" launchtype, the layers that were overwritten by another launch have their frame cached the moment they are overwritten (that is the frame the element will resume at), so a relaunch shows it at once; layers that were not overwritten just keep playing.  This is not done for the "Catch up" launchtype, as its layers keep running in the background and the frame they will be at is not known beforehand.  The frames of all elements together never take more than 4 Gb, and no frame is cached while less than 4 Gb of memory is free.  When the 4 Gb is reached, the elements of the banks you have on screen get preference: when you select another bank, the cached frames of the bank you left make room for those of the newly selected bank, which then fill up in the background.  If you change a deck or mix file that sits in the shelf, it is prepared again.  The frame caching can be turned off in the preferences ("Video", "Cache first frames of shelf decks and mixes").

### 

### LIVE MODUS / PREVIEW MODUS

This toggle button shows the current modus and allows switching between the two.  The two modi are completely separate streams with their own layer stacks: live modus is meant to be used for performance while preview allows preparing streams/layers/decks without interfering with the main performance stream; this performance stream is generally the one output to eg. a beamer.  The performance stream is calculated at the project resolution (see "Preferences") while the preview stream is calculated at one third of that, not to steal away to much processing time or video memory. 

![](https://www.ewocprojects.com/build/img/preview_controls.png)

In preview mode, a lot of extra buttons appear next to the performance output monitor, allowing streams to be "sent" from one modus to the other: full mixes and separate decks can be sent, and sending to/from the scenes on the performance stream (preview modus doesnt have scenes itself). 

### 

### LAYER WARP

The LAYER WARP toggle button (left of the deck B speed slider, it turns green when on) switches the middle of the mix room to the layer warp editor.  Layer warp bends the picture of a layer with a free-form "network" of knots: corners can be pulled apart, edges curved, and every part of the layer can be moved to any place on the output.  It works on the layer's output either before or after its effects and masks.  Warps are saved with the layers (projects, mixes, decks, layer files) and are copied along when layers are copied or sent between the modi.

While LAYER WARP is on, the current layer settings block (mixmode, layer controls, effects box) and the loopstation block are hidden (loopstation lines keep on playing), and a big black 16:9 canvas takes their place.  The canvas shows the output frame.  All layers that are selected in the layer stack (see "Layer stacks") are displayed in it: a single selected layer at full opacity, several layers each at 50%.  Only the current layer shows its network.  Their corners and outer edges are accentuated, to help with aligning (see "Snapping").  Click the button again to leave the editor; all changes are applied directly, so the warped layers just keep on running.

**The network.**  The network divides the layer in "steps": the "X Steps" and "Y Steps" sliders (default 1 and 1: just four corner knots) set the number of divisions in both directions, up to 32.  Changing the steps keeps the current shape.  Knots are shown as light blue rings (filled when hovered) and turn orange when selected.  Each row and column of knots is a curve through its knots; the surface between the curves follows them.

- Leftdrag a knot to move it.  Other selected knots move along.
- Leftclick a knot to select it; leftclick a selected knot again (without dragging) to deselect it.  Shift or ctrl (cmd on macOS) + leftclick adds/removes a knot to/from the selection.
- Leftdrag on empty space draws a selection box, selecting the knots inside (replacing the previous selection).  Shift or ctrl (cmd on macOS) + leftdrag does the same but adds to the selection.
- Hovering a line of the network (also the outer edges) turns the whole row or column light blue.  Leftdrag a line to move the entire row or column, from one side of the network to the other.
- If you leftclick on empty space without dragging, the next selected layer behind comes to the front and becomes the current layer, while the old current layer goes to the back.
- Mouse wheel zooms the canvas out and in, as far in as needed for fine adjustments.  When zoomed out a white-bordered box shows the part that ends up in the mix, so knots and layers outside of it can still be edited.  When entering layer warp, the view is zoomed out slightly, so the knots on the edges don't sit on its border; if the network of any selected layer (its knots or the curves between them) stretches outside the mix area, it is zoomed out and panned further, so the whole network is visible.  Middlemouse drag pans the view at any zoom, to look at the warp from a different position (the white-bordered box marks the mix area whenever the view is zoomed or panned).

**Knot types.**  The "Knot type X" and "Knot type Y" options set the type of the selected knots in the horizontal and vertical direction.  They work like the knot types in the curve automation editor:

- SMOOTH (default): a smoothly curved interpolation through the knot without handles.
- CONSTANT: no handles; the curve eases straight in and out of the knot.
- FLUID: a handle with two ends in line with one another; dragging one end turns the other to stay on the same line, but the two ends keep their own, independent lengths.
- BROKEN: a handle with two independently editable ends.

Handles are shown only on selected knots, and only for Fluid and Broken ones.  A knot has up to four handle ends (left, right, up, down): knots on the outer edges have fewer, corners have two.  Leftdrag a handle end to shape the curve.  Setting the X or Y type of a corner to Fluid sets both to Fluid: the corner then acts as one fluid knot, its two handles staying on one line through the knot (with independent lengths), so dragging one turns the other.

**Snapping.**  Hold alt while dragging to snap to the main grid, to the edges of the output frame, and to the corner points and outer edges of the other selected layers (a yellow guide shows what it snapped to).  The main grid is the dark grey grid in the canvas; the "Grid X" and "Grid Y" sliders (default 8 and 8) set its number of divisions.

**Shift and scale.**  The network always sits on the outer edges of the layer image (for a letterboxed layer: the image itself, not the black bars around it), whatever the layer's scale and shift are: the editor shows the layer unscaled and unshifted.  The layer's scale and shift (set with the pan handle and scale slider on the layer monitor) are applied to the warped result, so the layer monitor and the outputs show it scaled and shifted as usual.  A white outline in the editor marks the output frame, i.e. the part of the image the mix actually shows: when the layer is scaled up or shifted, the image is cut off at that outline.  A MIRROR effect on a POST warped layer keeps folding about the screen's axes, as without a warp.  The network still sits on the original image and follows the layer's scale and shift, so on a shifted layer the mirrored picture is not centred in the network.

**Feather.**  The "Feather" slider (0 to 100, default 0) fades the warped layer out at the edge of its shape, growing inwards, in the same way as the Feather of a projection mapping outline, except that it is specified differently and the fade is a plain linear one.  The edges of the frame count as edges of the shape too: an unwarped layer fades on all four sides, and where the network reaches outside the frame the layer fades at the frame edge.  The alpha is 0 on the edge of the shape, so the edge is fully transparent (black when the layer is used as a mask), and rises evenly to full strength at the feather depth.  The value is a percentage of half the frame: 100 fades all the way to the middle of the shape.  0 gives a sharp edge.  It is saved with the layer and is part of the warp undo and of copy/paste network.

**PRE / POST.**  Two buttons next to each other; exactly one is always on, per layer.  "POST" (default) warps the finished layer, after its effects and masks.  "PRE" warps the raw layer first, so effects and masks are then applied to the warped image.  With PRE, the layer's shift and scale are part of the warp, so the effects work on the whole warped image exactly as it is shown in the layer monitor (nothing is cropped, e.g. when rotating).

**Copy/paste network.**  "COPY NETWORK" copies the current layer's entire network, with its shift and scale, to a clipboard in memory; "PASTE NETWORK" replaces the current layer's network, shift and scale by it.  This works between any layers, and the clipboard is kept when leaving warp mode (not when the program is closed).

**Undo and cancel.**  Layer warp has its own undo: ctrl-z (cmd-z on macOS) undoes and ctrl-y (cmd-y) redoes warp edits (knot moves, steps, knot types, PRE/POST, feather, pastes) while the editor is on; the global undo is not used for them.  "CANCEL" reverts all warp changes made since entering the editor and leaves it.

### 

### Loopstation

The block on the right of the layer controls/settings block harbours the loopstation.  The loopstation allows "recording/automating" eg. parameter values being changed (also buttons, layer scale and pan, wipe xy settings and loop scrub) on recording "lines" and loop those recordings indefinitely after recording them.  Choose a loopstation line using the upright rectangular boxes on the far left of it (the current one will be marked white) and click the red circle (shortcut key "R") to start recording.  You can record multiple parameters on one line, so go ahead, perform, and click the red circle again ("R") to stop recording.  Then click the green circle to start a looping playback cycle of the control snippet you recorded, or the blue circle to play the snippet only once.  Clicking these two circles will also end recording first if and when it was running.  Preferences have an option to set if, after recording, the current line mark will move to the next element line.  Every line also has a color marker: the color of a line will show in the layer stack scrollbar on the layer(s) that contain parameters that are automated by said line. When any content is recorded in a line, a black square will show on the line's color marker.  The speed of playback of a line can be set by setting the "LPST Speed" slider.  the green area with white marker shows the playback position in the recording and can be used to clickdrag/scrub loop position.

Loopstation lines can, instead of recorded lines, also contain curve automation lines.  See "Curve automation editor".  This editor can be entered either through the parameter/button rightclick menu or the rightclick menu of an already automated loopstation line.

Right mouse menu allows clearing a loopstation line's contents, doing loop length matching (see "Main layer controls"), doing beatmatching (matching loopstation line playback length to a chosen number of beats/bars)  and MIDI learning scrubbing the loopstation line loop.  You can also enter the loopstation line's curve automation edit mode ("Edit mode"), copy the curve automation of the line or paste the curve in the clipboard into this line's automation (see "Curve automation editor").

**Selecting multiple lines.**  Shift-click or ctrl-click anywhere on a loopstation line to select it: a thick white border is drawn around the line, and it becomes the *base* of the selection.

- Shift-click another line to select all lines from the base line up to that line (each gets the white border).
- Ctrl-click another line to add just that line to the selection.  Ctrl-clicking a line that is already selected takes it out of the selection again.
- Leftclick anywhere outside the loopstation (the scroll boxes excepted) to cancel the selection.

The selection is saved with the project (as is the MIDI control described below).

**One MIDI control for several lines.**  Rightclick a line that is part of the selection (a single selected line counts too): a menu with one entry, "MIDI Learn", pops up.  Choose it and move the MIDI control you want to use (rightclick cancels the learn message).  That control now scrubs the playback position of *all* selected lines together, so the parameters and buttons they automate - recorded, or filled by a curve - move along with a single fader or knob.  If you move a slider or knob, it scrubs the lines continuously as described.  If you press a MIDI button (a note or program change key) instead, it becomes a toggle: each press jumps all assigned lines between the start (0%) and the end (100%) of their loop.  The loopbox moves there and every parameter and button the line automates immediately takes the value of the line's first event (0%) or last event (100%), for recorded lines and curve lines alike.  Lines without content are ignored, and lines that are scrolled out of view are still steered.  Learning a new control replaces the old one.  The control stays assigned to those lines when you cancel the selection (and it is saved with the project); to steer a different set of lines, select them and do the MIDI learn again.

The "beat threshold" slider at the top sets at which volume threshold beat matching kicks in.  It uses top volume (mostly the beat kick) measured over a short interval: when this top volume drops below the beat threshold setting, the beatmatched element will grind to a halt, allowing for it to react to intermediary "soft" sections and beat-heavy ones alike.

### MIDI clock

Besides Ableton Link and the beat detected from the audio input, the tempo and beat everything beatmatched goes by (beat switching, loop beatmatching, beatmatched loopstation lines) can also come from MIDI clock.  MIDI clock is the timing signal that drum machines, hardware sequencers, DJ gear and DAWs (Ableton Live, ...) send to keep other devices at the same tempo: 24 pulses for every quarter note, together with Start/Continue/Stop messages.

**Turning it on.**  In the Preferences, "Input devices" tab, turn on "Use MIDI clock" (the first item of the list), turn on the MIDI device that sends the clock in the list below it, and click save.  To receive the clock from another program on the same computer you need a virtual MIDI port (on Windows for instance loopMIDI) that the other program sends its clock to.  In Ableton Live, turn on "Sync" for that port in its MIDI preferences.

**Clock in.**  EWOCvj2 follows the tempo of the incoming clock, averaged over two beats, so it follows tempo changes smoothly.  A Start message sets the beat position back to the first beat of a bar, and Stop freezes it.  If the clock stops arriving (or the sender is stopped), the program falls back to Link (when on) or to the audio beat detection.

**Clock out.**  With "Use MIDI clock" on, EWOCvj2 also sends MIDI clock to the first MIDI output port, following the current beat source (Link or the audio beat detection) and staying locked to its beat position.  It sends Start at the first beat of a bar and Stop when there is no tempo.  The incoming clock is never sent back out.

**The beat source box.**  At the top of the loopstation, a status box shows which beat source is active, its tempo in bpm and the beat in the bar that is playing (four segments):

- "LINK": the Ableton Link session, with its number of peers.
- "MIDI": the incoming MIDI clock.  It reads "MIDI --- bpm" while no clock arrives.
- "AUDIO": the beat detected from the audio input.  It reads "NO AUDIO INPUT" when no audio device could be opened.

Leftclick the box to step through the sources: LINK, MIDI and AUDIO.  Sources that are not available (Link or MIDI clock not turned on, no audio input) are skipped.  Link is used by default when it is on.  The chosen source is saved in the project.

On the right of the box is the "Latency" slider (milliseconds), which shifts the incoming beat in time to compensate for the delay between the program and what you see on the output.  Each source remembers its own latency setting.  For AUDIO, this place holds the beat threshold slider instead.

**Setting the start of the bar.**  The audio beat detection and a MIDI clock that was joined while already running only know the tempo, not where a bar starts.  On the MIDI and AUDIO sources, a small red box appears at the right end of the status box (it turns light blue when hovered).  Leftclick it on the first beat of a bar: the four segments restart from there, beatmatched loopstation lines and loop-beatmatched layers jump back to their beginning, and beat switching counts its intervals from that beat.  You don't have to hit the beat exactly: the click is snapped to the nearest beat, before or after it.

- Clicking just after the beat makes that beat the bar start.  Synced lines and layers jump to the short time that has passed since it, so they stay on the beat.
- Clicking just before the beat makes the coming beat the bar start.  Synced lines and layers jump to just before their end, and restart on that beat.

A Start message from a MIDI clock sender clears this setting again, as the bar start is then known.

### Curve automation editor

![](https://www.ewocprojects.com/build/img/curve_edit.png)

Curve automation allows parameters or buttons to have curve "envelopes" that steer their values.  The curve automation is integrated in the loopstation, allowing scrubbing/setting speed/playing loop or playing one-shot.  Enter the editor either through the parameter/button rightclick menu or the rightclick menu of an already automated loopstation line.  The curve editor will as default show a straight line, with total size 1 (in seconds) and climbing in a constant fashion from the parameter's range bottom to its range top (buttons switch off in the bottom area half and on in the top area half).  On either side of this straight "curve", there are knots (small purple boxes) that can be dragged with leftmouse.  Knots are corner/control points of the value curve that will be followed by the parameter's value.  Extra knots can be added by clicking anywhere on the curve.  The exact location of a knot can be set by the two knot position sliders.  There are three different kinds of knots:

- CONSTANT: straight (linear) corners in the curve

- FLUID: bezier flowing curved changes.  They use a "handle" that has two clickable ends that allow editing the curve's shape.  Fluid control knots have a fluid curve flowing through them.

- BROKEN: ridged bezier curve changes.  They have two separately editable handle lines that are independent of one another, allowing "ridges" in the curve (the orange knot in the image above is broken).

Knots can always be changed from one type to another.

The green circle icon functions as a curve loop preview button: when entering the curve editor, previous automation of the line will keep on running, until you click this button.  It allows you to view the curve's effects on the parameter live and realtime.  Switching it off returns to the previous automation state.

Clicking "APPLY" applies the curve to the currently selected loopstation line, clicking outside the curve editor area cancels the curve edit.

The "Total (s)" slider lets you set the total length of the automated curve line.

Beat synced curves: a curve is beat synced when its loopstation line is beatmatched.  You can set the beatmatching (right mouse menu of the line, "Beatmatch") on an empty line first, by rightclicking the line's number box, and then make the curve: the curve editor takes that number of beats as the curve's length ("Total (beats)", which can still be changed, and then sets the beats of the line) and shows a beat grid (brighter at every fourth beat).  Or make the curve first, and beatmatch the line afterwards: the next time you enter the curve editor the curve is stretched to that number of beats.  A beat synced curve line plays the curve once per its length in beats, locked to the beat - Ableton Link when that is on in the preferences, otherwise the beat detected from the audio input - so it keeps in step when the tempo changes.  Switching the beatmatching of the line off makes it a normal seconds curve again.

### Deck monitors

All layers in the deck A or B list/stack are combined using the per-layer mixmodes/wipes. The result of these two stacked combinations (A and B) are displayed in their respective deck monitors. When rightclicking the deck monitor a menu appears It allows viewing the monitor view fullscreen or displaying its contents on external connected display devices (do note display devices are not hotpluggable during program execution; you will need to cennect them before running the program). You can also set the monitor image to be sent out through NDI.  When this is on, a green "NDI" message flashes on the monitor.When using some of the wipes between layers in the layer stack, certain settings can be adapted for the wipe by leftclickdrag on the deck monitor when the layer with that wipe is current. Namely RECTANGLE, ZOOMED RECTANGLE, ELLIPSE and REPEL allow center of rectangle/ellipse/circle to be set, while for BARS and PATTERN the x and y divisions are changed. Use the Factor slider on the layer to travel the wipe setting from none to full.  

### 

### Output monitors

In performance mode: one monitor displaying the output stream image after combining the deck monitor images between which you can crossfade using the "Crossfade" slider.  In preview mode: two monitors of which the lower one displays the output of the preview streams, and the upper one displays the output of performance mode, which keeps on running during preview.  Rightclick menu allows viewing the monitor view fullscreen or displaying its contents on external connected display devices (do note display devices are not hotpluggable during program execution; you will need to cennect them before running the program).  This will be where you set up eg. your beamer for outputting your show.  You can also set the monitor image to be sent out through NDI.  When this is on, a green "NDI" message flashes on the monitor.  Also, there are wipe settings (see "Mimode/wipe" above) that dictate the wipe used for combining deck A and B, with Crossfade slider travelling the wipe setting from none to full.  The "Mapping" menu option allows assigning the mix to projection mapping outlines (see Projection mapping on the left).

### 

### Deck speed sliders

Above the deck monitors you can find the deck speed sliders, they provide an extra level of speed control on the deck level. 

### 

### Record button

This button, when clicked, starts a recording of a video of the output stream to disk.  The file will be in HAP format (watch your disk space!).  Every frame the program outputs is recorded, so the recording has the same framerate as your output.  When clicking the button again (the red circle will be blinking when recording) the recording will stop. Every recording session will go into its own, numbered, video file.  When recording ends a small thumbnail file of the latest recording will show next to the record button, allowing dragging the recording like any other content (for reusing your ouput).

### 

### Gate to media bins

On the right side of the screen the "BINS" wormgate is shown that can transport you to the media bins screen.  Functionality explained in "Wormgates" on the "Bins room" page.

### 

### NDI 6

This is a communication standard for realtime sharing of video between NDI capable applications. You can send or receive video streams to eg. other VJ software like Resolume, and even rewire video through virtual webcams. EWOCvj2 allows sending/receiving multiple single layer video monitors ("Select NDI source" and "Toggle NDI ouput"), or sending the content of deck and mix monitors ("Toggle NDI ouput"). This is accomplished by using the rightmouse menus of said element monitors. When sending, a green "NDI" mark will be shown on the said elements. When receiving in a layer, the layer type will show to be "NDI". Don't process to many streams, because there is a clear effect on framerate when sending/receiving. Do note also EWOCvj2 uses NDI version 6 (the latest) and may not be compatible with software that uses older NDI standard versions.  Go to https://ndi.video/tools/ to get your hands on the official NDI tools, allowing monitoring and virtual webcam assignment among other things.

### 

### Main menus

There are two approaches to accessing the main menu that allows project operations and preferences settings.

First, you can just rightmouse click anywhere on the screen where there are no UI elements ("empty" areas).  A menu will open with these options:

- "New project": pops up a filebrower in which you can set name and location of a new project.  A new project will be started.

- "Open project": pops up a filebrowser allowing you to open the .ewocvj file in a project directory to open that project.

- "Save project": saves the current project under its current name at its current location.

- "Save project as": allows saving the current project under a new name and/or at a new location. 

- "Recover autosave": pops up a filebrowser in the current project's autosave folder.  Enter any project autosave subfolder and choose the .ewocvj file therein to open an autosaved project snapshot.  Saving the project after this will save under the original project name, not the autosave name.  Autosave settings in "Preferences".

- "Clean slate": erases layer stacks, scenes and shelves of the current view.  Keeps bins.  Keeps content of the non-active modus (being either live or preview).

- "Preferences": opens preferences, see below.

- "Configure general MIDI": opens general MIDI assignment settings, see below.

- "Beatmatch device": pops up a submenu that allows setting the audio input device used for taking input from to steer beatmatching.

- "Set output LUT": calibrates an output display with a 3D LUT.  A menu pops up with the output displays (the same ones as in "Show on display" of the monitor menus; identical monitors are told apart by adding " 1", " 2", ... to their name).  Choose a display and a submenu pops up with "None" and all available LUTs (see "LUT effect" in "Effects box"), the current one marked with a "v".  The chosen LUT is applied to everything shown on the output windows on that display, at full strength: the LUT is supposed to be made for that display, so there is no intensity setting.  The settings are kept per display in the preferences and so stay over program runs.  They are not part of the project.  The same entry is in the "CONFIGURE" menu below.

- "Set primary screen" and "Set secondary screen": choose the display the program runs on and an optional second display with a room of its own, see "Second monitor" in the Bins room.  The displays that are neither of those are the external displays used for output.  The same entries are in the "CONFIGURE" menu below.

- "Quit": quits the program. A requester will pop up that allows just quitting, quitting after saving the current project at the current timepoint, or cancelling the quit operation.

Second way to enter the main menu is by moving the mouse to the upper screen border.  A menubar will appear:

- "FILE": allows project operations, loading deck and mi files and loading content in specific layers/layer queues.

- "CONFIGURE": allows preference operations, setting the beatmatch device, setting the output LUTs of the output displays and choosing the primary and secondary screen.

- "PRIMARY ROOM": allows switching rooms.  With a secondary screen, a "SECONDARY ROOM" menu appears next to it: each screen can show any room, and choosing the room of the other screen swaps the two.

- "HELP": contains a link to the online documentation

##### 

### Preferences

Choosing this main menu option lands you in the preferences window.  At the left are the different prefs categories.  Click one to select it:

- "Project": settings specific to the current project:
  
  - "Project name": allows renaming your project; filenames on disk will also be changed.
  
  - "Project output video width": the resolution width used to process video.
  
  - "Project output video height": the resolution height used to process video.
  
  - "Project target framerate": the framerate around which this project will try to process at.  When resources are limited, actual framerate might be lower.
  
  - "Seat name": name of your machine's seat when sharing media bins content with other computers (either local or on the internet).
  
  - "Handshake password": password that seats need to connect to each other when sharing media bins content.  A seat can only connect to a server seat that has the same password set, so set the same one on all your seats.  Leave empty for no password.  The password is sent as plain text over the network and stored as plain text in the preferences file, so use it together with a firewall.  Seats that are already connected stay connected when you change it; it is checked the next time a seat connects.

- "Video": default settings regarding video:
  
  - "Default output video width": the resolution width at which a new project's output width will be set. 
  
  - "Default output video height": the resolution height at which a new project's output width will be set.
  
  - "Default target framerate": the target framerate at which a new project's target framerate will be set.
  
  - "Stash HAP encoded videos": will copy/stash the original video files that have been encoded to HAP to a subfolder of your Videos folder.
  
  - "Cache first frames of shelf decks and mixes": on by default.  When on, the first frame of every video layer of the decks and mixes in the shortcut shelf is decoded in the background and kept in memory, so that triggering such an element shows picture immediately instead of waiting for the videos to open (see "Shortcut shelf").  Turn it off to save memory and background processing: all cached frames are released at once.  Turning it on again starts caching again.
  
  - "16-bit processing (experimental)": off by default.  When on, layers, effects and mixes are processed with 16 bits per channel (floating point) instead of 8: less banding in fades, blends and effect chains, and 10-bit and HDR videos keep their precision.  It costs about twice the video memory and some speed.  With it off, everything works exactly as before in 8 bit.  Takes effect after restarting the program.
  
  - "10-bit output (experimental)": off by default, and only shown when "16-bit processing" is on.  Output windows are then sent to the display with 10 bits per channel instead of 8, which gives smoother gradients.  The graphics driver and the display have to be set to 10 bits per channel too, otherwise nothing is gained.  If no 10-bit window can be made the program falls back to 8 bit.  This is not HDR output.  Takes effect after restarting the program.
  
  - "HDR output (experimental)": off by default, Windows only.  Mixes HDR and SDR content and shows the result in real HDR on the output windows and the control window (the layer, deck and output monitors) of displays that have HDR switched on in Windows.  Details:
    
    - HDR videos (PQ or HLG, and Hap HDR) are shown at the brightness the file states (in nits), brighter than SDR white; SDR content looks as it always did, and effects or mix modes (like Add) can push it past white, so it glows.  The program uses the "SDR content brightness" slider of Windows (Settings, Display, HDR) of your screen to decide how bright SDR white is.
    
    - It switches the program to floating point processing by itself, so "16-bit processing" does not have to be on; "10-bit output" is hidden because HDR replaces it.
    
    - Output windows on displays that are not in HDR mode get the picture with the highlights rolled off instead of clipped.  The same goes for NDI output, thumbnails, the input of AI effects, and recordings of SDR layers.
    
    - Output recordings are stored as Hap HDR while this is on (Windows only), keeping the highlights.  Recordings of a layer (record and replace) are stored as Hap HDR whenever the layer's video is HDR, whatever this setting is; with HDR output off the picture has already been rolled off to SDR range, so only with HDR output on are the highlights really kept.  Hap HDR recordings use more processing and memory than normal ones, so on a slower computer frames may be dropped.
    
    - ISF effects were made for values up to white.  Sixteen of the bundled ones that would clip highlights, invert them to negative values or quantize them wrongly (for instance Color Controls, Color Levels, LGG, Posterize, Toon, Glow, Color Invert) are adapted while loading when HDR output is on; the files themselves are not changed, so they stay usable in 8 bit mode and in other programs.  Other ISF effects and third-party ISF and FFGL effects may still clip or behave oddly on HDR highlights.
    
    - Takes effect after restarting the program.

- "Interface": interface related settings:
  
  - Select needs click: if on a leftmouse click will be needed to select a layer.  If off, selection is done by simply hovering over the layer.
  
  - Show tooltips: does the program show a tooltip after hovering over an element for some seconds.
  
  - Long tooltips: when off only tooltip titles will be shown.
  
  - "Autostart playback by default": autostarts content the moment it is loaded.
  
  - "Looped playback by default": new layers default to looped playback.
  
  - "Keep masks on video change": when changing the content file in this layer, the layer mask will be kept.
  
  - "Keep effects on video change": when changing the content file in this layer, all effects already present will be kept, otherwise the effects list will be cleared. A new, empty layer has nothing to keep, so a layer file loaded into it brings its own effects and masks.
  
  - "Loopstation element stepping": when on, at the end of recording a loopstation line, the current line will be set at the next empty line.
  
  - "Show EWOCvj2 logo text": if you are distracted by the main onscreen EWOCvj2 logo, you can turn it off here.

- "Program":
  
  - "Undo system": turns the undo system on/off.  You can use Ctrl-Z and Ctrl-Y to undo/redo actions.  This setting is mainly added to augment performance/responsiveness when preforming live.  But nice to have when preparing your sets beforehand.
  
  - "Autosave": turns autosaving on/off.
  
  - "Autosave interval (minutes)": the autosave interval in minutes.  Edit the value with the keyboard.
  
  - "Loopstation: always same 8 MIDI controls": when off, every single line on the loopstation will use its unique assigned (see "Genaral MIDI") MIDI control for scrubbing.  When on, the same eight MIDI controls will be used all the time, mapped to the visual part of the loopstation list (which can change by scrolling), so the first assigned MIDI value will influence the first visual on-screen line always.  
  
  - "Beat detection minimum bpm": for the program to know the right beat pattern when detecting it, you should set the minimum bpm (beats per minute) here: the program will then always assume the bpm is between this value and double this value.  Edit the value with the keyboard.
  
  - "Ableton Link": syncs tempo and beat with other Link enabled programs and devices (Ableton Live, Resolume, phone apps...) on the network.  When on, beat switching and beatmatching follow the exact Link beat instead of the beat detected from the audio input, so no audio input is needed.  Layers that are beatmatched (full loop) play phase locked to the beat, loopstation lines that are beatmatched stay in step with the beat, and the beat detection threshold slider is replaced by a Link status box showing the tempo, the number of peers and the beat in the bar.  Right of the status box is the "Latency" slider (milliseconds, -250 to 250), which shifts the Link beat in time to compensate for the delay between the program and what you see on the output: positive values make the beat come earlier.  The latency is remembered between sessions.  Takes effect when the preferences are saved.
  
  - "Link: send detected tempo": when on (and Link is on), the tempo detected from the audio input is proposed to the other Link participants whenever it changes by more than 1 bpm.

- "Directories": sets a few folder options:
  
  - "Projects": the folder used for storing/accessing your projects.
  
  - "Content root": the folder used for storing/accessing content files, eg. your root video folder.
  
  - "Generations": the folder used for storing/accessing your AI genrerated videos and images.
  
  - "Global search": appears when you assign global search folders for the content retargeting system.

- "Input devices": a list of connected MIDI control devices.  When connecting a new device, you will need to first activate it here before you can use it.  the system will remember the activation state of previously activated devices.  The first item, "Use MIDI clock", turns MIDI clock in and out on or off (see "MIDI clock"); it takes effect when the preferences are saved.

- "OSC": settings for controlling EWOCvj2 remotely with OSC messages (see the OSC control page).  They take effect when you click save:
  
  - "OSC Control": turns OSC control on/off.  When off, the program doesn't listen for OSC messages at all.
  
  - "OSC port": the UDP port the program listens on for OSC messages (1 to 65535, default 9000).  Edit the value with the keyboard.  Changing it restarts the listening, so a controller has to send a message again before it gets feedback.
  
  - "OSC Feedback port": the UDP port the program sends its state to, on the computer that sends it OSC messages (1 to 65535, default 9001).  Edit the value with the keyboard.
  
  - "Localhost only": when on, only OSC messages from the computer EWOCvj2 itself runs on are used, and feedback can only go to this computer.  The port is still open on the network, but messages from other computers are ignored.
  
  - "OSC Password": when filled in, a computer has to send the password with `/osc/auth` before any of its OSC messages are used, and feedback only goes to computers that did.  Empty means no password.  Changing it makes every computer authenticate again.  The password is stored as plain text in the preferences file and OSC itself isn't encrypted, so use it together with a firewall or "Localhost only".
  
  - "Safe mode": when on, OSC messages that save, open, create, delete or rename files and content, clear a loopstation line or HAP encode (addresses ending in `save`, `open`, `new`, `delete`, `rename`, `insertdeck`, `insertmix`, `insertinbin` or `hapencode`, and `/loopstation/.../clear`) are ignored.  Everything else keeps working, so a controller can still play, but can't write files on this computer, erase anything or start HAP encoding.  Loading files (`load`, `loaddeck`, `loadmix`, `loadshelf`) still works.
  
  - "Old hardware": for slow computers or controllers.  Feedback is sent 4 times per second instead of 30, and the more detailed parts are left out: effect parameters, mixer and source plugin parameters, playback positions (layers and loopstation lines), loopbox positions, queue clip names and shelf element names.  Everything else is still reported.  Turning it off sends the complete state again.

Click save or cancel after making your changes.

### 

### MIDI

The MIDI control (controlling program parameters with outboard devices: knobs, sliders, scratchwheels,...) in EWOCvj 2 is split into two separate parts. 

First, you can make the program learn individual MIDI commands to control certain parameters/buttons. This is done by rightmouse clicking program elements.  when "MIDI Learn" appears in the menu, you can assign a MIDI control to that element by choosing the learn option, then turning/sliding the control you want to use on your MIDI device to assign or rightmouse click to cancel assignment.  

One MIDI control can drive any number of parameters and buttons at once: assigning it to another element adds that element, and the earlier ones keep responding.  Each element listens to one control only, so teaching it a new control makes it let go of the old one.

The MIDI assignments of a layer's controls and effects are saved with the layer, so they come along in layer, deck, mix and project files, also when you launch them from a shelf.

Second is the system called "General MIDI". This system consists of a mapping of your MIDI devices to several common controls that's used persistently throughout program use, not depending on your particular project.  Choose "Configure general MIDI" in the main menu to set it up.  There are four options (top of screen):

- "Layer controls": sets common layer controls.  There are four sets of these, labelled A, B, C and D. Each layer has a green box displaying one of the sets or "off": this enables you to use a certain set/device to control that layer.  Under the scene selection boxes to the left and to the right there is a green box that allows selecting a set also.  When you set this, all the layers in the layer stack deck will be changed to that setting.  Best practice: first set the deck set, then change particular individual layers at will.  The layer controls configuration window shows a visual representation of settings (using an MP3 MIDI control deck layout):
  
  - SPEED: playback speed.
  
  - ONE: set play speed to normal (x1.0) for sliders that have a “center” MIDI command.
  
  - FREEZE: pause playback when touching scratch wheel.
  
  - SCRATCH1: forward/backward wheel movement scratching, when not touching the touchplate.
  
  - SCRATCH2: forward/backward wheel movement scratching, when touching the touchplate.
  
  - OPACITY: layer opacity
  
  - SWAP DIR: swap play direction
  
  - LP: toggle layer looping
  
  - Symbols for PLAY/PAUSE, FRAME BACKWARD, FRAME FORWARD.

- Leftclick a box/circle to enter learning mode. Now move the MIDI control you want to use and it will be set. (Rightclick exits the learn message). Test by using the assigned MIDI control, the respective box in the configuration window should turn green.

- "Shelf buttons": shows a visual rendition denoting both shelves with their 16 elements.  Leftclick a box to enter learning mode. Now move the MIDI control you want to use and it will be set. (Rightclick exits the learn message).

- "Loopstation buttons": shows a visual rendition denoting the loopstation lines list. Scroll with the triangle boxes.  Leftclick a box to enter learning mode. Now move the MIDI control you want to use and it will be set. (Rightclick exits the learn message).

- "Scene buttons": shows a visual rendition denoting both deck's scene buttons (4 elements each). Leftclick a box to enter learning mode. Now move the MIDI control you want to use and it will be set. (Rightclick exits the learn message).

When you have finished setting up the general MIDI, click either SAVE or CANCEL to continue.

### Projection mapping

The MAPPING button on the mix room screen accesses the AI assisted projection mapping outline detection view.  See Projection mapping on the left.

### 
