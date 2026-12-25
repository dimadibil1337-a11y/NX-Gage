# Building NX Gage for Horizon

Use the release asset `NX-Gage-0.0.14-source.tar.zst`: this is the prepared source tree matching v0.0.14, not an object cache. The repository also exposes the port sources and original base patches for review.

The release was compiled with devkitA64/libnx + Switch Mesa EGL, SDL2, FFmpeg, libarchive and Switch portlibs. The devkitPro Docker image layer digests used for the build are recorded in `patches/devkitpro-manifest.json`; the EKA2L1 upstream and submodule revisions are recorded beside it. The source archive includes the already-patched Horizon libuv 1.52.1 tree and the original port recipe from TooTallNate/pacman-packages, with its license.

On a Linux host with devkitPro Switch development packages installed:

```sh
tar --zstd -xf NX-Gage-0.0.14-source.tar.zst
cd NX-Gage-source
export DEVKITPRO=/opt/devkitpro
./build-switch.sh
```

The output is `build-switch/src/emu/switch/EKA2L1-NX.nro` (the internal CMake name is preserved). Normal CMake/Ninja clean-build workflow is supplied here; the release itself was compiled incrementally from the identical pinned source tree. Exact clean rebuild in a different environment has not been independently repeated. SDK and portlibs downloads are not bundled. Follow the relevant upstream source/licenses for the toolchain and portlibs; the source archive does include the emulator and the modified libraries corresponding to its port.

No user game files or firmware are required to compile.
