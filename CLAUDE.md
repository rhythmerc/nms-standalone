# nms-standalone: notes for Claude

- **What this is**: a runtime, renderer and tools that run the player's own installed copy of No Man's Sky on a Meta Quest 3.
  Read `docs/PLAN.md` first. The approach is open-isolation's. Its lifter and pcrecomp's were copied here (`tools/recomp/lifter`, headers in
  `tools/recomp/runtime`, `THIRD-PARTY-NOTICES.md`): nothing is used from another project's folder, and fixes there do not arrive by themselves.
- **Never commit** the game's files, anything extracted from them, or generated code (lifter output, disassembly, decompiler
  output). It goes to `out/`, which is ignored.
- **Copy protection**: Steam's wrapper (`.bind`) is never read, unpacked or changed, and the player's files are never patched. Our runtime starts at the
  game's own start and so does not run it (the user's decision, 2026-12-29, for running on other systems).
  **Ownership** is checked in its place: `tools/setup/owned.py` compares the whole copy with Steam's version by hash, asks the player's Steam whether it is the full game or the trial (`steam_says.py`), and only then writes the record without which the
  runtime does not start the game. Never ship a record, or write one without that check. The install is read only.
- **Target binary**: Steam's Windows `NMS.exe`, build 27085133. `image.py` refuses others: addresses belong to one build.
- **Python**: `.venv/bin/python` (`python3 -m venv .venv`, then `.venv/bin/pip install -r requirements.txt`). At most two lift tests at once: this PC has 16 GB.
