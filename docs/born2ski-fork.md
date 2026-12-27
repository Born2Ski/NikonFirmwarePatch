# Born2Ski 分支：Nikon Z8 的 RAW 预拍与照片功能 / Born2Ski fork: RAW pre-capture and photo tools for the Nikon Z8

[简体中文](#简体中文) · [English](#english)

## English

This fork of [NikonFirmwarePatch](https://github.com/XinmiaoZhao/NikonFirmwarePatch) adds photo features on top of upstream
v0.5.0, mostly for long RAW pre-capture bursts (wildlife). The work is on branch `feature/raw-extras-menu`, and every
version tested on the camera is tagged (`photo-tools-v11.0` to `photo-tools-v18.3`, `photo-tools-v19.5-public`). Everything here
was tested on one Z8 by the author. It is experimental firmware: the warnings of the upstream [README](../README.md#english) apply. Firmware
files are never distributed. You build them yourself from Nikon's own C3.11 package (see [Build](#build)).

### Features

| Feature | What it does | Upstream |
|---|---|---|
| Pre-capture NEF fixes | Six SubIFDs with the stock tags, NEF-typed burst-start ID, series symbol in playback, parts on 512-byte boundaries (faster writing), in-camera NEF (RAW) processing | Being integrated by the maintainer (#61) |
| C60 RAW | C60 records NEFs (DX area) like C15/C30, up to 60 pre-release frames | Being integrated by the maintainer (#61) |
| Turbo RAW | RAW-only bursts decode only some frames; the others get gray previews and skip development, so bursts last longer | Fork only (left out upstream for now) |
| Auto N (v14) | Turbo RAW chooses how many frames to skip from the writer's measured pace | Fork only |
| Turbo RAW review (v11, v14.5, v15; C20 from v19.5) | A Series playback speed that plays a series in real time showing only the decoded frames, also after power off/on and with the "Start series playback" button (pause included) | Fork only |
| C20 (v11; CH 20 with pre-capture from v18.0) | The C15 position becomes C20: a CH burst at an even 20 fps that starts at the half-press. With a Pre-release burst time, only the frames of that time before each full press and while it is held are written. Quiet until the first full press, PRE icon, stops 60 s after the half-press. CH stays stock. From v18.3 the burst goes quiet after the full press is let go (as C30), and the AF-area mode buttons change the AF area during the pre-capture. (Until v17.4: C15 at 20 photos per second, 33/67 ms apart in FX) | Fork only |
| Release mode per photo shooting menu bank | With Extended menu banks On, each bank keeps its release mode, pre-release and post-release burst | PR #67 (release modes); pre-release part ready as a follow-up |
| FX image area with DX lenses | Choose FX with a DX lens attached | #49; the maintainer will port it as a Custom Settings option, off by default |
| Fast card writes (v13; CH v16.3) | During pre-capture NEF writes: CFexpress slot rate limiter off, 512-byte packets, per-file flush deferred to the burst's last NEF. From v16.3 also for every CH file (rate limiter off, 512-byte packets; the per-file flush stays) | Fork only; proposed upstream |
| Continue when buffer full (v16) | When the buffer is full, a RAW burst goes on at the card's pace until the shutter is released (like CH) instead of stopping | Fork only |
| Faster C30 DX sensor (v16.1) | During a C30 burst with the DX image area the sensor runs at 60 instead of 30 fps (twice the AF readings); photos stay at 30 per second | Fork only |
| Deferred flushes in CH and C20 (v17.4) | With Fast card writes On, the flush of a CH or C20 file waits while later photos come. (v17.4 also had the half-press pre-capture in CH; v18.0 moved it to C20) | Fork only |
| RAW extras menu (v12) | Photo shooting menu row 2: a page with the switches of the features above; from v18.0 its title shows the version | Fork only |
| Bird model from card (v19.0) | Birds subject detection runs a bird network read from `Z8BIRD.BIN` on the card instead of Nikon's: checked first, replaced in memory only (flash is never written), Off after every power-on. No model file is part of this branch | Fork only |
| Detection 60/s (v19.0) | Subject detection on every detection image of the 120 fps live view: 60 per second instead of 30. Saved; active from the first half-press after power-on | Fork only |
| Turbo RAW in C20 (v19.0) | RAW-only C20 bursts with Turbo RAW develop the first, every 5th and the last photo (and all photos up to 0.5 s after a release); frees the image processor for subject detection | Fork only |
| Zoomed look (v19.0) | With Detection 60/s, every second bird-detection look sees a 2× enlarged quarter of the picture (around the AF area, or in Auto-area the strongest bird head); its boxes are mapped back and merged with the full looks'. Saved; active from the first half-press | Fork only |

Details: [RAW pre-capture](raw-precapture.md#english), [release mode per bank](release-mode-banks.md#english),
[FX image area with DX lenses](dx-lens-fx.md#english), [CHANGELOG](../CHANGELOG.md).

### Results

RAW only, ProGrade CFexpress 4.0 512 GB card unless noted. Each line compares two settings of the same firmware.

| Change | Mode | Before | After |
|---|---|---|---|
| NEF parts on 512-byte boundaries (03.12.f1) | C30 FX HE, slower card | 134 frames, 6.4 NEFs/s | 184 frames, 14.3 NEFs/s |
| Turbo RAW Off → On (03.12.t1) | C30 FX HE★ | 73 frames | 129 frames, 20.4 NEFs/s |
| Turbo RAW Off → On (03.12.t1) | C60 DX HE★ | 203 frames | 267 frames, 31.3 NEFs/s |
| Fast card writes Off → On (03.12.k2) | C30 FX HE★ | 21.0 NEFs/s (987 MB/s) | 238 frames, 24.2 NEFs/s (1,819 MB/s) |
| Fixed N → Auto N (03.12.a1/a2) | C30 FX HE★ | 238 frames | 462 frames, 30 NEFs/s until the card's own buffer is used up |
| Fixed N → Auto N | C30 FX HE | about 14 fps (every frame decoded) | 485 frames, keeps up at 30 fps |
| Fixed N → Auto N | C60 DX HE★ | 214–266 frames | 542 frames |
| Fixed N → Auto N | C60 DX HE | 394–519 frames | 664 frames |
| Continue when buffer full Off → On (03.12.y2) | C30 FX HE★, SanDisk CFexpress 128 GB | 86 frames, stops at the full buffer | 316 frames in 20 s: 30 fps to the full buffer, then 13.4 photos/s until release |
| Fast card writes Off → On in CH (03.12.f2) | CH 20 FX HE★ | 14.9 NEFs/s | 16.6–16.8 NEFs/s (+12 %), buffer never full |
| Faster sensor (03.12.z2) | C30 DX | sensor 30 fps | sensor 60 fps, photos still 30 per second |
| Deferred CH flush, Fast card writes Off → On (03.12.j4) | CH 20 FX HE★ | 15.3 NEFs/s | 17.9 NEFs/s (+17 %) |
| Pre-capture in CH (03.12.j4, 03.12.j8) | CH 20 FX HE★, Pre-release 0.5 / 1 s | stock CH: frames only from the full press | kept frames reach back 482 / 994 ms before the press; 142 written, 186 cancelled, 0 mismatches |
| C20 as CH 20 (03.12.i7) | C20 FX HE★, Pre-release 0.5 s | former C20: photos 33/67 ms apart | 50.1 ms apart, no missing number |
| Detection 60/s Off → On (03.12.q4) | S, C30 and C120 live view | 30 detections/s | 60 detections/s (20/s in CH 20 bursts) |
| Turbo RAW in C20 Off → On (03.12.q6) | C20 bursts | subject-detection job 19.8 ms | 5.2 ms; with Detection 60/s 39.5 detections/s in C20 bursts (03.12.q8) |
| C20 let-go (03.12.k3) | C20, Pre-release 0.5 s | burst runs on 150–230 ms: 3–6 unsaved photos with sound and indicator | closing sound at the let-go, silent buffering |
| Zoomed look Off → On (03.12.m2) | S, Birds, viewfinder, a bird chart | bird eye in 0 % of looks | eye in 14–30 % of zoomed looks; 5.2 ms per enlargement, 58.5 looks/s; C20 cadence unchanged |

#### Combined

The features remove one limit after another, so they pay off together (C30, FX, HE★, RAW only, same card):

| Build | Frames per burst | NEFs written per second | What limits it next |
|---|---|---|---|
| Every frame decoded (Turbo RAW Off) | 73 | ~8.6 | the decode, ~116 ms per frame |
| + Turbo RAW (every 5th frame decoded) | 129 | 20.4 | the card writes (987 MB/s cap, a flush per file) |
| + Fast card writes | 238 | 24.2 | the decoded frames: the writer waits ~70 ms before every 5th NEF |
| + Auto N (N picked from the writer's pace, 8 here) | 462 | 30 (= capture) until the card's own buffer is used up (~300 frames), then ~22 | the card's buffer, then the camera's frame buffer |

Fast card writes alone changes little on a build that decodes every frame, and Turbo RAW alone stops at the card. With all
three, C30 FX HE★ RAW runs about 15 s at 30 fps (462 frames including pre-release), 6× the burst with every frame decoded.
C60 DX HE★: 203 frames with every frame decoded, 267 with Turbo RAW, 542 with all three. C30 FX HE keeps up with 30 fps
throughout (485 frames in 16 s, ended by releasing the shutter).

### Versions

| Tag | Firmware | Commit | Adds |
|---|---|---|---|
| `photo-tools-v11.0` | 03.12.s7 | `86e9683` | Release-mode banks, C20, FX area with DX lenses, Turbo RAW review |
| `photo-tools-v12.0` | 03.12.m1 | `ca53e8b` | RAW extras menu |
| `photo-tools-v13.0` | 03.12.k2 | `0560218` | Fast card writes |
| `photo-tools-v14.0` | 03.12.a2 | `7735834` | Auto N |
| `photo-tools-v14.5` | 03.12.e1 | `30ecac5` | Turbo RAW review follows Auto N |
| `photo-tools-v15.0` | 03.12.e3 | `5d19d26` | Turbo RAW review after power off/on and with the button |
| `photo-tools-v16.0` | 03.12.y3 | `0b46aaf` | Continue when buffer full |
| `photo-tools-v16.3` | 03.12.f3 | `64312c0` | Faster C30 DX sensor (v16.1), Fast card writes in CH |
| `photo-tools-v17.4` | 03.12.j9 | `3fe63f9` | Pre-capture in CH from the half-press (v17.0–v17.4) |
| `photo-tools-v18.0` | 03.12.i6 | `451f66e` | C20 = CH 20 with pre-capture, CH stock again, version in the menu |
| `photo-tools-v18.3` | 03.12.k8 | `1c09f93` | C20: quiet after the let-go, AF-area hand-off during the pre-capture |
| `photo-tools-v19.5-public` | 03.12.d6 | `088af4e` | Bird model from card, Detection 60/s, Turbo RAW in C20 and its series playback, Zoomed look |

### Build

1. Get Nikon's Z8 C3.11 firmware package (`Z_8_0311.bin`) and the upstream
   [v0.5.0 toolkit](https://github.com/XinmiaoZhao/NikonFirmwarePatch/releases/tag/v0.5.0), and extract the toolkit.
2. Copy the files of tag `photo-tools-v19.5-public` (for v18.3: tag `photo-tools-v18.3`) over the extracted toolkit.
3. `python tools/build_precapture_unit.py` compiles the pre-capture, RAW recording menu and `z8nvme` units, and checks each
   against the bytes pinned in `resources/compiled.json`. The pins come from Apple clang 21.0.0 (clang-2100.4.1.1); another
   compiler may produce different bytes, and the check then stops.
4. `python patch.py Z_8_0311.bin --features still-photo-tools raw-precapture --version 03.12 --tag d6 --output build/v19.5`
   gives v19.5 public: `Z_8_0312.bin` with SHA-256 `7aa38592b5e55043cb22173fc6909c6074c4cd14cd6db82382563f7234a66166`.
5. `python verify.py Z_8_0311.bin build/v19.5/Z_8_0312.bin --features still-photo-tools raw-precapture --version 03.12 --tag d6`
6. v18.3 (tag `photo-tools-v18.3`'s files): the same steps with `--tag k8` (and `--output build/v18.3`) give `Z_8_0312.bin` with
   SHA-256 `212e9fcf417347b9b5c849e6d1fb967e9726425eada95117dcf98f5a2664564a`; verify with `--tag k8`.

Version and tag are labels only (the camera shows them); the code is C3.11's.

### Known limitations

- **Turbo RAW:** frames that are not decoded have gray previews in the camera and in apps that show the embedded preview.
  The RAW data is complete, and in-camera NEF (RAW) processing renders them normally.
- **Turbo RAW review** uses `Z8REVIEW.BIN` in the card root. Frames shot with older firmware, or whose card lacks that
  file, are stepped through at fixed steps. C20 bursts need v19.5: those shot with older firmware still play gray photos.
- **Fast card writes:** tested with one card (ProGrade CFexpress 4.0 512 GB). It applies only while pre-capture NEFs are
  written; a power loss in the middle of a burst can lose the NEFs written since the last flush. It and its menu row exist
  only in builds without the video groups.
- **Continue when buffer full:** in the slowed part the photos come on whole sensor frames (33, 67 or 100 ms apart in
  C30), and Turbo RAW review plays that part faster than real time. Post-release burst 1/2/3 s counts photos, not seconds;
  use Max for long bursts. Tested with C30 FX HE★ on one card so far.
- **C20 (v18.0):** its pre-capture needs a Pre-release burst time (0.3, 0.5 or 1 s); tested with one card. Builds with the
  video groups keep the former C20 (C15 at 20 photos per second). After an update from v17.4 with C20 selected, choose a
  release mode once. The
  remaining-frames counter falls to 0 during a long half-press (cosmetic: the buffer really fills, and frames that
  are not kept are dropped at the writer). The camera's Max. shots per burst setting may end a long half-press
  before 60 s.
- **C20 AF-area hand-off (v18.3):** only the AF-area mode buttons work during the pre-capture; dials and other buttons
  stay blocked, as in a stock burst. Tested on a Z8 (03.12.k8).
- **v19 features:** "Bird model from card" needs a network file made for it (`Z8BIRD.BIN`, format in `z8nvme/birdmodel.inc`);
  none is distributed, and the row is Off after every power-on. Detection 60/s and Zoomed look need the 120 fps live view of
  the viewfinder (the rear screen runs 30 fps). Zoomed look skips birds over 96 px in its window, a cautious rule that keeps
  many looks full on large birds; it was measured indoors on a bird chart, and AF on real birds is still being judged. Turbo
  RAW in C20 gives gray previews to the photos it does not develop, as Turbo RAW does elsewhere.
- **C120 RAW is not supported.** An experiment recorded C120 NEFs in the camera, but common converters cannot open its
  4140 × 2756 HE RAW.
- The remaining-frames counter does not count down during C15/C30 RAW bursts (as upstream).

## 简体中文

（本节中文由 AI 根据英文原文翻译。）

本分支基于 [NikonFirmwarePatch](https://github.com/XinmiaoZhao/NikonFirmwarePatch) v0.5.0，增加了一些照片功能，主要用于长时间的
RAW 预拍连拍（野生动物摄影）。代码位于分支 `feature/raw-extras-menu`，每个在相机上测试过的版本都有标签（`photo-tools-v11.0` 至
`photo-tools-v18.3`，以及 `photo-tools-v19.5-public`）。所有内容都由作者在一台 Z8 上测试。这是实验固件，上游 [README](../README.md#简体中文) 中的风险说明同样适用。
不分发固件文件：请用尼康官方的 C3.11 固件包自行构建（见[构建](#构建)）。

### 功能

| 功能 | 作用 | 上游 |
|---|---|---|
| 预拍 NEF 修复 | 六个 SubIFD 与原厂标签、NEF 类型的连拍起始编号、回放中的连拍组图标、各部分按 512 字节对齐（写入更快）、机内 NEF（RAW）处理 | 维护者正在整合（#61） |
| C60 RAW | C60 像 C15／C30 一样记录 NEF（DX 区域），预拍最多 60 帧 | 维护者正在整合（#61） |
| Turbo RAW | 仅 RAW 连拍只解码部分帧；其余帧使用灰色预览并跳过显像，因此连拍更长 | 仅本分支（上游暂不收录） |
| 自动 N（v14） | Turbo RAW 根据写入器实测速度决定跳过多少帧 | 仅本分支 |
| Turbo RAW 回放（v11、v14.5、v15；C20 自 v19.5 起） | 一个连拍回放速度：按实际时间播放连拍组，只显示已解码的帧；关机重开后以及用“开始连拍回放”按钮（含暂停）时同样有效 | 仅本分支 |
| C20（v11；自 v18.0 起为带预拍的 CH 每秒 20 张） | C15 的位置变为 C20：半按快门即开始的 CH 连拍，均匀的每秒 20 张。设置了预拍连拍时间时，只写入每次完全按下前该时间内以及按住期间的帧。第一次完全按下前静音，显示 PRE 图标，半按 60 秒后停止。CH 保持原厂。自 v18.3 起，松开完全按下后连拍静音（与 C30 相同），预拍期间 AF 区域模式按钮可切换 AF 区域。（v17.4 及以前：C15 每秒 20 张，FX 间隔 33／67 毫秒） | 仅本分支 |
| 释放模式随照片拍摄菜单库切换 | “扩展菜单库”开启时，每个菜单库保存自己的释放模式、预拍连拍与释放后连拍 | PR #67（释放模式）；预拍部分已准备好作为后续 PR |
| DX 镜头使用 FX 影像区域 | 安装 DX 镜头时可选择 FX | #49；维护者将以“自定义设定”选项（默认关闭）移植 |
| 存储卡快速写入（v13；CH 为 v16.3） | 预拍写入 NEF 期间：CFexpress 插槽限速关闭、512 字节数据包、每个文件的 Flush 推迟到连拍最后一个 NEF。自 v16.3 起 CH 的每个文件也适用（限速关闭、512 字节数据包；每个文件的 Flush 保留） | 仅本分支；已向上游提议 |
| 缓存满时继续拍摄（v16） | 缓存写满后，RAW 连拍按存储卡的写入速度持续到松开快门（与 CH 相同），而不是停止 | 仅本分支 |
| 更快的 C30 DX 传感器（v16.1） | DX 影像区域的 C30 连拍期间传感器以每秒 60 帧运行（原为 30 帧，对焦读数加倍）；照片仍为每秒 30 张 | 仅本分支 |
| CH 与 C20 推迟 Flush（v17.4） | 开启存储卡快速写入时，后面还有照片时 CH 与 C20 文件的 Flush 推迟。（v17.4 还在 CH 中提供半按预拍；v18.0 移至 C20） | 仅本分支 |
| RAW 附加功能菜单（v12） | 照片拍摄菜单第 2 行：包含上述功能开关的页面；自 v18.0 起标题显示版本 | 仅本分支 |
| 从存储卡读取鸟类模型（v19.0） | “鸟类”主体检测使用存储卡上 `Z8BIRD.BIN` 的鸟类网络而非尼康的网络：先检查文件，只在内存中替换（从不写入闪存），每次开机后为关闭。本分支不含模型文件 | 仅本分支 |
| 每秒 60 次检测（v19.0） | 主体检测在每秒 120 帧实时取景的每一张检测图像上运行：每秒 60 次而非 30 次。设置会保存，开机后第一次半按起生效 | 仅本分支 |
| C20 的 Turbo RAW（v19.0） | 开启 Turbo RAW 的仅 RAW C20 连拍只对首张、每第 5 张与最后一张（以及松开后 0.5 秒内的所有照片）显像；为主体检测腾出图像处理器 | 仅本分支 |
| 放大检测（v19.0） | 配合每秒 60 次检测，鸟类检测每隔一次看放大 2 倍的四分之一画面（以对焦区域为中心，自动区域时以最强的鸟头为中心）；其框换算回整幅画面并与整幅检测的框合并。设置会保存，开机后第一次半按起生效 | 仅本分支 |

详细说明：[RAW 预拍](raw-precapture.md)、[释放模式随菜单库切换](release-mode-banks.md)、[DX 镜头使用 FX 影像区域](dx-lens-fx.md)、
[更新日志](../CHANGELOG.md)。

### 结果

除注明外均为仅 RAW、ProGrade CFexpress 4.0 512 GB 存储卡。每一行比较同一固件的两种设置。

| 改动 | 模式 | 之前 | 之后 |
|---|---|---|---|
| NEF 各部分按 512 字节对齐（03.12.f1） | C30 FX HE，较慢的卡 | 134 张，每秒 6.4 个 NEF | 184 张，每秒 14.3 个 NEF |
| Turbo RAW 关 → 开（03.12.t1） | C30 FX HE★ | 73 张 | 129 张，每秒 20.4 个 NEF |
| Turbo RAW 关 → 开（03.12.t1） | C60 DX HE★ | 203 张 | 267 张，每秒 31.3 个 NEF |
| 存储卡快速写入 关 → 开（03.12.k2） | C30 FX HE★ | 每秒 21.0 个 NEF（987 MB/s） | 238 张，每秒 24.2 个 NEF（1,819 MB/s） |
| 固定 N → 自动 N（03.12.a1／a2） | C30 FX HE★ | 238 张 | 462 张，在存储卡自身缓存用尽前每秒 30 个 NEF |
| 固定 N → 自动 N | C30 FX HE | 约每秒 14 张（每帧都解码） | 485 张，跟上每秒 30 张 |
| 固定 N → 自动 N | C60 DX HE★ | 214–266 张 | 542 张 |
| 固定 N → 自动 N | C60 DX HE | 394–519 张 | 664 张 |
| 缓存满时继续拍摄 关 → 开（03.12.y2） | C30 FX HE★，SanDisk CFexpress 128 GB | 86 张，缓存写满即停止 | 20 秒 316 张：缓存写满前每秒 30 张，之后每秒 13.4 张直到松开快门 |
| CH 的存储卡快速写入 关 → 开（03.12.f2） | CH 20 FX HE★ | 每秒 14.9 个 NEF | 每秒 16.6–16.8 个 NEF（+12%），缓存未写满 |
| 更快的传感器（03.12.z2） | C30 DX | 传感器每秒 30 帧 | 传感器每秒 60 帧，照片仍为每秒 30 张 |
| CH 推迟 Flush，存储卡快速写入 关 → 开（03.12.j4） | CH 20 FX HE★ | 每秒 15.3 个 NEF | 每秒 17.9 个 NEF（+17%） |
| CH 预拍（03.12.j4、03.12.j8） | CH 20 FX HE★，预拍 0.5／1 秒 | 原厂 CH：只有完全按下后的帧 | 保留的帧最早在完全按下前 482／994 毫秒；142 帧写入、186 帧取消，0 处不符 |
| C20 改为 CH 每秒 20 张（03.12.i7） | C20 FX HE★，预拍 0.5 秒 | 原来的 C20：间隔 33／67 毫秒 | 间隔 50.1 毫秒，编号无缺失 |
| 每秒 60 次检测 关 → 开（03.12.q4） | S、C30 与 C120 实时取景 | 每秒 30 次检测 | 每秒 60 次检测（CH 20 连拍中每秒 20 次） |
| C20 的 Turbo RAW 关 → 开（03.12.q6） | C20 连拍 | 主体检测任务 19.8 毫秒 | 5.2 毫秒；配合每秒 60 次检测，C20 连拍中每秒 39.5 次（03.12.q8） |
| C20 松开快门（03.12.k3） | C20，预拍 0.5 秒 | 连拍继续 150–230 毫秒：3–6 张不保存的照片带快门声与指示 | 松开即播放结束音，静音继续预拍 |
| 放大检测 关 → 开（03.12.m2） | S、“鸟类”、取景器、鸟类图表 | 0% 的检测找到鸟眼 | 14–30% 的放大检测找到鸟眼；每次放大 5.2 毫秒，每秒 58.5 次检测；C20 节奏不变 |

#### 组合效果

这些功能依次消除一个又一个瓶颈，因此组合起来才真正见效（C30、FX、HE★、仅 RAW、同一张存储卡）：

| 构建 | 每次连拍张数 | 每秒写入 NEF 数 | 下一个限制 |
|---|---|---|---|
| 每帧都解码（Turbo RAW 关） | 73 | 约 8.6 | 解码，每帧约 116 毫秒 |
| + Turbo RAW（每第 5 帧解码） | 129 | 20.4 | 存储卡写入（每秒 987 MB 的限速、每个文件一次 Flush） |
| + 存储卡快速写入 | 238 | 24.2 | 解码帧：写入器在每第 5 个 NEF 前约等待 70 毫秒 |
| + 自动 N（按写入器速度选择 N，此处为 8） | 462 | 在存储卡自身缓存用尽前为 30（= 拍摄速度，约 300 张），之后约 22 | 存储卡缓存，然后是相机的帧缓存 |

单独使用存储卡快速写入时，在每帧都解码的构建上几乎没有提升；单独使用 Turbo RAW 时则受限于存储卡。三者组合时，C30 FX HE★ RAW
以每秒 30 张连续拍摄约 15 秒（含预拍共 462 张），是每帧都解码时的 6 倍。C60 DX HE★：每帧都解码 203 张，Turbo RAW 267 张，
三者组合 542 张。C30 FX HE 全程跟上每秒 30 张（16 秒 485 张，松开快门结束）。

### 版本

| 标签 | 固件 | 提交 | 新增 |
|---|---|---|---|
| `photo-tools-v11.0` | 03.12.s7 | `86e9683` | 释放模式随菜单库切换、C20、DX 镜头使用 FX 区域、Turbo RAW 回放 |
| `photo-tools-v12.0` | 03.12.m1 | `ca53e8b` | RAW 附加功能菜单 |
| `photo-tools-v13.0` | 03.12.k2 | `0560218` | 存储卡快速写入 |
| `photo-tools-v14.0` | 03.12.a2 | `7735834` | 自动 N |
| `photo-tools-v14.5` | 03.12.e1 | `30ecac5` | Turbo RAW 回放跟随自动 N |
| `photo-tools-v15.0` | 03.12.e3 | `5d19d26` | Turbo RAW 回放在关机重开后及按钮回放时同样有效 |
| `photo-tools-v16.0` | 03.12.y3 | `0b46aaf` | 缓存满时继续拍摄 |
| `photo-tools-v16.3` | 03.12.f3 | `64312c0` | 更快的 C30 DX 传感器（v16.1）、CH 的存储卡快速写入 |
| `photo-tools-v17.4` | 03.12.j9 | `3fe63f9` | CH 半按快门开始预拍（v17.0–v17.4） |
| `photo-tools-v18.0` | 03.12.i6 | `451f66e` | C20 = 带预拍的 CH 每秒 20 张，CH 恢复原厂，菜单显示版本 |
| `photo-tools-v18.3` | 03.12.k8 | `1c09f93` | C20：松开后静音，预拍期间可切换 AF 区域 |
| `photo-tools-v19.5-public` | 03.12.d6 | `088af4e` | 从存储卡读取鸟类模型、每秒 60 次检测、C20 的 Turbo RAW 及其连拍回放、放大检测 |

### 构建

1. 获取尼康 Z8 C3.11 固件包（`Z_8_0311.bin`）和上游 [v0.5.0 工具包](https://github.com/XinmiaoZhao/NikonFirmwarePatch/releases/tag/v0.5.0)，
   并解压工具包。
2. 将标签 `photo-tools-v19.5-public` 的文件（v18.3 则为标签 `photo-tools-v18.3`）覆盖到解压后的工具包。
3. `python tools/build_precapture_unit.py` 编译预拍、RAW 记录菜单与 `z8nvme` 三个单元，并逐一与 `resources/compiled.json` 中固定的
   字节核对。这些字节由 Apple clang 21.0.0（clang-2100.4.1.1）生成；其他编译器可能生成不同的字节，此时核对会停止。
4. `python patch.py Z_8_0311.bin --features still-photo-tools raw-precapture --version 03.12 --tag d6 --output build/v19.5`
   生成 v19.5 public：`Z_8_0312.bin`，SHA-256 为 `7aa38592b5e55043cb22173fc6909c6074c4cd14cd6db82382563f7234a66166`。
5. `python verify.py Z_8_0311.bin build/v19.5/Z_8_0312.bin --features still-photo-tools raw-precapture --version 03.12 --tag d6`
6. v18.3（标签 `photo-tools-v18.3` 的文件）：同样的步骤使用 `--tag k8`（以及 `--output build/v18.3`）生成 `Z_8_0312.bin`，SHA-256 为
   `212e9fcf417347b9b5c849e6d1fb967e9726425eada95117dcf98f5a2664564a`；校验时同样使用 `--tag k8`。

版本号与标签只是标识（相机会显示它们）；代码为 C3.11。

### 已知限制

- **Turbo RAW：** 未解码的帧在相机中以及显示内嵌预览的软件中为灰色预览。RAW 数据完整，机内 NEF（RAW）处理可正常显像。
- **Turbo RAW 回放**使用存储卡根目录的 `Z8REVIEW.BIN`。用旧固件拍摄的帧，或所在存储卡没有该文件时，按固定步长回放。C20 连拍需要
  v19.5：用旧固件拍摄的 C20 连拍回放时仍有灰色照片。
- **存储卡快速写入：** 只用一张卡测试过（ProGrade CFexpress 4.0 512 GB）。只在写入预拍 NEF 时生效；连拍中途断电可能丢失上次
  Flush 之后写入的 NEF。该功能及其菜单行只存在于不含视频功能组的构建中。
- **缓存满时继续拍摄：** 减速部分的照片只能落在整个传感器帧上（C30 中间隔 33、67 或 100 毫秒），Turbo RAW 回放播放该部分时快于
  实际时间。释放后连拍设为 1／2／3 秒时按照片张数计算而非秒数；长时间连拍请选“最大”。目前只用一张卡测试过 C30 FX HE★。
- **C20（v18.0）：** 预拍需要设置预拍连拍时间（0.3、0.5 或 1 秒）；只用一张卡测试过。含视频功能组的构建仍使用原来的 C20
  （C15 每秒 20 张）。从 v17.4 更新时若已选择 C20，请重新选择一次释放模式。长时间半按时剩余张数降到 0（仅显示问题：
  缓存确实写满，未保留的帧在写入器处丢弃）。相机的“每次连拍的最多拍摄张数”设定可能在 60 秒前结束长时间半按。
- **C20 切换 AF 区域（v18.3）：** 预拍期间只有 AF 区域模式按钮有效；拨盘与其他按钮与原厂连拍时一样不起作用。已在一台 Z8 上测试（03.12.k8）。
- **v19 功能：** “从存储卡读取鸟类模型”需要为它制作的网络文件（`Z8BIRD.BIN`，格式见 `z8nvme/birdmodel.inc`），本分支不分发
  任何模型文件，每次开机后该行为关闭。每秒 60 次检测与放大检测需要取景器每秒 120 帧的实时取景（背屏为每秒 30 帧）。放大检测
  跳过窗口内超过 96 像素的鸟，这一保守规则在大鸟上会让许多检测保持整幅；它在室内用鸟类图表实测，真实鸟类上的对焦效果仍在评估。
  C20 的 Turbo RAW 与其他模式的 Turbo RAW 一样，不显像的照片为灰色预览。
- **不支持 C120 RAW。** 一次实验已能在相机中记录 C120 NEF，但常用转换软件无法打开其 4140 × 2756 的 HE RAW。
- C15／C30 RAW 连拍期间剩余张数不倒数（与上游相同）。
