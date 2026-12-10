#!/usr/bin/env bash
set -euo pipefail

repo_dir="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)"
game_dir="$repo_dir/game_gog"
install_path="$(winepath -w "$game_dir")\\"

# The GOG files do not create the 32-bit install entries the editor requires.
wine reg add 'HKLM\SOFTWARE\Infogrames Interactive\Civilization III' \
    /v Install_Path /t REG_SZ /d "$install_path" /f /reg:32 >/dev/null
wine reg add 'HKLM\SOFTWARE\Infogrames\Civ3PTW' \
    /v Install_Path /t REG_SZ /d "${install_path}civ3PTW\\" /f /reg:32 >/dev/null
wine reg add 'HKLM\SOFTWARE\Infogrames\Conquests' \
    /v Install_Path /t REG_SZ /d "${install_path}Conquests\\" /f /reg:32 >/dev/null

cd "$game_dir/Conquests"
exec wine ./Civ3ConquestsEdit.exe "$@"
