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