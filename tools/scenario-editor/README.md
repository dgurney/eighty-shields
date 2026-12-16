# Eighty Shields Scenario Editor

From the repository root, run one of these commands with a Civilization III
Complete installation in `game_gog/`. Set `CIV3_DIR` to use a different
installation. The first launch builds the GPUI editor in its own Cargo
workspace.

```sh
./run-editor.sh
./run-editor.sh 'game_gog/Conquests/Conquests/4 Middle Ages.biq'
./run-editor.sh scenarios/Austria.biq
```

This editor works but is still very much a work in progress with rough edges.

## macOS app

Run `tools/bundle-editor-macos.sh` from the repository root to build
`target/scenario-editor/release/Scenario Editor.app`. You can move the app
to Applications and open it from Finder. Keep it private because it contains
a copy of your game files.

The script uses `CIV3_DIR` or `game_gog/`, bundles SDL3 and the
[scenarios](../../scenarios/README.md), and signs the app ad hoc.
Set `CODESIGN_IDENTITY` to sign with a specific identity. To package an
existing build, pass the executable, then optionally the installation
directory and output path.

```sh
tools/bundle-editor-macos.sh target/scenario-editor/release/scenario-editor game_gog 'target/Scenario Editor.app'
```

Use **File → Installed scenarios** to browse the bundled scenarios.
Saving an edited scenario from the app prompts for a copy outside the
bundle so the original and the app signature stay intact. At launch,
`CIV3_DIR` overrides the bundled installation.
