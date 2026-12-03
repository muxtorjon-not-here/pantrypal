# Fried Eggs on Toast — new recipe + AI video prompts

## The recipe (crispy-edged fried eggs on pan-toasted bread)

One pan does everything: toast the buttered bread first, then fry the eggs in hot oil in the same pan.
Hot oil gives the whites crispy brown edges, and spooning oil over the whites cooks the top while the
yolks stay runny.

- 1 serving · 8 minutes · Easy · equipment: stove
- **Ingredients:** egg 2 pcs · bread 2 slices · vegetable oil 2 tbsp · butter 1 tbsp · salt a pinch · black pepper a pinch
- **Optional:** green onion 1 stalk (to garnish)

### Steps (timers in PantryPal format)

| # | Step text | Timer |
|---|-----------|-------|
| 1 | Butter one side of each bread slice and toast them in the pan over medium heat, about 2 minutes per side, until golden. Move the toast to a plate. | 4 |
| 2 | Pour the oil into the same pan, turn the heat to medium-high and wait about 1 minute until it shimmers. Crack in both eggs, low and gently. | 1 |
| 3 | Fry until the edges are brown and crispy and the whites are set, tilting the pan and spooning hot oil over the whites but not the yolks. | 2:30 |
| 4 | Season with salt and pepper, lift the eggs onto the toast, sprinkle with green onion if using, and eat right away. | — |

Ready-to-paste block for `data/recipes.txt` (replaces the old `fried-eggs-toast` block — still 4 steps,
so the RU/UZ translation blocks keep the same step count, only their text changes):

```
[recipe]
id = fried-eggs-toast
name = Fried Eggs on Toast
icon = 🍳
cuisine = International
minutes = 8
servings = 1
difficulty = Easy
equipment = stove
tags = breakfast, quick, eggs
description = Pan-toasted buttery bread topped with two crispy-edged fried eggs and runny yolks.
ingredient = egg | 2 pcs
ingredient = bread | 2 slices
ingredient = vegetable oil | 2 tbsp
ingredient = butter | 1 tbsp
ingredient = salt | a pinch
ingredient = black pepper | a pinch
optional = green onion | 1 stalk
step = Butter one side of each bread slice and toast them in the pan over medium heat, about 2 minutes per side, until golden. Move the toast to a plate. | 4
step = Pour the oil into the same pan, turn the heat to medium-high and wait about 1 minute until it shimmers. Crack in both eggs, low and gently. | 1
step = Fry until the edges are brown and crispy and the whites are set, tilting the pan and spooning hot oil over the whites but not the yolks. | 2:30
step = Season with salt and pepper, lift the eggs onto the toast, sprinkle with green onion if using, and eat right away.
[end]
```

---

## AI video prompts

Paste these into a text-to-video tool (Veo, Sora, Kling, Runway…). To make the clips link up:

1. **Paste the "Shared scene" text at the start of every prompt** so the kitchen, pan, plate and hands stay the same.
2. **Use image-to-video when the tool supports it:** give the *last frame* of the previous clip as the start
   image of the next one. Each prompt says what its clip starts and ends on.
3. 8–10 seconds each, 16:9, no music, no text or captions, no faces (hands only).
4. Save as `web/media/videos/fried-eggs-toast/step-1.mp4` … `step-4.mp4` (or upload in Admin → Recipes & media).

### Shared scene (prefix for every prompt)

> Realistic cooking video, 16:9, steady camera at a 45-degree angle above a home kitchen counter. Warm soft morning
> light from a window on the left. Light grey stone countertop, a black gas stove on the right with one medium
> black non-stick frying pan, a light wooden cutting board on the left. A plain white round plate, a black
> silicone spatula and a metal tablespoon. Only a cook's hands are visible: clean hands, rolled-up dark grey
> sleeves, no rings. Slices of square white sandwich bread, brown-shelled eggs, a small dish of soft butter, a
> clear bottle of sunflower oil. Natural colours, sharp focus, real food, no text, no music.

### Step 1 — butter and toast the bread (timer 4 min)
> [Shared scene] Two slices of white bread on the wooden board. A butter knife spreads a thin layer of soft butter
> over one side of each slice. The hand turns the stove knob and a medium blue flame lights under the pan. Both
> slices go into the pan butter-side down with a soft sizzle and are pressed lightly with the black spatula. The
> spatula flips them to show an even golden, crispy side, then lifts both slices onto the white plate.
> **Ends on:** the plate of two golden toasts beside the stove, the empty pan on the flame.

### Step 2 — heat the oil and add the eggs (timer 1 min)
> [Shared scene] **Starts on:** the empty pan on the flame, the plate of toast beside it. The hand pours about two
> tablespoons of sunflower oil into the pan and turns the flame slightly higher; the hand tilts the pan to spread
> the oil until its surface shimmers, with no smoke. One hand cracks a brown egg on the counter and opens it low
> over the pan so the egg slips in gently, yolk whole, then a second egg beside it. The whites bubble at once.
> **Ends on:** two eggs sizzling in the pan.

### Step 3 — fry and baste (timer 2 min 30 s)
> [Shared scene] **Starts on:** two eggs sizzling in the pan. The edges of the whites turn lacy, brown and crispy.
> One hand tilts the pan so oil pools at the side; the other scoops hot oil with the metal tablespoon and spoons it
> over the whites around the yolks, never onto the yolks. The whites turn fully opaque, the yolks stay glossy and
> runny. **Ends on:** close view of two fried eggs with crispy brown edges and shiny orange yolks.

### Step 4 — season and serve (no timer)
> [Shared scene] **Starts on:** the finished eggs in the pan. Fingers sprinkle a pinch of salt and a twist of black
> pepper over them. The black spatula lifts one egg onto a toast on the white plate, then the second onto the other
> toast. A few slices of green onion are sprinkled on top. A fork cuts into a yolk and it runs over the toast.
> **Ends on:** a slow push-in on the finished plate, steam rising.

---

## Gemini (Veo) prompts — one per step, send each in its own message

Gemini makes one 8-second clip per message. Each prompt below repeats the full scene so it stands on its own.
For better continuity, attach the last frame of the previous clip as an image and add:
"Use this image as the first frame."

### Step 1
```
Create an 8-second realistic cooking video, 16:9, one continuous shot from a fixed camera at a 45-degree angle above a home kitchen counter. Warm soft morning light from a window on the left. Light grey stone countertop, black gas stove with one medium black non-stick frying pan, a plain white round plate beside it. Only a cook's hands are visible: clean hands, rolled-up dark grey sleeves, no rings. No faces, no text, no music; natural kitchen sounds only (gentle butter sizzle).
Action: two slices of square white bread, buttered on one side, are already in the pan over a medium blue flame, butter-side down, sizzling. A black silicone spatula presses them lightly, then flips both slices to show an evenly golden, crispy side. In the last two seconds the spatula lifts both toasts onto the white plate.
Ends on: two golden toasts on the white plate beside the stove, the empty pan still on the flame.
```

### Step 2
```
Create an 8-second realistic cooking video, 16:9, one continuous shot from a fixed camera at a 45-degree angle above a home kitchen counter. Warm soft morning light from a window on the left. Light grey stone countertop, black gas stove with one medium black non-stick frying pan, a white plate with two golden toasts beside it. Only a cook's hands are visible: clean hands, rolled-up dark grey sleeves, no rings. No faces, no text, no music; natural kitchen sounds only.
Action: a hand pours a small amount of sunflower oil from a clear bottle into the empty pan and tilts the pan so the oil spreads and starts to shimmer, no smoke. The hand cracks a brown egg on the counter edge and opens it low over the pan so it slips in gently with the yolk whole, then a second egg beside it. The whites start bubbling and sizzling at once.
Ends on: two raw-looking eggs sizzling side by side in the hot oil.
```

### Step 3
```
Create an 8-second realistic cooking video, 16:9, one continuous shot from a fixed camera at a 45-degree angle, slightly closer on a black non-stick frying pan on a gas stove. Warm soft morning light from the left. Only a cook's hands are visible: clean hands, rolled-up dark grey sleeves, no rings. No faces, no text, no music; natural sizzling sounds only.
Action: two eggs fry in hot sunflower oil; the edges of the whites turn lacy, golden-brown and crispy. One hand tilts the pan so the oil pools at one side; the other hand scoops hot oil with a metal tablespoon and spoons it over the whites around the yolks, never onto the yolks. The whites turn fully white and set while the yolks stay glossy, bright orange and runny.
Ends on: close view of two fried eggs with crispy brown edges and shiny runny yolks.
```

### Step 4
```
Create an 8-second realistic cooking video, 16:9, one continuous shot from a fixed camera at a 45-degree angle above a home kitchen counter. Warm soft morning light from a window on the left. Black gas stove with a black non-stick pan holding two crispy-edged fried eggs; next to it a plain white round plate with two golden toasts. Only a cook's hands are visible: clean hands, rolled-up dark grey sleeves, no rings. No faces, no text, no music; natural kitchen sounds only.
Action: fingers sprinkle a pinch of salt and a twist of black pepper over the eggs. A black silicone spatula lifts one egg onto one toast, then the second egg onto the other toast. A few slices of green onion are sprinkled on top. A fork cuts into one yolk and it runs over the toast.
Ends on: a slow push-in on the finished plate, steam rising.
```
