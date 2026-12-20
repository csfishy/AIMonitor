# AI Monitor Creator Kit v1

Create a companion for Windows x64 from a description or a reference image. **Starter** contains a single idle pose. **Luma** demonstrates animation frames, sounds, particles and fallback poses.

## Make your first companion

1. Open **Settings → Create & share** or run `AIMonitor-win-x64.exe --creator`. Select the light bulb for a walkthrough. Use the arrow keys to navigate and Esc to restore your draft.
2. Describe the character, choose a plan and select the prompt language. For **Reference image**, open or paste an image and choose how closely the agent should follow it.
3. Use **Draft in Codex** or **Draft in Claude** in a local Code workspace. Review the path and permissions, then send the draft yourself. Avoid clicking or typing during handoff. Check for a partial draft before retrying.
4. Alternatively, **Copy prompt** includes the schema, actions and examples. Attach the original image or use **Copy image** in the same message. The text alone contains no image or audio files.
5. Ask the agent for `output/companion.aimon-pet`, a contact sheet and a fallback report. A PNG alone is only the artwork. Import the archive without extracting it, review the preview and apply it to Codex or Claude. Dismiss any existing companion and start a new task to see the change.

Use the advanced export option for an offline copy of the kit. For examples, see [prompt templates](PROMPTS.md) and [Luma's manifest](Luma/manifest.json).

## Build from one transparent PNG

Extract the kit into a `creator-kit` folder next to the executable. Open PowerShell in that directory's parent. Keep outputs outside the character source folder and choose unused paths for initialization and packaging.

~~~powershell
$ai = '.\AIMonitor-win-x64.exe'
& $ai --list-actions | Out-Null
& $ai --init-pack .\creator-kit\Starter\sprites\idle.png --output .\MyPet | Out-Null
& $ai --validate-pack .\MyPet | Out-Null
& $ai --missing-actions .\MyPet | Out-Null
& $ai --contact-sheet .\MyPet | Out-Null
& $ai --pack .\MyPet --output .\MyPet.aimon-pet | Out-Null
& $ai --validate-pack .\MyPet.aimon-pet | Out-Null
& $ai --preview-pack .\MyPet.aimon-pet
& $ai --demo --pack .\MyPet.aimon-pet
~~~

Check `$LASTEXITCODE` after each command. Zero means success, 1 means a validation or output failure, and 2 indicates a command or report error. Close the demo from its tray menu.

- Inspect `pack-report.json` before running the next command, which can overwrite it. Resolve errors before packaging.
- Validation writes `pack-preview.png`. In `contact-sheet.png`, green counts show dedicated frames and orange arrows indicate fallbacks. Check timing and sound in the live preview.
- Read `actions.json` and `manifest-v1.schema.json` before editing. Only idle is required. Assign your own unique ID, name, author and license before publishing. Preserve the ID and increment the version on updates.
- Use transparent PNGs up to 4,096 pixels per side and 25,165,824 pixels combined, including references. Use 24 kHz mono 16-bit PCM WAV clips up to five seconds. Limits are 128 actions, 1,024 frames and 32 MiB per ZIP.
- Exclude scripts, external paths and SVG guides. The character folder may contain private reference material. Check its contents and distribution rights before sharing. Validate the final archive.

## Token estimates and tracking

Full reference-image mode uses one reported run per model on the same image.

| Model | Total tokens | Output tokens |
| --- | ---: | ---: |
| GPT-6.3 Astra medium | 873,528 | 9,530 |
| Opus 5.5 medium | 2,117,665 | 54,626 |

Other plans estimate 25% fixed work plus 75% scaled by the number of poses divided by 37. Totals round to thousands. Output follows each sample's output share rounded to hundreds. The remainder is input including cache. Prompt length is estimated separately. Image complexity and retries can change actual usage. Handoff leaves model settings unchanged.

Keep the leading tracking ID. Normal mode matches local tasks and counts subsequent turns in the same conversation until another creation, verified output or manual settlement. Settle before switching topics. Canceling tracking leaves files and agent processes intact. Demo mode skips task logs.

**Creations** includes known failed and stopped costs in totals. Only verified, complete, successful records contribute to local estimates. One match shows its actual usage. Multiple matches show a range that can include different models. Review the output and confirm import yourself.
