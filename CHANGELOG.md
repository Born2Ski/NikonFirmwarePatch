# 更新日志 / Changelog

## 未发布 / Unreleased

以下为 Born2Ski 分支 `feature/raw-extras-menu`（photo-tools v18.0，固件 03.12.i6，标签 `photo-tools-v18.0`；各版本另有标签 `photo-tools-v11.0` 至 `photo-tools-v18.0`）在 v0.5.0 之上的改动：提供给上游的预拍改动（PR #61），另加 C20、释放模式随照片拍摄菜单库切换、DX 镜头使用 FX 影像区域、Turbo RAW 回放速度、RAW 附加功能菜单、存储卡快速写入、自动 N、按钮连拍回放、缓存满时继续拍摄、更快的 C30 DX 传感器、CH 的存储卡快速写入、半按快门开始预拍，以及即 CH 每秒 20 张加预拍的 C20。固件 03.12.i6（`still-photo-tools` + `raw-precapture`）的功能已在 Z8 机身上测试（缓存满时继续拍摄以 03.12.y2、更快的 C30 DX 传感器以 03.12.z2、CH 的存储卡快速写入以 03.12.f2、CH 半按快门开始预拍以 03.12.j4 与 03.12.j8 、新的 C20 以 03.12.i7 测试，均为同一代码加测试日志；03.12.i6 本身通过日常检查）。预拍单元、RAW 记录菜单单元与 z8nvme 单元及组合配方已用 Apple clang 21.0.0（clang-2100.4.1.1）重新生成。构建方法：将本分支文件覆盖到解压后的 v0.5.0 完整工具包（其余预编译单元不变），运行 `python tools/build_precapture_unit.py` 编译并核对这三个单元，再按默认预编译模式构建。（本条中文由 AI 根据英文原文翻译。）

### 新增

- **C20 改为带预拍的 CH 每秒 20 张；CH 恢复原厂（RAW 附加功能，photo-tools v18.0，固件 03.12.i6，已在 Z8 机身上测试）。** RAW 附加功能的 C20 一行开启时，C20（C15 的位置）现在以每秒 20 张进行 CH 连拍，并带有 v17.4 的半按预拍：预拍连拍 0.3、0.5 或 1 秒、PRE 图标、第一次完全按下前静音、半按 60 秒后停止，开启存储卡快速写入时推迟 Flush。FX 下照片间隔同样为均匀的 50 毫秒（原来的 C20 每 3 个传感器帧取 2 帧，间隔 33／67 毫秒）。CH 在任何 CH 速度下均为原厂（无预拍、无 PRE 图标）；C20 始终为每秒 20 张，不改变 CH 速度（自定义设定 d1）。“CH20 预拍摄”一行已取消；关闭 C20 即为原厂 C15。释放模式随菜单库切换时保留 C20。RAW 附加功能页面的标题显示版本（“RAW extras 18.0”）。保存为 CH 加字节 0xA03D732A5 的第 6 位；钩子位于设置服务（规则、保存）、界面读取设置、实际 CH 速度以及释放模式按钮的拨盘步进，对其他设置直接调用原厂函数。仅用于不含视频功能组的构建（含视频功能组时 C20 仍为 C15 每秒 20 张）。从 v17.4 更新时若已选择 C20，请重新选择一次释放模式。实测（ProGrade CFexpress，FX HE★ 仅 RAW，固件 03.12.i7 = 本代码加测试日志）：C20 连拍每张间隔 50.1 毫秒，编号无缺失；CH 每秒 10 张与 20 张，半按时无动作；C20 关／开、菜单库切换与关机重开均符合预期；118 个 NEF 全部通过 check_nef；固件 03.12.i6 通过日常检查。（本条中文由 AI 根据英文原文翻译。）

- **CH 半按快门开始预拍（RAW 附加功能，photo-tools v17.4，固件 03.12.j9，已在 Z8 机身上测试）。** 自 v18.0 起在 C20 中运行，CH 恢复原厂（见上）。释放模式为 CH、预拍连拍为 0.3、0.5 或 1 秒，且 RAW 附加功能新增的“CH20 预拍摄”一行开启（默认）时，半按快门即开始普通的 CH 连拍，松开半按即结束连拍。完全按下只决定写入存储卡的内容：完全按下前预拍时间内以及按住期间拍摄的帧写入存储卡，其余帧由写入器取消。一次半按中可多次完全按下，每次都保留其帧（最多 32 次）。连拍在半按 60 秒后自动停止。第一次完全按下之前拍摄时静音（无快门声音、无释放指示）；从第一次完全按下起与原厂 CH 一样有声音。CH 下显示 C 档的 PRE 图标：就绪时为白色，缓冲时为绿点，按住完全按下时隐藏。开启存储卡快速写入时，若后面的照片已经拍摄，CH 文件的 Flush 推迟；连拍最后保留的文件立即 Flush。预拍连拍设为“无”或关闭该行时为原厂 CH。钩子：快门线路回调（半按松开须在下一次 EX 开关报告之后才确认）、CSC 事件处理、拍摄声音、释放指示与图标状态；每次开机后第一次真正半按之前不做任何操作。该行保存为字节 0xA03D732A6 的第 2 位（置位 = 关）；新增字符串 3259。实测（ProGrade CFexpress，CH 每秒 20 张，FX HE★ 仅 RAW）：固件 03.12.j4（v17.1 加测试日志）：开启存储卡快速写入时每秒写入 17.9 个 NEF，关闭时 15.3 个；没有窗口外的帧被写入；保留的帧最早在完全按下前 482 毫秒（预拍 0.5 秒）与 994 毫秒（1 秒）；固件 03.12.j8（v17.3b 加测试日志）：10 次半按，142 帧写入、186 帧取消，0 处不符，344 张静音、176 张有声音，203 个 NEF 全部通过 check_nef，没有死机；固件 03.12.j9：日常检查通过（半按 70 秒在 60 秒时停止、40 秒后完全按下、原厂 CH、S、C20、CL）。（本条中文由 AI 根据英文原文翻译。）

- **CH 的存储卡快速写入（RAW 附加功能，photo-tools v16.3，固件 03.12.f3，已在 Z8 机身上测试）。** 释放模式为 CH 时，写入任务为非预拍任务写入的每个文件都像预拍 NEF 一样标记给 z8nvme（1 开始并带文件编号、2 已写入、6 完成）：开启存储卡快速写入时，写入该文件期间总线限速关闭、数据包为 512 字节；没有“还有帧”标记，因此每个文件的 Flush 保留。CL 不变（最多每秒 10 张，原厂写入器跟得上）。实测（固件 03.12.f2 = 本代码加 NVMe 测试日志；ProGrade CFexpress，CH 20 FX HE★ 仅 RAW）：开启时每秒写入 16.6 与 16.8 个 NEF，关闭时 14.9 个（+12%），缓存未写满，358 个 NEF 全部通过 check_nef，没有存储卡错误。（本条中文由 AI 根据英文原文翻译。）

- **C30 DX 连拍时传感器更快（photo-tools v16.1，固件 03.12.z3，已在 Z8 机身上测试）。** 实时取景帧率判定的公共存储路径（0x40f2ad34）上的一个钩子：C15／C20／C30／C60 序列运行时，判定返回 C30、C60 与 C15／C20 DX 每秒 120 帧、C15／C20 FX 每秒 60 帧；原厂照片帧选择按实际使用的帧率索引分频，因此照片速率不变。相机按读出方式限制实际帧率（FX 每秒 30 帧、DX 每秒 60 帧、C120 每秒 120 帧），所以实际变化只有 DX 影像区域的 C30：连拍期间传感器以每秒 60 帧运行（原为 30 帧，对焦读数加倍），照片仍为每秒 30 张。实测（固件 03.12.z2 = 本代码加测试日志）：C30 DX 传感器每秒 60 帧，照片均匀每秒 30 张；C30 FX、C20、C60、C120 不变；160 个 NEF 与 126 个 C120 JPEG 全部通过 check_nef，没有死机。（本条中文由 AI 根据英文原文翻译。）

- **缓存满时继续拍摄（RAW 附加功能，photo-tools v16，固件 03.12.y3，已在 Z8 机身上测试）。** 画质包含 RAW 时，C15／C20／C30／C60 连拍在缓存写满后不再停止：没有空间的帧不拍（与 C15 跳过部分传感器帧的方式相同），写入器腾出空间后的第一帧即拍成照片，因此连拍按存储卡的写入速度持续到松开快门，与原厂 CH 相同。存储卡写满时连拍仍会结束；仅 JPEG 的连拍不变。原厂在帧处理函数的连拍状态（0x40f80608）中，当空闲帧数不超过尚未提交的照片数，或标志 0x55（“没有空闲帧”，由缓存池事件处理设置）或 0x56 被设置时结束连拍；三个钩子使计数和这两个标志不再结束连拍，并把没有空间的帧标为非照片。RAW 附加功能新增一行“缓存满时继续拍摄”，默认开启，保存为字节 0xA03D732A6 的第 1 位（置位 = 关；第 0 位仍为存储卡快速写入）；存储卡快速写入移到最后一行。新增字符串 3258。实测（固件 03.12.y2 = 本代码加测试日志；SanDisk CFexpress 128 GB，C30 FX HE★ 仅 RAW）：开启时 20 秒 316 个 NEF：缓存在 78 张后写满之前为每秒 30 张，之后每秒 13.4 张直到松开快门，存储卡稳定每秒写入 13.2 个 NEF；关闭时 86 个 NEF，与原厂相同。减速部分的照片间隔为 33、67 或 100 毫秒，Turbo RAW 回放播放该部分时快于实际时间。（本条中文由 AI 根据英文原文翻译。）

- **Turbo RAW 回放在关机后与按钮回放时同样只显示真实帧（photo-tools v15，固件 03.12.e3，已在 Z8 机身上测试）。** 记录哪些帧有真实预览的表现在保存在写入该 NEF 的存储卡根目录的 `Z8REVIEW.BIN`（1,264 字节，含校验）中：连拍写完（没有待写的帧且连拍计数归零，或距上次保存已满 1 秒）时保存，开机后在第一次记录或第一次回放查询前读回一次；文件缺失或损坏时回退到固定步长。按钮开始的连拍回放（“开始连拍回放”，例如 Fn1）现在也只显示真实帧并按实际时间播放：该按钮在播放期间每 33 毫秒重复一次并前进一张（0x406339d0 处的跳转），每张真实帧保持其拍摄间隔后跳到下一张真实帧；再次按下按钮暂停／继续，与原厂相同。实测：自动回放与 Fn1（含暂停／继续）在关机重开后均只显示真实帧；`Z8REVIEW.BIN` 与 NEF 的预览逐帧一致（325 帧，44 张真实）。另外，诊断用文件尾代码现在只在设置 `PRECAPTURE_DIAGNOSTIC_FOOTER` 时编译（日常构建从不使用），预拍代码区多出 2.7 KB。（本条中文由 AI 根据英文原文翻译。）

- **Turbo RAW 回放跟随自动 N（photo-tools v14.5，固件 03.12.e1，已在 Z8 机身上测试）。** 写入器把它写入的每个 C15／C20／C30／C60 NEF（文件夹与文件编号、预览是否真实、连拍帧率）记入内存中的环形表（8192 帧，`z8precapture/review_table.inc`，已在电脑上验证）。Turbo RAW 回放据此跳到下一张真实帧（至少相隔 33 毫秒拍摄时间，不越过连拍组），每张显示到下一张真实帧的拍摄间隔；表中没有的帧仍按固定步长。表位于 0x409FEB00–0x409FEFE0 的内存别名中（`z8dxlens` 的窗口上限因此由 0x409FF000 降为 0x409FEB00）。（本条中文由 AI 根据英文原文翻译。）

- **自动 N（photo-tools v14，固件 03.12.a2，已在 Z8 机身上测试）。** 开启 Turbo RAW 时，仅 RAW 的帧在以下情况解码：首帧、最新一帧，或距上一张解码帧至少 N 帧。N 由该帧类型的处理时间、释放模式的帧间隔与写入器实测的每个 NEF 用时自动算出（最多 12），取代固定的 N（FX 5、DX 3、C60 4／3）；C30 FX HE 现在也只解码部分帧。实测（ProGrade CFexpress 4.0 512 GB）：C30 FX HE★ 每次连拍 462 张（v13 为 238），在存储卡自身缓存用尽前每秒写入 30 个 NEF；C30 FX HE 485 张，跟上每秒 30 张（原约 14 张）；C60 DX HE★ 542 张（原 214–266）；C60 DX HE 664 张（原 394–519）。（本条中文由 AI 根据英文原文翻译。）

- **存储卡快速写入（RAW 附加功能，photo-tools v13，固件 03.12.k2，已在 Z8 机身上测试）。** 预拍写入器写入 NEF 期间：CFexpress 插槽的总线限速关闭（原厂对该卡限为每秒 987 MB），根端口与存储卡使用 512 字节数据包（原厂 128 字节），并且在连拍仍有待写帧时跳过文件系统每个文件之后的 NVMe Flush（连拍最后一个 NEF 照常 Flush）。NEF 之间以及其他一切（普通拍摄、回放、视频）保持原厂设置；若在这些设置下写入失败或超过 0.4 秒，限速与数据包修改在重启前关闭。新单元 `z8nvme`（仅照片／RAW 组合，0x40A12000）；RAW 附加功能第七行“存储卡快速写入”，保存在自己的字节 0xA03D732A6 中，默认开启（不含视频功能组时显示）。实测：每个 NEF 的 RAW 数据由每秒 0.99 GB 提高到 1.82 GB；C30 FX HE★ 仅 RAW 每秒 30 张拍摄 238 张，每秒写入 24.2 个 NEF（关闭时 21.0 个，与原厂相同）。（本条中文由 AI 根据英文原文翻译。）

- **RAW 附加功能菜单（照片拍摄菜单，photo-tools v12，固件 03.12.m1，已在 Z8 机身上测试）。** 照片拍摄菜单第 2 行（原厂隐藏的条目 2CAAh）现在是“RAW 附加功能”页面，每个自定义功能一个开关：Turbo RAW、Turbo RAW 回放、C20、DX 镜头：FX 区域、库：释放模式、库：预拍，以及（v13 起，不含视频功能组时）存储卡快速写入。默认与 v11 相同（除 Turbo RAW 沿用其原值外全部开启）。开关保存在设置组 1Eh 的空闲字节 0xA03D732A5 中；C20 与 DX 镜头改为运行时切换（固件映像保留原厂值）。字符串表由 0x40A7C000 移至 0x40A8C000，使四个功能组同时选择时也能放下。（本条中文由 AI 根据英文原文翻译。）

- **Turbo RAW 回放速度（播放菜单）。** “播放菜单 › 连拍回放 › 自动连拍回放选项 › 自动连拍回放速度”新增第五项 **Turbo RAW**（沿用 Turbo RAW 菜单行的标签，选中后该行显示 RAW 图标，不新增字符串）。选中后连拍组按实际时间回放，只显示 Turbo RAW 解码的帧：每次计时器触发前进 N 帧（N 按相机当前的释放模式、影像区域与 RAW 记录推算，与解码时相同：C30 FX HE★ 为 5，DX 为 3，C60 HE★／HE 为 4／3，C20 FX／DX 为 5／3），计时器运行 N 个帧间隔（C30 FX HE★ 每秒 6 张）；对每帧都解码的设置逐帧播放（每秒最多 30 张），C20／C30／C60 以外按“按当前释放模式速度”播放。连拍组的结束为下一个连拍组的第一张之前一张（图像请求 0x5a），在该张执行原厂的连拍结束流程。实现：速度页面（状态 0x275 的行、进入回调、确定动作）、选项页面中的数值图标，以及自动回放计时器（0x4061C898／0x406322DC 的间隔，0x40632310 的移动：先不发通知地把目标的前一张设为当前图像，再由原厂移动一张显示目标）。该选择保存在设置组 1Eh 的空闲字节 0xA03D732A7 中，原厂速度设置 6408h 不变。已在 Z8 机身上测试（固件 03.12.s7，两个 C30 FX HE★ 连拍组：只显示真实预览、按实际时间播放、在每组最后一张停止）。见 [RAW 预拍](docs/raw-precapture.md)。（本条中文由 AI 根据英文原文翻译。）

- **释放模式随照片拍摄菜单库切换。** “扩展菜单库”开启时，释放模式（单张、低速、高速、C20、C30、C60、C120、自拍）与预拍选项（预拍连拍、释放后连拍）保存在每个照片拍摄菜单库（A–D）中，选择该菜单库时恢复（[问题 #41](https://github.com/XinmiaoZhao/NikonFirmwarePatch/issues/41)第 1 项，以及第 2 项中的预拍选项）。没有菜单项；数值保存在设置组 1Eh 的空闲字节中；代码 1,372 字节（`z8relbank/patcher.py`，`prerelease=True`）。已在 Z8 机身上测试（固件 03.12.r2：释放模式；03.12.r4：预拍连拍与释放后连拍）。见[释放模式随照片拍摄菜单库切换](docs/release-mode-banks.md)。（本条中文由 AI 根据英文原文翻译。）

- **C15 改为每秒 20 张并显示为 C20（已在 Z8 机身上测试，固件 03.12.q2）。** v18.0 起由带预拍的 CH 每秒 20 张取代（见上）。传感器帧率保持原厂设置：FX 下以每秒 30 帧运行，每 3 帧取 2 帧作为照片（间隔交替为 33 与 67 毫秒）；DX 下以每秒 60 帧运行，每第 3 帧为照片（间隔 50 毫秒）。取景与对焦保持原厂 C15 的帧率。预拍 0.3／0.5／1 秒保存 6／10／20 帧（原为 5／8／15），开启 Turbo RAW 时仅 RAW 的连拍在 HE 下也只解码部分帧（FX 每第 5 帧、DX 每第 3 帧）。“C15”字样（36 种语言）改为“C20”，拍摄画面与释放模式选择中的图标显示 20（每秒 15 张的高速连拍保留自己的图标）。Z8 机身配高速 CFexpress 卡、FX HE★、预拍 1 秒实测：12.5 秒连拍 251 张，每秒写入 20 个 NEF，缓存未写满。FX HE、DX 以及定时释放后连拍尚未测试。（本条中文由 AI 根据英文原文翻译。）

- **DX 镜头使用 FX 影像区域。** 针对[问题 #45](https://github.com/XinmiaoZhao/NikonFirmwarePatch/issues/45)：`raw-precapture` 现在允许在安装电子 DX 镜头（Z 卡口 DX，或经 FTZ 转接的 F 卡口 DX）时选择 FX（36×24），相当于 D850 的“自动 DX 裁切：关闭”。相机不再自行切换到 DX；需要时请手动选择 DX。照片、视频和延时摄影的“选择图像区域”、8K 与 FX N-RAW／ProRes RAW 视频尺寸、图像区域按钮功能以及 PTP 图像区域设置不再被 DX 镜头锁定。使用 DX 镜头时“图像除尘参照图”仍不可用，镜头仍报告为 DX（EXIF、PTP）。36 处固定字节修改（`z8dxlens/patcher.py`），无新代码；`resources/combinations.json` 中包含 `raw-precapture` 的配置各增加这 36 行。已在 Z8 机身上测试（固件 03.12.d2）。见 [DX 镜头使用 FX 影像区域](docs/dx-lens-fx.md)。（本条中文由 AI 根据英文原文翻译。）

- **C60 RAW。** C60 现在与 C15／C30 相同：预拍历史帧和正式帧按普通“画质”（RAW、RAW+JPEG、JPEG）和“RAW 记录”（HE／HE★）输出，预拍最多 60 帧（每秒 60 帧下 1 秒）。C60 始终记录 DX 区域（5408×3608 NEF，与 C15／C30 的 DX 文件相同）。已在 Z8 机身上测试（固件 03.12.q1 与 03.12.v9，启用部分解码时每秒 60.0 帧，HE★ 每次连拍 214–266 张）；本构建每帧都解码（固件 03.12.u1）：HE★ 每秒 59.9 帧下一次连拍 201 张后缓存写满，每秒写入 20 个 NEF。C120 RAW 仍不支持。（本条中文由 AI 根据英文原文翻译。）

- **Turbo RAW（照片拍摄菜单）。** 新增开关行，位于“照片拍摄菜单”第三行（“扩展菜单库”之下，即原厂隐藏的条目 2CAAh），外观与“长时间曝光降噪”相同，默认关闭。开启后仅 RAW 连拍只解码部分帧：C30 的 HE★ 与 C20 的 HE／HE★（FX 每 5 帧、DX 每 3 帧）与 C60（HE★ 每 4 帧、HE 每 3 帧），另加首帧和最新一帧；其余帧写入生成的灰色预览，并跳过主 JPEG 编码与显像处理，因此连拍更长（同一代码在 Z8 机身上实测，固件 03.12.v9：C30 FX HE★ 每次连拍约 128 张、每秒 20.5 个 NEF；C60 HE★ 214–266 张）。关闭时每帧都解码（固件 03.12.u1 的行为）。设置保存在设置组 1Eh 中设置 1E50h（1 字节）之后的空闲字节中，随该组保存：0 = 从未设置（按关闭处理），1 = 关，2 = 开。菜单只有一行说明，因为全部功能组同时选择时共享文本区只剩约 3.9 KiB。新增字符串 3250–3251；`z8patch/contract.py` 相应调整：`raw-precapture` 现在总有语言表，复制边界覆盖它们。已在 Z8 机身上测试（固件 03.12.t1，仅 RAW HE★）：开关可切换，关机及取出电池后保持；开启时 C30 FX 每次连拍 129 张、每秒 20.4 个 NEF，C60 DX 267 张、每秒 31.3 个；关闭时 73 张与 203 张，所有预览均为真实图像。（本条中文由 AI 根据英文原文翻译。）

### 修改与修复

- **RAW 记录菜单单元移至预拍代码区末尾。** `raw-precapture` 的 RAW 记录菜单单元（312 字节）由 0x409F9000 移至 0x409FF000，预拍单元可使用 0x409F0000–0x409FF000；菜单行为不变，其 C 档判断另含 C60（C60 RAW 见下）。（本条中文由 AI 根据英文原文翻译。）
- **预拍 NEF 文件头。** 针对[问题 #23](https://github.com/XinmiaoZhao/NikonFirmwarePatch/issues/23)、[#27](https://github.com/XinmiaoZhao/NikonFirmwarePatch/issues/27)：机身自带的 NEF 读取器要求 IFD0 的 SubIFDs 恰好六项且后三项偏移非零，旧文件头只写三项（回退路径两项），因此“NEF（RAW）处理”提示“无法编辑照片”。现在始终写六个 SubIFD，SubIFD3–5 采用原厂无图像时的空占位。
- **与原厂 NEF 标签表对齐。** 新增 NEFInfo 块 0x05–0x07、0x0C、0x10–0x13（由原厂写入函数生成）和 MakerNote 0x0046、0x008C、0x00A4；不再从 JPEG 头带入 IFD0 0x013E／0x013F／0x0211、Exif 0xA500 与 MakerNote 0x0050。
- **RAW-only 预拍的连拍起始文件编号。** NEF 头由原厂为 JPEG 计划生成的文件头构建，因此 MakerNote 0x0056 的连拍起始编号为 JPG 类型，指向 RAW-only 下被取消的 JPEG。仅写 NEF 时，现将该编号的类型改为 NEF；原厂写入器完成时用于回放文件列表的 M+0x118／+0x11C 在写入期间同样给出 NEF 类型，写完后恢复。只修改通过原厂校验的编号；同卡 RAW+JPEG 不变。
- **RAW-only 连拍的回放连拍组图标。** RAW-only 时 NEF 写完后会取消该帧的 JPEG 成员，取消操作按数据库刷新回放列表中的条目，而数据库不含连拍字段，因此连拍组图标要到重新插卡后才显示（分组与翻组正常）。现在取消后按原厂写入器完成时的方式（0x406cd6bc–0x406cd75c）再次发送该 NEF 的“文件已写入”事件，带 NEF 类型的起始编号与连拍序号；只用于卡 1／2 上的连拍帧，不写卡。
- **C15／C30 连拍的 NEF 写入加速（固件 03.12.f1 实测）。** 旧 NEF 把 VGA、FHD 和整幅预览紧接排列在未对齐的文件偏移上；约四分之三的 NEF 在原厂写入器中要多用约 0.13 秒，RAW 帧每秒只能写入 5–6 张，缓存很快写满。现在 NEF 各部分与原厂 NEF 一样从 512 字节边界开始（在 MakerNote 范围内及预览之间补零）；图像数据不变，文件大小不变或增加 4 KB（RAW 数据仍从 4 KB 边界开始）。Z8 机身配 CFexpress 卡、仅 RAW 实测：C30 HE 由 134 张增至 184 张（每秒 6.4 → 14.3 个 NEF），C30 HE★ 66 → 74 张，C15 HE★ 90 → 130 张；C15 HE 每秒写入 14.4 个 NEF（拍摄 15 张／秒），一次连拍 412 张。剩余的限制是相机对缓存中每帧的解码（每秒约 245 MB 压缩 RAW），见已知问题。（本条中文由 AI 根据英文原文翻译。）
- **预拍 NEF 可在机内执行 NEF（RAW）处理（已在 Z8 机身上测试，固件 03.12.v9）。** 预拍 NEF 的 MakerNote 0x0034（快门模式）沿用高速连拍 JPEG 文件头中的 0x60（电子快门，高速），原厂固件从不把该值写入 NEF；“润饰 › NEF（RAW）处理”遇到该值会使相机重启（只改该值的普通 Z8 NEF 同样如此）。现在写入普通 Z8 NEF 的 0x10（电子快门）。预拍 NEF 现可在机内处理。用早期构建拍摄的文件仍带 0x60。（本条中文由 AI 根据英文原文翻译。）

### English

Changes of the Born2Ski branch `feature/raw-extras-menu` (photo-tools v18.0, firmware 03.12.i6, tag `photo-tools-v18.0`; every version is tagged, `photo-tools-v11.0` to `photo-tools-v18.0`) on top of v0.5.0: the pre-capture changes offered upstream (PR #61), plus C20, release mode per photo shooting menu bank, FX image area with DX lenses, Turbo RAW review, the RAW extras menu, Fast card writes, Auto N, series playback with the button, Continue when buffer full, a faster C30 DX sensor, Fast card writes in CH, pre-capture from the half-press and C20 as CH 20 with that pre-capture. The features of firmware 03.12.i6 (`still-photo-tools` + `raw-precapture`) were tested on a Z8 (Continue when buffer full as 03.12.y2, the faster C30 DX sensor as 03.12.z2, Fast card writes in CH as 03.12.f2, pre-capture in CH as 03.12.j4 and 03.12.j8, and the new C20 as 03.12.i7, each the same code with a test log; 03.12.i6 itself in an everyday check). The pre-capture, RAW recording menu and z8nvme units and the combination recipes were regenerated with Apple clang 21.0.0 (clang-2100.4.1.1). To build, copy this branch over an extracted v0.5.0 toolkit (the other prebuilt units are unchanged), run `python tools/build_precapture_unit.py` to compile and check the three units, then build in the default prebuilt mode.

**Added**

- **C20 is CH 20 with pre-capture; CH is stock again (RAW extras, photo-tools v18.0, firmware 03.12.i6, tested on a Z8).** With the RAW extras row C20 On, C20 (the C15 position) now runs a CH burst at 20 fps with the half-press pre-capture of v17.4: Pre-release burst 0.3, 0.5 or 1 s, PRE icon, quiet until the first full press, stops 60 s after the half-press, deferred flushes with Fast card writes On. The photos are an even 50 ms apart in FX too (the former C20 took 2 of every 3 sensor frames, 33/67 ms). CH is stock at every CH speed (no pre-capture, no PRE icon); C20 always runs at 20 fps and leaves the CH speed (custom setting d1) alone. The row "Pre-capture on CH20" is gone; C20 Off gives stock C15. Release-mode banks keep C20. The title of the RAW extras page shows the version ("RAW extras 18.0"). Stored as CH plus bit 6 of byte 0xA03D732A5; hooks in the settings service (rule, store), the UI's setting reads, the effective CH speed and the release-mode button's dial steps, each of which goes straight to the stock function for every other setting. Only in builds without the video groups (with them C20 stays C15 at 20 photos per second). After an update from v17.4 with C20 selected, choose a release mode once. Measured (ProGrade CFexpress, FX HE★ RAW only, firmware 03.12.i7 = this code with a test log): C20 bursts at 50.1 ms per photo with no missing number, CH at 10 and 20 fps with nothing at the half-press, C20 Off/On, banks and power off/on as expected, 118 NEFs pass check_nef; firmware 03.12.i6 passed an everyday check.

- **Pre-capture in CH from the half-press (RAW extras, photo-tools v17.4, firmware 03.12.j9, tested on a Z8).** From v18.0 it runs in C20 and CH is stock (see above). With release mode CH, Pre-release burst 0.3, 0.5 or 1 s and the new RAW extras row "Pre-capture on CH20" On (the default), the half-press starts a normal CH burst and letting go of it ends the burst. The full press only decides what goes to the card: frames captured within the pre-release time before a full press, and while it is held, are written; the writer cancels the others. Several full presses inside one half-press each keep their frames (up to 32). The burst stops by itself 60 s after the half-press. Before the first full press the stills are quiet (no shutter sound, no release indicator); from the first full press on they sound as in stock CH. The C-mode PRE icon is shown in CH: white when ready, a green dot while buffering, hidden while the full press is held. With Fast card writes On, a CH file's flush waits while a later photo is already taken, and the last kept file of a burst is flushed at once. Pre-release burst None, or the row Off, gives stock CH. Hooks: the shutter-line callbacks (a half-press release counts only after the next EX switch report), the CSC event handler, the shot sound, the release indicator and the icon state; nothing acts before the first real half-press of a power-on session. The row is stored as bit 2 of byte 0xA03D732A6 (set = Off); new string 3259. Tested (ProGrade CFexpress, CH 20 fps FX HE★ RAW only): firmware 03.12.j4 (v17.1 with a test log): Fast card writes On 17.9 NEFs/s against 15.3 NEFs/s Off, no frame written outside its window, the kept frames reach back 482 ms before the press at 0.5 s and 994 ms at 1 s; firmware 03.12.j8 (v17.3b with a test log): 10 half-press sessions, 142 frames written and 186 cancelled with 0 mismatches, 344 quiet and 176 sounded stills, 203 NEFs pass check_nef, no hang; firmware 03.12.j9: everyday check passed (a 70 s half-press stops at 60 s, a full press after 40 s, stock CH, S, C20, CL).

- **Fast card writes in CH (RAW extras, photo-tools v16.3, firmware 03.12.f3, tested on a Z8).** With release mode CH, every file the writer task writes for a non-pre-capture job is marked for z8nvme like a pre-capture NEF (1 begin with the file id, 2 written, 6 done): while Fast card writes is On, the bus rate limiter is off and packets are 512 bytes during the file; there is no "more frames" marker, so the per-file flush stays. CL is unchanged (at most 10 fps; the stock writer keeps up). Measured (firmware 03.12.f2 = this code with an NVMe test log; ProGrade CFexpress, CH 20 FX HE★ RAW only): 16.6 and 16.8 NEFs/s with Fast card writes On against 14.9 NEFs/s Off (+12 %), the buffer never full, 358 NEFs pass check_nef, no card errors.

- **Faster sensor in C30 DX bursts (photo-tools v16.1, firmware 03.12.z3, tested on a Z8).** One hook on the live-view rate decision's common store path (0x40f2ad34): while a C15/C20/C30/C60 sequence runs, the decision returns 120 fps for C30, C60 and C15/C20 DX and 60 fps for C15/C20 FX; the stock photo-frame selector divides by the rate index in use, so the photo rates stay. The camera caps the applied rate per readout (FX 30 fps, DX 60 fps, C120 120 fps), so the net change is C30 with the DX image area: the sensor runs at 60 instead of 30 fps during the burst (twice the AF readings) and photos stay at 30 per second. Tested (firmware 03.12.z2 = this code with a test log): C30 DX sensor at 60 fps with photos at an even 30 per second; C30 FX, C20, C60 and C120 unchanged; 160 NEFs and 126 C120 JPEGs pass check_nef, no freeze.

- **Continue when buffer full (RAW extras, photo-tools v16, firmware 03.12.y3, tested on a Z8).** With RAW in Image quality, a C15/C20/C30/C60 burst no longer stops when the buffer is full: frames without room are not taken (as C15 skips sensor frames) and a photo is taken on the first frame after the writer frees room, so the burst goes on at the card's pace until the shutter is released, like stock CH. A full card still ends the burst; JPEG-only bursts are unchanged. Stock ends the burst in the frame handler's burst state (0x40f80608) when the free frames are at most the photos not yet submitted, or when flag 0x55 ("no free frame", set by the pool event handler) or 0x56 is set; three hooks keep the count and these two flags from ending it and make frames without room non-photos. New RAW extras row "Continue when buffer full", On by default, stored as bit 1 of byte 0xA03D732A6 (set = Off; bit 0 stays Fast card writes); Fast card writes moves to the last row. New string 3258. Tested (firmware 03.12.y2 = this code with a test log; SanDisk CFexpress 128 GB, C30 FX HE★ RAW only): On, 316 NEFs over 20 s: 30 fps until the buffer filled after 78 frames, then 13.4 photos per second until release, with the card writing a steady 13.2 NEFs per second; Off, 86 NEFs, as stock. In the slowed part the photos are 33, 67 or 100 ms apart, and Turbo RAW review plays that part faster than real time.

- **Turbo RAW review after power off/on and with the button (photo-tools v15, firmware 03.12.e3, tested on a Z8).** The table of which frames have real previews is now saved to `Z8REVIEW.BIN` (1,264 bytes, with a checksum) in the root of the card the NEF went to: when a burst has been written (no frames waiting and the burst count back to 0, or a second since the last save). After power-on it is read back once, before the first recording or the first review lookup; a missing or damaged file falls back to the fixed steps. Series playback started with the button ("Start series playback", e.g. Fn1) now also shows only the real frames in real time: the button handler repeats every 33 ms while it plays and moves by one (the branch at 0x406339d0); each real frame is held for its capture interval and the move then goes to the next real frame. The button again pauses and resumes, as stock. Tested: auto playback and Fn1 (with pause and resume) show only real frames, also after power off/on; `Z8REVIEW.BIN` matched the NEFs' previews frame by frame (325 frames, 44 real). Also: the diagnostic footer code is now compiled only with `PRECAPTURE_DIAGNOSTIC_FOOTER` set (everyday builds never use it), which frees 2.7 KB in the pre-capture code area.

- **Turbo RAW review follows Auto N (photo-tools v14.5, firmware 03.12.e1, tested on a Z8).** The writer records every C15/C20/C30/C60 NEF it writes (folder and file number, real or gray previews, burst rate) in a RAM ring of 8192 frames (`z8precapture/review_table.inc`, checked on the host). Turbo RAW review steps to the next real frame (at least 33 ms of capture time on, within the series) and shows each for the capture interval to the next real one; frames not in the table keep the fixed steps. The table lives in the RAM alias of 0x409FEB00–0x409FEFE0 (so the `z8dxlens` window now ends at 0x409FEB00 instead of 0x409FF000).

- **Auto N (photo-tools v14, firmware 03.12.a2, tested on a Z8).** With Turbo RAW On, a RAW-only frame is decoded when it is the first, the newest or at least N frames after the last decoded one. N is worked out per frame from the frame type's processing time, the release mode's frame interval and the writer's measured time per NEF (at most 12), replacing the fixed N (FX 5, DX 3, C60 4/3); C30 FX HE is now partially decoded too. Measured with a ProGrade CFexpress 4.0 512 GB card: C30 FX HE★ 462 frames per burst (v13: 238), 30 NEFs written per second until the card's own buffer was used up; C30 FX HE 485 frames, keeping up at 30 fps (was about 14); C60 DX HE★ 542 frames (was 214–266); C60 DX HE 664 (was 394–519).

- **Fast card writes (RAW extras, photo-tools v13, firmware 03.12.k2, tested on a Z8).** While the pre-capture writer writes a NEF: the CFexpress slot's bus rate limiter is off (stock limits this card to 987 MB/s), root port and card use 512-byte packets (stock 128), and the NVMe Flush the file system sends after each file is skipped while more frames of the burst are waiting (the burst's last NEF flushes as usual). Between NEFs and for everything else (other shooting, playback, video) the settings are stock; a write that fails or takes over 0.4 s with these settings turns the limiter and packet changes off until the camera restarts. New unit `z8nvme` (photo/RAW selections only, 0x40A12000); RAW extras seventh row "Fast card writes", in its own byte 0xA03D732A6, On by default (shown without the video groups). Measured: RAW data per NEF 0.99 → 1.82 GB/s; C30 FX HE★ RAW-only 238 frames at 30 fps, written at 24.2 NEFs per second (Off: 21.0, as stock).

- **RAW extras menu (Photo shooting menu, photo-tools v12, firmware 03.12.m1, tested on a Z8).** Row 2 of the Photo shooting menu (the stock hidden item 2CAAh) is now "RAW extras", a page with one switch per custom feature: Turbo RAW, Turbo RAW review, C20, DX lens: FX area, Bank: release mode, Bank: pre-release, and (from v13, without the video groups) Fast card writes. Defaults match v11 (all On; Turbo RAW keeps its earlier value). The switches are kept in the spare saved byte 0xA03D732A5 of settings group 1Eh; C20 and the DX lens change are now switched at run time (the image keeps the stock values). The string tables move from 0x40A7C000 to 0x40A8C000 so that all four groups still fit.

- **Turbo RAW review (Playback menu).** Playback menu › Series playback › Auto series playback options › Auto series playback speed gets a fifth choice, **Turbo RAW** (the Turbo RAW row's label; the speed row then shows a RAW icon; no new strings). A series then plays back in real time and shows only the frames Turbo RAW decoded: each tick of the auto playback timer moves N frames (from the camera's current release mode, image area and RAW recording, as the decoder chose them: 5 for C30 FX HE★, 3 for DX, 4/3 for C60 HE★/HE, 5/3 for C20 FX/DX), and the timer runs N frame intervals (6 per second for C30 FX HE★); settings that decode every frame play every frame (at most 30 per second), and outside C20/C30/C60 it plays like At current release mode speed. A series ends on the image before the next series' first image (image request 0x5a), where the stock series end sequence runs. Hooks: the speed page (state 0x275: rows, entry callback, OK action), the value icon on the options page, and the auto playback timer (interval at 0x4061C898/0x406322DC; the move at 0x40632310 sets the frame before the target as the shown image without the property notification, then the stock move by one shows the target). The choice is a spare saved byte of settings group 1Eh (0xA03D732A7); the stock speed setting 6408h is not changed. Tested on a Z8 (firmware 03.12.s7, two C30 FX HE★ series: only real previews, real-time pace, stops on each series' last frame). See [RAW pre-capture](docs/raw-precapture.md#english).

- **Release mode per photo shooting menu bank.** With Extended menu banks On, the release mode (S, CL, CH, C20, C30, C60, C120, self-timer) and the Pre-Release Capture options (pre-release and post-release burst) are stored in each photo shooting menu bank (A–D) and restored when the bank is selected ([issue #41](https://github.com/XinmiaoZhao/NikonFirmwarePatch/issues/41) item 1, and the pre-release part of item 2). No menu item; the values are kept in spare saved bytes of settings group 1Eh; 1,372 bytes of code (`z8relbank/patcher.py`, `prerelease=True`). Tested on a Z8 (firmware 03.12.r2: release mode; 03.12.r4: pre-release and post-release burst). See [release mode per photo shooting menu bank](docs/release-mode-banks.md#english).

- **C15 takes 20 photos per second and is shown as C20 (tested on a Z8, firmware 03.12.q2).** Replaced in v18.0 by C20 = CH 20 with pre-capture (see above). The sensor rate stays stock: 30 fps in FX, where 2 of every 3 frames become photos (alternately 33 and 67 ms apart), and 60 fps in DX, where every 3rd frame does (50 ms apart); viewfinder and AF keep stock C15's rates. Pre-release keeps 6/10/20 frames for 0.3/0.5/1 s (stock 5/8/15), and with Turbo RAW on, RAW-only bursts decode only some frames with HE as well (every 5th in FX, every 3rd in DX). The "C15" label (36 languages) reads "C20", and the release-mode icon in the shooting display and the release-mode selection shows 20 instead of 15 (CH at 15 fps keeps its icon). Measured on a Z8 with a fast CFexpress card, FX HE★ with 1 s pre-release: 251 frames over 12.5 s, written at 20 NEFs per second without filling the buffer. FX HE, DX and a timed post-release burst have not been tested yet.

- **FX image area with DX lenses.** For [issue #45](https://github.com/XinmiaoZhao/NikonFirmwarePatch/issues/45): `raw-precapture` now lets you choose FX (36×24) with an electronic DX lens attached (Z-mount DX, or F-mount DX on the FTZ), like "Auto DX crop: Off" on the D850. The camera no longer switches to DX by itself; select DX when you want it. The photo, video and time-lapse "Choose image area" items, the 8K and FX N-RAW/ProRes RAW video sizes, the image-area button functions and the PTP image-area settings are no longer locked by a DX lens. Image Dust Off ref photo stays unavailable with DX lenses, and the lens is still reported as DX (EXIF, PTP). 36 fixed byte edits (`z8dxlens/patcher.py`), no new code; in `resources/combinations.json` every profile that includes `raw-precapture` gains these 36 rows. Tested on a Z8 (firmware 03.12.d2). See [FX image area with DX lenses](docs/dx-lens-fx.md#english).

- **C60 with RAW.** C60 now works like C15/C30: history and post-release frames follow ordinary Image quality (RAW, RAW+JPEG, JPEG) and RAW recording (HE/HE★), with up to 60 pre-release frames (1 s at 60 fps). C60 always records the DX area (5408×3608 NEFs, the same files as DX in C15/C30). Tested on a Z8 (firmware 03.12.q1 and 03.12.v9, with partial decoding on: 60.0 fps, HE★ 214–266 frames per burst); this build decodes every frame (firmware 03.12.u1): HE★ 201 frames at 59.9 fps until the buffer is full, 20 NEFs written per second. C120 RAW is still unsupported.

- **Turbo RAW (Photo shooting menu).** A new switch row, the third row of the Photo shooting menu (below Extended menu banks; the stock hidden item 2CAAh), drawn like Long exposure NR, Off by default. On, RAW-only bursts decode only some frames: HE★ in C30 and HE/HE★ in C20 (FX every 5th, DX every 3rd frame) and C60 (HE★ every 4th, HE every 3rd), plus the first and the newest frame; the other frames get generated gray previews and skip the main JPEG encode and development, so bursts last longer (the same code measured on a Z8 with firmware 03.12.v9: C30 FX HE★ about 128 frames per burst at 20.5 NEFs per second; C60 HE★ 214–266 frames). Off, every frame is decoded (the behaviour of firmware 03.12.u1). The value is kept in the spare byte after setting 1E50h (one byte) in settings group 1Eh and saved with the group: 0 = never set (treated as Off), 1 = Off, 2 = On. The row has one line of help, because the shared text area has about 3.9 KiB left with every group selected. New strings 3250–3251; `z8patch/contract.py` follows: `raw-precapture` now always has language tables, and the copy boundary covers them. Tested on a Z8 (firmware 03.12.t1, RAW-only HE★): the switch toggles and is kept after power-off and battery removal; On, C30 FX ran 129 frames per burst at 20.4 NEFs per second and C60 DX 267 at 31.3; Off, 73 and 203 frames, every preview real.

**Changed and fixed**

- **RAW recording menu unit moved to the end of the pre-capture cave.** The `raw-precapture` RAW recording menu unit (312 bytes) moves from 0x409F9000 to 0x409FF000, so the pre-capture unit may use 0x409F0000–0x409FF000; the menu behaves as before, and its C-mode test also covers C60 (see C60 RAW below).
- **Pre-capture NEF header.** For [issue #23](https://github.com/XinmiaoZhao/NikonFirmwarePatch/issues/23) and [#27](https://github.com/XinmiaoZhao/NikonFirmwarePatch/issues/27): the camera's own NEF reader requires exactly six SubIFDs in IFD0 with non-zero offsets for the last three. The previous header wrote three (two on the fallback path), so Retouch › NEF (RAW) processing reported “Unable to edit picture”. Six are now always written; SubIFD3–5 are the empty placeholders stock firmware writes when a frame has no such image.
- **Stock NEF tag lists.** Adds NEFInfo blocks 0x05–0x07, 0x0C, 0x10–0x13 (produced by the stock writer functions) and MakerNote 0x0046, 0x008C, 0x00A4. IFD0 0x013E/0x013F/0x0211, Exif 0xA500 and MakerNote 0x0050 are no longer carried over from the JPEG header.
- **Burst-start file ID in RAW-only pre-capture.** The NEF header is built from the header the camera made for the JPEG plan, so MakerNote 0x0056 carried a JPG-typed burst-start ID pointing at a JPEG that RAW-only cancels. When a card gets only the NEF, the ID now has the NEF type. The stock writer's completion, which re-reads M+0x118/+0x11C for the playback file list, sees the same NEF-typed ID during the write, and the word is restored afterwards. Only IDs the stock validator accepts are changed; RAW+JPEG on one card is unchanged.
- **Series symbol in playback for RAW-only bursts.** In RAW-only, the frame's JPEG member is cancelled after the NEF is written. The cancel refreshes the playback-list entry from the database, which has no series fields, so the series symbol appeared only after the card was reloaded (grouping and group navigation already worked). After the cancel, the NEF's "file written" event is now sent again, built as the stock writer's completion builds it (0x406cd6bc–0x406cd75c), with the NEF-typed start ID and the shot number. This applies only to series frames on card 1 or 2 and writes nothing to the card.
- **Faster NEF writing in C15/C30 bursts (tested on a Z8, firmware 03.12.f1).** The NEF placed the VGA, FHD and full-size previews back to back at unaligned file offsets. For about three of every four NEFs the stock writer took about 0.13 s longer, so RAW frames reached the card at only 5–6 per second and the buffer filled quickly. Every part of the NEF now starts on a 512-byte boundary, as in stock NEFs (zero padding inside the MakerNote's range and between the previews); the image data is unchanged and a file is the same size or 4 KB larger (the RAW data still starts on a 4 KB boundary). Measured on a Z8 with a CFexpress card, RAW-only: C30 HE 134 → 184 frames (6.4 → 14.3 NEFs per second), C30 HE★ 66 → 74, C15 HE★ 90 → 130; C15 HE writes 14.4 NEFs per second against 15 frames per second and ran 412 frames in one burst. The remaining limit is the camera's decode of each buffered frame (about 245 MB of compressed RAW per second); see the known issues.
- **In-camera NEF (RAW) processing of pre-capture NEFs (tested on a Z8, firmware 03.12.v9).** Pre-capture NEFs carried MakerNote 0x0034 (ShutterMode) = 0x60 (electronic, high speed) from the high-speed frame capture's JPEG header, a value stock firmware never writes into a NEF; Retouch › NEF (RAW) processing restarts the camera when it meets it (a normal Z8 NEF with only this value changed does too). The NEF now carries 0x10 (electronic), as a normal Z8 NEF does. Pre-capture NEFs now process in camera. Files recorded with earlier builds still carry 0x60.

## [v0.5.0](https://github.com/XinmiaoZhao/NikonFirmwarePatch/releases/tag/v0.5.0) — 四组补丁重新分组 / Regrouped feature set

2026-11-21 发布。以下变化相对于 v0.4.0。

### 新增

- **N-RAW 4.1K 3:2。** N-RAW 3:2 改为独立的视频文件类型“N-RAW 12位 3:2(NEV)”，带专用的 10 项画面尺寸列表和取景画幅标志。除原有 8.3K 30／25／24p 外，新增 4.1K（4128×2752）120／100／60／50／30／25／24p；4.1K 30／25／24p 由 8280×5520 全幅读出按 2:1 过采样。列表中的 `[FX 3:2]` 改为 `[FX]`。
- **SDR HEIF。** “色调模式”的 SDR 行可选 JPEG 或 HEIF，普通照片无需切换 HLG 即可保存 10 位 `.HIF`；照片菜单显示 SDR-J／SDR-H。颜色与同场 JPEG 一致，sRGB 与 Adobe RGB 均可用。
- **照片裁切比例。** “选择图像区域”新增 4:3、2.39:1 和 65:24（XPan），取景、JPEG／HEIF 与 NEF 均按比例裁切，L／M／S 各有对应尺寸。照片拍摄菜单、i 菜单和指定的 Fn 键（按住并转动拨盘）都可选择七种画幅。
- **Mac app。** 新增图形界面的 Z8 补丁构建器（Apple 芯片，macOS 14 或更高），内置同一版工具包，按顺序完成输入检查、构建、独立核验和读回校验，界面有简体中文、繁體中文和英文。见 [Mac app 说明](docs/macos-app.md)。

### 修改与修复

- **分组。** 构建选项改为 `video-recording`、`log-colour`、`still-photo-tools`、`raw-precapture`。原 `framing` 与 `video-quality` 合并为视频录制；原 `photo-tools` 拆为照片工具和 RAW 预拍，只装预拍时不再附带像素位移合成。v0.4.0 的组名会被拒绝。
- **像素位移页面。** 改用原厂菜单的按键、可点按底栏（MENU 取消／OK 确定）和字形宽度；左键与 MENU 一样返回，确认页取消回到列表，有损压缩的组提示“仅支持无损压缩”。合成引擎不变。
- **ProRes 文件类型名称。** 装入视频录制组后，ProRes 行显示“ProRes 422 10位(MOV)”，文件类型帮助的标题相应改为 ProRes 422。
- **高速画面捕捉的照片格式。** 在 C15、C30、C60、C120 中，压缩照片临时使用 JPEG，HEIF 禁用；C15/C30 中无损压缩选项禁用，保存的无损按高效率★记录。回到普通释放模式即恢复当前菜单库的偏好。
- **Adobe RGB JPEG。** 安装照片工具后，Adobe RGB 的 SDR JPEG 嵌入 Nikon Adobe RGB ICC，macOS 预览、小米相册等软件因此按 Adobe RGB 显示。
- **分发。** 工具包只收构建与核验所需的文件和文字说明，带十九份与源码匹配的编译单元。截图、色彩报告与数据和 macOS app 源码只留在仓库中。

### English

Released 2026-11-21. Changes are relative to v0.4.0.

**Added**

- N-RAW 3:2 is now its own movie file type, N-RAW 12-bit 3:2 (NEV), with a ten-entry frame size list and a separate live-view framing mark. Besides 8.3K 30/25/24p it adds 4.1K (4128×2752) at 120/100/60/50/30/25/24p; 4.1K 30/25/24p is oversampled 2:1 from the full 8280×5520 readout. `[FX 3:2]` in the list becomes `[FX]`.
- The SDR row of Tone mode chooses JPEG or HEIF, so ordinary photos can be saved as 10-bit `.HIF` without HLG; the photo menu shows SDR-J or SDR-H. Colours match a same-scene JPEG in sRGB and Adobe RGB.
- Choose image area adds 4:3, 2.39:1 and 65:24 (XPan). Live view, JPEG/HEIF and NEF are cropped, with matching L/M/S sizes. The photo shooting menu, the i menu and an assigned Fn button (hold and turn the dial) all offer the seven areas.
- Z8 Patch Builder, a Mac app for Apple silicon and macOS 14 or later, bundles the same toolkit and runs the input check, build, independent verification and read-back in one pass, in Simplified Chinese, Traditional Chinese and English. See the [Mac app guide](docs/macos-app.md).

**Changed and fixed**

- Build options are now `video-recording`, `log-colour`, `still-photo-tools` and `raw-precapture`. `framing` and `video-quality` merge into video recording; `photo-tools` splits into the still-photo tools and RAW pre-capture, so pre-capture alone no longer brings pixel-shift merge. v0.4.0 group names are rejected.
- The pixel-shift page uses the stock menu keys, a tappable footer (MENU Cancel / OK) and stock glyph widths. The left key goes back like MENU, Cancel on the confirmation page returns to the list, and lossy groups show "Use lossless". The merge engine is unchanged.
- With video recording installed, the ProRes file type row reads "ProRes 422 10-bit (MOV)", and the file type help heading reads ProRes 422.
- In C15, C30, C60 and C120, compressed photos use JPEG and HEIF is disabled; C15/C30 disable the lossless option and record a saved lossless setting as HE★. An ordinary release mode restores the active bank’s preferences.
- With the still-photo tools installed, Adobe RGB SDR JPEGs embed the Nikon Adobe RGB ICC profile, so apps such as macOS Preview and the Xiaomi gallery display them as Adobe RGB.
- The toolkit now carries only the files that build and verify firmware, plus the text guides, with nineteen matching compiled units. Screenshots, the colour report and its data and the macOS app source stay in the repository.

## [v0.4.0](https://github.com/XinmiaoZhao/NikonFirmwarePatch/releases/tag/v0.4.0) — 四组补丁 / Four feature groups

2026-11-10 发布。以下变化相对于上一公开功能系列 v0.3.0／v0.3.0-r1。v0.4.0 的源码、九份预编译补丁单元和固件补丁与预发布版 v0.4.0-rc.2 相同，只更新版本标注和下载链接；RC2 补全了 README 使用说明、致谢和模拟器截图，固件补丁与 RC1 相同。

### 新增

- **构建选项。** 可独立选择画幅、视频品质、Log 色彩和照片工具，或从原厂 C 3.11 一次构建任意非空组合，共 15 种。分别使用 `framing`、`video-quality`、`log-colour`、`photo-tools`；原来的四个 CLI 名称仅适用于对应旧工具包。
- **反挤压监看。** 画幅组新增关闭及 1.25× 至 2.00× 共七种校正倍率；按视频菜单库保存，用于取景、放大导航和回放，录像保留原始像素比例。开放门和 N-RAW 四档画质仍归同一组。
- **H.265 码率。** 视频品质组提供原厂标称码率的 100%、60%、45%、30%、20%，菜单可显示当前模式的目标 Mbps。100% 使用星标。ProRes 的 HQ／422／LT／Proxy 继续按菜单库保存，新增 HQ 星标。
- **Log 录像与监看。** 视频菜单可选 N-Log／BT.2020、S-Log3／S-Gamut3.Cine、Log3G10／REDWideGamutRGB。两种新增 Log 使用实拍标定的线性矩阵与色度补偿，具有对应的图标、片段名称和显示辅助。
- **DX RAW 预拍。** 照片工具扩展 C15/C30 的 DX 输出，保留完整 DX 预览，并按所选画质写出 RAW 或 RAW+JPEG。FX 和 DX 的无损选项在预拍时回退为 HE★。
- **后期与复核。** 增加中英文色彩报告、实拍／模拟色差图、两套机内监看表的来源、Resolve／Final Cut Pro 输入设置，以及供后期使用的 65³ F LUT。

### 修改与修复

- **像素位移组识别。** 修复[问题 #17](https://github.com/XinmiaoZhao/NikonFirmwarePatch/issues/17)。扫描器按文件类型、卡槽、文件夹和起始编号分别读取组身份；过去从 0001、2049 等之外的编号起拍时，完整组可能在列表中消失。现在无需重置文件编号，同一文件夹连续多组、跨 DSC_9999 边界和副卡组也可识别。常规完整性、曝光及位移检查仍然生效。
- **N-RAW 代理回放。** 详情页名称与显示辅助根据片段自己的 Log 名称选择。机身实测覆盖旧录与新录素材；回取景时恢复录像菜单选择。保留 RAW 本体的原厂色调分类，便于后期按 RAW 解码。
- **显示几何。** 反挤压状态下同步调整 AF 框、亮起的 AF 点与触控映射。影片回放按当前反挤压倍率显示。
- **视频菜单与编码。** ProRes 和 H.265 的星标按格式分流；离开 H.265 模式时，码率行显示百分比。调整 H.265 保护计时，避免部分 4K50/60 模式选 60% 后意外变成全帧内编码。
- **组合与分发。** 四组共享菜单布局、语言资源及菜单库字段复制。完整 toolkit 提供九份与源码匹配的编译单元。Windows CI 使用经哈希验证的发行 ZIP 构建固件，并将全选输出与提供的参考哈希比较。

### English

Released 2026-11-10. Changes are relative to the previous public series, v0.3.0/v0.3.0-r1. The source, nine compiled patch units and firmware patches of v0.4.0 match pre-release v0.4.0-rc.2; only version labels and download links changed.

**Added**

- Choose any of four build groups from stock Z8 C 3.11. The CLI supports all 15 nonempty combinations and has an interactive selection mode.
- Framing adds seven anamorphic desqueeze factors (1.25× through 2.00×) plus Off. The factor follows the movie bank in live view and is selectable for playback. Open gate and the four N-RAW quality tiers stay together.
- Video quality adds five H.265 bitrate targets (100/60/45/30/20%) and a displayed target in Mbps. The highest H.265 setting and ProRes HQ have format-specific stars.
- Select N-Log, S-Log3 or Log3G10 in the recording menu. Both new Log modes have calibrated recording matrices, chroma compensation, clip labels, icons and dedicated monitoring transforms.
- C15/C30 RAW pre-capture supports DX geometry and previews as well as FX. Lossless selection produces HE★ in pre-capture.
- The bilingual colour report, measurements, control simulations, grading instructions and optional 65³ F LUT document the capture-to-post workflow.

**Changed and fixed**

- Pixel-shift group discovery now checks the fields in the burst-start word individually. Complete groups can start at any file number, share a folder, roll over DSC_9999 or reside on the secondary card. This fixes the empty-list symptom in [issue #17](https://github.com/XinmiaoZhao/NikonFirmwarePatch/issues/17).
- N-RAW proxy playback selects the label and assist transform from the clip’s own Log name. The tester confirmed both on existing and new recordings. Returning to live view restores the recording selection.
- Desqueeze adjusts lit AF points, AF overlays and touch mapping. ProRes and H.265 share icon resources while keeping format-specific indicators and independent saved settings.
- The H.265 row shows a percentage outside H.265 mode. A protection-timer correction prevents an unintended all-intra pattern in certain 4K50/60 modes at the 60% setting.
- The toolkit bundles nine reviewed compiled units. Windows CI downloads and verifies the release ZIP before building and checking the reference full-selection firmware. RC2 restores the bilingual setup and recovery guidance, contributor credits and emulator gallery; its firmware patches match RC1.

## [v0.3.0-r1](https://github.com/XinmiaoZhao/NikonFirmwarePatch/releases/tag/v0.3.0-r1) — 2026-10-29

- v0.3.0 的第一次主机工具修订，修复 [issue #12](https://github.com/XinmiaoZhao/NikonFirmwarePatch/issues/12)：Windows 的反斜杠路径被误判为源码不匹配。
- 源码身份键统一为 `/`；仍逐字节校验源码与预编译补丁，不改变哈希要求。
- 加入 Windows／POSIX 路径回归、缺失与损坏文件负控，以及 Windows 默认预编译构建检查。
- 四份补丁机器码、15 种组合配方、原厂 C 3.11 输入要求及机内功能均与 v0.3.0 相同。原 v0.3.0 标签与附件保持不变。

English: first host-tool revision of v0.3.0. Fixes Windows source-path comparison by using forward-slash manifest keys, while preserving exact byte/hash checks. Adds cross-platform path regression, integrity negative controls and Windows prebuilt CLI checks. Firmware code, all 15 recipes and the required C 3.11 input are unchanged; the original v0.3.0 tag and assets are retained.

## [v0.3.0](https://github.com/XinmiaoZhao/NikonFirmwarePatch/releases/tag/v0.3.0) — 2026-10-29

- 新增机内像素位移组浏览、选择与 NEFX 合成，支持 4／8／16／32 张无损 NEF 组。
- 新增 FX 3:2 N-RAW 开放门，支持 8.3K 30／25／24p。
- 新增 N-RAW Fine／Basic，形成 High／Fine／Normal／Basic 四档，并提供相应菜单、文件标识与剩余录制时间估算。
- 四个功能选项可独立选择，共 15 种非空组合；ProRes 可与“开放门＋N-RAW”分别构建。
- 改进 RAW 预拍剩余张数：计入 NEF，并随 RAW 压缩、JPEG 档位及 ★ 设置刷新。
- 改进 RAW 预拍的登记拒绝处理：只尝试 JPEG 回退，不再绕过数据库直接写 NEF；后续帧可继续尝试正常 NEF 写入。停止文件机制仍保留。

English: adds in-camera pixel-shift merging, FX 3:2 N-RAW at 8.3K 30/25/24p, four N-RAW quality tiers, and independent selection of four features. Improves pre-capture remaining counts and database-refusal handling; the stop-file mechanism remains in use.

## [v0.2.0](https://github.com/XinmiaoZhao/NikonFirmwarePatch/releases/tag/v0.2.0)

- RAW 连拍／预拍新增 HE★，可在机内“RAW 记录”选择 HE／HE★。
- 移除对 `Z8PRE.CFG` 的依赖，直接使用机内设置；旧配置文件不再读取。
- QUAL／f2、i 菜单和取景画质标识使用普通“画质”设置。
- 完善双卡备份及 RAW／JPEG 分卡规则，每帧使用提交时的主卡槽和副卡槽设置。
- 保留 ProRes 四档与菜单库分别保存功能。

English: adds HE★ RAW capture, removes the CFG dependency, aligns quality controls/displays with the ordinary menu, and extends dual-card routing using the settings stored when each frame is submitted.

## [v0.1.0](https://github.com/XinmiaoZhao/NikonFirmwarePatch/releases/tag/v0.1.0)

- 首次公开面向官方 Nikon Z8 C 3.11 的补丁构建工具。
- 提供 ProRes HQ／Standard／LT／Proxy，支持按拍摄菜单库分别保存。
- 提供 C15／C30 HE RAW 连拍与预拍，使用普通画质菜单选择 RAW／RAW+JPEG／JPEG；NEF 带整幅预览并支持机内回放。
- ProRes 与 RAW 预拍可单独或组合构建。
- 提供源码、预编译补丁工具包和独立固件核验工具。

English: first public release for official Z8 C 3.11, with four ProRes grades, per-bank settings, C15/C30 HE RAW/pre-capture, selectable feature combinations, precompiled patch distribution and independent output verification.
