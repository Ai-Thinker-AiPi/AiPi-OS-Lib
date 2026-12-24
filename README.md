<p align="left">
  <a href="README.zh.md"><img src="https://img.shields.io/badge/lang-%E4%B8%AD%E6%96%87-d73a4a?style=flat-square" alt="中文"></a>
</p>

<p align="center">
  <img src="https://github.com/Ai-Thinker-AiPi/.github/raw/main/profile/assets/logo-aipi-dark.png" alt="Ai-Thinker AiPi" width="420">
</p>

<h1 align="center">AiPi-OS-Lib</h1>

<p align="center"><em>Public artefact distribution for AiPi-OS</em></p>

---

**Prebuilt artefacts only; no kernel source.** This repository is populated from the private kernel repository [`AiPi-OS`](https://github.com/Ai-Thinker-AiPi/AiPi-OS). Each tagged release is copied from its release package, byte for byte, so consumers and external CI can pull the delivered library, headers, frozen config and contracts through a git submodule.

> **Public does not mean open source.** The artefacts are proprietary software; see [LICENSE](LICENSE). They may be linked into product firmware and shipped with products — including volume production and commercial sales — free of charge. Not permitted: reverse engineering the binary, redistributing the artefacts as a standalone SDK or component package, or redistributing the kernel source.

## 1. Latest release

| Field | Value |
|---|---|
| Distribution tag | `aipi-os-beta-v0.0.42` |
| Kernel commit | `acf1279` |
| DDCP | `v1.0.0` |
| SDK | `v2.3.41` |
| ABI tag | `v1.9 = 0x7A43AB54` |
| Target | `bl618-freertos` (BL618DG / FreeRTOS / AP core) |

One tag is one complete artefact. The authoritative values live in `VERSION` and `VERSION.json`; browse the repository Releases for all tags. Upgrade by changing the tag — do not edit any file in this repository.

## 2. Contents

```
lib/libaxk_core.a        core static library (loader / VM / capability table / ABI tag / events / mailboxes / memory pool)
include/axk/**           public headers (common, execution, comm, kernel, platform, service, packages)
config/axk_config.h      frozen port configuration
port_sample/             platform adaptation reference (g_axk_port 9 functions + g_axk_osal 31 interfaces + CMake discovery)
bench/rt/                real-time benchmark source
docs/                    public contracts (porting, host link, state/param, console/logdump, ...)
LICENSES/                third-party notices (AiPi-Magic-DDCP MIT + version stamp)
VERSION · VERSION.json · MANIFEST.json · SYMBOLS.md · LICENSE
```

The library contains the bytecode loader/VM, capability registry, scheduler, event/mailbox IPC, memory pools, diagnostics/persistence and DDCP transport glue. Task and platform adaptation is supplied by the consumer through `g_axk_osal` / `g_axk_port`; this repository ships only `port_sample/` as a reference. The DDCP message-layer headers (MIT) are included under `include/axk/comm/`; see `LICENSES/` for their notice and version stamp. For a new platform layer, copy `port_sample/` and follow its README: include headers from `include/` rather than copying them. `port_sample/CMakeLists.txt` discovers the headers with `find_path` and fails with a `FATAL_ERROR` naming the required include directory; each `.c` adds a `__has_include` guard as a second check.

## 3. Usage as a submodule

```bash
# First integration: pin a tag, do not follow main
git submodule add https://github.com/Ai-Thinker-AiPi/AiPi-OS-Lib.git libs/aipi-os
git -C libs/aipi-os checkout aipi-os-beta-v0.0.42
git add .gitmodules libs/aipi-os && git commit -m "chore(axk): add AiPi-OS beta-v0.0.42"

# Upgrade
git -C libs/aipi-os fetch --tags
git -C libs/aipi-os checkout aipi-os-beta-vX.Y.Z
git add libs/aipi-os && git commit -m "chore(axk): bump AiPi-OS to <tag>"

# New teammate / CI
git submodule update --init --recursive
```

Pin a tag or commit in product repositories; do not track a floating `master` in production.

## 4. Verification

- **Product sync:** `MANIFEST.json` carries a SHA-256 for every file. The consumer's preflight and `axk-sync.py --check` compare the target directory file by file; a mismatch is an error.
- **Release zip:** verify the published zip against its `.sha256` file before unpacking.
- **Version tuple:** compare `VERSION` / `VERSION.json` (lib tag, kernel commit, DDCP tag, SDK, toolchain). For this release the key values are `sdk=v2.3.41`, `ddcp=v1.0.0`, `ABI tag v1.9 = 0x7A43AB54`, `gcc 14.3.0`, `RVC, double-float ABI` and `-fshort-enums`. Any mismatch means the wrong artefact.

## 5. Documents

| Language | Document |
|---|---|
| Chinese | [docs/porting.zh.md](docs/porting.zh.md) — porting guide: interface tables, implementation notes, header lookup, acceptance checklist |
| English | [docs/porting.md](docs/porting.md) — porting guide |

Other public contracts shipped in `docs/`: `host-link.md` (host link protocol), `state-param-contract.md` (state and persisted parameters), `console-logdump-contract.md`, `exec-pluginless-test-plan.md`, `v1c-contract.md`, `board-test-m5-m6.md`. The kernel source, issue tracker and development rules are in the upstream [AiPi-OS repository](https://github.com/Ai-Thinker-AiPi/AiPi-OS).

## 6. Boundaries

1. This repository accepts no code changes or pull requests — artefacts are generated only by the kernel repository's release process.
2. Do not hand-edit the `.a`, headers or `config/axk_config.h`; `MANIFEST.json` will catch the mismatch.
3. The library is the core binary only. The platform adaptation implementation (`g_axk_osal` / `g_axk_port`) belongs to the product repository or platform source package; `port_sample/` here is only a reference.
