---
sidebar_position: 5
title: Gen room
---

![](https://www.ewocprojects.com/build/img/genroom.png)

# Gen room

### Intro

The gen room, or AI generation room allows you to locally (on your machine; no external services) generate either videos or images, depending on the model backends you have installed (choose "Optional AI installs" in the main startup project choice screen or choose Edit->Install AI modules and download Flux and/or LTX-2.5).  Do note you need a considerable amount of GPU VRAM to run either of these generation models: Flux needs 12Gb+, while LTX-2.5 comes in three quality/VRAM tiers - see "Backend" below.

LTX-2.5's weights are gated on HuggingFace: before you can download them, you need to visit the model's page on huggingface.co while logged in (you need a HuggingFace account) and accept its license/consent form, then generate a HuggingFace access token (huggingface.co -> your profile -> Access Tokens) and paste it into the "HF Token" field on the "Optional AI installs" screen. All three LTX-2.5 tiers share the one token.

### GPU requirements

On Windows and Linux, Flux and all LTX-2.5 tiers need an **NVIDIA GPU**: they run in ComfyUI on the CUDA build of PyTorch, which only works with NVIDIA cards. On a machine without one (e.g. an AMD or Intel GPU), their entries on the "Optional AI installs" screen are greyed out with the message "No NVIDIA GPU detected - this module requires one", so you don't end up downloading many gigabytes of models that can't run. The same goes for the other GPU-heavy optional installs: ReCoNet (style training), EDVR and FlashVSR (video upscaling) and SAM 3 (segmentation / AI assisted projection mapping). Real-ESRGAN image upscaling works on any GPU (NVIDIA, AMD, Intel). On macOS (Apple Silicon) none of this applies: these modules run on the Mac's own GPU.

### Backend

Depending on what you installed, you can choose here between the Flux backend (AI image generation) and the three LTX-2.5 backend tiers (AI video generation):

- "LTX 2 High Quality" (BF16): the full-precision, non-distilled 22B model. Best quality, but needs at least ~32Gb VRAM.

- "LTX 2 Fast Blackwell" (NVFP4): the distilled 22B model quantized for NVIDIA's Blackwell architecture. Needs a Blackwell-generation card (RTX 50-series, B100, B200) - it won't run on older GPUs.

- "LTX 2 Consumer" (GGUF): the distilled 22B model quantized to GGUF Q4_K_M. Most VRAM-efficient tier (~16Gb), and runs on any NVIDIA GPU that fits it - the practical choice if you don't have a Blackwell card or 32Gb+ VRAM to spare.

All three tiers offer the same set of presets below - pick whichever tier fits your hardware.

### Presets list

Depending on the chosen backend, here you can choose between a number of preset operations:

Flux:

- "Text-to-Image": translates a natural language text prompt into an image.  You can set:
  
  - "Seed": set this to "0" to have a randomized seed.  Other values trigger generations that are consistent even when run several times.
  
  - "Steps": the number of generation steps: the higher, the better the generation quality and the longer generation takes.  Generally kept at 4 for Flux.
  
  - "Width": width in pixels of the generated image.
  
  - "Height": height in pixels of the generated image.
  
  - "Reference images": see "Input box" below.

- "Content+Scene": keeps the visual content from the Input box (a person, object, product, etc.) consistent while placing it into a scene driven by the text prompt and an optional Scene reference image.  You can set:
  
  - "Seed", "Steps", "Width", "Height": see above.
  
  - "Reference strength": how strongly the Input box's content is retained.
  
  - "Scene": an optional second reference image (drag it into the Scene box below the Input box) supplying the environment/scene the content gets composited into.  Comes with its own "Strength" slider.

LTX-2.5:

- "Text-to-Video": translates a natural language text prompt into a video. You can set:
  
  - "Seed": set this to "0" to have a randomized seed. Other values trigger generations that are consistent even when run several times.
  
  - "Steps": the number of generation steps: the higher, the better the generation quality and the longer generation takes.
  
  - "Frames": the number of frames of the resulting video.
  
  - "Width": width in pixels of the generated video.
  
  - "Height": height in pixels of the generated video.

- "Image-to-Video": translates a still image (loaded into the Input box) into a video, taking into account the text prompt. You can set:
  
  - See above.

- "First & Last Frame to Video": generates a video that transitions from a first frame image (Input box) to a last frame image (Last Frame box). You can set:
  
  - See above.
  
  - "First Frame Strength"/"Last Frame Strength": how strongly each end anchor is honoured.

- "Extend from input" (Image-to-Video and First & Last Frame to Video): lets the generation continue an existing video.  Load a video into the Input box and use the green frame bar next to it to select a frame other than the first one; the option then appears below the other parameters (it is hidden while the first frame is selected, or when the Input box holds an image).  The selected frame is used as the first frame of the generation, as usual.  You can set:
  
  - "Extend from input": "OFF" (default) gives just the generated clip.  "ON" glues the generated clip onto the input video: the result is the input video up to the selected frame (the selected frame itself is left out, since the generation starts with it), followed by the generated clip - so it extends the input video.
  
  - While it is "ON", the generation uses the resolution of the input video (rounded to a multiple of 32, as LTX requires), regardless of the Width and Height sliders.  The generated frames are scaled to the exact size of the input video when gluing.
  
  - LTX tends to shift exposure, colors and contrast slightly in a generation.  To hide the seam, the generated part is automatically color-matched to the input: the selected input frame and the first generated frame show the same picture, so the per-channel brightness and contrast difference between them is measured and corrected on all generated frames.  The input part is left untouched.
  
  - The result is encoded at the frame rate set for the generation, so set "FPS" to the frame rate of the input video to keep its speed unchanged.

- "First Frame All Frames": takes a reference video (Input box) and propagates an edit made to its first frame across the *whole* clip. Load the original video into the Input box, and the already-edited version of its first frame into the Content box below it - the result follows the video's own motion/camera/timing while consistently carrying the visual edit established in that first frame through every subsequent frame. You can set:
  
  - See above.
  
  - "Strength" (on the Content box): how strongly the first-frame edit is propagated.

- "Multiple subject reference": puts up to four different subjects (people, animals, objects) from reference images into one generated video, optionally in a reference background (uses the Licon MSR IC-LoRA). Five reference boxes appear: "REF 1" to "REF 4" for the subjects and "BACKGROUND". Fill the subject boxes in order, starting with REF 1; empty boxes are skipped. At least one subject is needed to enable GENERATE. The background is optional. Six prompt boxes appear, stacked below each other:
  
  - "PROMPT": describes the scene and the action, e.g. "Figure 1 rides Figure 2 along the beach".  The subjects are internally numbered "Figure 1" to "Figure 4" after the REF boxes they are in (counting only filled boxes), and the descriptions are passed to the model under those names.
  
  - "REF 1-4 DESCRIPTION": one box per subject. Describe in a few words what the subject in that reference image is, e.g. "a woman in a red coat". Descriptions help the model tell the subjects apart, and keep their looks consistent.
  
  - "BACKGROUND DESCRIPTION (optional)": describes the background image.
  
  - Tips: keep the descriptions short and literal; use photorealistic reference images with a clean, single subject (illustration-style images work poorly with this LoRA); if the background is ignored, describe it explicitly in its description box.
  
  - You can set: See above.
  
  - "Strength": how strongly the reference images are applied (0.0–2.0, default 1.2). Higher values keep the faces and looks of the subjects closer to the references, but too high gives oversaturated, less defined results and less control over things like lighting.
  
  - Note: the LoRA was trained on LTX 2.3 and is used on LTX 2.5 here, so results may vary. It is available in the LTX backends only (the content is installed with the LTX install options; if you already have LTX installed, the program offers the update at startup).

- "Cutout Guides": takes a reference video (Input box) that has a normal, moving background with a fixed/static "cutout" subject composited flatly on top of it (e.g. a pasted-in cutout that doesn't animate, but moves over the background video) - and makes that cutout "come alive", rendering it as a realistically moving, fully-integrated entity within the moving background. You can set:
  
  - See above.

- "Camera Warp":  takes an input video and allows setting a moving camera path around the scene.  Click "Edit Camera" to enter the camera path UI.  A pointcloud view of the scene will be calculated and shown.  Place the cursor anywhere on the video frame "line" box and use Alt+Leftmousedrag (for orbiting), Shift-Leftmousedrag (for panning) and mousewheel (for zooming in/out) to place the camera in the position you would like it to be on that frame and click "Add Keyframe" to set a camera path keyframe on that particular video position.  The program will calculate a fluent path from keyframe to keyframe.  "Delete Keyframe" deletes a keyframe and "Clear All Keyframes" clears out all keyframes.  Click "Apply" to exit the UI with the new camera path or "Cancel" without it.  Then generate the video and the resulting video will follow the camera path that was set.

How far you can push the camera, and how much each range can be trusted:

|              | Azimuth      | Elevation    | Why                                                                         |
| ------------ | ------------ | ------------ | --------------------------------------------------------------------------- |
| **Reliable** | up to ±45°   | −20° to +30° | evenly represented in training, and the range that was swept properly       |
| Usable       | ±45° to ±90° | +30° to +40° | in the data but not systematically tested                                   |
| **Weakest**  | —            | below −20°   | 22 of 719 scenes. Looking up at a subject is the direction the data starves |

### 

### Input box

In this box, you can put an image or video that serves as an input for one of the presets.  Depending on the preset this needs to be either video or image.  You can drag over content from other parts of the program (using the wormgates), or you can rightclick the box, which will allow you to either clear it ("Clear") or load content into it ("Browse") from a filebrowser.  

A video can also be put in any box that expects an image (Input, Last Frame, Content/Scene and REF boxes).  A green vertical loop bar then appears to the right of the box, which selects the video frame that is used as image: the bottom of the bar (the default) is the first frame, the top is the last.  Drag on the bar to choose; the frame is shown in the box and in a larger popup while dragging.

##### REF images:

![](https://www.ewocprojects.com/build/img/REFbox.png)

When in the Flux backend, ten "REF" boxes will appear.  These allow the user to set up to four reference images, which can be used in image generation.  Examples:

- Prompt "The man wears the jacket", with a reference image of a man and a reference image of a jacket -> generates man wearing that praticular jacket.

- Prompt "Change reference image 1 into the style of reference image 2": does exactly that.
  
  The strength with which each reference image influences the result can be set with the respective "Strength" sliders.

### Prompt box

This box allows typing a natural language text prompt that will guide your generation.

Above the box, once it contains text, two buttons appear:

- "CLEAR": empties the prompt box.
- "ENHANCE": lets the AI rewrite your prompt into a richer, more detailed one.  It starts the ComfyUI server if needed and replaces your text with the enhanced version, with the box in edit mode so you can tweak the result before generating.  While it is working, the prompt box, CLEAR and the history arrows are locked, and ENHANCE is also unavailable while a generation is running.

#### Prompt history

Every prompt that has been run as a generation, and both the original and the result of every ENHANCE, is remembered, also after you quit the program.  Prompts are kept per preset: the three LTX backends share their presets' prompts, and each Flux preset has its own.  For "Multiple subject reference" the prompt and the five description boxes are kept together as one entry.  A prompt that is already in the list is not added again, and a new prompt is always added at the end of the list, wherever you were in it.

Two arrow buttons to the right of ENHANCE step through the prompts of the current preset: the left arrow goes back to earlier prompts, the right arrow goes forward again.  A greyed out arrow means there is nothing further in that direction.  Stepping replaces the text in the prompt box (also the description boxes of "Multiple subject reference"), and ends any text editing in progress.

The prompt you are working on is not lost while you step through the history: it is kept at the end of the list as a draft, and the right arrow brings you back to it after the newest prompt.  That allows copying text from old prompts (select it in the prompt box and use Ctrl/Cmd-C), then going back to the draft and pasting it (Ctrl/Cmd-V).  The draft is kept when you step with the arrows; once you generate with it, it becomes a normal entry of the list.

### Negative prompt box

This box allows typing a natural language text prompt that will guide your generation by typing what should be *avoided* in the generation; like "busy movement" or "camera movement".

### GENERATE/CANCEL button

This button will start the generation process.  WHen processing it changes into the self-explaining CANCEL button.

### Status messages

Here status messages, like which part of the process is running, or a progress bar that shows the generation progress.

### History list

When a generation is finished, its result will show as an (animated) thumbnail.  All generations of this session will be put in a thumbnail list, which, when longer than four elements, can be scrolled by the "scroll items" boxes.  Elements can be dragged anywhere, or deleted (rightclick -> "Delete").  The rightclick -> "Export" option allows the item, which is, by default, saved in the Generations folder (settable in Preferences, defaults to EWOCvj2/generations in your platform specific Documents folder), to be exported to any location/name from within a filebrowser.   Once exported, the history item will refer to the new exported filepath, so when dragging it somewhere, you will be dragging the new file, not the old one.  All generations will stay in the Generations folder also, even when exported, so get into the habit of cleaning out the Generations folder once in a while, or it might grow big.  

Leftclick a history item to preview it in the preview box.

### Preview box

Shows generated items when clicked in the history list.

### Gate to media bins

On the right side of the screen the "BINS" wormgate is shown that can transport you to the media bins screen. Functionality explained in "Wormgates" on the "Bins room" page.

### Second monitor

With a secondary screen set (see "Set secondary screen"), the gen room can be the room of either screen, chosen with the "PRIMARY ROOM" or "SECONDARY ROOM" menu in the top menu bar.  The fullscreen preview then runs on the screen the gen room is on.  Functionality explained in "Second monitor" on the [Bins room](binsroom.md#second-monitor) page.

### 
