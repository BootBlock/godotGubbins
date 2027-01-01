---
name: redline
description: Find and fix performance problems in a Godot game with the godotGubbins addon (Redline, Diagnose, Capture, Benchmark). Use it when a game is slow, stutters or uses too much memory, to learn what limits the frame rate, to time a block of code or a GPU pass, to prove that a change made the game faster, to act on a finding such as CPU-NODES-001, or to show performance figures over a game. Not for errors, crashes or wrong behaviour.
---

# Redline: find and fix performance problems

godotGubbins measures a Godot game from inside. Measure first, change one thing, then measure again in the same way.

Is there a folder `addons/gubbins` in the project? If not, the addon is not installed. Show the user
[how to install it](https://github.com/BootBlock/godotGubbins#quick-start). The project must have been opened in the editor once.

## Start here

1. Find what is wrong. A low frame rate all the time: [findings](guides/findings.md) prints each problem, its cost, and what to
   check first. A stutter now and then: [record](guides/record.md) names the longest frames.
2. If nothing names the code, put cost scopes around the suspects and record the scene again.
3. Save a baseline before you change anything: [prove](guides/prove.md).
4. Make one change. Start with less work, then a better script, and only then C++, threads or a shader.
5. Compare with the baseline. Report the numbers before and after, also when nothing changed.

## Which guide?

| Question | Guide |
|---|---|
| What limits the frame rate? Which problems does this scene have? What do I do about a finding? | [findings](guides/findings.md) |
| How long does my code take? Why does it stutter now and then? | [record](guides/record.md) |
| Which frames are long while somebody plays? | [hitch](guides/hitch.md) |
| Does the memory grow, and what holds it? | [memory](guides/memory.md) |
| Is it faster now? Does it stay under a limit in CI? | [prove](guides/prove.md) |
| Which pass is slow on the GPU? | [gpu](guides/gpu.md) |
| How does the user see the figures in the game? | [show](guides/show.md) |
| How does the running game warn me when my code takes too long? How do I change a limit, or switch a rule off? | [rules](guides/rules.md) |

A question that no guide answers: the [list of pages](https://github.com/BootBlock/godotGubbins/blob/main/README.md#what-it-does) has one
for each task. A long page begins with a list of its sections. Read that one section.

To read a figure, wait for an event, try another value and measure its cost, press keys, read errors or look at nodes while the game runs, use the skill `pitwall`.

## Rules

- **`--headless` has no GPU.** It measures scripts, nodes, physics and memory, but no video memory. For drawing, run with a window that
  draws. A script that waits for `RenderingServer.frame_pre_draw` waits for ever there. Ask the user before one opens on their screen, or use a hidden desktop: see [gpu](guides/gpu.md).
- **A figure that is not known is not 0.** The addon says "not measured" or gives the reason. Say the same in your report.
- **Do not claim a gain that you did not measure.** One run proves nothing: a benchmark does several and gives an interval.
- **Remove what you added for the measurement,** such as a benchmark or a script of yours. Cost scopes may stay: while nothing records,
  each costs one branch and the engine's call. While something records, each costs about 0.15 µs on a desktop computer.

## Tell us

A guide that is wrong or hard to follow, an answer that misled you, a missing feature, or a step that could be easier: file it as an
[issue](https://github.com/BootBlock/godotGubbins/issues). Search first. Issues are public, so ask the user before you file one,
and name no private project, path or person.
