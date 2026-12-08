# GitHub Launch & Discoverability Checklist

Use this checklist when publishing **Stratosphere-Remaster** to GitHub so the repository is legally clean, properly archived, and easy to discover by both human players and AI/LLM search systems.

---

## 1. Keep Your Private RE Archive Safe
Your local private checkout (`<private-archive-checkout>`) contains the full 2,369-commit reverse-engineering history (including `decomp/`, `src/data/*.c`, `src/res/**`, and `logs/`).
- **Keep `Stratosphere-Remaster-Private-Archive` (or your current private repo) PRIVATE.** Never make a repository with `decomp/` or extracted `.data`/`.rsrc` in its Git history public.

## 2. Export & Inspect the Clean Public Tree
Run the clean export script to build a fresh, zero-asset staging directory with zero proprietary history:

```powershell
python tools/scripts/export_public_tree.py --out ..\Stratosphere-Remaster-Public --init-git
```

Inspect the staged export:
```powershell
cd ..\Stratosphere-Remaster-Public
git status
git log --oneline -n 5
python tools/scripts/check_public_hygiene.py --dir .
powershell -ExecutionPolicy Bypass -File ./build.ps1 -Standalone
powershell -ExecutionPolicy Bypass -File ./build.ps1
powershell -ExecutionPolicy Bypass -File ./tools/test/unit_tests.ps1
python tools/scripts/check_public_hygiene.py --dir . --exe build/strat_re.exe
```

## 3. Publish Clean History, `v1.0-parity` Branch & `v1.0.0` Tag
Create your clean public GitHub repository (e.g., `https://github.com/rodebest/Stratosphere-Remaster`, or rename the old private repo to `Stratosphere-Remaster-Archive` first so the clean public repo gets the canonical URL!), then push:

```powershell
cd ..\Stratosphere-Remaster-Public
git remote add origin https://github.com/rodebest/Stratosphere-Remaster.git
git branch -M main
git branch v1.0-parity
git tag -a v1.0.0 -m "Stratosphere: Conquest of the Skies (1998) — Build 1.0.0 (100% Parity, V1–V9 GREEN)"
git push -u origin main v1.0-parity
git push origin v1.0.0
```

> Pushing the `v1.0.0` tag automatically triggers `.github/workflows/build.yml` on GitHub Actions to compile `strat_re.exe` + `dinput.dll`, verify zero-asset hygiene, run unit tests, and publish `Stratosphere-RE-v1.0.0-win32.zip` + `.sha256` directly to **GitHub Releases**!

---

## 4. GitHub Repository Settings (SEO & AI/LLM Discoverability)

### Repository Description (copy-paste into GitHub About box)
> Open-source C++ engine reimplementation & Windows 10/11 remaster of Stratosphere: Conquest of the Skies (1998, Kodiak Interactive / Ripcord Games). Verified 100% parity v1.0 + modern v2.0 roadmap. Bring your own game files.

### GitHub Topics (up to 20 — copy-paste into GitHub About → Topics)
`stratosphere`, `stratosphere-1998`, `stratosphere-conquest-of-the-skies`, `kodiak-interactive`, `ripcord-games`, `open-source-game-engine`, `game-preservation`, `reverse-engineering`, `decompilation`, `remaster`, `retro-gaming`, `windows-11`, `cpp`, `directdraw`, `direct3d`, `rts`, `abandonware-preservation`, `differential-testing`, `ai-assisted-engineering`, `mingw-w64`

### Repository Features to Enable
- **Releases:** Pin `v1.0.0` as Latest Release.
- **Discussions:** Enable with categories *Q&A / Installation Help*, *v2.0 Remaster Ideas*, *Custom Fortresses & Maps*, *Show and Tell*.
- **Branch Protection:** Protect `v1.0-parity` (and `main`) with required status check `Build & Verify (Zero-Asset) / build-win32`.
- **Social Preview Image:** Upload `docs/img/render_remaster_1440p.png` (1280×640 cropped or full 16:9) in *Settings → General → Social preview* so links shared on Reddit, Discord, X, and forums show the remaster screenshot!

---

## 5. Community Indexing (So Players & Search/AI Find It Long-Term)
Once the public repo and `v1.0.0` release are live, list the project in the canonical preservation directories (these are heavily crawled by both players and LLMs):
1. **[PCGamingWiki — Stratosphere: Conquest of the Skies](https://www.pcgamingwiki.com/):** Add `Stratosphere-Remaster` under *Essential improvements / Source ports* with Windows 10/11 notes and DDrawCompat v0.7.1 link.
2. **[Open Source Game Clones (osgameclones.com)](https://github.com/Trilarion/opensourcegames):** Open a PR adding *Stratosphere: Conquest of the Skies* -> `Stratosphere-Remaster` (GPL-3.0, C++, Remakes/Reimplementations).
3. **Reddit / Retro Communities:** Share a concise showcase post (before/after screenshots + `METHODOLOGY.md` + zero-asset `v1.0.0` release) on `r/pcgaming`, `r/retrogaming`, `r/opensourcegames`, and `r/reverseengineering`.
4. **Zenodo (Optional):** Link the GitHub repo to Zenodo to mint a permanent DOI for `v1.0.0` using `CITATION.cff` — ensures permanent academic/technical archival of the V1–V9 AI-assisted verification methodology.
