# Local replay restart on macOS

The graphical macOS build automatically caches Lua bytecode and static
assets when a demo is hosted with `--only-local` and `LoadingMT = 0`.
These caches live in one process. Exiting and relaunching the engine
starts with empty RAM caches.

- The Lua cache stores compiled chunks keyed by name and source. The
  combined key and bytecode budget is 64 MiB. Lua states are recreated.
  Set `BAR_LUA_CACHE=off` to bypass it, or `BAR_LUA_CACHE=ram` to explicitly
  enable it for local loads.
- `BAR_RELOAD_REUSE=off` disables the restart handoff and its automatic
  Lua cache opt-in. The next graphical load must match the demo, game,
  map, archive checksums and texture settings to reuse assets.
- Terrain restoration also compares the original heights. QTPFS checks
  its complete input key on every load. `QTPFSCache=0` disables both its
  disk and RAM snapshots. See [disk usage](../qtpfs_cache/README.md#disk-usage).
  The old private `BAR_QTPFS_CACHE_DIR` files are left untouched.

## Regression check

Only add `restart.lua` as `luaui/widgets/gui_check_replay_restart.lua` to
a disposable copy of the game. Run a matching replay of All That Glitters
v2.2.3 in a separate write directory with `--only-local` and the default
settings above. The widget skips the lobby, calls `Spring.Reload` twice
and quits after the third load.

Check for three identical `pfs-checksum` values and passes 0, 1 and 2.
Both reloads should log `[RestartAssets] match=1`, terrain, icon atlas,
map textures and path hits, and nonzero `[LocalLua]` hits. Repeat with
`BAR_LUA_CACHE=off BAR_RELOAD_REUSE=off`. The checksums should agree and
only the disk cache should restore QTPFS. Use a fresh process per run.
