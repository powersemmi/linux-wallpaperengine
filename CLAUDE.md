# linux-wallpaperengine (moloko fork): rules for agents

This is a fork of Almamu/linux-wallpaperengine, packaged for one machine (Ryzen 9 7900X, niri on
Wayland). The user-facing description is `pkg/README.md` (Russian). Progress, decisions and known
limitations live in `pkg/STATUS.md`; update it whenever the package changes state.

## Branches

- `main` mirrors `upstream/main` (https://github.com/Almamu/linux-wallpaperengine) and never gets
  commits of its own.
- `moloko` is the default branch on GitHub. It is `upstream/main` plus a short series of real
  commits: the background-layer default, two `CMakeLists.txt` fixes (CEF flags, bundled
  libraries out of the install), a `[[maybe_unused]]` on `ScriptEngine::m_mediaSource` that
  clang needs under CEF's `-Werror`, workspace parallax (`src/WallpaperEngine/Input/WorkspaceParallax.*`
  with hooks in `CWallpaper`, `CScene`, `RenderContext` and `ApplicationContext`), the web wallpaper
fixes (libcef kept in NEEDED, stale-size CEF paints dropped, browsers closed before CefShutdown,
CEF profiles under `$XDG_RUNTIME_DIR/linux-wallpaperengine` with flock liveness), the media source
fixes (bus opened on the first update so CEF subprocesses hold no connection, Position polled per
interval, bus read while paused, MPRIS-only match rule), the web event bridge
(`wallpaperRegisterAudioListener` and `lweRegisterIdleListener`: `CEF/RenderProcessHandler.*` in the
render process, `WebBrowser/Bridge/*` and `CWeb` in the main process, `OnDemandPlaybackRecorder`), the shader
include fix (includes moved before `main` keep the `#if` context of their line, `ShaderUnit`), particles
drawn with `SOFTBLENDING` off (`CParticle`: scenes have no depth buffer), the package in
  `pkg/`, and these notes. Keep the series short and rebase-friendly; code changes go in their own
  commits, separate from packaging.

## Syncing with upstream

```sh
git fetch upstream
git switch main && git merge --ff-only upstream/main && git push origin main
git switch moloko && git rebase upstream/main
# build and smoke-test (below), then:
git push --force-with-lease origin moloko
```

If upstream changes the mouse parallax in `CScene`, `CImage` or `CParticle`, or the final blit in
`CWallpaper::render`, re-check the workspace parallax commit against it.
If upstream changes the `--layer` option, the CEF flag handling or the `add_subdirectory` calls of
`src/External`, re-check the code commits against it; drop a commit that upstream made redundant.

## The package

- `pkg/PKGBUILD` builds `linux-wallpaperengine-moloko` from the fork's `moloko` branch over
  git+https: a local build tests what is pushed, not the working tree.
- paru decides on an update by the `pkgver` in `pkg/.SRCINFO`, not by the branch: the package is not
  `-git`. To publish a code change, set `pkgver` in `pkg/PKGBUILD` to `r<rev-list --count>.<short
  sha>` of the code commit, regenerate `.SRCINFO` and push both; the user then runs
  `paru -Sy --pkgbuilds && paru -S linux-wallpaperengine-moloko`.
- After any PKGBUILD change regenerate `pkg/.SRCINFO` with `makepkg --printsrcinfo > .SRCINFO`
  (inside `pkg/`) and commit both.
- Build flags follow the linux-moloko kernel package: `_name=value` from the environment, checked in
  `_check_flags` at the start of `prepare()`. A new flag is a default line at the top, a `_flag`
  call, its use in `build()`, and a row in the README table.
- Compiler: `_cc=clang` (default) or `_cc=gcc`, always by path (`/usr/bin/clang`,
  `/usr/bin/clang++`, `/usr/bin/gcc`, `/usr/bin/g++`): `clang` in the user's `PATH` is a
  compiler-cache shim. Clang links with lld and archives with `llvm-ar`/`llvm-ranlib`. GCC uses
  `gcc-ar`/`gcc-ranlib` and ld.bfd, because lld cannot link GCC LTO objects; the PKGBUILD drops the
  `-fuse-ld=lld` of the user's makepkg.conf in that case.
- LTO: `_lto=full|thin|no`, default `full`. The PKGBUILD puts `-flto=<mode>` (GCC: `-flto=auto`)
  into CFLAGS, CXXFLAGS and LDFLAGS itself instead of using CMake's IPO switch, which would pick
  ThinLTO for clang. CEF's macros test each warning option with `check_cxx_compiler_flag`, so the
  GCC-only `-Wno-*` options drop out under clang and `-Werror` stays on.
- `-march` and `-O` come from `CMAKE_<LANG>_FLAGS(_RELEASE)`. CEF's macros append their own
  `-march=x86-64` and `-O2` after them; `CMakeLists.txt` removes those two items. Check the
  effective flags in `build/compile_commands.json` after a rebase: every target must show the
  chosen compiler, `-march=native`, `-O3` and `-flto=full`.
- The bundled libraries in `src/External` are added with `EXCLUDE_FROM_ALL` and kissfft is static:
  `/opt/linux-wallpaperengine` holds only the program and CEF. After a rebase, list the package
  contents (`tar -tf *.pkg.tar.zst`) and check that no `include/`, `bin/` or tool binaries crept in.
- The runtime `depends` were taken from the `NEEDED` entries of the program, its library and the
  CEF libraries; recheck them when upstream adds a dependency.
- paru discovers the package through `Path = pkg` in the user's `/etc/paru.conf`.

## Building and verifying

- `cd pkg && makepkg -Cf` (no `-s`/`-i`: they need sudo). The user's makepkg.conf puts the build
  in `/tmp/makepkg/linux-wallpaperengine-moloko`. A full build takes minutes and downloads CEF
  (~350 MB): run it in the background and do not poll it.
- Smoke test without installing, in the user's niri session:
  run `/tmp/makepkg/linux-wallpaperengine-moloko/pkg/linux-wallpaperengine-moloko/opt/linux-wallpaperengine/linux-wallpaperengine --silent --screen-root DP-3 2305352822`
  under `timeout -s INT 12`. While it runs, `niri msg layers` must list the
  `linux-wallpaperengine` surface under the Background layer of DP-3, and `grim -o DP-3` shows
  the frame. The log must end with `Stopping`, without a crash.
- Iterate on code with a dev build of the working tree in `cmake-build-dev/` (ignored by git):
  the same cmake call as the PKGBUILD's `build()` with clang and `-O3`, LTO left out for speed.
  The binary is `cmake-build-dev/output/linux-wallpaperengine`. Run it with
  `LD_LIBRARY_PATH=cmake-build-dev/output` (absolute path): its RUNPATH points at the downloaded CEF
  `Release/` directory, which has no `icudtl.dat`, and web wallpapers abort in CefInitialize there.
- Web wallpaper check: the dev binary with `--assets-dir
  ~/.local/share/Steam/steamapps/common/wallpaper_engine/assets
  ~/.local/share/w-engine/wallpapers/demons-shot` under `timeout -s INT 12`. While it runs, its
  profile is in `$XDG_RUNTIME_DIR/linux-wallpaperengine/`; after exit only `.lock` stays there, and
  the log ends with `Shutting down CEF` without a crash.
- Web event bridge check: a scratch web project whose page registers both listeners and posts what
  it gets to a local HTTP logger (`fetch` to 127.0.0.1 works: CEF runs with web security off). Run
  the dev binary with `--window 0x0x640x360 --no-fullscreen-pause` (without the flag a fullscreen
  window pauses the engine and the CEF message loop with it, and nothing arrives); play a tone with
  `pw-play`. The audio listener must get about 30 calls a second that react to the tone, and
  `lweRegisterIdleListener(3000, ...)` must report `true` after 3 s without input. The log shows
  `Starting audio capture for web listeners` and `Idle listeners use ext-idle-notify-v1 version 2`.
- Workspace parallax check: run the dev binary on DP-3 with `--workspace-parallax stdin
  --workspace-parallax-log`, feed `DP-3 0.5 0` then `DP-3 0.5 1`, and grab `grim -o DP-3` at each;
  the image must move up by strength × 1440 px. With `--workspace-parallax niri` the log shows the
  spring after `niri msg action focus-workspace-down`. Screenshots catch the user's windows: delete
  them after use.
- Never touch `/etc/paru.conf`, the niri config or the Noctalia config: they belong to the user.
