# AI that designs sounds, arrangements and songs: next steps

Advice written 2026-11-09, for the plan to use AI prompting to design instruments, band
arrangements, backing tracks and multi-layer songs from the engine's own sounds, with the
sequencing and timeline also written by the AI.

**Decided 2026-11-09:** a chat built into the app (not an MCP server driven by an outside agent),
talking to models through **OpenRouter** with the player's own OpenRouter key. The technical plan
is in "The chat agent" at the end; sections 1 to 7 are the advice that led to it.

## 1. This changes the Direction, so decide it on purpose

`docs/ROADMAP.md` says the app is "not a DAW" and that tracks, piano rolls and timelines "stay out
until the user asks." Asking now is allowed, but it is the biggest change to what the app is since
2026-11-06. Keep the spirit of the current rules:

**The AI writes data, and the engine plays it.** The AI never runs on the audio thread and never
produces sound. It produces things the engine already understands: patches, band charts and
styles, dream settings, note clips. Then:

- the real-time rules hold unchanged;
- anything the AI makes can be saved, undone, edited by hand and replayed exactly;
- a bad AI answer produces a bad file, never a click on stage.

## 2. Most of what it needs already exists

| What the AI makes | What it maps to in the engine |
|---|---|
| A sound ("a dark felt piano with tape wobble") | A **patch**: a base preset plus parameter overrides. That is exactly how `Presets.cpp` already stores sounds. |
| A backing band | **Band**: a style, a chart, tempo and key on the four band parts. |
| Background or ambient music | **Dream**: a mood, key, density and seed. |
| Melodies, hooks, parts of their own | **Note clips**, played by the existing MIDI sequence player (the take player). |
| A whole song | A new **Song document**: sections (intro, verse, chorus…), each saying which layers play and with what. |

The only big new piece is the **Song document** plus a **player that steps through sections**,
and later a **timeline view** to see and edit it.

## 3. Let the AI decide structure, not every note

LLMs are good at form, harmony, style choice, orchestration and short motifs. They get unreliable
when writing thousands of timed notes for a long piece. So split the work:

- **The AI chooses:** sections, chords, band style per section, which parts play, density,
  dynamics, and short motifs in a compact text notation. The band patterns already work this
  way, as one character per step.
- **The engine's generators expand that:** the band and Dream already turn charts and moods into
  notes. A motif can be repeated, transposed and varied by code.

The result is smaller outputs, lower cost, fewer timing mistakes, and songs a player can still
tweak by hand.

## 4. Build it in phases

1. **Prototype outside the app first (days).** Define the Song document as a JSON file and teach
   `hk_render` to play it. Then use Claude Code itself to write song files from prompts and listen
   to the renders. This tests the format, which is the hard part, before any chat UI is built.
   Changing a file format is cheap now and expensive later.
2. **Sound designer in the app.** A chat panel turns a prompt into a patch. It fits the current
   Direction ("works from a patch"), and it exercises the whole tool loop on the smallest problem.
3. **Producer.** A prompt becomes band style, chart and sections for practice or backing tracks.
4. **Composer and timeline.** Multi-layer songs with clips, a timeline view, and export to audio.
   Recording to `.m4a` already exists.

## 5. The AI's tools (Claude API tool use)

- **Reading:** list presets and categories; the parameter table with each parameter's range, unit
  and meaning (generate it from `Parameters`, not by hand); styles and moods.
- **Writing:** create a patch, set the band, write a clip, set sections.
- **Checking:** render the result offline and report numbers: loudness against the library,
  clipping, silence, stuck tails. This is what `preset_levels.py` and `library_check.py` already
  measure. The AI can't hear, but it can read those numbers and fix a patch that is 9 dB too quiet.
- **Applying:** everything goes through `setValue` and `EditHistory`, so one AI change is one undo
  step and the player can always step back.

## 6. Technical choices

- **Model:** Claude Opus 5.5 (`claude-opus-5-5`), with adaptive thinking.
  - Its default effort is `medium`; set it explicitly. `medium` will likely do for patch edits,
    `high` for composing whole songs.
  - Turn on the server-side refusal fallback (`fallbacks: "default"`).
  - Costs $4 per million input tokens and $20 per million output; cached input costs $0.20 per
    million.
- **Swift:** there is no official Anthropic Swift SDK. Call the Messages API directly with
  `URLSession` and stream the replies (server-sent events).
- **Tool settings:** use `strict: true` on the tools so arguments always match their schema.
  Forcing a particular tool call (`tool_choice` "any"/"tool") is rejected on this model, so let the
  model choose and say in the prompt which tool to use.
- **Caching:** put the parameter table, preset list and style list at the front of the request
  (tools, then system prompt) and mark that prefix for caching. It is large and rarely changes, so
  every turn after the first reads it at the cached price.
- **Rough cost** (an estimate, not measured):
  - A patch tweak: about $0.02–0.10 per turn once the table is cached.
  - Arranging a whole song: about $0.20–0.60.
  - Composing a whole song is cheap if the AI writes structure, and costly if it writes every note.
- **The API key:** never ship one inside the app, because anyone can pull it out of an itch.io
  download. Two options:
  - **Bring your own key:** each player pastes their key, stored in the macOS Keychain. Simplest,
    with no server, but only technical users will manage it.
  - **Your own server in between:** it holds the key, with accounts, limits and billing. That is
    needed for non-technical users, but it means running a service and paying for players' usage.

## 7. Limits to plan for

- **Number of layers:** 4 keyboard parts plus 4 band parts, and four parts playing already use
  about 45 % of the CPU budget.
  - Rendering extra layers offline to audio and mixing them would bring back sample playback,
    which was ruled out, and starts to make this a DAW.
  - Keep songs within the eight live parts, at least at first.
- **Legal:** the AI must not write songs that copy existing ones, or name tunes still in
  copyright. The rules already in `CLAUDE.md` go into the AI's system prompt too.
- **Live use:** the AI belongs in preparation, before you play. Mid-song, the stage rules still
  apply: no typing, no waiting.

## The chat agent (decided 2026-11-09)

A chat panel inside the app, its agent loop written in Swift, models reached through OpenRouter.
The Direction counts it as an exception, like the macros and Dream: it prepares sounds and music,
and stays out of performing.

```
Chat panel (SwiftUI)  ── your message, Stop, Undo this turn
   ▼
AssistantSession (main actor: the conversation and the loop)
   ├──► OpenRouterClient ── HTTPS ──► openrouter.ai/api/v1/chat/completions (streamed)
   ▼
AssistantTools (tool definitions + executor) → EngineController → EditHistory → C API
```

**OpenRouterClient** (`app/Sources/AssistantKit`, Foundation only, tested without a network):
- The OpenAI-style Chat Completions endpoint, because it works with every model OpenRouter offers.
  OpenRouter also has an Anthropic-style endpoint, but its status is not documented.
- Streamed replies (server-sent events): `data:` lines, `: OPENROUTER PROCESSING` keep-alive
  comments, `data: [DONE]` at the end. An error after the stream started arrives as a chunk with an
  `error` object and `finish_reason: "error"`. Usage and cost arrive in the last chunk.
- Tool calls stream in fragments and are put together by index. Tool results go back as `tool`
  messages with the `tool_call_id`. The tools are sent on every request.
- Reasoning: `reasoning: {effort}`. A reply's `reasoning_details` are kept exactly as received and
  sent back unchanged, in order, on that assistant message, so a model keeps its thinking across
  tool calls.
- Caching: a `cache_control` breakpoint at the end of the system prompt, which holds the knob
  catalogue; tools and system come first and are encoded with sorted keys, so the prefix is the
  same bytes every time. `session_id` keeps a conversation on one provider so the cache is found.
  `prompt_tokens_details.cached_tokens` shows whether it works.
- Fallbacks: `models: [primary, fallback]`. The reply's `model` says which one answered.
- Errors: 401 bad key, 402 out of credits (no retry), 429 and 503 retried after `Retry-After`,
  502 model down (the fallback takes over), 400 and 403 shown with their message.
- No `strict` on Chat Completions tools: every tool call is checked against its schema in the app.
- The model is a setting: the list comes from `GET /api/v1/models?supported_parameters=tools`,
  with the newest Claude Opus as the default. Tool use quality differs between models, so the
  standard requests below are tried on any model before it is recommended.
- The key: pasted once, tested, kept in the Keychain, never logged. OpenRouter advises a credit
  limit on every key; Settings says so. A switch asks providers not to keep data
  (`provider.data_collection: "deny"`).

**AssistantTools:** `get_state`, `set_parameters` (by name, checked against ranges),
`search_presets`, `load_preset`, `save_patch` (only after a yes on screen), `set_part`, `band_*`,
`dream_*`, `audition` (an offline render reporting loudness, peak, brightness and decay), later
`song_*`. The knob catalogue is generated from `hk_param_get_info`, so new knobs reach the agent
without code changes.

**AssistantSession:** a loop written by hand: stream the reply, run the tools it asks for, send all
results back, repeat (at most about 15 rounds a message). The history is only ever appended to;
changes you make between messages go in as a short system note. Everything one reply changes is one
undo step ("Undo AI: …"). Conversations are saved as JSON in the support folder.

**Chat panel:** a drawer over the right of the window (⌘K), text streamed in, each tool call shown
as a line of what changed, Stop, Undo this turn, New chat, the cost so far. Off while recording and
in Stage View.

**Order of work:** (1) OpenRouterClient and its tests; (2) knob tools, `get_state`, the loop and
a plain panel; (3) presets, parts, band and Dream tools; (4) `audition`; (5) key settings, saved
conversations, cost, polish; (6) later the Song document and the timeline.

**Status 2026-11-09:** steps 1 to 5 are built (`app/Sources/AssistantKit`,
`app/Sources/Hammerklavier/Assistant`, `Views/Assistant`), with tests that need no network. Checked
against the live API without a key: the model list (the newest Claude Opus is picked by default,
`:batch` and other variants left out), and that a bad key is refused. Still to try with a key: a
whole conversation, and how OpenRouter streams tool calls and reasoning
(`OPENROUTER_LIVE=1 … swift test --filter LiveOpenRouterTests`). The system prompt is about 15 000
tokens (`HK_ASSISTANT_PROMPT=path` writes it out), cached after the first message.

**Standard requests** for trying a model or a prompt change (each run costs money, so only on
request): "warmer Rhodes", "jazz trio in F at 120", "rain-like Dream for sleep", "split: bass on the
left, strings on the right", "make this patch quieter without losing the attack".

## Arranged takes (built 2026-11-10)

The first part of phase 4, by the route of section 3: the model decides, code writes the notes.
A take (`Arranger.Arrangement`) is tracks of notes in beats, each with a part and a sound. The
model writes notes in a compact note text only to transcribe (pictures, PDFs) or compose; every
change that a rule can make is an `edit_take` operation. Files the player attaches are theirs:
MusicXML and MIDI are read exactly, pictures and PDF pages go to the model as images. A take plays
through the take player, so the score, speed, loop and fretboard work on it, and saves as `.mid`
(any program), `.hkpatch` and `.hktake`. Still to come: the Song document's sections and the
timeline.
