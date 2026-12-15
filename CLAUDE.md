# Templar: No Misgivings: rules for every session

- **Bump the version with every fix or update.** Each pull request merged to `master` that fixes
  or updates anything adds 1 to the 0.X version shown on the title screen (0.1, 0.2, ... no upper
  limit). After merging `master` into your branch, run
  `python3 scripts/bump_version.py --after origin/master`; CI's `version` job fails a pull request
  that isn't ahead of its base. Details: `docs/RELEASES.md`.
- Never commit game data or anything extracted or derived from it; rebuild assets at runtime
  from the player's own files.
- Never stretch graphics: pixels are always square, widescreen is a wider view of the world.
- Never use the owner's real name in commits, code, docs or PR text: call him "Illuminerdi".
- **Accuracy tracker**: `docs/accuracy-functions.tsv` lists every engine function and whether it
  was checked against the original (`docs/accuracy-tracker.md`). After adding, renaming or removing
  an engine function run `python3 scripts/accuracy_tracker.py update` (CI's `version` job checks it);
  after checking or fixing one, `python3 scripts/accuracy_tracker.py set FUNC STATUS ADDRESS NOTE`.
  For batches: `scripts/accuracy_setup.sh` (prebuilt DOSBox-X, Ghidra project, build), then
  `scripts/accuracy_batch.py prepare N` / `record FILE`.
- `ROADMAP.md` is the plan: add a row to its Done table when an item lands.
