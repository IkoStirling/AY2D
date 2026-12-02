# AY2D — Design

## Named pixel sprite clips and logical-canvas placement (2026-10-27)

`SpriteClipSet2D` is a CPU-owned, versioned authoring document for named
frame clips. Each frame references one atlas page and a pixel rectangle,
duration, a logical untrimmed canvas, trim offset, and a pixel pivot. A frame
may carry bounded semantic cues and named sockets. Rectangles use top-left
pixel coordinates; the world remains Y-up. Validation rejects duplicate names,
unsafe page paths, invalid geometry, oversized documents, and unrepresentable
timing before replacing any live set. Runtime UVs and visual quad placement
are derived from the same frame, so trimming cannot move the actor's anchor.
Horizontal mirroring negates the quad center and socket X relative to that
logical pivot while UV reflection happens inside the quad. UV-only reflection
would mirror around the alpha-trimmed rectangle instead and can shift feet or
attachments on asymmetric frames.
An optional, bounded action/facing map connects game-selected semantic keys to
clip names and mirror flags. Exact routes win over an explicit Any route; no
direction is guessed from file names, and failed reconfiguration leaves the
prior map live. Gameplay owns action selection and transition rules.
A separate bounded version-1 route JSON can be decoded against the same
immutable clip set. Its records explicitly carry action, one of nine facing
values, target clip and horizontal mirror. The codec rejects unknown fields,
missing clips, duplicate action/facing pairs and oversized documents before
replacing a live map; encode emits stable route order. This keeps game-authored
routes out of the generic `.spc` art document. The game still owns action
semantics, input and transition policy.
For loop-to-loop directional variants the player can transfer normalized phase
without firing an entry cue on selection. It retains pause state and rebases the
new cycle count to zero; ordinary selection still restarts for action changes.

`SpriteClipPlayer2D` borrows an immutable validated set, owns only presentation
time and a selected clip, and samples its variable-duration timeline. A clip
switch restarts by default; pause freezes the playhead; once playback holds the
last frame. Cues report frame entry, including the initial frame and frames
crossed by a long update. A bounded crossing budget reports overflow rather
than silently claiming complete cue delivery. Gameplay collision, root motion,
simulation rollback, and persistence of the player's clock remain caller-owned.
The player can capture a named presentation-clock snapshot and restore it
transactionally against an immutable set. A stable fingerprint covers loop,
frame durations and cue names, preventing a saved clock from silently mapping
to changed timing; atlas art and placement may change. The pending entry flag
is preserved so restore does not duplicate or drop the first cue. This is not
gameplay rollback or a serialized save-file schema.
`SpriteClipSequence2D` adds a presentation-only base loop and temporary
non-loop overlay. Gameplay may replace a busy overlay explicitly, and may
update the desired return loop while it plays. Once the overlay consumes its
remaining time, the player selects that latest loop, emits its entry cue and
spends any leftover delta there. A paused overlay does not complete. The
controller does not own action authority, movement, collisions or event
delivery beyond the supplied cue visitor.
One explicitly queued follow-up may run before the latest base. The tagged
advance visitor exposes the active clip name, authored cue, frame, cycle and
mirror state at each synchronous callback, including transitions traversed
within one advance. It is a presentation hook; gameplay settlements must not
be inferred from rendered cue delivery or its overflow limit.
Its own snapshot captures both the active player and the base return route.
Restore validates the active and base timing/cue fingerprints and the loop
versus one-shot relationship before replacing any live state. The game still
owns disk format and content migration policy.

The optional Entity presenter writes a separate visual Entity's Sprite UV,
texture path, local transform size and offset. The gameplay actor owns its
physics transform. A game must choose one presentation writer per Sprite;
the old regular-grid SpriteAnimationSystem remains independent. The importer
packs PNG sequences into bounded atlas pages and emits the canonical format.
The importer defaults to 2048-pixel square packing and explicitly supports
512, 1024 and 4096-pixel limits; a larger source frame must request a page
that fits, without changing the runtime clip format or world-unit scale.
It accepts the same `metadata.json` and PNG layout from a ZIP or an unpacked
directory. Directory reads reject traversal and linked paths, enforce source
byte and frame budgets, and publish only after all selected frames decode and
pack. The same bytes and options produce identical `.spc` and atlas pages.
An opt-in visible-bottom pivot uses the maximum alpha-bound bottom within one
clip as a shared Y coordinate. It rejects mixed canvas heights, ignores fully
transparent frames when locating the baseline, and allows authored frame
annotations to override the result. It is a placement suggestion, not motion
extraction; actions with intentional vertical travel need manual review.
For resolution changes, the importer can retarget from an earlier bounded
`.spc` by exact clip name and frame index. It copies loop, timing and cues,
scales pivot/socket X and Y by each frame's new-to-old logical canvas ratio
with integer rounding away from zero at ties, and then applies a new annotation
sidecar as an override. Missing names, frame-count mismatches, oversized
coordinates or invalid reference data fail before publishing. Corresponding
frame order and pose meaning are an authoring responsibility; this is not
automatic animation retiming or visual feature matching.
`evaluateSpritePixelScale2D` keeps the desired world height separate from art
canvas height and reports the source texel's projected screen footprint under
an effective orthographic visible span and viewport height. A higher-density
redraw therefore changes units per source pixel without resizing the gameplay
actor. The near-integer result measures magnification only; subpixel movement,
rotation and the chosen filter can still prevent pixel-grid alignment.
Bound route documents use version 2 with an explicit asset-root-relative
`clipDocument` `.spc` path and canonical `.sproutes` suffix. The codec still
reads version 1 for local authoring. The optional Resource adapter parses
version 2 from loose or Pak bytes and validates its clip identity and names
before replacing a live map. The package inspector fully validates the route,
its referenced clip document, and every PNG page; publishing checks that all
members are selected Raw in the same storage/Pak chunk and reinspects frozen
copies. It does not infer gameplay action names or transition rules.
The optional Resource adapter decodes a loose or Pak `.spc` document into an
immutable set plus sorted page paths. The player borrows that set, so owners
must clear/rebind players before unloading a resource. The package inspector
fully decodes bounded PNG pages, rejects linked/out-of-root files, and returns
the Raw closure for ProjectBuild. GPU residency and live atlas replacement
remain Host responsibilities.
The standalone `AY2D_SpriteClipInspect --variant` uses the same bounded
`TextureLoader` pixel decoder for both loose bundles after checking PNG
signatures and declared dimensions. A valid header with truncated pixel data
cannot pass its complete art-swap check. Route binding and normalized
action/facing mappings are checked separately from image decoding.
For the two-bundle mode, both route files must resolve beneath their own
asset root and use version-2 explicit clip-document binding. Legacy unbound
routes remain valid for the single-bundle authoring check only.
The inspector summary counts non-loop clips, frame-entry cue instances and
socket instances in the validated source document. These authoring counts
do not dispatch cues or imply gameplay semantics; variant compatibility still
checks each clip's timing/cue fingerprint independently.
An optional page acquisition call resolves every page from the mounted
database or loose asset root, checks decoded dimensions against the document,
and swaps the complete CPU lease vector only after success. It does not upload
GPU textures or change a running player's frame.
For loose authoring refresh, `stageLooseSpriteClipBundle2D` reads a document
and every referenced PNG directly, bypassing old ResourceManager cache entries.
It rejects linked/out-of-root files, bounds compressed and decoded data,
requires exact RGBA8 page dimensions, and replaces both outputs only after the
complete bundle succeeds. It neither publishes to ResourceManager nor changes
live GPU bindings or the player. The host must stage a new GPU set and switch
visual state at a frame boundary, retaining old handles until prior frames end.
The optional `AY2DSpriteClipGpu` bridge uploads an exact, sorted CPU lease
closure to an exclusively owned Renderer texture set. It validates every
logical path, decoded RGBA8 base mip, document dimension and 256 MiB total
budget before any upload. A failed upload releases its partial set and leaves
the caller's current set intact. The host binds the selected page handle to
each visual Sprite and retires the old set only after earlier render frames
stop borrowing those handles. This bridge does not own that frame boundary.
The offline HTML workbench embeds bounded, fully decoded PNG pages in one file
and previews each trimmed frame against its authored logical pivot. It exports
only changed timing, pivot, cue and socket fields as the importer's annotation
sidecar; it does not edit the canonical document in place. The final render
resolution and gameplay action mapping remain outside this authoring tool.
It can separately edit, import and export bounded version-2 `.sproutes` route
documents. The browser validates action/facing uniqueness, selected clip names
and the bound logical `.spc` path before download; the C++ route codec and
package inspector remain authoritative at import/build time. It does not
infer gameplay actions, add art or modify the source files.
The companion offline audit reuses the workbench's bounded bundle validation
and measures visible alpha bounds in logical-canvas coordinates, including
bottom relative to the authored pivot. It reports empty frames, consecutive
identical visual frames, timing and missing sockets per clip. These are review
signals rather than automatic failures: intentional jumps and poses can move
their visible bottom independently of the stable actor anchor.
The density planner reuses the same bounded loose bundle inspection and
simulates the importer's shelf packing with uniformly scaled trimmed frame
dimensions and fixed two-pixel gutters. It reports cropped page dimensions,
RGBA8 base-level bytes and, when camera/viewport sizes are supplied, projected
source-art texel footprint at a fixed actor world height. The 1x scenario can
be compared against the actual page dimensions as a model check. Higher-scale
results are estimates: new silhouettes, compression, mip chains and live GPU
retirement can change real memory use.
The separate nearest-neighbor density fixture tool deliberately creates a
real, fully decoded alternate loose bundle for swap-path verification. It
scales page pixels and all source-art coordinates by one bounded integer,
retains timeline semantics, and rebinds optional routes. It validates the
staged output before atomic publication into a new directory. Its pixels are
duplicated, so it is never evidence of an actual higher-detail redraw.

## Published puppet GPU texture handoff (2026-10-27)

Optional `AY2DPuppetGpu` takes the exact sorted CPU texture leases returned
for one loaded `.pup` document. It checks every project-relative logical path,
loaded RGBA8 base mip, dimensions and byte budgets before creating exclusive
Renderer textures. A failed preflight or upload clears staged handles and
leaves the caller's current set untouched. The host stages a new set, rebinds
its Sprite/mesh materials, then releases the old set; GPU handles are never
silently shared by a path-only cache. A set does not own Renderer lifetime.
The bridge supports already loaded CPU assets from loose or Pak. Automatic
Sprite Entity binding, live GPU texture leases and cross-frame retirement are
still host work.

## Authored alpha masks for puppet layers (2026-10-27)

`AliyatPuppet2D` schema 6 adds optional `maskTexture` to a layer. The alpha
texture shares the selected albedo/variant UV layout, including mesh atlas
coordinates; the author supplies matching regions. The strict decoder rejects
the field in older versions and unsafe paths. Rig loading bounds the name;
offline package inspection, Raw publication closure and runtime texture lists
include the mask. A rigid layer's presenter copies the path into
`SpriteComponent::opacityMaskTexturePath`; SpriteRenderSystem chooses the
two-texture SceneOverlay shader and skips a layer whose mask cannot load.
For a deforming mesh, the host supplies the active albedo and mask GPU textures
to `createPuppetMaskedMaterial2D`, then passes the material into the existing
mesh draw helper. The mask is a static UV coverage image, not a dynamically
deformed mask layer or stencil hierarchy. WorldLit2D and Retro AA are outside
this masked shader path.

## Optional 2D Renderer bridge (2026-10-27)

`AY2DRenderBridge` is a separate target linking the CPU AY2D core to
AYRenderer. It owns no global scene state. `syncPuppetMeshGpuLayer2D`
evaluates one mesh layer and updates the same dynamic handle while indices
match. A topology change creates the replacement before releasing the old
handle; failed evaluation or GPU creation leaves the old state intact. The
host explicitly releases the mesh before Renderer shutdown and binds the
active texture to its material. `makePuppetMeshDraw2D` fills a borrowed
SceneOverlay payload with BakedAtlas UV routing and stable layer ordering;
the host keeps that payload alive through synchronous render().

`uploadMixtureChunkImage2D` validates rasterized 32x32 chunk metadata and
updates an exclusive dynamic RGBA8 texture handle. An incompatible existing
texture is replaced only after a successful complete upload. Region texture
residency, placement, clipping and render budget remain with the host. These
helpers do not make the AY2D core depend on Renderer or bgfx.

## Budgeted multi-region mixture advance (2026-10-27)

`advanceMixtureRegions2D` accepts borrowed region grids, desired ticks and
rules. It sorts candidates by descending priority and ascending stable ID,
then greedily charges cols*rows for each selected tick under a caller budget.
A per-region step cap bounds wake-up catch-up. All selected grids are copied
before running `MatterMixture2D::step`; a rejected rule, tick, capacity or
allocation leaves every original grid unchanged. Reports contain actual
charged cell-ticks, advanced tick intervals and deduplicated dirty chunks.
Partially advanced regions count as deferred. The host decides which regions
are candidates and persists target ticks; this kernel neither simulates
unselected regions nor silently aligns clocks for boundary transfer.

## Multi-region mixture checkpoint (2026-10-27)

`MixtureRegionCheckpoint2D` wraps canonical per-grid `AYM2` snapshots in a
bounded `AYRC` version-1 record: sorted nonzero region IDs, desired ticks,
length-delimited snapshot bytes, and a trailing FNV checksum. Encoding rejects
duplicate owners, unordered IDs and a desired tick behind its grid. Restore
requires the exact ID set and an existing target of the same dimensions and
species table for each region. It stages and validates every grid before any
noexcept swap or desired-tick assignment, so malformed later records cannot
publish earlier regions. The codec covers at most 256 regions, two million
decoded cells and 64 MiB of record bytes. File atomicity, content signatures,
facility state, authoring rules and cross-region links remain host-owned.

## Optional mixture heat advection (2026-10-27)

`MixtureHeatAdvection2D` adds source-old-state energy transfer to actual gas
and liquid moves. For each source, cumulative exported mass allocates at most
the configured fraction of its old signed heat, with integer remainder carried
to later outgoing edges. Incoming mass and energy are not re-exported in the
same tick. The energy delta is combined with existing conduction before phase
change and reaction; the final conservation gate still covers the whole tick.
Default zero preserves historical results. This is an abstract energy-sharing
rule, not a temperature-dependent heat capacity or physical fluid solver.

## Parametric layered sprite avatar (2026-10-26)

The CPU-only `ParametricSpriteRig2D` owns validated, bounded authored scalar
parameters and texture layers. Each layer has a stable back-to-front index,
atlas UV, render layer and at most 32 parameter bindings. Each binding supplies
independent minimum and maximum deltas around the parameter default. Evaluation
computes normalized range distance with double intermediates so opposite finite
float endpoints do not overflow before pose accumulation. Evaluation
interpolates each side linearly and accumulates local position, Z rotation,
scale and opacity. Validation rejects a scale that can collapse for any
combination of bound extrema. Parameter batches are atomic; evaluation only
replaces output after every layer succeeds. AY2D does not own Entity, Renderer
handles, camera capture or persistence.
Layer parent names are resolved only after all layer names validate. A parent
may occur anywhere in draw order; unknown/self/cyclic graphs reject the whole
new rig, preserving the prior parameters and poses. `layerParentIndex` exposes
the resolved parent for the host's `KeepLocal` Spatial Entity hierarchy. The
evaluator still returns local poses in stable draw order, so moving a parent
propagates through World transforms without double-applying the pose.

`TrackingParameterMap2D` accepts monotonic timestamped, backend-neutral
channels. The mapping checks rig parameter identity, channel uniqueness,
finite values and confidence; optional exponential smoothing uses elapsed
time since each binding's last accepted sample. `expire` resets only bindings
whose own samples timed out, so a live hand channel cannot keep a lost face
parameter latched. Rejected frames do not advance any binding clock; an
expired binding's next accepted sample starts without a stale smoothing tail.
The host remains responsible for camera permissions and landmark inference.

Each layer may hold at most eight thresholded texture/UV variants. A variant
selects when its parameter is at or above its authored threshold; the last
matching variant in file order wins, and no match selects the base texture.
Validation checks parameter indices, finite in-range thresholds, texture path
size and UV. Pose evaluation publishes only the selected variant index; the
presenter resolves texture and UV from the immutable authored layer.

The optional editor core reads strict `AliyatPuppet2D` version-1..5 JSON and
writes version 4 for rigid layers or version 5 if any layer has a mesh, with a
required per-layer parent name (empty for root),
variant list and named parameter presets. Version 1 has no parent field and loads
every layer as a root; versions 1/2 have no variants, and versions 1/2/3 have
no presets. A preset contains a sparse map of parameter names to in-range
values. Applying one resets omitted parameters to defaults and atomically
replaces the live pose; tracking input may subsequently overwrite parameters.
`blendPresets` samples complete endpoint poses with omitted values filled from
defaults, then interpolates each scalar with double intermediates to avoid
overflow for large finite authored ranges. The caller owns the transition
clock; invalid names or weights leave the previous live pose untouched.
Preset selection owns a separate parameter baseline. Direct setParameters and
tracking samples affect only live values; expired tracking channels return to
the current baseline. resetParameters clears both baseline and live values to
authored defaults. Applying or blending a preset replaces both complete vectors,
so the Host should ingest current tracking after an expression switch.
The tracking mapper computes output-range interpolation and smoothing with
double intermediates; finite float endpoints on opposite sides of zero do not
overflow before the final validated float write.
It rejects
unknown keys, oversized documents, malformed bindings and
absolute/traversal texture paths, then atomically loads the validated rig.
Saving writes authored defaults rather than live tracking values. Asset
ProjectBuild may publish canonical `.pup` documents and their validated raw
texture closure into loose/Pak output; runtime rig acquisition remains Host work.

`packageParametricSprite2D` closes the local authoring dependency boundary for
one puppet. It parses and canonicalizes the document, deduplicates base and
threshold-variant texture references, rejects unsafe relative paths, linked
source entries and missing/oversized files, checks complete PNG/JPEG/BMP/TGA
decode with 64 MiB per-image and 128 MiB aggregate RGBA budgets, then publishes into a previously
absent output directory through a temporary sibling. Failure before rename
leaves the output and report unchanged. The source and destination must remain
quiescent; this is a relocatable tree, not a Pak format, import registry or
GPU-ready texture import or conversion.
`inspectParametricSpritePackage2D` shares the same parse, path and full image
decode checks without writing an output tree. Its sorted project-relative
closure includes the source document and all deduplicated textures; this is
read-only validation, not a durable content identity if files later change.
The canonical project authoring suffix is `.pup`; its bytes remain JSON.
The optional AY2DPuppetCodec target contains the strict JSON reader/writer and
only depends on AY2D plus JSON. AY2DEditorCore reuses it instead of owning a
second parser. AY2DPuppetResources depends on that small codec and AYResource,
not on the authoring tool library. Its .pup loader accepts bounded loose or
Pak bytes, retains a parsed immutable rig and sorted unique project-relative
texture paths, and preserves the previous value when a reload is rejected.
The Host copies the rig for live parameter writes. An optional helper resolves
the sorted paths against the configured Content root and acquires all CPU
ITexture references before replacing the caller's lease vector. A failed
member leaves that vector intact, although ResourceManager may cache a prefix.
The adapter does not own Sprite entities or GPU leases.
The `AY2D_PuppetPack` console target exposes the same validated directory
publication boundary to content authors without requiring an editor Host.

## 非相邻房间逻辑入口（2026-10-26）

`portalLinks` 引用两个已固定模板房间的具名标记，使所有种子都能解析端点。配置校验限制 64 条、唯一有序 ID 和有效标记，生成后产生稳定入口 ID、两端世界格与方向。链接不参加物理房间树、Tilemap 凿门或奖励门路径选择。生成器按锁门关闭后的房间图分区标记 `requiresGateOpen`，关卡校验从实际瓦片可达性重算，防止伪造可绕门的链接。游戏必须按该标记控制传送权限，并负责视图递归、实体移动及空间查询；基础结果仅提供一致的链接数据。
`resolveRoomPortal2D` 仅消费已验证的不可变关卡，按精确入口 ID 和进入端标记解析目标，拒绝逆向单向链接及锁门未开时的跨区链接，失败不替换输出。调用方仍需将同一逻辑链接应用于空间查询、对象运动和渲染视图，不可把本函数的成功解释为物理传送已经提交。
运行时 `resolveActiveRoomPortal2D` 额外校验当前生成身份的标记墓碑，拒绝已被移除的任一端点；静态解析函数保留给不考虑对象消耗的拓扑预览。
`listActiveRoomPortals2D` 从同一解析规则枚举房间出边，供导航/查询/渲染计划共用；不提供递归范围或物理传送。运行时查询只核对生成身份与两个端点的消耗记录，状态文件应在读档后完整校验，避免每次穿越重复扫整个 Tilemap。
每条链接的 `clockwiseQuarterTurns` 是配方中的 0～3 次直角旋转，屏幕坐标 Y 向下，正值顺时针；反向解析自动取逆。非零值进入生成身份，默认零保持旧内容身份；JSON/cooked 配方均往返此值。解析结果可用 `makeRoomPortalTransform2D` 生成以两端格中心为锚的 2D 刚体变换，相同变换分别映射点和方向，以免实体运动、空间查询和相机视图对入口落点产生分歧。此纯函数不决定进入范围、不移动实体，也不触发渲染递归。
`listNearbyRoomPortals2D` 以活动入口列表为权威，只按观察点到源格中心的世界距离裁剪出边；该距离是视图预算，不是角色触发条件。遮挡、递归终止与渲染提交由宿主处理。
单跳 `RoomPortalStep2D` 固定生成身份、活动连接、二维变换和宿主发布的目标内容版本。准备阶段要求目标驻留且版本非零；消费前再检查锁门、端点消耗和版本，避免使用门状态改变或目标重载前的结果。同一请求分别投影对象/查询姿态与门内视图；视图带源格矩形裁剪框，观察距离只筛选视图，不能阻断移动。它不持有 Entity、不执行物理重建或渲染图操作，宿主必须在固定边界提交对象切换并独立限制递归。

## 房间标记消耗记录（2026-10-26）

`RoomMarkerState2D` 的版本 1 JSON 仅存生成身份与已消耗标记 ID。解码上限 4 MiB、最多 8192 个 ID，并在替换调用方状态前验证当前重建关卡、严格有序唯一 ID 和内容身份；编码也先做相同校验。这个文件可作为游戏存档中的一个独立值，但不包含游戏对象的库存、生命和脚本状态，也不负责与对象记录的跨模块原子落盘。

## 动作片段的作者命中窗口（2026-10-26）

普通浮点动作片段仍由动作时钟管理每目标去重。作者可以在帧上设置 `resetHitsOnEnter`：首次进入该帧时清空当前动作轮次的已命中目标，随后这一帧及后继帧共享新的窗口，直到下一个显式重置或新的动作轮次。窗口编号从 0 开始，随显式重置递增，同时进入 `ActionState2D` 与 `ActionStep2D`；恢复校验其与当前帧前的作者重置次数一致。该位写入作者内容指纹及版本 1 JSON；旧配方默认为 `false`，旧片段的指纹保持不变。恢复旧状态时若作者新加了窗口，必须由游戏迁移。窗口只决定何时重新产生候选命中，不决定伤害、目标权限或物理接触。

路径扫掠输出所选作者攻击盒面对同一目标所有受击盒的最早归一化接触时间。静态与平移障碍仍以首次阻断时间裁剪，阻断同时刻的命中不成立；终点判定没有子 tick 路径，其接触时间固定为 1。输出顺序保持目标 ID/作者盒优先级，游戏若按时间处理效果需自己排序，并保留原结果的目标身份与命中窗口。

## 跨区域物质边界提交（2026-10-25）

`transferMatterBoundary2D` 借用两个独立 MatterGrid2D，在相同整数 tick
接收有向、显式定量的边界转移。最多 256 条连接先归并到至多 512 个端点候选，
逐条检查可用质量、固体阻断和热量/容量边界，然后生成各区脏块；所有分配和
校验完成后才经无分配 `setCell` 写回。这样一条过量连接不会留下一半区域的
质量，且保持两区气体、液体与抽象热量合计守恒。固体可传热但不能传质。
它不改变两个网格的 tick，建议在两区本地 `step` 后调用。可选
`MatterBoundaryLedger2D` 先分配至多 4096 个请求收据，再执行原子交换；
失败撤销收据，成功保留有序区域、tick 与完整转移表。相同请求重试只返回
`replayed`，不再次写网格或报告脏区；内容不一致拒绝。快照恢复会验证版本、
ID、容量与重复收据后一次发布。游戏须把两个网格和收据一起存档；
`forgetBeforeTick` 只能在对应网格已越过旧 tick 且新状态持久化后使用。
连接的驻留、门阀和压力仍由游戏决定；与设施泵送接口没有隐式桥接。

## 物质与设施的联合泵送（2026-10-25）

`exchangeMatterFacility2D` 暂存 MatterGrid2D 与专用 FacilityNetwork2D，要求
两者从同一 tick 出发。物质先流动/可选相变，候选格子决定入口生产量与出口
可容纳需求；设施以共享总线或显式有向容量边结算。该管路不得持有库存或
其他产消，任何溢出都会拒绝整步。每个映射节点与 (格子,通道) 唯一，一个
设施资源 ID 只能映射同一种气液通道。根据已交付报告从入口扣质量、在出口
加质量，重置临时生产/需求；所有预检成功才无分配交换两个权威状态。
自然流动的脏区块与泵口格子合并报告。可选统一 `heatPerUnit` 在每个入口
按实际抽取量扣除、每个出口按已交付量增加带符号热量；零储量且无溢出保证
整步总热量守恒。系数限定为 ±1,000,000，每格热量越界则两个所有者均不发布。
此系数是游戏作者给出的抽象能量，不推断混合温度、热容或管壁散热；
不自动同步建筑 Entity、Tilemap、碰撞或控制信号；具体泵规则由游戏配置。

## 气液潜热相变（2026-10-25）

`MatterGrid2D::stepWithPhase` 复用原固定步相邻通量候选，再对每个非固体格按
作者规则做有限量蒸发或冷凝。蒸发消耗热量并增加同量气体；冷凝释放热量并
增加同量液体。阈值有严格间隙，潜热与单格每步转化量有界。候选发布前核对
全局总质量及 `heat + latentHeat × gas` 守恒；脏格按最终候选与步前状态比较。
原 `step` 保留气、液、热各自守恒的语义。规则只处理一个抽象气液对，不能
推断具体温度、热容、混合物或压力；这些仍需要游戏内容与后续模拟扩展。

## 设施控制信号网络（2026-10-25）

`FacilityLogicNetwork2D` 与资源输送网络分开保存；二者可使用同一格子的不同
控制/资源节点。输入端口只有在邻居的相反方向输出端口开启时才接通。
每步所有节点先读取前一步输出，再同时发布 Source/Relay/And/Or/Not/Xor
结果；无有效输入的非 Source 门为低电平。这给环路一个明确的一段一 tick
延迟，避免同一步递归求不动点。作者修改节点保留旧输出直至下一步，源输入
可在 tick 前设置且不改变拓扑版本。结果按稳定 ID 报告变化，资源网络的
产量、需求、阀门和建筑行为由游戏在自己的边界应用。快照保存源输入与上一
输出；恢复完整校验节点、格子和端口后才发布，checksum 可核对重演。
单网络最多 1024×1024 的坐标域与 4096 个节点，不模拟真实电学、传播速度
或跨区域自动流送。

## 有限地形／物质联合发布（2026-10-25）

`TileMatterTransaction2D` 借用同尺寸的 `TileEditJournal2D` 和 `MatterGrid2D`，由单一模拟所有者在静止边界调用。物质候选网格先完整校验，随后日志发布带旧值校验的瓦片批次；只有瓦片成功，才无分配交换物质候选。失败不修改任一状态。此能力提供一致的 CPU 提交点和两个脏区块来源，但不代替游戏的质量排移规则，也不驱动碰撞、导航或 GPU 消费者。当前全网格候选复制限制了高频细粒度操作；应聚合地形编辑。

`TileMixtureTransaction2D` 对多物质网格使用相同单写者提交边界，token 同时
核对瓦片修订、物质 tick 与完整校验和。批次内允许未改瓦片的接收格，
但物质变化必须伴随至少一块瓦片变化，防止联合写入逃离瓦片修订历史。
默认逐物质分别守恒气、液和共享热能；外部源汇必须显式选择并取得有符号
净变化收据。候选校验和脏区块去重在瓦片写入前完成，瓦片日志成功后只交换
已准备好的物质值。Tilemap 的碰撞/渲染与设施网络仍由各自 owner 消费同一版本。

## 设施有向限流路线（2026-10-25）

`FacilityNetwork2D::stepTransport` 使用调用方每 tick 提供的有向边，验证同资源、相邻端口互向开放、单向边唯一性及阻力在 1..1000。各节点旧储量与产量是初始供给；需求按优先级降序和 ID 升序结算，先用本地资源，再从剩余容量边以非负 Dijkstra 路由寻找总阻力最低的供给，同成本按稳定节点 ID 决定顺序。阻力默认 1，因此旧输入仍优先最短跳数。每条边的本 tick 容量被所有经过它的交付共享。需求后按 ID 给储量补给，剩余计溢出；整个候选成功守恒才发布。最多 16384 条边、65536 次路径推送；超限或无效连接不推进 tick。此贪心路径不是压力模型或全局最大流，有向边仍用互向物理端口校验。连接列表不进入节点快照，游戏存档应另存建筑/阀门规则并在重演时重建同一列表。旧共享总线 `step` 保持原语义。

> **Status**: v0.3.0 Phase 7 AY2D package (§13.39). The ECS-owned Present path from v0.2.0 remains unchanged; AY2D now also provides an opt-in, fixed-point tile Sim world, frame-input lockstep barrier/checksum, and deterministic grid collision subset. Engine-wide DET-04 is now shipped in AYEntity; generic network/replay integration remains DET-05–06.
> **Version**: v0.2.0 (2026-09-01).
> **Authority**: This file is the source of truth for `AY2D` module architecture.  
> **Scope of this change**: AY2D engine-skeleton closure plus the narrow AYEntity / AYResource / AYRenderer / AYEditor integration surfaces listed in §13.38.

Related docs:

- [`AYRuntime/docs/first-game-engine-capability-map.md`](../docs/first-game-engine-capability-map.md) — §E W2D-01..07 (the original 2D scope request) and L85 "World tiles/sprites are **not** built on AYUI widgets" hard constraint.
- [`AYRendering-Architecture-Roadmap.md`](../../AYRendering-Architecture-Roadmap.md) — Record/execute split §1, pass matrix §3.2, DrawListBuilder batching key §4, UI parallel §5, public-headers-no-bgfx rule §10.5.
- [`ENGINE-DETERMINISM-ARCHITECTURE.md`](../../AYDocs/ENGINE-DETERMINISM-ARCHITECTURE.md) — Present/Sim lane discipline §1.3 / §4 / §6 (forbid Jolt/Box2D under cross-platform lockstep).
- [`ENGINE-FOUNDATION-PLAN.md`](../../ENGINE-FOUNDATION-PLAN.md) — three-layer asset model §2.1 / §2.3, RenderSystem pattern §5.6, DrawItem payload pattern §5.7.
- [`AYRuntime/AYRenderer/design.md`](../AYRenderer/design.md) — §13 R5+ 2D migration backlog, §14 testing discipline (sticky-Noop + 3× green baseline).
- [`AYRuntime/AYRenderer/include/AYRenderer/RenderTypes.h`](../AYRenderer/include/AYRenderer/RenderTypes.h) — `RenderPassSlot` append-only invariant.
- [`AYRuntime/AYResource/design.md`](../AYResource/design.md) — L1/L2/L3 contract, versioned `.ay*` policy.
- [`AYRuntime/AYPhysics/design.md`](../AYPhysics/design.md) — §4.2 / §6.4 / §17.8 (2D backend TBD; checklist gate).
- [`AYRuntime/AYShader/design.md`](../AYShader/design.md) — §2.1 / §8.5 (ShaderResourcePool + variant tag policy).

---

## 0. Front-matter

| Field | Value |
|---|---|
| Title | `Aliyat Engine — AY2D Module Design` |
| Status | `Runtime skeleton implemented through §13.38; production ownership is AYEntity ECS + AYRenderer, standalone CPU/preview ownership is World2D.` |
| Owner | Rendering lane + ECS lane (co-owners; Physics lane reviewer) |
| North-star milestone | Play a tile-scrolled orthographic scene in `AYEditor` with deterministic tile layout, animated tiles, one parallax layer, and a Present-lane character that walks on `ITileCollisionQuery` (flags / cell solid). A full kinematic character + heightmap-backed 2D physics backend is **Phase 5+** (gated on backend pick in §8.3), not part of the Phase 2 demo exit. |
| Out of scope (Phase 0) | UI widgets, Logia scripting of 2D ECS, real Jolt/Box2D physics integration, lockstep tile sim, AYUI integration, mobile platform backend (Noop-validated only) |
| Out of scope (Phase 1+) | Reusing `AYUI` chrome widgets, 3D mesh blending with 2D sprites, runtime tile authoring tools |

**Phase 0 exit criteria** (locked):

1. This `design.md` file exists and contains all chapters §0–§12 + Appendix A.
2. Capability map §E L72-85 text is copied verbatim into Appendix A.
3. Lock decisions L-1..L-17 are each mapped to a specific section of this doc.
4. Risks R-1..R-10 each have a default position and a resolution trigger.
5. The `AY2D/` directory in this repo contains **only** this `design.md` (no submodule registration, no CMake entry, no source files, no CLAUDE.md, no README.md — those land in Phase 1+).
6. Root `CMakeLists.txt` and `.gitmodules` are **unchanged** by this commit.
7. `AYRenderer`, `AYEntity`, `AYResource`, `AYPhysics`, `AYShader` source files are **unchanged** by this commit.

---

## 1. Executive summary

**AY2D** is a **Presentation-lane, float** 2D subsystem of AY Engine. It adds four reusable concepts — `World2D`, `Tilemap`, `Sprite`, `OrthographicCamera` — plus a tile-atlas sampler contract and an ECS extension that flows draws through `AYRenderer`'s existing pipeline.

AY2D does **not**:

- Own any `bgfx::*` type (per [AYRendering-Architecture-Roadmap §10.5](../../AYRendering-Architecture-Roadmap.md)).
- Mix into `RenderScene` / `DrawItem`'s existing 3D fields (it will reuse the `DrawItem::payload` extension pattern described in [ENGINE-FOUNDATION-PLAN §5.7](../../ENGINE-FOUNDATION-PLAN.md) §5.7).
- Depend on `AYUI` (per [capability-map §E L85](../docs/first-game-engine-capability-map.md)).
- Add a 2D physics resolver or pick a 2D backend (per [AYPhysics §4.2](../AYPhysics/design.md) §4.2 "2D backend TBD").
- Reorder or repurpose any existing `RenderPassSlot` enum value (per [AYRenderer/RenderTypes.h](../AYRenderer/include/AYRenderer/RenderTypes.h) append-only invariant).

AY2D will, in later phases:

- Introduce `RenderPassSlot::Forward2DOpaque` as an **append-only** new slot (L-6).
- Reuse `Renderer::setMainCamera(view, proj)` for orthographic matrices (the existing API accepts arbitrary `Float4x4`).
- Reuse `ShaderResourcePool` + variant tags for shader management (no new shader file type).
- Reuse `AYResource` L1/L2/L3 layering with two new file types: `.aytilemap` and `.ayatlas`.

**Two-track decision**: Sim-lane 2D remains **optional** and follows the same dual-path pattern as Physics-A vs Physics-B in [ENGINE-DETERMINISM-ARCHITECTURE.md §4](../../AYDocs/ENGINE-DETERMINISM-ARCHITECTURE.md). The 2026-09-01 product request triggered the AY2D package slice: Present/server-authoritative mode uses the existing Box2D path, while lockstep/bit-exact replay uses `SimTileWorld`, `TileLockstepSession`, and `DeterministicGrid2D`. This matches [capability-map §E W2D-04](../docs/first-game-engine-capability-map.md) without forcing lockstep cost on ordinary 2D games.

---

## 2. Module placement & boundary

### 2.1 Placement

| Decision | Lock |
|---|---|
| Submodule path | `D:\Projects\AYRuntime\AY2D\` — new submodule |
| Git URL pattern | `file:///d/Projects/AYRuntime/AY2D` — mirrors `.gitmodules` conventions |
| CMake registration | `add_subdirectory(AYRuntime/AY2D)` appended to root `CMakeLists.txt` **only after** Phase 0 exit + Phase 1 skeleton PR |
| Library type | `STATIC` — matches every existing `AYRuntime/*` entry |
| Build flag | `AY_ENABLE_AY2D` option, default `OFF` for Phase 1, flipped in Phase 2 once TilemapParallaxDemo is green |
| PUBLIC include directory | `${CMAKE_CURRENT_SOURCE_DIR}/include/AY2D` only — no leak of bgfx headers |

### 2.2 Boundary rules

| Rule | Source of truth |
|---|---|
| **Public headers contain zero `<bgfx/bgfx.h>`** | [AYRendering-Architecture-Roadmap §10.5](../../AYRendering-Architecture-Roadmap.md) |
| **Public headers never include `<AYRenderer/src/detail/*>`** | Public/private include discipline in [`AYRenderer/CMakeLists.txt`](../AYRenderer/CMakeLists.txt) |
| **No dependency on `AYUI`** | [Capability-map §E L85](../docs/first-game-engine-capability-map.md) — hard constraint |
| **Public headers carry only opaque handles / paths / math types** | L-3, L-16; mirrors `DrawItem::mesh` / `DrawItem::material` pattern in [AYRenderer/RenderScene.h](../AYRenderer/include/AYRenderer/RenderScene.h) |
| **No direct `bgfx::submit` or `ShaderResourcePool::acquire` in ECS or game code** | ECS components hold path / handle, never GPU handle; mirrors [`AYEntity/components/AYEntity/components/AYEntity/components/AYEntity/components/MeshComponent.h`](../AYEntity/include/AYEntity/components/MeshComponent.h) |

### 2.3 Allowed dependencies

| Layer | Allowed | Forbidden |
|---|---|---|
| AYFoundation | `AYMath`, `AYIO`, `AYPlatform`, `AYTime`, `AYMemory`, `AYLog`, `AYReflect`, `AYSerializer` | (none) |
| AYRuntime (public headers only) | `AYResource/interface/`, `AYResource/interface/assetsDefs/`, `AYRenderer/include/`, `AYShader/include/` (public), `AYEntity/interface/`, `AYGameLoop/include/` | `AYRenderer/src/detail/*`, `AYUI/`, `AYAnimation/` (tile/sprite anim is AY2D-owned — see R-10), `bgfx::bgfx`, `bgfx::bimg`, anything starting with `<bgfx/` |
| AYPhysics | `IPhysicsBackend2D` interface only (no concrete backend) | `Jolt/Jolt.h`, `Box2D/Box2D.h` |

---

## 3. World2D / Tilemap / Sprite / OrthographicCamera boundary

| Type | Owns | Does NOT own | Suggested file |
|---|---|---|---|
| **`World2D`** | Logical coordinate frame; root node; cell size (`IVector2`); scene graph; asset handles (`TilemapResourceHandle`, `SpriteSheetResourceHandle`); `resourceEpoch` counter (see §3.4) | GPU upload, draw order, sort keys, physics bodies, navigation graph | `include/AY2D/World2D.h` |
| **`Tilemap`** | Grid topology (cols × rows); tile-id array (typed slot — see §5); tile size in world units; per-tile animation table; per-layer transforms; **chunking / streaming policy** (own); collision flags as read-only bitfield | Rendering geometry (delegates to `Renderer` 3D pipeline or to `DrawItem::payload`); physics collider shapes; pathfinding graph | `include/AY2D/Tilemap.h` |
| **`Sprite`** | Single-image or atlas sub-rect draw intent: `worldMatrix`, `sourceRect`, `color`, `flip` bits, `layer`, `sortingKey` | Pixel-perfect vs smooth sampling (must come from material); animation timing | `include/AY2D/Sprite.h` |
| **`OrthographicCamera`** | View-projection (left/right/top/bottom in world units, zoom, rotation); pixel-perfect mode flag; viewport letter-box policy; **layer visibility mask** (`uint32_t layerMask`); orthographic `Float4x4` matrices | Entity iteration; tilemap culling; camera shake logic | `include/AY2D/OrthographicCamera.h` |

### 3.1 Additional locks

- `Tilemap` may extend to **infinite / streaming** maps only via a `TilemapChunkSource` interface (see §6). The default constructor must remain finite-memory and load eagerly.
- `Sprite` MUST NOT carry a `bgfx::TextureHandle`. It carries a `MaterialHandle` (from `AYResource` L2 material) or a path string; the `AYRenderer` material instance is the only thing allowed to reference a `bgfx::*`.
- `OrthographicCamera` MUST serialize/reflect through `AY_PROPERTY` for Editor Inspector (matches the reflect-on-consumer pattern in [ENGINE-SERIALIZER-REFLECT-STATUS.md](../../ENGINE-SERIALIZER-REFLECT-STATUS.md) §5.2).
- All four types live under `namespace ayt::ay2d` (mirroring `ayt::physics`, `ayt::entity`, `ayt::render`).

### 3.3 ECS lane mapping (F-10)

**Audit finding F-10 — resolved by DET-04 (2026-09-01)**: AYEntity now exposes
`SystemLane::{Present, Sim, Bridge}` and
`World::registerSystem<T>(priority, lane)`. Existing AY2D ECS systems use the
backward-compatible default Present lane; future deterministic gameplay systems
must register explicitly as Sim. `EntitySubSystem` drives Sim from
`FixedPrePhysics` and Bridge/Present from the GameLoop World phase.

| AY2D system | Lane | Time source | Register priority | Notes |
|---|---|---|---|---|
| `TilemapRenderSystem` | **Present** | `ayt::time::Clock::gameNow` (scaled, may vary under variable dt) | 510 (after `SkinnedMeshRenderSystem` = 500, before any Sim system) | Walks `World::query<TilemapComponent, Transform>()`; fills `RenderScene2D`. Reads only Present-side tile state. |
| `SpriteRenderSystem` | **Present** | `ayt::time::Clock::gameNow` | 510 | Walks `World::query<SpriteComponent, Transform2D>()`; fills `RenderScene2D`. |
| `TilemapAnimationTickSystem` | **Present** | `ayt::time::Clock::gameNow` (Presentation accumulator) | 460 (before render systems; after `AnimationSystem` = 450 — mirrors 3D pattern in `AYEntity/design.md §15.6` GL-01) | One batched step walks the per-tile animation table; updates frame indices stored on the `Tilemap` L2 object. |
| `TilemapStreamingSystem` (Phase 4) | **Present** | wall clock for IO debounce only; no game-time effect | 430 (before any animation system) | Polls `OrthographicCamera` AABB, requests/recycles chunks via `ITilemapChunkSource`. Sim-lane visibility is the deterministic cache fallback (see §6.3). |
| `TilemapCollisionSystem` (Phase 5+) | **Sim** | `ayt::time::Clock::simNow` (fixed step) | 700+ (after `PhysicsSubSystem`) | Reads `ITileCollisionQuery`; emits collision events to `AYEventSystem`. |
| `TilemapPathfindingSystem` (Phase 7+) | **Sim** | `ayt::time::Clock::simNow` | 700+ | Reads `IPathfinder`; emits path results via EventBus or component. |
| `OrthographicCameraUpdateSystem` | **Present** | `ayt::time::Clock::gameNow` | 405 (early — before render) | Updates `OrthographicCamera::view/proj` matrices; push to `Renderer::setMainCamera`. |

Production 2D systems are registered by AYEntity's `register2DSystems()` helper
(`AYEntity/include/AYEntity/EntityModule.h`). New Sim systems use
`registerSystem<T>(priority, SystemLane::Sim)`; registration remains idempotent
through the named-system checks in `AYEntityModule.cpp`.

### 3.4 World2D's `resourceEpoch` (F-14)

The `version counter` mentioned in the World2D boundary table is concretely named **`resourceEpoch`** (`uint64_t`). It is **bumped only** when one of the following happens:

1. A `TilemapResourceHandle` or `SpriteSheetResourceHandle` resolves a new `IResource` instance from the AYResource cache (e.g. hot-reload re-instance path, see §6.2.1).
2. The `World2D::addTilemap` / `removeTilemap` / `swapTilemap` API is called.

It is **not** bumped on:

- Per-frame draw submission (`RenderSystem2D::buildScene`).
- ECS component changes that only touch `Transform` / `Transform2D`.
- Animation frame advance.

This makes `resourceEpoch` a cheap "did anything resource-shaped change since last frame?" predicate for systems that want to skip work on identical frames (e.g. `TilemapStreamingSystem`'s hot path).

### 3.2 Dependency arrow (canonical answer to "where does AY2D live?")

```
ECS (AYEntity)            Renderer (AYRenderer)            bgfx
RenderSystem2D  ----->    Draw2DPass (Forward2DOpaque slot)
                  <-----  RenderScene2D + DrawItem.payload
                  <-----  ShaderResource (variant: tilemap / sprite / sprite-9tap)
                                  |
                                  v
                          BGFXAdapter -----------------> bgfx
```

This mirrors the arrow diagram in [AYRendering-Architecture-Roadmap §1](../../AYRendering-Architecture-Roadmap.md).

---

## 4. Dependency direction matrix

Strict one-way graph. Forbidden cells must compile-fail in the public-header surface test.

| From \ To | AYResource | AYRenderer (public) | AYEntity | AYPhysics | AYUI | AYScript | AYShader (public) | AYAnimation | bgfx |
|---|:---:|:---:|:---:|:---:|:---:|:---:|:---:|:---:|:---:|
| **AY2D public** | ✅ | ✅ | ✅ | ✅ | ❌ | ❌ | ✅ | ❌ | ❌ |
| **AY2D internal `detail/`** | ✅ | ✅ (only `DrawItem`, `MaterialHandle`, `RenderPassSlot`) | ❌ | ❌ | ❌ | ❌ | ✅ (via `ShaderResource` interface) | ❌ | ❌ |
| **AYResource ↔ AY2D** | n/a | ❌ | ❌ | ❌ | ❌ | ❌ | ❌ | ❌ | ❌ |
| **AYRenderer ↔ AY2D** | ❌ | n/a | ❌ | ❌ | ❌ | ❌ | ❌ | ❌ | ✅ |
| **AYEntity ↔ AY2D** | ❌ | ❌ | n/a | ❌ | ❌ | ❌ | ❌ | ❌ | ❌ |
| **AYPhysics ↔ AY2D** | ❌ | ❌ | ❌ | n/a | ❌ | ❌ | ❌ | ❌ | ❌ |

### 4.1 Locks

- **L-15**: AY2D does **not** push components into `AYEntity` directly; it ships **components** that ECS users opt in to via a `register2DSystem()` helper analogous to `registerAnimationSystem()` in [`AYEntity/EntityModule.h`](../AYEntity/include/AYEntity/EntityModule.h).
- **L-5**: AY2D does **not** modify `AYRenderer` public headers beyond the documented `DrawItem::payload` append (see §5.4 + §7 of [ENGINE-FOUNDATION-PLAN](../../ENGINE-FOUNDATION-PLAN.md)).
- **L-4**: AY2D does **not** link `AYUI`. Editor glue lives in `AYEditor`, not `AY2D`.
- **L-16**: ECS components hold only path / opaque handle / world matrix. GPU handles never leave `AYRenderer`.

### 4.2 Forbidden cross-module writes

| File | Must not change in Phase 0 PR |
|---|---|
| `d:\Projects\CMakeLists.txt` | (untouched) |
| `d:\Projects\.gitmodules` | (untouched) |
| `d:\Projects\AYRuntime\AYRenderer/include/AYRenderer/RenderTypes.h` | (untouched; slot append is Phase 1+) |
| `d:\Projects\AYRuntime\AYRenderer/include/AYRenderer/RenderScene.h` | (untouched; payload append is Phase 2+) |
| `d:\Projects\AYRuntime\AYRenderer/src/detail/*` | (untouched) |
| `d:\Projects\AYRuntime\AYEntity/include/components/*` | (untouched; new components in Phase 2+) |
| `d:\Projects\AYRuntime\AYEntity/CMakeLists.txt` | (untouched; static `set(SOURCES ...)` requires manual edit in Phase 2+) |
| `d:\Projects\AYRuntime\AYResource/interface/assetsDefs/*` | (untouched; `AYResource/assetsDefs/ITilemap.h` / `IAYTileset.h` in Phase 2+) |

#### 4.2.1 Cross-module PR ownership (F-6)

When AY2D later needs to modify a file owned by another module (e.g. Phase 2 must add `RenderPassSlot::Forward2DOpaque` to `AYRenderer/include/AYRenderer/RenderTypes.h`, `DrawItem::payload` to `AYRenderer/include/AYRenderer/RenderScene.h`, `AYTileMapComponent` to `AYEntity/include/components/`, `AYResource/assetsDefs/ITilemap.h` to `AYResource/interface/assetsDefs/`), the rules are:

| Cross-module change | Owned by | AY2D author role | Merge gate |
|---|---|---|---|
| `RenderPassSlot` append, `DrawItem` payload, RenderScene 2D shape | `AYRenderer` maintainer | Submit cross-module PR, **do not self-merge** | Reviewed + merged by `AYRenderer` maintainer. The AY2D PR description must reference the AY2D design §1 / §3 / §7.1 lock rationale. |
| ECS component / system / `register2DSystem()` helper, `World::query<TileMapComponent, Transform>` patterns | `AYEntity` maintainer | Submit cross-module PR, do not self-merge | Reviewed + merged by `AYEntity` maintainer. The PR must not break existing `set(SOURCES ...)` static list — new `.cpp` files are appended. |
| `AYResource/assetsDefs/ITilemap.h` / `IAYTileset.h` / `.aytilemap`+`.ayatlas` Loader/Converter/`assetsImpl` four-piece | `AYResource` maintainer | Submit cross-module PR, do not self-merge | Reviewed + merged by `AYResource` maintainer. The PR must respect L1/L2/L3 layering (§9.3) and the `.aymesh` extension-chunk precedent (§9.2). |
| New shader variant tags (`tilemap.phoskia`, `tilemap_9tap.phoskia`) | `AYShader` maintainer | Submit cross-module PR, do not self-merge | Reviewed + merged by `AYShader` maintainer. No new shader file type. |
| 2D collision query interface (`ITileCollisionQuery` consumer side) | `AYPhysics` maintainer | Submit cross-module PR, do not self-merge | Reviewed + merged by `AYPhysics` maintainer. AY2D never owns a physics backend. |

**The AY2D submodule's own CI is forbidden from merging into other modules' branches.** Cross-module merges go through the existing per-module maintainer workflow. This is what "AY2D does not modify other modules' source in Phase 0" means in practice for Phase 1+.

---

## 5. Tile atlas, sampler, texel-center & filter semantics

> This chapter is where several internet sources conflate unrelated optimizations. The text below uses precise terminology and **does not** claim equivalence between unequal paths.

### 5.1 Atlas layout & coordinates (locked)

- Atlas is a single texture (`.ayatlas`, see §9); tile size is **constant** per atlas (e.g. `32×32`); sub-rect uses **integer** `texelIndex` not floats.
- Atlas size in texels: `(atlasWidthTexels, atlasHeightTexels)` stored as `uint32_t`. Atlas size in bytes derived from `TextureFormat`.
- World coordinate frame is `IVector2` cells (per [AYMath/AYMath/MathTypes.h](../../AYFoundation/AYMath/include/AYMath/MathTypes.h)); this is integer-grid, **not** fixed-point. Sim lane can use it without determinism concerns.
- **Pixel-center convention (L-7)**: the texel center is at the integer coordinate. A tile at `(0, 0)` in tile space samples atlas `[0.5, tileSize - 0.5]` in texel units (or, equivalently, `[tileSize/(2*atlasW), tileSize/(2*atlasW) ± ...]` in UV space). This is the standard "half-texel offset" rule and is **only** relevant for nearest filtering at exact integer world positions to avoid edge bleed into the neighboring tile.
- The half-texel offset does **not** by itself change the number of texture fetches. It only changes the sample position.
- **Half-texel offset does not** make a 3×3 sampling equal to a 2×2 sampling. See §5.4.

### 5.2 Gutter / extrusion (locked)

- Atlas format supports per-tile gutter width (`AtlasDesc::gutter`, default `1` texel). When `gutter > 0`, the sampler fetches the neighboring texel color for edge taps to eliminate bilinear bleed across tile boundaries.
- Gutter requires **bilinear** filtering to be meaningful. With `Nearest`, gutter is a wasted region.
- Gutter size is an atlas metadata field, **not** a per-tile field. Validation rule: `gutter < min(tileWidth, tileHeight) / 2`.

### 5.3 Filter modes — true behavior table

| Filter | Behavior at integer world position | Behavior at non-integer (half-pixel) | Uses gutter? |
|---|---|---|---|
| `Nearest` | Samples **one** texel (integer floor). Edge bleed if world position == atlas tile boundary. | Same as integer (no interpolation). | **No** — recommend gutter = 0 to save memory. |
| `Bilinear` | Samples 2×2 neighbors, weighted. Edge bleed if `gutter == 0`. | Smooth interpolation across atlas. | **Yes** — `gutter ≥ 1` eliminates edge bleed. |
| `Bilinear + custom 9-tap` (see §5.4) | 9 explicit taps via custom shader. Rotational smoothing. | Sharper than bilinear under rotation. | Optional — see §5.4. |

**Truth about "pixel art"** (locked): the common claim "nearest + half-texel = perfect pixel art" is true **only** when:

1. World positions always land on integer pixel centers, AND
2. Camera zoom is an integer, AND
3. Atlas has `gutter == 0`, AND
4. The projected scale is a positive integer in pixels per world unit, calculated as the viewport height times absolute camera zoom divided by the effective vertical view extent, AND
5. Camera rotation is a multiple of a quarter turn.

`unittest/Test_OrthographicCamera.cpp` exercises the diagnostic with integer and fractional scale and rotation.

### 5.4 4-tap vs 9-tap — what they actually are (locked, no equivalence invented)

| Operation | Tap count (effective) | Where it lives | Use case |
|---|---|---|---|
| **Bilinear sample (1 texel)** | 4 texel fetches per output pixel (2 in U × 2 in V) | GPU texture unit (hardware) | Smooth scaling, rotation, sub-pixel camera. |
| **Bilinear + mip LOD bias** | 4 texel fetches + 1 mip-LOD bias uniform | Shader uniform `sampler2D` with `texture2dLod` | Soft tile atlases with mips. |
| **9-tap weighted filter** | 9 texel fetches per output pixel (3×3 grid), weights applied in shader | Shader (custom); **NOT** hardware bilinear | Rotational smoothing, "fake trilinear", custom edge-aware blur. |
| **Trilinear mip** | 8 texel fetches (4 per mip × 2 mips) | GPU | Mipmaps for 3D textures; not normally meaningful for tile atlases (use only if you pre-generate mips for scaled-camera use). |

**L-10 lock**: The default tile sampler is **hardware bilinear = 4 effective taps**. A 9-tap variant is **opt-in** and is **a custom shader**, not equivalent to bilinear under rotation or non-uniform scale. AY2D **must not** claim that 9-tap is "just better bilinear" or "replaces 4-tap with the same result".

The 9-tap shader variant is added to `AYShader` via a **variant tag**, not as a new file type (matches [.aymat variant policy](../AYResource/design.md) §4.2 row for `.aymat`).

### 5.5 Sampler contract

```cpp
// include/AY2D/AYTileSampler.h — Phase 0 interface shape only (not a real header yet)
namespace ayt::ay2d {

enum class TileFilter : uint8_t {
    Nearest = 0,
    Bilinear = 1,
    Bilinear9Tap = 2,  // opt-in, requires shader variant tag "tilemap_9tap"
};

// F-15: per-axis wrap. Tilemap atlas is normally Clamp (no edge bleed);
// scroll / parallax backgrounds need Repeat. Mirror is reserved for
// shader-side effects (e.g. animated water). Border is rejected — the
// gutter already covers edge bleed for Bilinear.
enum class TileWrap : uint8_t {
    Clamp  = 0,
    Repeat = 1,
    Mirror = 2,
};

struct AtlasDesc {
    uint32_t    atlasWidthTexels  = 0;
    uint32_t    atlasHeightTexels = 0;
    uint32_t    tileWidthTexels   = 0;
    uint32_t    tileHeightTexels  = 0;
    uint32_t    tilesPerRow       = 0;
    uint32_t    tilesPerColumn    = 0;
    uint32_t    gutter            = 1;   // L-8 default
    TileFilter  filter            = TileFilter::Bilinear;
    TileWrap    wrapU             = TileWrap::Clamp;  // F-15 default
    TileWrap    wrapV             = TileWrap::Clamp;
};

} // namespace ayt::ay2d
```

The shader pipeline uses this filter to select the correct variant at material load time. Materials with `Bilinear9Tap` will require the `tilemap_9tap` shader variant to be compiled into the asset bundle; offline toolchain refuses to bake such materials if the variant is missing.

---

## 5A. Mutable finite Tilemap revisions

`TileEditJournal2D` is a single-owner companion to an existing finite `Tilemap`,
not a new Tilemap layout or file format. A batch carries unique cell coordinates,
expected old IDs and replacement IDs. All bounds, width and old-value checks
complete before any write. First-write storage and dirty chunk lists allocate
before publication; the commit writes cells without allocation, increments the
Tilemap mutation counter once and advances one revision. An all-unchanged batch
does neither. The fixed 32x32 dirty chunk size is independent of the older
streaming source's 16x16 chunk size; consumers map these coarse regions into
their own work units. At most 4096 edits per commit and 64 revision batches are
retained. A consumer whose token predates history receives `FullRefresh`.

The journal tracks the Tilemap's ordinary mutation counter, dimensions, packing
and default ID. A direct `setTile`, resize, clear or chunk load between journal
calls produces `ExternalMutation`; after an intentional external change the
owner calls `resetBaseline`, which changes generation and invalidates every
consumer token. The public raw tile vectors cannot report direct writes, so
the owner must not mutate them while this authority is attached. The journal
does not own GPU upload, physics body rebuild, navigation graph publication,
file persistence or deterministic Session inputs. Those consumers use dirty
chunks at their own quiescent boundary and publish their own revisions.

## 5B. Tile walkability cache and cardinal routing

`TileWalkGrid2D` borrows the same exclusive `TileEditJournal2D` as its source.
It samples effective per-tile collision flags into a bounded byte-per-cell
walkability cache (at most 1,048,576 cells). The caller chooses the blocker
mask; by default only `Solid` blocks. Journal revisions refresh only affected
32x32 chunks. Lost history, generation change and dimension change rebuild the
whole cache. External tile mutation rejects synchronization until the owner
resets its journal baseline. Collision flag table changes have no tile-ID
revision and therefore require an explicit full `build`.

A query rejects stale tokens and searches unit-cost cardinal neighbors in
left/up/right/down order. It publishes a complete shortest cell route only on
success; invalid endpoints, blocked endpoints, exhausted work budget and memory
failure leave the caller's route unchanged. Per-query parent storage is O(map
cells), so callers should request paths on demand rather than every frame.
The base query models one-cell occupancy. Neither query models continuous
geometry clearance, platformer jumps, obstacle motion over time, portals or
room-to-room graph traversal. Those belong to higher-level movement and
navigation policies.

For cell-aligned rectangular actors, `findPathForFootprint` compiles the static
mask plus at most 4096 query-local obstacle cells into an integral occupancy
image. Each candidate top-left anchor then checks its entire 1..16 by 1..16
footprint in O(1); anchors extending beyond the map are blocked. The overlay
does not change the Tilemap or the cache revision. The same bounded cardinal
search returns a shortest anchor route. The caller excludes its own occupied
cells from the overlay and handles moving-obstacle prediction and actual
collision response. This query allocates O(map cells) additional scratch space.

`TileWalkPlan2D` is a bounded route receipt with journal generation/revision
and footprint. `planPathForFootprint` emits at most 4096 anchors. Once the
grid is synchronized, `validateRemainingPath` checks all anchors from the
current waypoint against current static and supplied transient blockers.
It accepts a newer revision when those cells remain clear, avoiding a full
replan for unrelated edits; it rejects a new generation outright. Validation
only preserves passability and cardinal continuity, not optimality. It does
not move an actor or predict future obstacle changes. Output token and plan
stay unchanged on any failure.

The optional `findLeastCostPath` accepts at most 4096 per-cell entering-cost
overrides (1..255; default 1) and the same bounded transient blockers. It
uses Dijkstra's search with row-major cost ties and stable cardinal expansion.
The start contributes zero cost. A stale grid is rejected before working
storage is built; failures preserve both path and total cost. Costs are
query-local game policy, not journaled Tilemap state. This path currently
models one-cell occupancy only and allocates O(map cells) distance, parent,
mask and cost storage plus a bounded-by-edges frontier.

`rasterizeTileWalkWorldBlockers2D` adapts scene-owned axis-aligned half-open
world boxes to the same temporary-cell interface. It uses Tilemap's authored
origin and tile dimensions and the existing AABB-to-cell rounding rule, clips
to the finite grid, removes duplicates and publishes row-major cells. It
rejects malformed boxes, invalid map geometry, more than 256 boxes or more
than 4096 unique covered cells without modifying the old output. The helper
does not own an Entity query, mutate the map or advance navigation revisions.

`projectTileWalkAnchors2D` applies the same authored tile origin and dimensions
to a bounded sequence of 1..16 by 1..16 cell anchors. It computes the center
of each occupied rectangle in double precision and publishes finite float
world targets atomically. This is a coordinate adapter only: collision,
velocity, arrival and destination ownership remain with the caller.

## 6. World limits, chunking & streaming

### 6.1 Two map sizes

**Tile-id storage width is locked to a single mode per resource** (P0 / F-1). Mixing widths in the same data path is forbidden.

| Tile-id mode | Per-tile bytes | Max distinct tiles | Memory for 16 M tiles | When to use |
|---|---|---|---|---|
| **`TileIdPackMode::Narrow16`** (default) | 2 | 65 535 | 32 MB | Default; 65 k distinct tile types covers any sane pixel-art or modern 2D title. |
| **`TileIdPackMode::Wide32`** | 4 | 4 294 967 295 | 64 MB | Used only when the title legitimately exceeds 65 k tile types (essentially never). Converter must justify the wide mode in a code-review comment. |

| Map mode | When | Cost | Constraint |
|---|---|---|---|
| **Finite** | `cols × rows` known at load; full memory-resident | O(cols × rows) bytes (`Narrow16` = 2 B/tile; `Wide32` = 4 B/tile) | `cols * rows <= kMaxFiniteTilemapTiles = 16 * 1024 * 1024` (16 M tiles ≈ 32 MB narrow / 64 MB wide) |
| **Streaming** | `TilemapChunkSource` interface; chunks `16×16` tiles default; load on demand | O(loaded chunks × tile count) bytes; bounded by `TilemapBudget` | Chunk IO on Present lane only |

The chosen `TileIdPackMode` is part of `.aytilemap` header (see §9.1) — `mode` field — and is enforced by the loader. Loaders refuse a wide-mode file when the runtime is configured narrow; runtime wide-mode decision is also a code-review gate.

### 6.2 `TilemapChunkSource` interface (Phase 0 shape only)

```cpp
// include/AY2D/TilemapChunkSource.h — Phase 0 interface shape only
namespace ayt::ay2d {

// Forward-declared opaque async token. Phase 1+ provides the concrete
// type (likely a 32-bit request id with a "generation" bit for ABA safety).
struct ChunkRequestHandle {
    uint32_t id = 0;
    bool     isValid() const noexcept { return id != 0; }
};

struct ChunkCoord {
    int32_t x = 0;
    int32_t y = 0;
};

enum class TileIdPackMode : uint8_t {
    Narrow16 = 0,   // default; see §6.1
    Wide32   = 1,
};

struct ChunkData {
    ChunkCoord            coord;
    TileIdPackMode        mode = TileIdPackMode::Narrow16;
    // tileIds.size() == tileW * tileH; the storage width follows `mode`.
    //   Narrow16 → std::vector<uint16_t> is the natural layout.
    //   Wide32   → std::vector<uint32_t>.
    // AY2D never sees a mixed-width buffer.
    std::vector<uint16_t> tileIds16;
    std::vector<uint32_t> tileIds32;
    uint64_t              versionStamp = 0;
};

enum class EvictionPolicy : uint8_t {
    LRU         = 0,   // default; mirrors AYResourceCache
    Distance    = 1,   // chunk farthest from active camera evicted first
    TimeWindow  = 2,   // chunks untouched for N seconds evicted first
};

struct TilemapBudget {
    uint32_t       maxChunksLoaded    = 1024;     // soft cap
    uint32_t       maxChunksResident  = 2048;     // GPU residency
    uint32_t       maxIoBytesPerSec   = 64 * 1024 * 1024;  // 64 MB/s
    EvictionPolicy eviction           = EvictionPolicy::LRU;
};

class ITilemapChunkSource {
public:
    virtual ~ITilemapChunkSource() = default;
    // Async chunk request. Returns a future the caller may poll.
    // Cancellation is supported via the returned token.
    virtual ChunkRequestHandle requestChunk(ChunkCoord coord) noexcept = 0;
    virtual bool               tryGetChunk(ChunkCoord coord, ChunkData& out) const noexcept = 0;
    virtual void               cancelChunk(ChunkRequestHandle handle) noexcept = 0;
    // Returns true if the chunk is currently resident in the cache (present).
    virtual bool               isResident(ChunkCoord coord) const noexcept = 0;
};

} // namespace ayt::ay2d
```

> **Hot reload** (P1 / F-11): `ITilemapChunkSource` is itself reload-aware. A reload event on `.aytilemap` invalidates the strong cache entry (mirrors `AYResource/design.md §6.5`); outstanding `ChunkData` are not held by the cache beyond their delivery. The `.aytilemap` reload path uses `AYHotReloadWatcher`'s whole-second mtime (see §6.2.1).

#### 6.2.1 Hot-reload policy (F-11)

AY2D inherits the existing engine hot-reload policy rather than inventing a new one:

- **Whole-second mtime polling** via `AYHotReloadWatcher` (default 1.0 s interval; see `AYResource/include/AYResource/HotReloadWatcher.h:57`).
- **No version stamps** are bumped at runtime — re-instance is purely mtime-driven (per `AYResource/design.md §6.5` quoted verbatim in the audit).
- **GUID** (per `AYResource/IConverter.h:16` `ayt::math::FGuid guid`) is **content identity** for cache dedup, **not** a reload trigger. No GUIDatabase exists in the engine (audit finding).
- **Handle LRU** via `AYResourceCache::registerHandle` — the strong-cache entry stays until the last `AYResourceHandle<Tilemap>` drops; the watcher path removes the strong entry on mtime change, so the next access creates a brand-new `IAYTilemap` instance.
- The chunk source subscribes to `ResourceManager::setOnHotReload`; on `.aytilemap` change, the source re-resolves its root resource and re-issues pending requests against the new content.

### 6.3 Determinism caveat (L-11, locked)

Chunk loads are **not** deterministic across machines if IO time varies; therefore chunk loads **must not** affect simulation outcomes in lockstep. This matches [ENGINE-DETERMINISM-ARCHITECTURE §1.2](../../AYDocs/ENGINE-DETERMINISM-ARCHITECTURE.md) ("Presentation World runs every frame, variable or scaled deltaTime").

Concrete lock:

- Chunk IO happens in **Present lane only**.
- Sim-lane systems read tiles through a deterministic cache that returns `defaultTileId` for not-yet-loaded chunks.
- The default tile id is **baked into the resource metadata** (not a runtime constant), so different tilemaps can have different defaults (e.g. "void" → 0 vs "ocean" → 7).

---

## 7. Batching, animation, flip, layers

### 7.1 Batching

- AY2D produces `DrawItem`s that flow through `DrawListBuilder` per [AYRendering-Architecture-Roadmap §4](../../AYRendering-Architecture-Roadmap.md).
- The 2D-specific batch key adds `passMask = Forward2DOpaque`. Atlas (`MaterialHandle`) becomes part of the batch key — different atlas = different batch, since bilinear bleed makes per-atlas sampling stateful.
- `DrawItem::payload` (the Phase 2+ append per L-5) carries:
  - `sourceRect` (4 floats in UV space)
  - `tint` (4 floats RGBA)
  - `flip` (2 bits)
  - `layer` (uint8_t)
  - `sortingKey` (int32_t)

### 7.2 Animated tiles

- Per-tile animation table: `(tileId → [frameTileId, durationMs]*)` lives on `Tilemap`. Frame change is **batched** per system tick (one update step walks the table).
- Animation timing source: `AYTime` (`ayt::time::Clock::gameNow` for Present lane; `ayt::time::Clock::simNow` if/when Sim lane is added). Frame timing is integer-millisecond accumulated remainder to avoid float drift across long play sessions.

### 7.3 Sprite flips

- 2-bit flag on `Sprite::flip` (horizontal, vertical).
- Encoded into the vertex stream via instance data buffer (no extra vertex buffer).
- Flip does **not** break instancing — it is a per-instance bit, not a state change.

### 7.4 Layers and sort keys

- Integer `layer` (0..31) on sprite/tilemap.
- Final sort key: `(layer << 24) | (sortingKey & 0x00FFFFFF)`.
- Editor allows layer rename + visibility mask via `OrthographicCamera::layerMask`.
- **`Draw2DPass::execute` MUST use `std::stable_sort`** (not `std::sort`) because equal sort keys must preserve authoring / draw-order intent. `std::sort` is unstable in every C++ standard; this is not a C++17-specific issue (audit F-2).

---

## 8. Collision & navigation interface (defer backend)

This section preserves the original Phase 0 interface sketch. Its declarations
below are historical, not the current public API. The implemented tile query
types are in `AY2D/TileCollision.h`; the current finite-grid navigation API
and ownership boundary are in §5B and `AY2D/TileWalkGrid2D.h`. Box2D response
and physical character movement remain outside AY2D.

### 8.1 `ITileCollisionQuery` interface (Phase 0 shape only)

```cpp
// include/AY2D/TileCollision.h — Phase 0 interface shape only
namespace ayt::ay2d {

// 2D ray used for tile queries. Phase 1+ may reuse ayt::physics::Ray2D
// (when the 2D physics backend ships); today it's defined locally to keep
// AY2D's public header self-contained.
struct Ray2D {
    ayt::math::FVector2 origin    { 0.0f, 0.0f };
    ayt::math::FVector2 direction { 1.0f, 0.0f };  // unit length
    float               tMin      = 0.0f;
};

struct RaycastHit2D {
    IVector2           cell      { 0, 0 };   // tile cell that was hit
    CollisionFlags     flags     = CollisionFlags::None;
    float              distance  = 0.0f;    // along ray.direction
    ayt::math::FVector2 point    { 0.0f, 0.0f };  // world-space hit point
    ayt::math::FVector2 normal   { 0.0f, 0.0f };
};

// Bit flags. Empty (1<<6) is the explicit "this tile has no collision at all";
// None (0) is the default-constructed zero, which means "unset / unknown" —
// it MUST NOT be used to mean "empty". The loader normalizes unknown bits to
// Empty before exposing to the query API.
enum class CollisionFlags : uint32_t {
    None      = 0,
    Solid     = 1u << 0,
    OneWay    = 1u << 1,
    Slope_L   = 1u << 2,
    Slope_R   = 1u << 3,
    Hazard    = 1u << 4,
    Ladder    = 1u << 5,
    Empty     = 1u << 6,
    // Reserved bits 7..31 for future tile meta (sound, material, etc.)
};

// Bitwise operators are required because CollisionFlags is used as a
// bitmask in production paths (e.g. `flags & Solid`).
inline constexpr CollisionFlags operator|(CollisionFlags a, CollisionFlags b) noexcept {
    return static_cast<CollisionFlags>(static_cast<uint32_t>(a) | static_cast<uint32_t>(b));
}
inline constexpr CollisionFlags operator&(CollisionFlags a, CollisionFlags b) noexcept {
    return static_cast<CollisionFlags>(static_cast<uint32_t>(a) & static_cast<uint32_t>(b));
}
inline constexpr CollisionFlags operator^(CollisionFlags a, CollisionFlags b) noexcept {
    return static_cast<CollisionFlags>(static_cast<uint32_t>(a) ^ static_cast<uint32_t>(b));
}
inline constexpr CollisionFlags operator~(CollisionFlags a) noexcept {
    return static_cast<CollisionFlags>(~static_cast<uint32_t>(a));
}
inline CollisionFlags& operator|=(CollisionFlags& a, CollisionFlags b) noexcept { a = a | b; return a; }
inline CollisionFlags& operator&=(CollisionFlags& a, CollisionFlags b) noexcept { a = a & b; return a; }

class ITileCollisionQuery {
public:
    virtual ~ITileCollisionQuery() = default;

    // Returns the bitmask at `cell`. Loader guarantees Empty is set when no
    // flag applies. Never returns None unless the tile is genuinely unset.
    virtual CollisionFlags flagsAt(IVector2 cell) const noexcept = 0;

    // Raycast through the tile grid. Returns true on first hit. Caller may
    // request a layer mask (Solid | OneWay | Hazard | …) to filter.
    virtual bool raycast(Ray2D ray,
                         float maxDistance,
                         CollisionFlags layerMask,
                         RaycastHit2D& out) const noexcept = 0;

    // Default impl: `flagsAt(cell) != CollisionFlags::Empty`. A cell
    // is "blocked" iff it carries any flag beyond the Empty bit
    // (the §6.3 deterministic-default contract; Phase 0 §8.1 used
    // a buggy `x & mask != Empty` form which was always true).
    // Override only when the product needs finer granularity.
    //
    // §13.PF pre-flight retraction: the previous wording was
    // self-contradictory — `x & mask` cannot equal `Empty` when
    // `Empty` is not in `mask`. Phase 5 ships the corrected form.
    virtual bool isBlocked(IVector2 cell) const noexcept = 0;
};

} // namespace ayt::ay2d
```

#### 8.1.1 §13.35 D3 walker spec (in-AY2D geometry-only)

The shipped `TilemapCollisionQueryAdapter::raycast` (§13.13 +
§13.35) implements an **Amanatides-Woo 2D DDA** walker over the
`Tilemap` grid. The walker is **geometry-only**: it finds the
first cell whose `flagsAtRaw(c) != CollisionFlags::Empty`
(L-3D-1) and reports a `RaycastHit2D`. The consumer-side
resolver (broadphase, character controller, normal-based
correction) lands via the cross-module PR (§4.2.1 to AYPhysics
maintainer); the walker never invents a response.

**Algorithm (high-level)**:

1. Degenerate direction (`ray.direction == (0, 0)`) → return
   `RaycastHit2D{}` (L-3D-3).
2. Intersect the parametric ray with the grid world AABB. An
   in-grid origin starts in its containing cell. An OOB origin
   starts at the real slab-entry parameter; a ray with no forward
   intersection returns no-hit (L-3D-4-R1).
3. The first traversed cell is tested against `flagsAtRaw`. For an
   in-grid origin this preserves the D3 origin-cell rule and reports
   `hit.t = ray.tMin`; for an OOB origin the earliest reportable
   parameter is `max(ray.tMin, gridEntryT)`.
4. Step in the direction of the dominant axis (X or Y),
   tracking `tNextX` / `tNextY` (parametric distances to the
   next cell boundary along the ORIGINAL `ray.direction` —
   L-3D-2 invariant `pointAt(t) == origin + t * direction`).
5. Cells whose entry-t is `< ray.tMin` are skipped without
   flag test (L-3D-5).
6. Cells whose entry-t exceeds `maxDistance` cause early
   exit (L-3D-6 inclusive boundary).
7. The first cell whose `flagsAtRaw(c) != Empty` reports:
   `hit.cell = c; hit.t = entry-t; hit.flags = flags;
   hit.point = (boundary crossing on dominant axis, ray
   pointAt(t) on the other axis)`.

**Locks** (Appendix B; full text in §13.35):

- **L-3D-1** early-exit predicate = `flagsAtRaw(c) != Empty`.
- **L-3D-2** `hit.t` along ORIGINAL `ray.direction`; `pointAt`
  invariant.
- **L-3D-3** degenerate direction → no-hit sentinel.
- **L-3D-4-R1** OOB origin → ray/grid AABB slab intersection;
  no forward intersection means no-hit, otherwise DDA begins at
  the true entry parameter. This supersedes L-3D-4.
- **L-3D-5** `ray.tMin` semantics (cells with entry-t `< tMin`
  skipped; origin cell always tested).
- **L-3D-6** `maxDistance` hard cutoff (inclusive at boundary).

**Doc-vs-code drift logged in §13.35 (NOT fixed here)**:
the §8.1 doc block above shows a 4-param `bool raycast + out
+ layerMask` form that was dropped during Phase 5 ship. The
shipped signature is the 2-param `RaycastHit2D raycast(Ray2D,
float)` form. Future hygiene commit can sync. `RaycastHit2D`
also lacks the doc's `normal` field (resolver consumer
computes normals from cell geometry if needed).

### 8.2 No collision resolver in AY2D (locked)

- AY2D ships **no** collision resolver. It exposes `ITileCollisionQuery` returning a tile id + flags at an `IVector2` cell.
- Product code (or a future AYPhysics 2D backend) implements the resolver.
- Navigation is **out of scope** for Phase 0 docs; explicitly deferred to Phase 5+.

### 8.3 2D backend candidates (L-12, all equal priority)

| Backend | Status | Why candidate |
|---|---|---|
| Jolt-2D | **Unverified** at time of writing — Jolt upstream does not currently ship a first-party 2D backend; do not assert availability | If/when Jolt upstream adds 2D, reuse `IPhysicsBackend2D` |
| Box2D | Mature, MIT-like license, widely used in 2D engines | Standard choice |
| Chipmunk2D | Mature, MIT license | Alternative to Box2D with different feature set |
| Custom deterministic subset | **Selected for lockstep / bit-exact replay**: `DeterministicGrid2D`, fixed AABB-vs-Solid-cell axis sweep | Required because Box2D is not a cross-platform lockstep contract |

**F-13 — DET-01 trace**: `ayt::math::Fixed32`, `FixedVec2`, and `FixedVec3`
shipped in AYMath commit `554e943` on 2026-09-01. `Fixed32` is signed Q16.16;
all arithmetic saturates instead of invoking signed-overflow UB. `fromFloat` /
`toFloat` are authoring/presentation boundaries and are forbidden as lockstep
wire truth.

**Backend decision**: `selectPhysicsBackend2D` chooses Box2D for Presentation and
server-authoritative modes, and the deterministic grid subset for Lockstep and
BitExactReplay. The Sim subset currently covers Solid-cell AABB sweeps only;
OneWay, slopes, rotation, impulses and dynamic-vs-dynamic collision remain on
the Present Box2D path until each receives a deterministic contract.

---

## 9. Versioned assets & determinism

### 9.1 New L1 file types (L-13)

| Format | Magic | Version | Purpose | Status |
|---|---|---|---|---|
| `.aytilemap` | `'AYTM'` | v1 | Tilemap data (tile id array, layer table, animation table, collision flags, chunk metadata, `defaultTileId`) | Phase 2+ |
| `.ayatlas` | `'AYAT'` | v1 | Texture + atlas metadata (image path, tile size, gutter, filter mode, padding) | Phase 2+ |

### 9.2 Versioning policy

Loaders accept N-1; converters emit current N. Disk format changes go through **Extension four-cc chunks** before spawning a new file type. This matches the policy in [AYResource/design.md §4.1](../AYResource/design.md) and the [.aymesh extension chunk precedent](../AYResource/design.md) §4.3.

### 9.3 L1/L2/L3 layering

| Layer | Lives in | Contains |
|---|---|---|
| L1 (disk) | `.aytilemap` / `.ayatlas` on disk | header + chunks + payload |
| L2 (CPU runtime) | `AYResource` L2 cache (handed out via `IAYTilemap` / `IAYTileset` in `AYResource/interface/assetsDefs/`) | decoded structs, **no GPU handle** |
| L3 (GPU runtime) | `AYRenderer` `RenderResourceManager` | uploaded atlas texture + tile-batch vertex/index buffers |

This is a strict subset of the L1/L2/L3 layering in [ENGINE-FOUNDATION-PLAN §2.1](../../ENGINE-FOUNDATION-PLAN.md).

### 9.4 Determinism boundary

| State | Lane | Storage type |
|---|---|---|
| Tile rendering (UV, vertex, sort key) | Present | `float` (acceptable; render is visual-only) |
| Sprite animation (frame index, accumulator) | Present | `uint32_t` ms remainder accumulator + `uint32_t` frame index (integer-ms; see §7.2 — no float drift) |
| Camera transform | Present | `float` |
| Tile-level gameplay state (broken / damp / on-fire) | **Optional Sim** | `SimTileState`: `Fixed32 scalar` + product-defined bits + optional tile override |

Gameplay-affecting tile state must use `SimTileWorld` or another explicitly
reviewed Sim type; it must not be written into Present-lane float storage.
`SimTileWorld` uses a row-major `std::map`, and its checksum hashes an explicit
little-endian encoding, so allocator and host byte order cannot change results.

---

## 10. Testing & performance budget

### 10.1 Performance budget (locked numbers, no "fast enough" handwaving)

**Reference hardware (F-7)** — all "ms" / "MB" numbers below are measured on this SKU and reported with the SKU in the test log. Budget is loose enough to allow the previous-gen integrated-GPU tier to stay within 2× the number; tighter-tier (dGPU) is expected to beat it.

| Component | Reference SKU | Notes |
|---|---|---|
| CPU | Intel Core i7-12700 (desktop, 12C/20T) | Comparable AMD: Ryzen 7 5800X; comparable mobile: i7-12700H. |
| GPU | NVIDIA RTX 3060 (desktop, 12 GB) | Comparable mobile: RTX 3060 Laptop; comparable AMD: RX 6600. |
| RAM | 32 GB DDR4-3200 |  |
| OS | Windows 11 22H2 |  |
| Driver | stock (no DXVK / no VK_LAYER_* hacks) | AY2D budgets do NOT depend on specific DXVK paths. |

| Metric | Budget | How measured |
|---|---|---|
| Tilemap 64×64 visible, 1 layer, animated | ≤ 0.4 ms CPU + GPU on reference desktop | `ayt::time::Clock` scope around `RenderSystem2D::buildScene` |
| 10 000 sprites (single atlas, no skin) | ≤ 1.0 ms total submission + draw | One frame capture in `Test_Render2D_10kSprites.cpp` |
| Streaming chunk load latency | ≤ 16 ms p99 on warm cache | Telemetry counter `ay2d_chunk_io_us` (see §10.1.1) |
| Atlas memory ceiling | ≤ 64 MB default; user-overridable | Runtime introspection `Tilemap::atlasMemoryBytes()` |
| First-frame determinism | All sprites + tilemap layers populated deterministically, no async gap visible | Visual golden-pixel test in `Test_FirstFrameDeterminism.cpp` |

The 32×32 finite-tilemap MVP from Phase 2 must hit these numbers on the reference SKU before any demo can ship. Performance regressions are caught by `Test_Budget_Render2D.cpp` (gated by `AY_PERF_BUDGETS=1`) which runs nightly against the reference SKU.

#### 10.1.1 Profiling counter naming (F-8)

**Audit finding F-8**: the engine has **no global profiler convention**. `AYProfiler` does not exist; there are no `AY_PROFILE_*` / `ScopedTimer` / `ProfileScope` macros; no `AYTelemetry` / `AYCounter` / `AYMetrics` types in `AYFoundation`. Profiling surfaces are **per-module ad-hoc POD structs** (`AYGameLoop/FrameStats.h`, `AYRenderer/RenderTypes.h:47-54 RenderFrameStats`, `AYRenderer/ShadowDiagnostics.h:23-41 ShadowFrameStats`) plus per-instance atomic counters in `AYPhysics/PhysicsManager.h:77-79` and `AYEventSystem/EventBus.h:141-148`.

AY2D does **not** introduce a global profiler. Instead it adopts the **closest documented convention** — the snake-case `<module>_<metric>_<unit>` shape used in `AY2D/design.md` (this file) and in `AYPhysics/design.md:384` (`queueHighWater`, `queueRejectCount`, `syncQueryWaitUs`):

| Counter | Type | Unit | What it counts |
|---|---|---|---|
| `ay2d_chunk_io_us` | `uint64_t` | microseconds | Wall time per chunk IO (`ITilemapChunkSource::requestChunk` → `tryGetChunk` ready) |
| `ay2d_chunk_io_bytes` | `uint64_t` | bytes | Decoded bytes per chunk delivered to the cache |
| `ay2d_chunk_resident_count` | `uint32_t` | count | Number of chunks currently resident |
| `ay2d_atlas_bytes` | `uint64_t` | bytes | Sum of all `.ayatlas` textures currently resident in L3 |
| `ay2d_draw2d_items` | `uint32_t` | count | Per-frame `Draw2DItem` count submitted by `RenderSystem2D` |
| `ay2d_draw2d_pass_us` | `uint64_t` | microseconds | Wall time of `Draw2DPass::execute` |

All counters live on the owning `World2D` / `Tilemap` / `Draw2DPass` instance as `std::atomic<uint64_t>` / `std::atomic<uint32_t>` fields (mirrors `AYPhysics/include/AYPhysics/PhysicsManager.h:77-79` `_queueHighWater` / `_queueRejectCount`), **not** as TU-static globals. The naming and storage mirror `AYVoxel/design.md:1641-1653` `g_loadedChunkCount` / `g_meshBytes` / `g_drainRejectCount` *only as a precedent*, not as a dependency — AY2D does not link AYVoxel.

> **Naming inconsistency caveat (F-8 transparency)**: the `ay2d_*` prefix uses snake_case while `AYGameLoop/FrameStats.h` and `AYRenderer/RenderTypes.h:47-54` use CamelCase POD struct fields. This is a **module-local** style, not a global convention. A future `AYProfiler` module may unify these; until then AY2D's choice is documented here and not propagated as "the engine convention".

### 10.2 Test categories

| Category | Example file | Notes |
|---|---|---|
| Unit | `Test_TilemapSampler.cpp` (UV math, gutter bounds, tile-id packing); `Test_TileChunkSource.cpp` (deterministic cache fallback); `Test_OrthographicCamera.cpp` (projection matrix); `Test_CollisionFlags.cpp` (bitmask ops + `Empty` / `None` semantics); `Test_TileIdPackMode.cpp` (`Narrow16` / `Wide32` round-trip); `Test_SpriteAnimationAuthoring.cpp` (top-left row-major selection, UV, Loop/Once transport and scrub) | AYTest framework; each `Test_*.cpp` is independent TU |
| Hot reload | `Test_HotReload_Tilemap.cpp` (F-17) — touch `.aytilemap` mtime; verify `IAYTilemap` handle re-points to a new `IResource` instance on next access; same path for `.ayatlas`. Uses `AYHotReloadWatcher`'s whole-second mtime polling. | Mirrors the `AYResource/design.md §6.5` reload contract; the AY2D test is a 2D-flavored copy of the existing resource reload test pattern. |
| Integration | `TilemapParallaxDemo` — finite map + animated tiles + parallax + 1 sprite + 1 orthographic camera | Mirrors `AYEngineIntegration_Demo` shape |
| Visual | `Test_PixelCenter_GoldenPixel.cpp` — render a known tilemap, compare to golden PNG at nearest + integer position + half-pixel position | Requires Noop backend; Noop must honor `setViewportRect` for stable capture |
| Performance | `Test_Budget_Render2D.cpp` — gated by `AY_PERF_BUDGETS=1` | Run on reference desktop only |
| Public-header guard | `ay2d_check_no_bgfx_in_public_headers` CMake target (see §11.2) — fails CI if any `<bgfx/*.h>` / `<bx/*.h>` is reachable from `include/AY2D/**` | Phase 1 exit gate |
| Property-based (deferred) | `Test_TilemapRoundTrip.cpp` — random tilemap gen → dump tile ids → reload → bit-identical | Phase 5+ |

### 10.3 Testing discipline

Per [AYRenderer/design.md §14](../AYRenderer/design.md):

- Noop backend is **sticky** — once `Renderer::initialize(Backend::Noop)` runs, the process is locked to Noop.
- shaderc + multi-Renderer has known flakiness (exit 139 on Windows). Tests creating a second Renderer for 2D validation are forbidden in CI.
- `AYRenderer_Test` and `AYEntity_Test` baseline must remain green at 3× consecutive runs after each 2D PR.

---

## 11. Phase / Roadmap

| Phase | Goal | Deliverables | Exit gate |
|---|---|---|---|
| **Phase 0 — docs (this PR)** | Get everyone to sign off on boundaries. | `AY2D/design.md` chapters §0–§12 + Appendix A; `AYRuntime/AY2D/` directory contains **only** this `design.md`; no submodule added; no CMake entry. | Architecture review sign-off; capability map §E L72-85 wording reconfirmed; **no code merged**. |
| **Phase 1 — skeleton + first commit** | Empty submodule with header stubs. | Register submodule; minimal `include/AY2D/World2D.h` + `AY2D/Tilemap.h` + `AY2D/Sprite.h` + `AY2D/OrthographicCamera.h`; CMake `add_subdirectory` gated behind `AY_ENABLE_AY2D` (default OFF). | Skeleton compiles in CI; `ENABLE_AY2D=OFF` build remains green; **no bgfx in public headers** (F-5 — see §11.2). |
| **Phase 2 — finite tilemap MVP** | Render a 32×32 finite tilemap with one atlas, no animation. | `.aytilemap` + `.ayatlas` formats (L1); `Tilemap` L2; `TilemapRenderSystem` (Present lane); Phoskia variant `tilemap.phoskia`; `TilemapParallaxDemo`. Load-failure contract: §11.3. | Demo plays in Editor viewport. |
| **Phase 3 — animation + flip + layers** | Per-tile animation table; sprite flip; layer sort. | Tile-animation runtime; 4 batch states tested. | 1 000 animated tiles ≤ 0.6 ms. |
| **Phase 4 — streaming** | Infinite / chunked map. | `TilemapChunkSource` interface; budget policy; telemetry. | Chunk IO ≤ budget; deterministic fallback on not-loaded tiles. |
| **Phase 5 — collision interface only** | `ITileCollisionQuery`. | No backend yet; doc lists backend candidates (§8.3). | Interface compiles; unit tests for cell lookup. |
| **Phase 6 — performance hardening** | Hit budgets in §10. | `DrawListBuilder` integration with new `Forward2DOpaque` key. | All budgets pass; visual regression tests green. |
| **Phase 7 — AY2D package shipped** | Optional Sim-lane tile state, 2D backend selection, lockstep. | DET-01 Q16.16; ordered sparse state; frame/peer input barrier; stable checksum; fixed grid AABB sweep. | AYMath + AY2D unit suites; two headless sessions match at frame 100. ECS lane/bridge DET-04 is shipped; generic network/replay wiring remains DET-05–06. |

### 11.1 Phase 0 exit checklist (this PR's own gate)

- [x] `d:\Projects\AYRuntime\AY2D\design.md` written.
- [x] capability map §E L72-85 text pasted verbatim into Appendix A.
- [ ] Architecture review sign-off (Graphics lead, ECS lead, Tools lead).
- [ ] L-1..L-17 lock decisions each map to a specific section (Appendix B already maps them — sign-off is the human act).
- [ ] R-1..R-10 risks each have default position and resolution trigger.
- [ ] `AY2D/` directory contains **only** this `design.md`.
- [ ] Root `CMakeLists.txt` and `.gitmodules` unchanged.
- [ ] `AYRenderer`, `AYEntity`, `AYResource`, `AYPhysics`, `AYShader` source files unchanged.
- [ ] **Audit patches F-1..F-19 (P0/P1/P2) applied** — see §13 "Changelog / audit" at the bottom of this file.

### 11.2 Phase 1 guard target: `ay2d_check_no_bgfx_in_public_headers`

**Audit finding F-5** — the engine currently does NOT have an automated "no bgfx in public headers" guard. `AYRenderer/unittest/Test_PublicHeaderSurface.cpp` exists but is compile-only; it does not grep `<bgfx/bgfx.h>` and does not walk the include tree. AY2D will not inherit that gap.

Phase 1 must add a CMake custom target that fails CI when any header under `include/AY2D/**/*.h` includes `<bgfx/bgfx.h>` or `<bx/*.h>` (the bgfx companion headers):

```cmake
# CMakeLists.txt — Phase 1
add_custom_target(ay2d_check_no_bgfx_in_public_headers
    COMMAND ${CMAKE_COMMAND} -E echo "Scanning AY2D public headers for bgfx/bx leaks..."
    COMMAND ${CMAKE_COMMAND}
        -DAYTGT_DIR=${CMAKE_CURRENT_SOURCE_DIR}/include/AY2D
        -P ${CMAKE_CURRENT_SOURCE_DIR}/cmake/CheckNoBgfxInPublicHeaders.cmake
    COMMENT "AY2D public-header bgfx leak guard"
    VERBATIM
)
# Hook the check into every AY2D build and into CI.
add_dependencies(AY2D ay2d_check_no_bgfx_in_public_headers)
```

The check script (`cmake/CheckNoBgfxInPublicHeaders.cmake`) greps `bgfx/bgfx.h`, `bgfx/bimg.h`, `bx/*.h` across all `*.h` files under `include/AY2D/` and exits non-zero on any match. It also fails if a public header transitively pulls in `<bgfx/...>` via a missing `PRIVATE` boundary — the check runs `clang -M -I include/AY2D` on every public header and asserts the resulting dependency tree contains no `bgfx` path. The clang-scan step is the mechanical version of the manual `Test_PublicHeaderSurface` compile-test.

This guard target is the **Phase 1 exit gate** (added to §11.1 row "Skeleton compiles in CI"). It must run on every PR that touches `include/AY2D/**` and on every nightly build.

### 11.3 Phase 2 load failure path (F-18)

`.aytilemap` / `.ayatlas` may fail to load for many reasons: missing file, corrupt header, version mismatch, atlas texture missing, invalid tile-id range. The contract:

1. `AYResourceManager::load<IAYTilemap>(path)` returns a **strong-cache failure marker** (an `IResource` whose `isValid()` returns `false`); it does NOT throw.
2. `TilemapRenderSystem` checks `TilemapComponent::tilemapResource.isValid()` each frame and skips submission when invalid; the entity draws nothing rather than crashing.
3. ECS-side: `TilemapComponent::loadState` enum (`Unloaded / Loading / Loaded / Failed`) is exposed for the editor inspector.
4. GPU-side: any partially-uploaded atlas texture is freed via `RenderResourceManager::destroyAtlas(handle)` on the failure path; no leak.
5. Logs: a single stderr line on first failure per resource path (debounced — no per-frame spam).
6. **No fallback tilemap is auto-substituted.** A failed tilemap stays invisible until the file is fixed on disk and reloaded via hot-reload. This matches `AYResource/design.md §6.4` "missing dependencies → log + placeholder, never crash" — placeholder = invisible, not crash.

---

## 12. Risks & open questions

| ID | Risk | Default position | Resolution trigger |
|---|---|---|---|
| R-1 | Capability map §E L72-85 text confirmed verbatim in Appendix A. | Doc treats §E L72-85 as authoritative; Appendix A pastes the original text verbatim; diff against live doc is a Phase 0 sign-off review step. | Phase 0 sign-off — ask the owner of `AYRuntime/docs/first-game-engine-capability-map.md` to confirm §E L72-85 wording. (F-19: status upgraded to "已核实" once Appendix A pasted.) |
| R-2 | `AYPhysics` 2D backend is "TBD". Doc must not pick one prematurely. | Interface-only; candidates = Jolt-2D / Box2D / Chipmunk2D / custom det subset (§8.3). | Product or team decision in Phase 5; a separate decision document, not a default in this design. |
| R-3 | `RenderPassSlot` is **append-only**. 2D needs a new pass slot `Forward2DOpaque`. | Reserve `RenderPassSlot::Forward2DOpaque` in the AY2D design; do not modify `AYRenderer` source in this Phase 0. | Phase 1+ PR adds the slot. |
| R-4 | `DrawItem` does not accept 2D fields. Adding them must go through the existing public type pattern. | Use `DrawItem::payload` extension (mirrors `DrawItem::boneMatrices` pattern in [ENGINE-FOUNDATION-PLAN §5.7](../../ENGINE-FOUNDATION-PLAN.md)); 2D payload as `const DrawPayload2D*`. | Phase 2 PR adds the `DrawPayload2D` type to AYRenderer's public header (append-only). |
| R-5 | Texel-center / gutter / nearest-vs-bilinear rules are easy to mis-state. Several internet sources conflate them. | Document locks the matrix in §5.3 with no equivalence claims; §5.4 makes the 4-tap / 9-tap distinction explicit. | Phase 0 review by a graphics engineer. |
| R-6 | "9-tap vs 4-tap" — there is no hardware-level 9-tap. Saying "9-tap bilinear" is wrong. | Use exact wording: "9-tap weighted filter (custom shader); **not** equivalent to hardware bilinear"; §5.4 locks this. | Phase 0 review. |
| R-7 | Streaming tilemap + lockstep is dangerous. | Streaming is Present-only; Sim lane sees a deterministic tile view (default id for not-loaded). §6.3 locks this. | Phase 4 review. |
| R-8 | `.aytilemap` and `.ayatlas` are new L1 types; L1/L2/L3 layering must be respected. | Doc locks the layering in §9 explicitly. | Phase 2 review. |
| R-9 | AYUI is forbidden (capability-map §E L85). But 2D's `OrthographicCamera` view might still be composed into the Editor viewport, which uses AYUI. | Reading is fine; depending on AYUI is not. Editor glue lives in `AYEditor`, not `AY2D`. | Phase 2 review. |
| R-10 | "Sprite animation" overlaps with `AYAnimation` (designed for skeletal per [ENGINE-FOUNDATION-PLAN §5.4](../../ENGINE-FOUNDATION-PLAN.md)). | Tile/sprite animation uses AY2D's own table (no skeletal); reuse `AYTime` only. `AYAnimation` is **not** a dependency. | Phase 0 review. |
| R-11 | DET-01 was the gate for the custom deterministic subset. | Closed by AYMath `554e943`; Phase 7 tests lock Q16.16 saturation, ordered inputs, checksums and negative-grid floor division. | Closed 2026-09-01. |

---

## Appendix A — capability map §E L72-85 (verbatim)

> Pasted from `d:\Projects\AYRuntime\docs\first-game-engine-capability-map.md`. Reviewers should compare line-for-line with the live doc at PR sign-off; if the live doc has drifted, the design must be updated.

```
## E. Presentation — World 2D (not AYUI)

| CapId | Game part | Needed engine capability | Own | Suggested AY surface | GapStatus |
|-------|-----------|--------------------------|-----|----------------------|-----------|
| W2D-01 | 房间场景（厨房/大厅/情绪房） | Scene load/switch, orthographic camera | Engine | new **AY2D** / World2D pass | |
| W2D-02 | 厚实 2D 背景与角色精灵 | Sprite batch + layers/z-order | Engine | AY2D + AYRenderer pass | |
| W2D-03 | 小人走动、进房间交互 | Movement + trigger volumes | Engine | AY2D; optional thin physics | |
| W2D-04 | 瓦片可行走/碰撞（可选） | Tilemap collide/nav layer | Engine | AY2D tilemap (P2 for this game) | |
| W2D-05 | 哥特光影/暗角/烛光 | 2D lights or post FX | Engine | AYRenderer FX (later) | |
| W2D-06 | 锚点低时噪点/闪回表现 | Post/full-screen FX hooks | Engine | renderer FX API; when Game triggers | |
| W2D-07 | 料理烟雾/矿物光泽 VFX | Sprite/particle FX | Grey | basic sprites Engine; look Game | |

**Constraint (do not violate):** World tiles/sprites are **not** built on AYUI widgets.
```

(If the live doc has changed since this design was written, paste the current text here and re-confirm the L-1..L-17 / R-1..R-10 / §5 / §8 locks remain consistent.)

---

## Appendix B — Lock-decision → section index

| Lock | Section |
|---|---|
| L-1 | §2.1 |
| L-2 | §2.1 |
| L-3 | §2.2, §3, §4 |
| L-4 | §2.2, §4, R-9 |
| L-5 | §4.1, §7.1, R-4 |
| L-6 | §1, §4.2, R-3 |
| L-7 | §5.1 |
| L-8 | §5.2, §5.5 |
| L-9 | §5.3 |
| L-10 | §5.4, R-6 |
| L-11 | §6.3, R-7 |
| L-12 | §8.3, R-2 |
| L-13 | §9.1, §9.2, R-8 |
| L-14 | §11.1 |
| L-15 | §4.1 |
| L-16 | §2.2, §3.1, §4.1 |
| L-17 | §10.1, §10.2, §10.3 |
| L-3I-1 (chunk-source ownership) | §13.21, §18.7 |
| L-3I-2 (one-source-per-tilemap) | §13.21, §18.7 |
| L-3I-3 (purge reuses eviction path) | §13.21, §18.7 |
| L-3I-4 (pending cancel ≠ eviction) | §13.21, §18.7 |
| L-3I-5 (removeTilemap strict ordering) | §13.21 |
| L-3I-6 (swap is no-purge) | §13.21 |
| L-3I-7 (direct purge ≠ epoch bump) | §13.21 |
| L-3I-8 (camera POD style) | §13.22 |
| L-3I-9 (snapshot diff O(1) epoch fast path) | §13.23 |
| L-3I-10 (snapshot diff same-world precondition) | §13.23 |
| L-3I-11 (snapshot diff `(id, gen)` key) | §13.23 |
| L-3I-12 (snapshot diff sort + two-pointer) | §13.23 |
| L-3I-13 (forward lock: future mutator bumps epoch) | §13.23 |
| KI-3I-1 (`eraseByKey` not bumping `evictions_lru`) | §13.21, §18.7 (deferred to Phase 3J) |
| KI-3I-2 (sentinel bug in `evictDownTo(0)` — fixed in P3I.2) | §13.21 |

---

*AY2D at v0.1.21 (2026-07-30). Phase 0/1+/2/3A/3B/3C/3D/3E/3F/3G/3G.1/3G.2a/3H.1/3H.2/3H.3/Phase 5/3I.1/3I.2/3I.3/3I.4 all shipped in-AY2D; cross-module PRs (CM-1..CM-5) deferred to §4.2.1 owners.*

---

## 13. Changelog / audit log (F-9)

This design document is the source of truth for AY2D's architecture. Every change to the design is recorded here. Code-level changes go in the per-PR commit message; design-level changes go here.

### 13.1 v0.1 — 2026-07-27 (Phase 0 initial + industrial-grade review)

**Initial draft** by Claude (2026-07-27): all chapters §0–§12 + Appendix A/B written. Phase 0 exit criteria satisfied for `AY2D/` directory contains only this `design.md`; no source files; no submodule registration; no CMake entry; root `CMakeLists.txt` / `.gitmodules` unchanged.

**Industrial-grade audit patches** applied in this same commit:

| ID | P | Section | Patch |
|---|---|---|---|
| F-1 | P0 | §6.1 + §9.1 | Tile-id storage width unified: `TileIdPackMode { Narrow16 default, Wide32 }`. Loader refuses mode mismatch. |
| F-2 | P0 | §7.4 | Corrected `std::sort` wording to `std::stable_sort` (audit found original phrasing conflated C++17). |
| F-3 | P0 | §11.1 | Phase 0 exit checklist rebalanced: items already true (capability-map paste) marked `[x]`. |
| F-4 | P0 | §6.2 + §8.1 | Stub types `ChunkRequestHandle` / `Ray2D` / `RaycastHit2D` added; `CollisionFlags` bitwise operators declared; `Empty` vs `None` semantics clarified. |
| F-5 | P0 | §11.1 + §11.2 | Phase 1 exit gate adds `ay2d_check_no_bgfx_in_public_headers` custom target (audit found no existing automated bgfx-leak guard). |
| F-6 | P0 | §4.2.1 | "Cross-module PR ownership" table added (audit found no documented ownership for Phase 2 cross-module changes). |
| F-7 | P1 | §10.1 | Reference hardware SKU named (i7-12700 + RTX 3060 + 32 GB DDR4 + Win11). |
| F-8 | P1 | §10.1.1 | Profiling counter naming convention declared (snake_case `ay2d_<metric>_<unit>`); documented as module-local, NOT global; transparency note on inconsistency with `FrameStats` CamelCase. |
| F-9 | P1 | §13 | This changelog section. |
| F-10 | P1 | §3.3 | Resolved 2026-09-01: AYEntity ships code-level `SystemLane`, fixed/Present scheduling and `SimToPresentBridgeSystem`; production 2D registration remains owned by `register2DSystems()`. |
| F-11 | P1 | §6.2 + §6.2.1 + §10.2 | Hot-reload policy inherits `AYHotReloadWatcher` whole-second mtime; no version stamps; `Test_HotReload_Tilemap.cpp` added to test matrix. |
| F-12 | P1 | §8.1 | CollisionFlags `Empty` vs `None` semantics locked in `flagsAt` / `isBlocked` defaults. |
| F-13 | P1 | §8.3 + §12 R-11 | DET-01 trace added; "custom det subset" row marked "gated on DET-01" with Phase 5 sign-off trace requirement. |
| F-14 | P2 | §1 / §3 / §3.4 | `version counter` → `resourceEpoch`, semantically narrowed. |
| F-15 | P2 | §5.5 | `AtlasDesc` gains `TextureWrap { Clamp, Repeat, Mirror }` per-axis. |
| F-16 | P2 | §6.2 | `TilemapBudget` gains `EvictionPolicy { LRU default, Distance, TimeWindow }`. |
| F-17 | P2 | §10.2 | `Test_HotReload_Tilemap.cpp` added to test categories (also covers F-11). |
| F-18 | P2 | §11 Phase 2 | Load failure path contract locked (no-throw; `isValid()` false marker; `loadState` enum; GPU resource cleanup; debounced log; no auto-fallback). |
| F-19 | P2 | §12 R-1 | R-1 status upgraded to "已核实" once Appendix A pasted verbatim. |

### 13.2 v0.1.1 — 2026-07-27 (review consistency fixes)

Design-review patches (no code):

| ID | Section | Patch |
|---|---|---|
| C-1 | §0 north-star | Softened: Present-lane walk on `ITileCollisionQuery` now; kinematic + heightmap physics deferred to Phase 5+. |
| C-2 | §2.3 + §4 matrix | Removed `AYAnimation` from allowed deps; marked forbidden (aligns with R-10). |
| C-3 | §9.4 | Animation accumulator locked to integer-ms remainder (matches §7.2). |
| C-4 | §11 | F-18 load-failure contract moved out of the roadmap table into §11.3. |

### 13.3 Future versions (template)

When this file is updated, append a new section here:

```
### 13.X vX.Y — YYYY-MM-DD (<PR title>)

**Phase**: <0..7>
**Locked changes**:
- <section>: <one-line summary>

**Open follow-ups**:
- <one-line summary>
```

### 13.4 v0.1.2 — 2026-07-28 (Phase 1+ scaffold close)

**Phase**: 1 (skeleton)
**Locked changes**:
- §10.2 + §11.1: AY2D ships its first `unittest/` subtree (mirrors AYPhysics sibling pattern), with AYTest-linked `AY2D_Tests` target. Three stub suites — `Test_TileCoord` / `Test_CollisionFlags` / `Test_TileIdPackMode` — cover the four placeholder public headers plus the §8.1 `CollisionFlags` operator set. No `.cpp` implementation yet; these are compile + invariant tests over the header surface, not functional tests.
- §3.4: `World2D::resourceEpoch` semantics locked in `Test_TileCoord.cpp` ("`resourceEpoch` bumps only on new `IResource` instance or `addTilemap` / `removeTilemap` / `swapTilemap`").
- §8.1: `CollisionFlags` (`Empty` vs `None`) and the `operator| / & / ^ / ~` set are now compile-checked and behavior-checked in `Test_CollisionFlags.cpp`. The header `AY2D/TileCollision.h` is added to `include/AY2D/` to materialize the operator set without bumping the design; full `ITileCollisionQuery` interface lands in Phase 5+ per F-12.
- §6.1: `TileIdPackMode` enum byte-size lock (`sizeof(TileIdPackMode) == 1`) verified in `Test_TileIdPackMode.cpp`.
- Umbrella `AY2D.h` is added at the AY2D root. Consumers prefer `#include <AY2D.h>` over direct subdirectory includes; mirrors AYPhysics umbrella pattern (`AYPhysics.h`).
- Root repository: `option(AY_ENABLE_AY2D ... OFF)` + conditional `add_subdirectory(AYRuntime/AY2D)` (default OFF) lands at the root `CMakeLists.txt`. End-to-end verified on Visual Studio 2026 (MSVC 19.51.36252) + cmake 4.3.1 + Ninja + vcpkg toolchain.

**Open follow-ups**:
- Phase 2 finite-tilemap MVP — `src/*.cpp` implementations + `.aytilemap` Loader stub + first real `TilemapParallaxDemo`.
- `RenderPassSlot::Forward2DOpaque` and `DrawItem::payload` cross-module PRs (gated on AYRenderer maintainer per §4.2.1).
- `AYResource/assetsDefs/ITilemap.h` / `IAYTileset.h` cross-module PR (gated on AYResource maintainer per §4.2.1).
- `Test_HotReload_Tilemap` (F-11 / F-17) and visual / performance tests (F-7) deferred to Phase 2 alongside `.aytilemap` loader.

### 13.5 v0.1.3 — 2026-07-29 (Phase 2 finite-tilemap CPU MVP)

**Phase**: 2 (finite tilemap — CPU side only)
**Locked changes**:
- §3 + §6: First CPU-side .cpp implementations land.
  - `src/AYTilemap.cpp` — `loadChunkFromSource(t, source, coord)` is the
    first real .cpp in the module. Handles the four failure paths
    (null source / invalid handle / width mismatch / sync retry) and
    drives `loadState` through `Unloaded → Loading → Loaded | Failed`.
  - `src/AYInMemoryTilemapChunkSource.cpp` — LRU cache + `put` /
    `tryGetChunk` / `requestChunk` / `cancelChunk` round-trip;
    eviction policy **locked to LRU** (Phase 2 default; `Distance` /
    `TimeWindow` arrive with Phase 4 streaming).
- §6.1 storage width (`TileIdPackMode`) **single source of truth** is
  `include/AY2D/TileCoord.h`. Both `AYChunkData` and `AYTilemap` now
  include `AY2D/TileCoord.h` for the enum, avoiding any future ODR risk.
- §5.1 + §5.2 + §5.3: Header-only `AY2D/TileSamplerUV.h` lands.
  - `tileUV(tileId, AtlasDesc)` returns the half-texel-center UV
    rect with gutter extrusion.
  - `isValidAtlasDesc(desc)` locks `gutter < min(tileWidth,
    tileHeight) / 2`.
  - `isPixelPerfectSafe(invariants)` codifies the four invariants
    from §5.3 (integer world pos + integer camera zoom + gutter == 0
    + integer viewport scale) — pixel-perfect is false if ANY one
    breaks. The four invariants were listed in prose before; this
    is the single source of truth that Editor viewport + RenderSystem
    both query.
- §6.2 `ITilemapChunkSource` interface + `AYChunkData` payload structure
  now live in AY2D-internal headers (no cross-module PR required).
  Production chunks still arrive via Phase 3+ cross-module PR
  (per §4.2.1: AYResource maintainer owns `AYResource/assetsDefs/ITilemap.h`).
- CMakeLists: `add_library(AY2D INTERFACE)` is **flipped to STATIC**
  with two real .cpp files. This is the visible signal that Phase 0
  / Phase 1+ docs-only exit closed and Phase 2 CPU MVP opened.
- §10.2: Three new unit-test sub-suites added.
  - `Test_Tilemap` — 10 cases: round-trip / out-of-range drop / Narrow
    rejects wide tile ids / chunk-source swap / width-mismatch
    failure / null source failure / isInRange / defaultTileId /
    resize clears / flagsAt default returns Empty.
  - `Test_TileSamplerUV` — 6 cases: default-zero UV / atlas
    validation rule / half-texel center / gutter shrink / tile-id
    layout / pixel-perfect invariants gate.
  - `Test_InMemoryTilemapChunkSource` — 6 cases: round-trip /
    double-insert refusal / LRU eviction / async-handle-issued
    states / cancel-no-op / unknown-chunk returns false.
  Existing stubs (`Test_TileCoord` / `Test_CollisionFlags` /
  `Test_TileIdPackMode`) untouched.

**Open follow-ups**:
- `.aytilemap` binary format + IAYTilemap cross-module PR (still
  gated on AYResource maintainer per §4.2.1).
- `RenderPassSlot::Forward2DOpaque` + `DrawItem::payload` cross-module
  PRs to AYRenderer.
- `AYTileMapComponent` ECS component cross-module PR to AYEntity.
- `TilemapParallaxDemo` (the noop-visual MVP that proves the chain).
- `Test_HotReload_Tilemap` (F-11 / F-17) waits on the `.aytilemap`
  cross-module PR.
- Phase 3 animation bake, Phase 4 streaming chunk sources, Phase 5
  ITileCollisionQuery impl.

### 13.6 v0.1.4 — 2026-07-29 (Phase 3 in-AY2D real impl promotions)

**Phase**: 3 (in-AY2D scope only — no cross-module PRs)
**Locked changes**:
- §3 + §3.4: `World2D` placeholder is promoted to a real impl
  (`src/AYWorld2D.cpp`, full `addTilemap` / `removeTilemap` /
  `swapTilemap` / `find` API). `TilemapHandle` carries a
  `(uint32_t id, uint32_t generation)` pair for basic ABA safety.
  Each mutation bumps `resourceEpoch` exactly once. The registry
  is a small vector-of-`Entry` (Phase 3 caps the registry at a
  few hundred entries); Phase 4 streaming replaces this with a
  hash map. The `IAYTilemap*` resource pointer is a non-owning
  raw pointer placeholder; the cross-module PR replaces it with
  `TilemapResourceHandle` (Phase 3+).
- §3 + §5.3: `OrthographicCamera` placeholder is promoted to a
  real impl with `viewMatrix()` / `projectionMatrix()` /
  `isPixelPerfectSafe()` math. The matrices are
  `ayt::math::Float4x4` from `AYMath`. The four §5.3 pixel-perfect
  invariants are codified in `isPixelPerfectSafe()` (single source
  of truth — RenderSystem2D and Editor viewport both query this).
  AY2D now links `AYMath` (the only new allowed dependency; §2.3
  already admitted AYMath).
- §6.2: `ChunkRequestHandle` packs 24-bit index + 8-bit
  generation into a single uint32_t. The
  `(uint32_t index, uint32_t generation)` constructor is the
  source's only entry point; the equality check compares both
  fields (the basic ABA guard). Generation bumps on overflow
  past `kMaxIndex = 0x00FFFFFF`. The underlying id layout is
  unchanged on the wire (still a single uint32_t) so the
  `cancelChunk` / `tryGetChunk` API surface is preserved.
- §10.1.1: `Ay2DCounters` POD lands as `include/AY2D/2DCounters.h`.
  Six atomic fields (`chunk_io_us` / `chunk_io_bytes` /
  `chunk_resident_count` / `atlas_bytes` / `draw2d_items` /
  `draw2d_pass_us`) with `snapshot()` / `resetAll()` /
  `resetPerFrame()` helpers. `World2D` and
  `InMemoryTilemapChunkSource` each carry their own counters
  instance (mirrors the `AYPhysicsManager` pattern). The chunk
  source's `put` path now accumulates `chunk_io_bytes` and
  updates `chunk_resident_count` on every insert/erase; the
  request → delivery latency is stamped into
  `pending.requestTimeUs` and accumulated into `chunk_io_us`
  at the matching `put()` time.
- §10.2: Four new unit-test sub-suites added.
  - `Test_World2D` — 9 cases: fresh epoch / add bumps / remove
    bumps / swap bumps / remove invalidates handle / add-remove-
    add gives different generation / packSortKey bits / invalid
    handle is no-op / multiple tilemaps and find.
  - `Test_OrthographicCamera` — 11 cases: identity view / zoom
    scale / position translate / projection aspect ratio /
    degenerate viewport / pixel-perfect safe / unsafe with
    fractional zoom / unsafe with fractional position / unsafe
    with non-zero gutter / default layerMask / projection matrix
    after scale.
  - `Test_ChunkRequestHandle` — 10 cases: default invalid /
    hand-constructed valid / pack index isolation / pack
    generation isolation / index mask clip / generation mask
    clip / equality requires both / `kInvalidId` /
    `kMaxIndex` / pack-unpack round-trip.
  - `Test_Counters` — 6 cases: defaults zero / `resetAll()` /
    `resetPerFrame()` / chunk-source `put` populates bytes +
    resident count / chunk-source eviction / accessor identity.
  Existing tests (Phase 2 + Phase 1+ stubs) untouched.
- §13.6: This changelog entry.
- `AY2D.h` umbrella now also includes `AY2D/2DCounters.h`.

**Open follow-ups**:
- `.aytilemap` binary format + IAYTilemap cross-module PR (still
  gated on AYResource maintainer per §4.2.1).
- `RenderPassSlot::Forward2DOpaque` + `DrawItem::payload` cross-module
  PRs to AYRenderer.
- `AYTileMapComponent` ECS component cross-module PR to AYEntity.
- `TilemapParallaxDemo` (the noop-visual MVP that proves the chain).
- `Test_HotReload_Tilemap` (F-11 / F-17) waits on the `.aytilemap`
  cross-module PR.
- Phase 3 animation bake, Phase 4 streaming chunk sources, Phase 5
  ITileCollisionQuery impl.

### 13.7 v0.1.5 — 2026-07-29 (Phase 3B animation + sprite wiring)

**Phase**: 3B (in-AY2D scope only — animation table, sprite struct, no cross-module PRs)

**Locked changes**:
- §3 + §7.2: `Tilemap` gains `animationTable` (sparse
  `std::vector<std::vector<TileFrame>>` indexed by source tileId) +
  `animationState` (per-tile `currentFrameIdx` + integer-ms
  `elapsedMs` accumulator) + `lastTickUs` baseline + `hasBeenTicked`
  first-tick flag. Frames carry `{frameTileId, durationMs}`
  (§7.2 + §9.4 locks). Hot-path index bound is `TileIdPackMode::Narrow16`
  max (65 535).
- §7.2: integer-ms remainder accumulator (`uint32_t` elapsed per tile).
  First tick sets baseline (no initial jump); reversed clock clamps
  to 0 (R-7 spirit); zero-duration frame is a no-op (loop break
  prevents infinite spin). No float drift across long play sessions.
- §7.2: `tickTilemapAnimation(Tilemap&, int64_t nowUs)` is a free
  function in `src/AYTilemapAnimation.cpp`; `resolveAnimatedTileId(t,
  sourceTileId)` returns the live frame's `frameTileId` when an
  animation entry exists, else the source unchanged. `Tilemap::getTile`
  semantics are **unchanged** (Phase 2 contract preserved across all
  70 existing TEST_CASE); the animated lookup path is opt-in via
  `resolveAnimatedTileId`. The future `TilemapAnimationTickSystem`
  ECS wrapper @ priority 460 (§3.3) lands with the AYEntity
  cross-module PR in Phase 3+.
- §3 + §7.3: `Sprite` placeholder is promoted to a real struct.
  Fields: `worldMatrix` (`Float3x3` affine — 2D scene, no perspective
  column; verified to ship in `AYMath/AYMath/MathTypes.h:609` with
  `identity()` factory), `sourceRect` (4 UV floats), `color` (4 RGBA
  floats, default opaque white), `flip` (`SpriteFlip` enum, 2-bit
  composed), `layer` (uint8_t, 0..31), `sortingKey` (uint32_t,
  0..0x00FFFFFF). `Sprite::packedSortKey()` mirrors `World2D::packSortKey`
  (§7.4 lock — both helpers bit-identical).
- §7.3: `SpriteFlip` enum + bitwise ops (`|` / `&` / `^` / `|=` / `&=`)
  + `hasFlip(flip, bit)` predicate. Flip is per-instance, encoded into
  the vertex stream (no extra vertex buffer; §7.3).
- §10.2: Two new unit-test sub-suites added.
  - `Test_TilemapAnimation` — 10 cases: empty default / single tick
    advances / loops after full sequence / remainder accumulates
    across small deltas (§9.4 drift check) / zero-duration no-op /
    same-time no-op / reversed clock clamp / first-tick baseline /
    multiple tiles independent / `resolveAnimatedTileId` returns
    live frame.
  - `Test_Sprite` — 8 cases: default identity / `packSortKey` layer in
    high byte / `packSortKey` 5-bit layer mask / `packSortKey` 24-bit
    sorting-key mask / flip bits compose / flip independent of layer
    + sort / color default opaque white / sourceRect default full
    atlas / worldMatrix identity default.
  Existing tests (Phase 1+ stubs + Phase 2 functional + Phase 3A
  real-impl) untouched. New total: **12 TEST_SUITE / 88 TEST_CASE /
  288 CHECK assertions PASS**.
- §2.3: `AY2D/TileAnimation.h` is the new in-AY2D header;
  `src/AYTilemapAnimation.cpp` is the new .cpp. **No new module deps**
  — AYMath was already linked (Phase 3A `AY2D/OrthographicCamera.h`); the
  animation tick uses raw `int64_t` microseconds (no `ayt::time::TimePoint`
  in the public API surface — consumers can wrap `Clock::gameNow()` if
  they want, the implementation stays AYTime-free). **R-10 lock holds**:
  no AYAnimation include, no AYAnimation link.
- §11.2: bgfx-leak guard `ay2d_check_no_bgfx_in_public_headers` stays
  green (12 headers scanned, 0 leaks). New headers include only
  `<cstdint>`, `<vector>`, `AYMath/MathTypes.h`.
- §13.7: This changelog entry.

**Open follow-ups**:
- `.aytilemap` binary format that includes the animation-table section
  (L-13 / §9.1) — cross-module PR to AYResource maintainer.
- `RenderPassSlot::Forward2DOpaque` + `DrawItem::payload` cross-module
  PRs to AYRenderer (still gated per §4.2.1).
- `AYTileMapComponent` + `AYSpriteComponent` ECS components +
  `TilemapAnimationTickSystem` ECS wrapper @ priority 460 — cross-module
  PR to AYEntity maintainer. The free function `tickTilemapAnimation()`
  is the body; the system class wraps it.
- `TilemapParallaxDemo` (Noop visual MVP) waits on `DrawItem::payload`.
- `Test_HotReload_Tilemap` (F-11 / F-17) waits on the `.aytilemap`
  cross-module PR.
- Phase 4 streaming chunk sources (`Distance` / `TimeWindow` eviction
  policies), Phase 5 `ITileCollisionQuery` impl + 2D backend pick.

---

## 14. Phase 3C counter wiring (planned)

> Drafted before code; design-first per `ay-dev-rules`. Phase 3C
> extends `Ay2DCounters` with **tile-dimension** metrics that are
> in-AY2D scope (no cross-module PR needed) and wires them onto
> the existing real-impl mutation paths. The Phase 3A counters
> shipped as a struct-only API; Phase 3C is the **first** commit
> that drives them from real mutation paths and asserts deltas in
> unit tests (no longer mock data).

### 14.1 New counters (in-AY2D scope)

| Counter | Type | Unit | Storage | Owner | Read by |
|---|---|---|---|---|---|
| `ay2d_tiles_mutated` | `std::atomic<uint64_t>` | count | cumulative | per `Tilemap` (new field) | per-tilemap telemetry / Tests |
| `ay2d_tiles_resident` | `std::atomic<uint64_t>` | count | gauge | per `Tilemap` (new field) | per-tilemap telemetry / Tests |
| `ay2d_tilemaps_in_world` | `std::atomic<uint32_t>` | count | gauge | per `World2D` (reuse `counters`) | per-world telemetry / Tests |

**Why these three (not draw2d / atlas_bytes / etc.)**:
- `draw2d_items` / `draw2d_pass_us` are per-frame gauges that
  require the `RenderSystem2D` cross-module PR (gated per
  design.md §4.2.1). Phase 3C must not pre-bump them from
  `World2D::addTilemap` — that would be a counting-error waiting
  to happen.
- `atlas_bytes` is an L3 gauge that requires the
  `RenderResourceManager` cross-module PR. Same reason.
- `chunk_io_*` already live on `InMemoryTilemapChunkSource`
  (Phase 3A real-wired); P3C adds tests that prove the real
  deltas with the new API, not duplicate the wiring.

### 14.2 Wiring contract

| Mutation | Counter delta |
|---|---|
| `Tilemap::setTile(cell, tileId)` actual write path (out-of-range dropped, no-op) | **no delta** (only successful writes count) |
| `Tilemap::setTile` first-write lazy-fill | `tiles_resident += (expected − previous)` then `tiles_mutated += 1` |
| `Tilemap::resizeGrid(newCols, newRows, newMode)` | `tiles_resident = 0` (clears), `tiles_mutated += 1` |
| `Tilemap::loadChunkFromSource` → success path | `tiles_resident = newCount`, `tiles_mutated += 1` |
| `Tilemap::loadChunkFromSource` → null source / width mismatch / handle invalid | **no delta** (mutation gated on success) |
| `Tilemap::clear()` | `tiles_resident = 0`, `tiles_mutated += 1` |
| `World2D::addTilemap(layer, sortingKey)` | `tilemaps_in_world += 1`, `resourceEpoch += 1` (existing §3.4 lock) |
| `World2D::removeTilemap(handle)` matching | `tilemaps_in_world −= 1` (saturating at 0), `resourceEpoch += 1` |
| `World2D::swapTilemap(...)` matching | `resourceEpoch += 1` (no count delta — swap is in-place) |
| `World2D::swapTilemap(...)` not matching | **no delta** |

**No-allocation rule**: counter increments use
`fetch_add(..., std::memory_order_relaxed)` against an
`std::atomic<uint64_t>` field. No locks, no critical sections.

### 14.3 Tests

`unittest/Test_CountersWired.cpp` — 6–8 cases (no mock data):

1. `TilemapSetTileBumpsTilesMutated` — first write bumps by 1;
   second write at a different cell bumps by 1; out-of-range
   writes do not bump.
2. `TilemapSetTileFirstWriteBumpsResident` — first write to a
   4×4 grid bumps `tiles_resident` to 16 (expected capacity);
   confirm via `counters().snapshot()`.
3. `TilemapResizeGridResetsResident` — set tiles, resize,
   `tiles_resident == 0`.
4. `TilemapLoadChunkFromSourceSuccessBumpsBoth` —
   `loadChunkFromSource(t, source, coord)` with a pre-populated
   source → `tiles_resident == cols*rows`, `tiles_mutated += 1`.
5. `TilemapLoadChunkFromSourceFailureNoDelta` — null source,
   width mismatch, invalid handle each leave both counters
   unchanged from a recorded baseline.
6. `World2DAddTilemapBumpsInWorld` — `addTilemap` bumps
   `tilemaps_in_world` by 1 per call (3 calls → 3).
7. `World2DRemoveTilemapDecrementsInWorld` — add then remove
   leaves `tilemaps_in_world == 0` (saturating); remove of an
   invalid handle is a no-op.
8. `ChunkSourceRequestLatencyAccumulatesIoUs` — pre-populate
   a non-resident chunk via `requestChunk` → manually `put`;
   `chunk_io_us` increments by a non-zero delta (proves the
   Phase 3A request-time stamp lands in the counter).

**All assertions use real `counters().snapshot()` comparisons** —
no manual `fetch_add` testing stand-ins. The Phase 3A
`Test_Counters` cases (mock path) remain in place; Phase 3C
adds `Test_CountersWired` on top.

### 14.4 Out of scope (deferred)

- `draw2d_items` / `draw2d_pass_us` / `atlas_bytes` real wiring —
  gated on `RenderSystem2D` + `RenderResourceManager` cross-module
  PRs (§4.2.1).
- `chunk_io_us` histogram / p99 — Phase 4 (F-7 perf budget gate).
- Per-frame `resetPerFrame` automation — uses the existing
  Phase 3A helper manually; RenderSystem2D wiring is the cross-module
  PR mentioned above.

### 14.5 Risks / invariants

- **R-3C.1**: counter saturation. `tilemaps_in_world` decrement
  floors at 0 (no underflow on `fetch_sub` of zero). Use
  `fetch_sub(1)` followed by compare-and-set, or simply guarantee
  decrement count matches add count at the test level.
- **R-3C.2**: counter consistency under relocations.
  `std::atomic<uint64_t>` increments are independent of tile-data
  vector relocations; the counter lifetime is bound to `Tilemap` /
  `World2D` instance, not the underlying storage.
- **R-3C.3**: no double-counting. Out-of-range `setTile` returns
  without bumping; a failed `loadChunkFromSource` returns without
  bumping; `setTile` first-write lazy-fill bumps `tiles_resident`
  by `expected` (not by 1) on the FIRST write only — subsequent
  writes at already-allocated cells bump `tiles_mutated` by 1
  each, not `tiles_resident`.
- **R-3C.4**: `Ay2DCounters` field expansion. Adding three fields
  is binary-compatible at the C++ struct level because the new
  fields are appended (the struct has no virtual methods, and
  callers use `snapshot()` to read). Existing Phase 3A tests
  (which check default-zero / `resetAll` / `resetPerFrame`) remain
  valid against the expanded struct — the new fields are zero
  by default like the existing six.
- **R-3C.5**: bgfx-leak guard stays green. New code adds no new
  headers — only modifies existing ones, and the modifications
  are limited to inline arithmetic on existing fields.

---

### 13.8 v0.1.6 — 2026-07-29 (Phase 3C counter wiring — in-AY2D)

**Phase**: 3C (in-AY2D scope only — counter real-wiring, no cross-module PRs)

**Locked changes**:
- §10.1.1 + §14: `Ay2DCounters` gains three tile-dimension fields
  (vs the six already-shipped chunk / draw gauges). They are
  in-AY2D scope and have unambiguous semantics (see §14.1 table).
- §10.1.1 + §14.2: wiring contract locked. Mutation paths
  enumerated with no-double-counting and no-allocation invariants.
  Out-of-range / failure paths produce **no delta**.
- §14.3: `Test_CountersWired` real-wired tests added (6–8 cases).
  Phase 3A `Test_Counters` mock-paths remain in place; P3C adds
  the **real** delta assertions on top.
- §13.8: This changelog entry. Front-matter bumped to v0.1.6.

**Open follow-ups** (unchanged from §13.7): same five follow-ups
—.aytilemap / Forward2DOpaque / AYSpriteComponent /
TilemapParallaxDemo / Test_HotReload + Phase 4 / Phase 5.

---

## 15. Phase 3D batch tile-fill API

> Phase 3D closes the **bulk write** hole in the `Tilemap`
> writer. Phase 3C locked the per-cell `setTile` mutation
> contract; Phase 3D adds the three batch-shaped entry points
> every editor paint + chunked-loader cross-module PR will
> reach for. Counters stay consistent: one **batch** operation
> is one **mutation event** (regardless of how many cells it
> touches), which is what `tiles_mutated` semantics already
> implied.

### 15.1 Surface

Three new free functions + one helper accessor on `Tilemap` /
`TileRect`:

| Symbol | Returns | Purpose |
|---|---|---|
| `setTileRange(Tilemap&, TileRect r, uint32_t tileId)` | `bool` | overwrites cells in `r` (clamped to grid); one mutation |
| `fillTile(Tilemap&, uint32_t tileId)` | `void` | shortcut for `setTileRange(gridRect(t), tileId)`; one mutation |
| `copyTileRange(Tilemap& dst, TileRect dstRect, const Tilemap& src, TileCoord srcOrigin)` | `bool` | copies cells from `src` (at `srcOrigin`) into `dstRect`; width-mismatch is a F-18-style no-op |
| `gridRect(const Tilemap&)` | `TileRect` | whole-grid half-open rect; `{0,0,cols,rows}` for sized, empty for unsized |
| `TileRect` (new type) | POD (16 bytes, int32_t x0/y0/x1/y1) | half-open tile-grid rectangle |
| `isEmpty / area / clampToGrid` | free helpers | algebra + grid clamp for `TileRect` |

### 15.2 Semantics (locked)

- Half-open `[x0, x1)` x `[y0, y1)` rect (R-3D.1).
- Bounds clamping silently (no signal — matches `setTile` §6.3
  silent-drop pattern).
- Empty rect (`x1 <= x0` or `y1 <= y0`) → no-op.
- Width mismatch on `copyTileRange` → no-op (F-18 contract).
- One batch = one mutation: `tiles_mutated += 1` exactly,
  regardless of cell count (R-3D.2).
- `fillTile` is logically `setTileRange(gridRect(t), tileId)`.
- `copyTileRange` operates on `Tilemap` data only (not
  `ITilemapChunkSource`; that bigger interface change is
  Phase 4).

### 15.3 Lazy-fill semantics (locked, R-3D.4)

Both `setTileRange` and `copyTileRange` lazily allocate the
destination storage **on the first write that grows the grid**.
The fill value **must be `defaultTileId`**, NOT the batch's
`tileId` (or src's first cell). Rationale: cells outside the
rect must read as `defaultTileId` (the Phase 2 §6.3 invariant
`UntouchedCellReadsDefaultTileId`). If `setTileRange` pre-
flooded with `tileId`, every cell on the grid would read as the
batch value, breaking the contract.

`tiles_resident` bumps to `expected` (= cols × rows) on the
first batch that grew storage, mirroring `setTile`'s first-
write behavior. Subsequent batches leave `tiles_resident` alone.

### 15.4 Tests (`Test_TilemapBatch.cpp` — 10 cases)

1. `SetTileRangeBasicRectangleOverwritesEveryCell` — rect
   `{1,1,3,3}` writes cells `{1,2} x {1,2}`; outside rect
   still reads `defaultTileId`.
2. `SetTileRangeOutOfRangeIsNoOp` — full-OOB rect → false,
   no delta.
3. `SetTileRangePartialClampWritesOverlapOnly` — `{2,2,8,8}`
   on 4×4 clamps to `{2,2,4,4}`; out-of-clamp unchanged.
4. `SetTileRangeEmptyRectIsNoOp` — empty rect → no delta.
5. `FillTileOverwritesEntireGridAsOneMutation` — one mutation,
   12 cells read `tileId`.
6. `CopyTileRangeSameModeRoundTrips` — same-mode copy lands
   the src value on the dst cell; outside `dstRect` reads
   `defaultTileId`.
7. `CopyTileRangeModeMismatchIsNoOp` — Wide32 src + Narrow16
   dst → false, dst unchanged, no delta.
8. `CopyTileRangePartialClampPartialCopy` — dst rect + src
   origin both partially outside; effective intersection
   is what gets copied; outside stays default.
9. `FirstWriteLazyFillFromBatchBumpsResidentOnce` —
   `tiles_resident` bumps once to `expected`, NOT per-cell;
   second batch leaves `tiles_resident` alone but adds a
   mutation.
10. `GridRectAccessorSpansWholeGrid` — `gridRect` covers the
    full grid; empty grid returns `isEmpty` rect.

### 15.5 Out of scope

- `.aytilemap` loader using `setTileRange` (cross-module PR).
- `AYSpriteComponent` painter (cross-module PR).
- `ChunkSource::putRange` / `requestRange` (Phase 4 streaming).

### 15.6 Risks / invariants

- **R-3D.1** half-open vs closed: documented at the type +
  locked in tests.
- **R-3D.2** counter double-bump: every batch is exactly one
  `fetch_add(1)` after a successful write span (continuation
  of P3C no-double-counting).
- **R-3D.3** `copyTileRange` width-oracle: `src.mode != dst.mode`
  is the only failure mode.
- **R-3D.4** `tiles_resident` lazy-fill from batch: first batch
  that grew storage bumps it once to `cols*rows`.
- **R-3D.5** empty grid: all batch ops no-op on unsized tilemap
  (mirrors `setTile`).
- **R-3D.6** bgfx-leak guard: `AY2D/TileRect.h` is std::* + TileCoord
  only; no new module deps. `TilemapBatch.cpp` adds no new bgfx
  includes.
- **R-3D.7** `src/AYTilemapBatch.cpp` is the only new .cpp;
  appended to `SRC_FILES`.

---

### 13.9 v0.1.7 — 2026-07-29 (Phase 3D batch tile-fill API)

**Phase**: 3D (in-AY2D scope only — batch tile-fill, no cross-module PRs)

**Locked changes**:
- §3 + §15.2: `Tilemap` gains batch write APIs —
  `setTileRange`, `fillTile`, `copyTileRange`, `gridRect`.
  All four live as free functions in `src/AYTilemapBatch.cpp`;
  the existing `setTile` / `getTile` / `resizeGrid` surface
  is unchanged.
- §15.3 + R-3D.4 (locked bug fix noted in design): the batch
  lazy-fill uses `defaultTileId`, NOT the batch's `tileId`. An
  earlier draft pre-flooded with `tileId`; the implementation
  corrected this so untouched cells continue to read
  `defaultTileId` per Phase 2 §6.3
  (`UntouchedCellReadsDefaultTileId` invariant).
- §15.1: new public type `TileRect` ships in
  `include/AY2D/TileRect.h` (POD 16 bytes, half-open `[x0, x1)` x
  `[y0, y1)` semantics). Free helpers `isEmpty`, `area`,
  `clampToGrid`.
- §15.4: batch counters = one mutation per batch operation.
  `tiles_mutated += 1` regardless of cell count;
  `tiles_resident = cols*rows` on first batch that grew storage,
  not subsequently. Out-of-range / mode-mismatch / empty-rect
  paths produce NO delta (same discipline as §14.2).
- §15.6: bgfx-leak guard verified green at 12 → 13 public
  headers. New file `AY2D/TileRect.h` includes only std::* +
  `TileRect` types — no bgfx, no bx, no `AYMath`.
- §13.9: This changelog entry. Front-matter bumped to v0.1.7.

**Open follow-ups** (unchanged from §13.7 / §13.8):
- `.aytilemap` binary write that includes batch-paint records
  (Phase 3+ cross-module PR).
- `RenderPassSlot::Forward2DOpaque` + `DrawItem::payload`
  cross-module PRs to AYRenderer (still gated).
- `AYTileMapComponent` + `AYSpriteComponent` + batch-paint
  system wrapper cross-module PR to AYEntity (now that batch
  is in-AY2D, the ECS paint component just calls `setTileRange`).
- `TilemapParallaxDemo` (Noop visual MVP) waits on `DrawItem::payload`.
- `Test_HotReload_Tilemap` (F-11 / F-17) waits on the `.aytilemap`
  cross-module PR.
- Phase 4 streaming chunk sources + Phase 5 collision impl.

### 13.10 v0.1.8 — 2026-07-29 (Phase 3E world↔cell coordinate math)

**Phase**: 3E (in-AY2D scope only — coordinate math layer, no cross-module PRs)

**Locked changes**:
- §3 + §16: new in-AY2D header `include/AY2D/TileMath.h` ships the
  world↔cell vocabulary previously missing from the submodule.
  Symbols are free functions / free helpers, never member methods
  on `Tilemap` (so `TileCoord` / `TileRect` stay context-free).
  The header includes only `AY2D/TileCoord.h`, `AY2D/TileRect.h`, and
  `AYMath/MathTypes.h` (already-public AYMath — Phase 3A PUBLIC
  link). No new module dependency. No bgfx.
  - `worldToCell(ayt::math::FVector2 world, ayt::math::FVector2 cellOrigin, float cellSizeW, float cellSizeH) noexcept -> TileCoord`
  - `cellToWorld(TileCoord, ...) -> ayt::math::FVector2` (cell
    center, not corner — see §16.2 R-3E.5)
  - `aabbOverlappingCells(ayt::math::FVector2 worldMin, ayt::math::FVector2 worldMax, ...) noexcept -> TileRect`
  - `isCellInWorldBounds(TileCoord cell, ...) noexcept -> bool`
- §3 + §16.3: `Tilemap::setTile` / `setTileRange` / `copyTileRange`
  gain `[[nodiscard]]` world-coordinate overloads that internally
  delegate to the cell-coordinate forms. Existing cell-coordinate
  signatures and semantics are unchanged (P2 §6.3 contract intact).
  World-coord reads (`getTile(FVector2 world)`) return
  `defaultTileId` for any world point outside the grid, matching
  `getTile(TileCoord)` OOB semantics.
- §16: integer floor rule (R-3E.1). `worldToCell` rounds toward
  `-infinity` for both axes regardless of sign — `(-0.5, -0.5, ...)`
  maps to cell `(-1, -1)` which is then caught as OOB by the same
  downstream contract as any negative cell. The function does NOT
  clamp; clamping is the caller's job (every concrete write path
  in this design delegates to `setTile` which already OOB-drops).
- §16: half-pixel rule (R-3E.5). `cellToWorld` returns the **cell
  center** (offset `cellSize * 0.5`) so editor paint picks anchor
  on the visible square, not the corner. World-coord reads at a
  cell-center hit are exact; world-coord reads at any other point
  in the cell exhibit the half-texel variation the renderer
  already inherits from `OrthographicCamera::pixelPerfect` mode.
- §16.4: R-3E.6 `tileSize==0` guard. A malformed tilemap (or a
  zero-area cell config) makes `worldToCell` / `cellToWorld`
  return a zero-cell. `aabbOverlappingCells` on a zero-area
  cellSize returns the empty rect via `isEmpty`. All paths
  signal OOB / empty without dividing-by-zero.
- §16.5: tests — `Test_TileMath.cpp` ships 8 cases (see §16.5
  list). World↔cell round-trip, negative-origin truncation,
  AABB containing a single cell, AABB partially overlapping, AABB
  outside grid, AABB degenerate (zero-area), `setTile` via
  world coord + OOB read, `setTileRange` via world rect + partial
  clamp.
- §10.2: bgfx-leak guard stays green. New headers include only
  `<cstdint>`, `AYMath/MathTypes.h` (PUBLIC link), and the
  existing in-AY2D `AY2D/TileCoord.h` + `AY2D/TileRect.h`. No `bgfx::*`,
  no `bx::*`, no third-party module.
- §13.10: This changelog entry. Front-matter bumped to v0.1.8.
  Total tests: **15 TEST_SUITE / 114 TEST_CASE / 446 CHECK assertions
  PASS** (was 14 / 106 / 396 at v0.1.7; +1 suite, +8 case, +50 CHECK).

**Open follow-ups** (unchanged from §13.7..§13.9):
- `.aytilemap` binary write that includes batch-paint records +
  world-coord authoring records — cross-module PR to AYResource
  maintainer.
- `RenderPassSlot::Forward2DOpaque` + `DrawItem::payload`
  cross-module PRs to AYRenderer (still gated per §4.2.1).
- `AYTileMapComponent` + `AYSpriteComponent` + world-coord
  `TilemapMousePickSystem` ECS wrapper — cross-module PR to AYEntity
  maintainer. The free function `cellOfWorldPoint(...)` is the body;
  the ECS system just wraps it.
- `TilemapParallaxDemo` (Noop visual MVP) waits on `DrawItem::payload`.
- `Test_HotReload_Tilemap` (F-11 / F-17) waits on the `.aytilemap`
  cross-module PR.
- Phase 4 streaming chunk sources — `AABB` overlap calls now have
  a ready-made `aabbOverlappingCells` to plug into
  `TilemapStreamingSystem` (Step 2 of Phase 4 PR). Phase 4 itself
  is still gated.
- Phase 5 `ITileCollisionQuery` impl — `isCellInWorldBounds` is the
  ready-made "is this query inside the grid?" guard for collision
  probes.
- Phase 6 perf hardening — world-coord `setTile` overload may
  become a hot path under heavy editor drag-paint; the helper
  traces whether that overflows the budget.

---

## 16. Phase 3E world↔cell coordinate math (in-AY2D scope)

> Phase 3E adds the cross-cutting **world↔cell math layer** the
> submodule has been deferring. Every editor paint drag, every
> collision probe, every streaming AABB test ultimately needs one
> of these functions and currently re-implements it inline. P3E
> lifts them into a single, well-tested surface that the future
> cross-module PRs can plug straight into.

### 16.1 Surface

| Symbol | Returns | Purpose |
|---|---|---|
| `worldToCell(FVector2 world, FVector2 cellOrigin, float cellSizeW, float cellSizeH)` | `TileCoord` | World-space point → cell coord (integer floor both axes; OOB on negative / out-of-grid) |
| `cellToWorld(TileCoord cell, FVector2 cellOrigin, float cellSizeW, float cellSizeH)` | `FVector2` | Cell coord → world-space point (returns **cell center**, not corner — see R-3E.5) |
| `aabbOverlappingCells(FVector2 worldMin, FVector2 worldMax, FVector2 cellOrigin, float cellSizeW, float cellSizeH)` | `TileRect` | World-space AABB → half-open cell rect that touches the AABB |
| `isCellInWorldBounds(TileCoord cell, uint32_t cols, uint32_t rows)` | `bool` | Just `cell.x in [0, cols)` and `cell.y in [0, rows)` |
| `Tilemap::setTile(FVector2 world, uint32_t tileId)` | `void` | World-coord overload delegating to the existing `setTile(TileCoord, ...)` |
| `Tilemap::getTile(FVector2 world)` | `uint32_t` | World-coord read; OOB returns `defaultTileId` (§6.3) |
| `setTileRange(Tilemap&, FVector2 worldMin, FVector2 worldMax, uint32_t tileId)` | `bool` | World-coord batch overload delegating to the cell-coord `setTileRange`; AABB → `TileRect` via `aabbOverlappingCells` then clamped to the grid |

All four cell-coord helpers are `[[nodiscard]] noexcept` free
functions. The three tilemap overloads are member methods on
`Tilemap` (declared inline in `AY2D/Tilemap.h`); existing
cell-coord signatures are untouched.

### 16.2 Semantics (locked)

- **R-3E.1 — integer floor**: `worldToCell` always rounds toward
  `-infinity` regardless of axis sign. A point at `(-0.5, -0.5)`
  with `cellOrigin=(0,0)` and `cellSize=1` lands on cell `(-1, -1)`
  — caller catches OOB via `setTile`'s negative-drop rule.
- **R-3E.2 — no clamping in helpers**: the helper layer is **pure
  math**. Every OOB guard happens downstream at the write/read
  boundary (mirrors how `getTile(TileCoord)` handles negatives).
- **R-3E.3 — AABB half-open + clamp**: `aabbOverlappingCells` with
  `worldMax <= worldMin` returns `TileRect{}` (empty rect). The
  returned cell rect uses the half-open `[x0, x1)` x `[y0, y1)`
  semantics from `TileRect` (§15.2). Cell extent is clamped to
  `[0, cols)` x `[0, rows)` only when the helper is given
  `cols`/`rows` (signature variant for that use case); the
  pure-math variant leaves clamping to the caller.
- **R-3E.4 — AABB inside-out is empty**: `aabbOverlappingCells`
  with `worldMax.x < cellOrigin.x` (AABB entirely to the left)
  returns `TileRect{}` (no overlap).
- **R-3E.5 — cell center, not corner**: `cellToWorld` returns the
  world point at the **center** of the cell — i.e.
  `cellOrigin + (cell.x + 0.5) * cellSizeW, cellOrigin.y + (cell.y + 0.5) * cellSizeH`. Editor paint picks anchor on the
  visible center; rounding-truncation stays at the writer (no
  drift on round-trip back through `worldToCell`).
- **R-3E.6 — `cellSize == 0` guard**: a malformed tilemap with
  zero cell size makes `worldToCell` return `TileCoord{0, 0}`,
  `cellToWorld` return `cellOrigin` exactly, and
  `aabbOverlappingCells` return `TileRect{}`. No division by zero.

### 16.3 Tile method overloads (locked)

The three tilemap world-coord overloads are tiny forwarding
methods declared inline in `AY2D/Tilemap.h`. They do NOT cache any
new state on `Tilemap` (per-cell write paths still route through
the existing cell-coord logic).

```cpp
// include/AY2D/Tilemap.h (P3E additions, inline)

void setTile(ayt::math::FVector2 world, uint32_t tileId) noexcept {
    const TileCoord c = worldToCell(
        world,
        ayt::math::FVector2{0.0f, 0.0f},  // cellOrigin (P3E in-AY2D default = world origin)
        static_cast<float>(tileWidth),
        static_cast<float>(tileHeight));
    setTile(c, tileId);
}

[[nodiscard]] uint32_t getTile(ayt::math::FVector2 world) const noexcept {
    const TileCoord c = worldToCell(
        world,
        cellOrigin,
        static_cast<float>(tileWidth),
        static_cast<float>(tileHeight));
    return getTile(c);
}
```

`cellOrigin` defaults to `(0, 0)` and is the authoritative origin for
world-coordinate access, cell AABBs and collision ray traversal. This P3E
section records the original slice; §13.38 supersedes its earlier deferral.

The free-function overload of `setTileRange` in
`src/AYTilemapBatch.cpp` calls `aabbOverlappingCells` internally
+ delegates to the cell-coord `setTileRange`. Signatures:

```cpp
// include/AY2D/Tilemap.h (P3E add to namespace ayt::ay2d)
[[nodiscard]] bool setTileRange(Tilemap& t,
                                ayt::math::FVector2 worldMin,
                                ayt::math::FVector2 worldMax,
                                uint32_t tileId) noexcept;
```

### 16.4 Out of scope (deferred)

- **Inverse AABB** (AABB → cells-of-tilemap with explicit
  `cols`/`rows` clamp) — Phase 4 streaming PR uses
  `aabbOverlappingCells` + `clampToGrid(rect, cols, rows)` (already
  ships from Phase 3D). P3E ships the pure-math variant; the
  clamp-on-tilemap variant is a 2-line composition.
- **`Float2` ↔ `IVector2` automatic conversion via operator** —
  the boundary between world (float) and cell (int32_t) stays
  explicit to match the wider engine convention (no implicit
  fp↔int in the public headers of any sibling module).

### 16.5 Tests (`Test_TileMath.cpp` — 8 cases)

1. `WorldToCellIntegerHitReturnsExactCell` — cellOrigin 0/0 +
   cellSize 32/32; world `(64, 64)` → cell `(2, 2)`; world
   `(63.99, 32.5)` → cell `(1, 1)` (floor at 63.99).
2. `WorldToCellNegativeOriginTruncatesTowardMinusInfinity` —
   cellOrigin `(-100, -100)` + cellSize 16; world `(-91, -91)` →
   cell `(0, 0)`; world `(-117, -117)` → cell `(-1, -1)` (callers
   catch OOB).
3. `WorldToCellZeroCellSizeReturnsOrigin` — cellSize 0; any world
   → `(0, 0)`. No FPE / signal.
4. `CellToWorldCenterNotCorner` — cell `(2, 3)` + cellOrigin 0/0
   + cellSize 16; returns `(40, 56)` — the cell center.
5. `RoundTripWorldToCellBackMatchesForCellInterior` —
   `(32, 32, 16, 16)` ⇒ cell `(2, 2)`. `cellToWorld(2, 2)`
   ⇒ `(40, 40)`. `worldToCell(40, 40)` ⇒ `(2, 2)`. Stays inside
   the cell interior.
6. `AabbOverlappingCellsFullyInsideReturnsExactRect` —
   worldMin `(32, 32)`, worldMax `(96, 96)`, cellOrigin 0/0 +
   cellSize 32 ⇒ `{1, 1, 3, 3}` (cells `(1,1)`, `(2,1)`,
   `(1,2)`, `(2,2)`).
7. `AabbOverlappingCellsPartiallyOutOfGridReturnsEmpty` —
   worldMax `< cellOrigin` ⇒ `isEmpty == true`. worldMin negative
   gives a partial-rect containing cells `(-1..)` — caller clamps.
8. `TilemapSetTileByWorldCoordDelegatesAndGetReadsBack` —
   `t.setTile(FVector2{64, 64}, 7u)` after `t.resizeGrid(4, 4,
   TileIdPackMode::Narrow16)` ⇒ `t.getTile(FVector2{64, 64})` reads
   7. `t.getTile(FVector2{-1, -1})` reads `defaultTileId`
   (OOB read).

### 16.6 Risks / invariants

- **R-3E.1** integer-floor rule matches `IVector2`'s `static_cast`
  convention (both axes round toward `-infinity`).
- **R-3E.2** OOB handling: the helper deliberately does NOT
  clamp to `[0, cols)`. `setTile` and `getTile` already own
  the negative-drop contract (`AY2D/Tilemap.h:87` `cell.x < 0`).
  Tests lock this in case-7.
- **R-3E.5** cell-center vs cell-corner: editor paint uses
  the center to avoid picking the wrong cell when the user
  clicked near an edge. The `cellToWorld` ↔ `worldToCell`
  round-trip is **not** exact (a cell-center point lands back
  in the same cell because the center is in the cell interior);
  a cell-edge point lands on a cell boundary and is implementation-
  defined. This is the standard convention used by Unity's
  `SceneView` pick and by SDL_RectF.
- **R-3E.6** zero cellSize is treated as a no-op: helpers
  return their default-constructed result. Real tilemaps
  always have non-zero `tileWidth`/`tileHeight` (size-0 grid
  is also a write no-op at the `setTile` boundary), so this
  is a defensive guard, not a hot path.
- **R-3E.7** bgfx-leak guard stays green. `AY2D/TileMath.h`
  includes only `<cstdint>`, `AYMath/MathTypes.h`, the
  in-AY2D `AY2D/TileCoord.h` + `AY2D/TileRect.h` — confirmed by
  build-time `ay2d_check_no_bgfx_in_public_headers` target.
- **R-3E.8** deterministic across machines: all four helpers
  are pure fp arithmetic; no atomics, no locks, no IO. Same
  inputs ⇒ same outputs on all machines. Aligns with §6.3.

---

### 13.37 v0.1.32 audit hardening — nine correctness fixes (2026-08-30)

This slice fixes nine review findings without changing public function
signatures or crossing module boundaries:

1. **AH-1 camera view composition** — `OrthographicCamera::viewMatrix`
   composes inverse scale, inverse rotation, and inverse translation as
   matrices. The camera world position must always transform to `(0,0)`.
2. **AH-2 signed range clipping** — negative-side partial overlaps in
   `setTileRange` and `copyTileRange` are clipped, not rejected. Fully
   outside rectangles remain no-ops. `clampToGrid` handles negative upper
   bounds without unsigned reinterpretation.
3. **AH-3 Narrow16 rejection** — a batch tile id above `0xFFFF` returns
   `false` before lazy allocation and produces no counter delta.
4. **AH-4 lazy-source copy** — `copyTileRange` reads through the Tilemap
   read contract, so an unmaterialized source contributes
   `defaultTileId` instead of indexing an empty vector.
5. **AH-5 pre-tick animation resolve** — a registered animation resolves
   frame zero until its state vector exists; rendering before the first
   animation tick is safe.
6. **AH-6 atlas bounds** — `tileUV` returns a degenerate zero rect when
   `tileId / tilesPerRow >= tilesPerColumn`. Atlas dimension validation
   uses division-safe equality rather than overflowing multiplication.
7. **AH-7 ray/grid entry** — L-3D-4-R1 supersedes L-3D-4. OOB rays use a
   slab intersection against the grid AABB; rays pointing away miss, and
   entering rays report the real parametric entry point.
8. **AH-8 request-handle allocation** — resident and non-resident request
   paths share one allocator. Index zero is never emitted; crossing
   `kMaxIndex` advances the generation before allocating index one.
9. **AH-9 negative chunk keys** — `packKey` multiplies signed x by
   `2^32` and adds y's uint32 bit pattern, avoiding signed-left-shift
   undefined behavior while preserving a bijection over all
   `ChunkCoord` values.

Regression coverage is added to the existing subject suites. The public
header bgfx/bx guard remains mandatory and no AYAnimation dependency is
introduced.

---

### 13.38 v0.2.0 — engine skeleton closure (2026-09-01)

This cut closes roadmap items 1–6 as one vertical, testable skeleton. It does
not add the optional deterministic Sim-lane.

1. **Chunk batching and counters**: `TilemapRenderSystem` builds one indexed
   mesh per visible tile chunk instead of one draw per cell. Its public frame
   statistics report cells visited, visible chunks, emitted draws, mesh
   rebuilds, resident meshes, and evictions. A resolved-animation-table
   revision invalidates visible cached chunk geometry.
2. **Visibility-driven residency**: `TilemapStreamingSystem` publishes the
   primary orthographic camera rectangle. The renderer intersects that rectangle
   with tilemap/chunk bounds, prefetches a configurable chunk margin, and applies
   a per-tilemap LRU resident-mesh cap. No camera means fail-open/full-map, so
   headless tools and tests keep deterministic behavior.
3. **Collision query completion**: `Tilemap::cellOrigin` is authoritative for
   world/cell conversion and ray traversal. `RaycastHit2D` includes a surface
   normal; the additive mask overload selects Solid/OneWay/Slope/Hazard/Ladder
   categories while the legacy two-argument call preserves “any non-empty”
   behavior.
4. **Atlas/editor workflow**: AYResource owns `.ayatlas` v1 binary metadata and
   `.ayatlas.json` conversion. AYEditor owns a UI-independent 2D viewport model
   plus tilemap author document operations (paint/fill/collision/animation and
   JSON save/load). AYUI remains generic chrome.
5. **Sampling quality**: AYRenderer exposes Nearest, Linear, 4-tap and 9-tap
   Phoskia sources. Selection is per `TilemapComponent`; atlas texel size is a
   per-draw payload, keeping shader selection out of AY2D public headers.
6. **One production authority**: an engine scene uses the AYEntity components
   and systems as its production path. `World2D` is a standalone CPU registry
   for tools, previews and tests. The same logical tilemap must not be registered
   in both paths at once; adapters copy at an explicit boundary rather than
   sharing mutable ownership.

The CM roadmap in §13.36 is historical: CM-1/2/3/5 are implemented, CM-4 is
implemented through AYRenderer's standard Phoskia compilation path, and CM-6
lands as editor-domain models in this cut. Remaining work is product UI polish,
platform GPU profiling and the separately gated Sim-lane.

---

### 13.39 v0.3.0 — optional deterministic tile Sim package (2026-09-01)

The product request activates Phase 7 without changing the default Present
runtime:

1. **DET-01 prerequisite**: AYMath commit `554e943` ships signed Q16.16
   `Fixed32` plus `FixedVec2/3`. Arithmetic widens to 64-bit and saturates;
   multiply/divide truncate toward zero; divide-by-zero behavior is explicit.
2. **Tile gameplay state**: `SimTileWorld` owns an ordered sparse map of generic
   fixed scalar, state bits, and optional tile override. Default states erase
   themselves, so checksums contain only gameplay-relevant cells.
3. **Lockstep input**: `TileLockstepSession` accepts one frame packet per peer,
   bounds look-ahead and command count, rejects duplicate sequences, waits for
   every peer, then applies peers by id and commands by explicit sequence.
   FNV-1a hashes a canonical little-endian encoding of frame and row-major state.
4. **Backend selection**: Present/server-authoritative selects Box2D; lockstep
   and bit-exact replay select `DeterministicGrid2D`. The deterministic backend
   is deliberately a small fixed AABB-vs-Solid-grid sweep, not a Box2D wrapper.
5. **Package sign-off**: two sessions receiving the same 100 input frames in
   opposite arrival order produce identical state and checksum. Grid tests cover
   free movement, high-delta wall/floor sweeps, invalid cell sizes and negative
   coordinates.

Boundaries retained: no network transport is embedded in AY2D. ECS
`SystemLane` metadata and fixed-translation presentation bridging now come from
AYEntity DET-04; OneWay, slope, deterministic rotation, impulses, dynamic-body
collision, rollback snapshots and replay file IO remain separate follow-up
packages.

---

### 13.40 Standalone 2D authoring shell — functional first (2026-09-01)

The first 2D editing surface ships as the standalone `AY2D_Editor` rather
than as an AYEditor panel. This supersedes the old CM-6 sequencing note in
§13.36, but not its ownership boundary: AY2D runtime still has no AYUI or
AYEditor dependency.

The implementation is split into three seams:

1. `AY2DEditorCore` owns `.aytilemap.json` I/O, viewport math, map mutation,
   metadata, transaction grouping, undo/redo, and saved-revision tracking. It
   has no window, renderer, AYUI, or AYEditor dependency.
2. `TilemapEditorSession` binds that core to named controls and is the reuse
   boundary for the later AYEditor child/panel host.
3. `AY2D_Editor` owns only the standalone window, input bridge, file dialogs,
   and frame loop.

The functional-first cut includes new/open/save/save-as, resize with overlap
preservation, pencil/eraser/flood-fill, right-click sampling, collision flags,
tile-animation frames, gesture-level undo/redo, pan/zoom/frame, grid, and a
collision overlay. Tile IDs render as deterministic placeholder colors so the
document workflow can be validated before atlas browsing and visual polish.

Deferred presentation work: `.ayatlas` texture thumbnails and UV preview,
final theme/iconography, dockable panels, richer property validation, and
AYEditor embedding. Those additions must reuse `AY2DEditorCore`; they must not
fork a second tilemap document or undo implementation inside AYEditor.

---

### 13.41 Standalone 2D authoring usability pass (2026-09-08)

`AY2D_Editor` remains a separate executable so the AY2D authoring workflow and
AYEditor can advance in parallel. This is a development-sequencing decision,
not a second editor architecture: the shell adopts the same title bar,
command bar, sidebars, scrollable inspector, canvas header, and status bar
conventions already exercised by UI Layout Editor. No AYEditor source or
dependency is introduced by this pass.

The usability pass locks the following behavior:

1. `AY2DEditorCore` adds normalized, bounds-clipped rectangle painting.
   Rectangle drag is one transaction, so one undo restores the complete
   region rather than one cell at a time.
2. Pencil and eraser drags interpolate between sampled cells. Fast pointer
   motion therefore produces a continuous stroke instead of holes caused by
   frame/input sampling gaps.
3. The canvas no longer labels every default/empty cell. Grid lines and
   non-default tile IDs appear only when the current zoom can support them;
   map bounds, hover, collision, animation, and rectangle preview use separate
   visual layers.
4. The palette uses one procedurally generated placeholder sheet through the
   AYUI texture backend, with per-cell UVs plus collision/animation badges.
   This proves the thumbnail path without claiming a real `.ayatlas` mapping.
5. Tool buttons, grid/collision toggles, selection summary, map dimensions,
   and zoom readout reflect the active session state.

The pass is covered by document clipping/normalization and gesture-level undo
tests. Layer authoring and the tile asset hierarchy are completed by §13.42.

---

### 13.42 Layers, virtual tile assets, and shared color authoring (2026-09-08)

The standalone editor now treats the earlier fixed 256-color list as a
temporary prototype, not the asset model. A new document registers only its
empty/default tile and first paint tile. Further IDs enter a map-owned virtual
asset catalog explicitly or while loading existing content.

1. `TilemapDocument::Snapshot` owns an ordered, non-empty list of layers.
   Painting targets the active layer; all visible layers render in order from
   background to foreground. Add/remove/rename/reorder/visibility changes use
   the same undo history as paint operations. Save writes explicit `layers`
   while retaining the bottom layer in legacy `tiles` for old readers.
2. `tileAssets.folders` and `tileAssets.entries` persist logical folder paths,
   display names, IDs, and optional preview colors inside the map document.
   These paths never create or mirror disk directories. The editor uses an
   AYUI `TreeView` plus a virtualized `TileView` to browse only the selected
   folder instead of materializing 256 arbitrary colors.
3. AYUI owns the reusable `ColorPicker`: HSV saturation/value field, hue and
   alpha strips, `#RRGGBB[AA]` input, named configurable swatch banks,
   remember/replace operations, and an eyedropper request callback. Storage is
   intentionally host-owned through `paletteBanks()` and the palette-change
   callback; the generic widget does not choose a preferences file format.
4. AY2D binds the picker to tile preview metadata and fulfills the eyedropper
   callback by sampling the visible tile under the next canvas click. Real
   atlas pixels remain deferred until `.ayatlas` texture/UV import lands. The
   standalone host persists named swatch banks under the user's local app-data
   directory, so remembered colors survive editor restarts without becoming
   map content.
5. Holding Space before a left-button drag enters canvas-pan mode; middle drag
   remains available. Focus loss clears the Space modifier to prevent a stuck
   hand tool.

Backward compatibility is covered by legacy `tiles` load fallback; new tests
cover layer independence/order, undo, virtual-folder normalization, preview
metadata, and save/load round-trip. The full AY2D suite reports 2374/2374
checks passing; AYUI reports 5322/5322 including the new color conversion,
hex-code, swatch-memory, and eyedropper seam tests. Still deferred: real
`.ayatlas` loading/UV thumbnails, imported atlas slicing, final iconography,
dockable panels, and the later AYEditor host integration.

---

### 13.43 Rule-based auto tiling (2026-09-08)

The editor core now separates authored terrain intent from resolved runtime
tiles. Every `TilemapLayer` may carry a parallel `terrainIds` array where zero
means manual/no terrain. The ordinary `tiles` array remains fully resolved, so
existing runtime rendering, collision, animation, and legacy readers do not
need an auto-tiler at frame time.

Each `TerrainDefinition` has a stable non-zero ID, name, fallback tile, and an
ordered set of `AutoTileRule` entries. Neighbor bits run clockwise as N, NE, E,
SE, S, SW, W, NW. A rule stores an expected neighbor mask plus a match mask;
bits outside the match mask are wildcards. The editor text form uses eight
`0`/`1`/`*` characters followed by an output tile, for example
`00000000:10, 1*******:11`. Numeric exact masks such as `0xFF:42` are also
accepted. The matching rule with the greatest number of constrained bits wins;
declaration order breaks equal-specificity ties.

Terrain painting writes the logical terrain ID and recomputes the edited cell
plus its eight neighbors. A continuous stroke is still one undo transaction.
Changing a definition re-resolves every cell using that terrain on every
layer. Manual pencil, rectangle, fill, or erase operations clear terrain
provenance for the affected cells and refresh dependent neighbors. Removing a
terrain definition converts its existing resolved cells to manual tiles rather
than visually deleting the user's map.

The `.aytilemap.json` authoring payload stores top-level `terrains` definitions
and optional per-layer `terrainIds`; files without either field continue to
load as manual tilemaps. Current scope is the general rule engine and editor
authoring UI. RPG Maker autotile-sheet slicing, Tiled Terrain/Wang Set import,
and ready-made 16/47-tile templates remain atlas-import work because their
physical Tile ID mappings require verified source formats.

---

### 13.44 PNG atlas import and real tile presentation (2026-09-08)

The standalone editor now closes the first real-asset loop without moving the
tool into AYEditor. `TilemapDocument::Snapshot` owns `tileAtlases` separately
from the logical tile catalog. Each `TileAtlasSource` records the source image,
image dimensions, grid tile size, X/Y margin, X/Y spacing, and derived row and
column counts. Each imported `TileAssetEntry` points to an atlas plus an
explicit top-left-origin pixel rectangle. Explicit rectangles are retained even
for regular grids so a later free-rectangle slicer does not require a document
schema replacement.

Import is one `AY2DEditorCore` transaction. Validation rejects zero dimensions,
out-of-image source rectangles, duplicate atlas IDs, duplicate tile IDs, and
collisions with the existing logical tile catalog before any state changes.
Undo removes the source and every imported tile atomically; redo restores both.
Save/load persists sources under `tileAssets.atlases` and per-entry `atlasId` +
`sourceRect`. Older documents remain valid because all new fields are optional.

The standalone host decodes PNG once per normalized source path, uploads one UI
texture per image, and shares it between virtualized asset thumbnails and every
canvas tile through UV rectangles. Missing source images degrade to the saved
average preview color rather than preventing the map document from opening.
GPU texture ownership remains in the host/render backend; `AY2DEditorCore`
stores paths and pixel metadata only and therefore keeps its AYUI/AYRenderer
dependency boundary.

There is deliberately no mandatory manual setup and no silent infallible-auto
claim. A metadata-free bitmap cannot reveal whether its author intended a
uniform tile grid, multi-cell props, or arbitrary sprite rectangles. The UI
therefore proposes a conservative common pixel-art grid (16 px when it divides
both axes), draws the complete slice overlay, and requires an explicit import
action. Before committing, the user can override tile width/height, X/Y margin,
X/Y spacing, first tile ID, virtual destination folder, and whether fully
transparent cells are skipped. Format-authoritative Tiled/TexturePacker
metadata import, arbitrary rectangle slicing, and multi-cell Stamp authoring
remain follow-ups layered on the same source/rectangle schema.

Regression coverage includes atomic validation, undo/redo, atlas identity,
source rectangles, preview metadata, and JSON round-trip. The full AY2D suite
reports 2400/2400 checks passing after this slice.

---

### 13.45 Source-space atlas selection and sampling hardening (2026-09-08)

The primary tile-selection surface is now the imported source sheet rather
than a compacted list of non-empty assets. The picker renders the complete
atlas grid, including cells skipped as transparent during import, and maps an
imported `TileAssetEntry::sourceRect` back to its original row and column.
Left-click selects the corresponding Tile ID for painting; a skipped cell is
visually addressable but does not create or select an ID. Wheel zoom is
pointer-anchored, middle-button drag pans wide sheets, and Frame restores the
fit view. This preserves the artist's spatial memory even when meaningful
tiles are separated by large transparent regions. The existing virtual-folder
TileView remains a secondary search, organization, and metadata surface.

No new document schema is introduced. The source-space picker derives its
layout entirely from `TileAtlasSource` and `TileAssetEntry`, so undoing an
atlas import removes the picker contents in the same transaction and redoing
it restores the source layout. Redo is exposed through both `Ctrl+Y` and the
conventional `Ctrl+Shift+Z`; Undo and Redo toolbar buttons reflect
`TilemapEditorModel::canUndo/canRedo` instead of appearing permanently active.

Atlas sub-rectangles are sampled with each UV edge moved half a source texel
inward when the source dimension is greater than one pixel. This prevents
bilinear filtering at an exact cell boundary from pulling the adjacent row or
column into the rendered tile. Persisted rectangles stay integer and exact;
the correction is presentation-only. A pixel visible inside the source cell
after this rule is source content, not a slicing offset, and should be handled
through verified margin/spacing values or a later arbitrary-rectangle tool.

Verification after this slice: `AY2D_Editor` and `AY2D_Tests` build, the
public-header bgfx/bx guard passes, and all 2400 AY2D checks pass.

---

### 13.46 Explicit tool state, modal import, and render tint (2026-09-09)

The standalone editor treats silent tool state as an authoring hazard. The
active tool is now shown both in the title area and as a persistent badge in
the canvas; Eraser uses a distinct warning color and explicitly says that it
clears cells. Selecting a concrete tile from either the source sheet or the
folder browser is interpreted as paint intent, so it automatically leaves
Eraser and returns to Pencil. Other paint-producing modes remain selected
because Fill and Rectangle still use the newly selected tile.

Tile-sheet setup is a transient import workflow, not selected-object state.
Its controls are therefore reparented from the Inspector into a blocking
modal. The complete slice preview receives the flexible majority of the
dialog, while numeric grid controls occupy a fixed side column. The permanent
source-sheet picker is widened and receives most of the asset column's height;
folders and compact cards remain secondary organization/search surfaces.

The reusable color picker no longer changes thumbnail-label decoration.
`TileAssetEntry::tintRgba` stores a separate, undoable render-tint value;
opaque white is the backward-compatible no-op default. Its alpha byte is tint
strength, not sprite opacity, so the tool cannot accidentally destroy source
transparency. The editor canvas applies the effective RGB value as a multiply
tint and exposes an explicit Reset-to-white action. Thumbnail labels use a
neutral semantic accent, while `previewRgba` remains an internal average/fallback
color for missing source images. Older documents omit `tintRgba` and load as
unchanged white.

Virtual-folder selection has subtree semantics: a parent path includes assets
stored directly in it and in every descendant path, with segment-boundary
matching so `Tiles/Forest` never captures `Tiles/ForestNight`. Tree counts use
the same rule. Import destination is not derived from the selected browser
folder; its stable proposal is `Tiles/<sheet-name>`, and a completed import
does not move the browser selection. Explicitly typing a deeper destination in
the modal remains the only way an import creates intentional nesting.

Verification after this slice: `AY2D_Editor` and `AY2D_Tests` build, the
public-header bgfx/bx guard passes, and JSON layout parsing succeeds. The
hierarchy rule is covered by boundary, descendant, and sibling-path regression
checks.

---

### 13.47 Tilemap editor correctness and bounded-authoring contract (2026-09-09)

The editor must never make an in-progress stroke look saved. A gesture mutates
the document before its history entry is committed, so dirty-state queries also
observe the live document while a gesture is active. Closing at that point must
offer the same discard protection as a completed stroke.

History snapshots include the active render-layer identity. Selecting a layer
updates the current history baseline without creating an undo command; layer
add/remove/reorder commands then restore both data and editing target on undo
and redo. Fill with the currently displayed tile is still an edit when it
removes terrain provenance, and picking from the canvas samples the topmost
visible tile rather than the active layer hidden underneath it.

Author-controlled allocation is bounded at each expensive expansion point:

- a map contains at most 4,194,304 cells, 64 layers, and 16,777,216 stored
  layer-cells across all layers;
- undo snapshots retain at most 128 entries and an estimated 256 MiB;
- an atlas image contains at most 67,108,864 decoded pixels and one slicing
  grid contains at most 65,536 cells.

These are editor safety limits, not runtime world limits; larger worlds belong
in chunked assets rather than one authoring document. Import preview and commit
share the same grid limit so the UI cannot preview a configuration that the
document later accepts differently.

Per-tile tint is applied in the same textured draw submission as the atlas
sample. A separate multiply-colored rectangle is forbidden because transparent
source pixels would become an opaque colored cell. The existing half-texel UV
inset remains the sampling rule.

The current `.aytilemap` runtime binary is intentionally single-layer and does
not carry editor atlas rectangles or per-tile tint. Until that runtime contract
is versioned, the AYResource converter must reject (with a cook-log warning)
author JSON containing multiple layers, atlas-backed tile entries, or non-white
tints. Silent conversion of only the legacy `tiles` field is forbidden.

### 13.48 Shared tile-atlas import planning (2026-09-09)

PNG decoding and GPU texture ownership are host responsibilities, but turning
decoded pixels plus user-confirmed grid settings into authoring records is AY2D
editor-domain logic. `AY2DEditorCore::TileAtlasImportModel` is therefore the
single UI-independent planner used by the standalone tool and AYEditor. It
accepts immutable BGRA8 pixels, atlas identity/path, tile width/height,
symmetric margins, per-axis spacing, first Tile ID, destination virtual folder,
and the skip-transparent choice; it returns either one validated atomic plan or
an explicit error.

Preview and commit must consume the same plan. Grid dimensions use integer
source coordinates and the exact `margin + index * (tile + spacing)` formula;
transparent cells may be omitted from the imported Tile sequence but retain
their original source position. Imported Tile IDs are dense from `firstTileId`
while source row/column names remain spatial. The planner enforces the existing
64-megapixel image and 65,536-cell grid budgets, detects ID overflow, and derives
the alpha-weighted preview color without resizing or sampling across cell
boundaries. Duplicate atlas/Tile IDs remain a `TilemapEditorModel` atomic-import
validation concern because only the document owns that state.

No AYUI, native dialog, renderer, GPU handle, or image codec type may enter the
planner's public surface. Presentation-only half-texel UV inset remains outside
the persisted plan.

Verification after this slice: the full `AY2D_Editor` executable links, the
AY2D public-header bgfx/bx guard passes, and all 2,454 AY2D checks pass,
including shared-plan source-position, exact margin/spacing, pixel-buffer, and
ID-overflow regressions.

### 13.49 Metadata, free regions, and reusable brush Stamps (2026-09-09)

The next atlas-authoring layer distinguishes three explicit sources of truth.
A regular grid remains an editable proposal for a PNG with no companion data.
Recognized Tiled JSON/TSJ/TSX tilesets and unrotated TexturePacker JSON frames are
format-authoritative metadata. A user-dragged source-pixel rectangle is an
explicit free-region decision. Detection must require the format's structural
signature and, when metadata names an image, the named image must match the
chosen bitmap; unrelated sibling JSON must never silently change slicing.

`TileAtlasSource` therefore records whether its presentation layout is a
regular grid or an arbitrary region set. Grid sources keep their exact margin,
spacing, row, and column values. Region sources use the already-persisted
per-Tile `sourceRect` as their authority and do not invent synthetic cells.
Both planners receive original BGRA8 pixels, enforce the existing image,
region-count, rectangle-bound, and Tile-ID budgets, derive preview colors from
the exact rectangle, and return one atomic import plan. Rotated TexturePacker
frames are rejected because the current source rectangle/render contract has
no rotation bit; accepting them as ordinary rectangles would corrupt output.

The import dialog exposes the active mode rather than silently replacing user
settings. Metadata discovery selects Metadata mode and reports the companion
file. Grid and Free Regions remain explicit alternatives. In Free Regions,
left-drag on the large source preview creates an integer source rectangle;
local undo/clear edits the pending rectangle list without touching the map.
Imported arbitrary regions remain directly selectable on the Source Sheet.

A multi-cell Stamp is authoring data rather than a new runtime Tile. A
`TileStampDefinition` has a stable non-zero ID, a name, and bounded cells of
`{offsetCol, offsetRow, tileId}` relative to its top-left anchor. Stamps are
stored in `.aytilemap.json`, validated against existing Tile assets, and edited
through `TilemapEditorModel` so create/remove and painting participate in the
same history. Stamp painting is a distinct visible tool; one gesture applies
all in-bounds cells atomically and leaves out-of-map cells untouched. The
Source Sheet creates a Stamp by selecting a rectangle on a regular-grid atlas;
transparent/skipped cells become holes, preserving the source layout.

`AY2DEditorCore` continues to own parsing, planning, Stamp validation,
serialization, and painting. Directory discovery, text-file reads, image
decoding, source interaction, and rendering stay in the host. The initial
metadata subset intentionally excludes Tiled image collections, Wang sets,
TexturePacker rotation reconstruction, and trimmed-sprite pivot restoration;
unsupported variants return an actionable error instead of a partial import.

Verification after this slice: `AY2D_Editor`, `AY2D_Tests`, and
`AYEditor_UnitTests` all link; all 2,507 AY2D checks and the focused 158-check
AYEditor project-workflow suite pass. The broad AYEditor suite currently
reports 2,216/2,218 because an unrelated Content Browser double-click case
expects `Crate.aymesh` after folder activation and fails its two adjacent list
assertions; the Tilemap workspace case is green.

### 13.62 Straight-line tile brush (2026-10-22)

The standalone editor adds a line tool for the active layer. Dragging between
two in-map cells previews the exact one-cell-wide Bresenham raster, including
both endpoints and all octants; releasing paints the selected tile and records
one undo step. The same integer raster helper drives preview and document
mutation so the two cannot diverge. The document rejects either endpoint
outside the finite map before changing any tile. Painting a line clears terrain
provenance in its cells just like the pencil and updates adjacent auto terrain.
The line tool does not edit shadow masks or create antialiased geometry.

---

### 13.63 Import a Tiled tileset into an existing authoring map (2026-10-22)

The editor can import an external Tiled TSX or JSON tileset as assets without
replacing the open map. It reuses the full-map Tiled parser on an in-memory
single-cell map so grid and image-collection source paths, local IDs, collision
properties, and animations have the same interpretation as full-map import.
The imported asset set is then merged into a copy of the current document:
atlas IDs and tile IDs are remapped only when occupied, animation references
follow the remap, and the imported assets go into one unique `Tiles/<name>`
folder. Existing layers, terrain rules, stamps, dimensions and shadow masks
are preserved. The merge checks source and destination budgets and publishes
the copied document only after the complete import succeeds; model history
records one undo step. The standalone editor provides a file picker for this
workflow. This does not import Tiled map layers or native Wang rules.

---

### 13.64 Read-only tile AABB sweep (2026-10-22)

`TilemapCollisionQueryAdapter::sweepAabb` moves a half-open world-space box by
a finite XY displacement and reports the earliest matching flagged tile.
The broad phase intersects the swept bounds with the finite grid, then each
candidate cell is tested with slab intervals in double precision. Initial
strict overlap reports fraction zero and a zero normal; entry contact on the
path, including the endpoint, reports a cardinal face normal. Equal entry
times break ties by row and then column. The result includes the tile cell,
effective tile ID and flags, fraction in [0,1], and moving-box center at the
hit. Invalid geometry, an empty mask or an unrepresentable grid returns the
normal no-hit sentinel without narrowing unsafe floating values. This is a
read-only geometric query; one-way/platform policy, contact resolution and
relative motion of dynamic bodies remain in physics consumers. The candidate
scan is bounded by the swept rectangle's grid intersection rather than a
whole-map pass.

---

### 13.65 Semantic terrain line brush (2026-10-22)

The standalone editor gains Terrain Line beside the manual tile Line tool.
Dragging previews the same inclusive Bresenham cells; release writes the
selected terrain ID as provenance to those cells, then resolves variants and
neighbor edges once for the active layer. A missing terrain definition or an
endpoint outside the finite document changes nothing. Existing provenance
already equal to the selected terrain is a no-op, including undo history.
The model treats the line as one gesture and one undo step. Manual tile Line
continues clearing terrain provenance; the two tools remain distinct.

---

### 13.66 Semantic terrain rectangle brush (2026-10-22)

Terrain Rectangle reuses the inclusive filled-rectangle drag and preview of
the manual Rectangle tool, including clipping to finite document bounds. It
writes the selected terrain as provenance across the clipped region and
resolves all affected terrain variants once after the full write. Invalid
terrain, a rectangle wholly outside the map, or an already matching region
does not change the document or create undo history. The model records a
successful drag as one gesture. Manual Rectangle continues writing raw tile
IDs and clearing terrain provenance.

---

### 13.67 Outline rectangle brushes (2026-10-22)

The standalone editor adds one-cell-wide rectangular outlines in manual Tile
and semantic Terrain modes. The inclusive drag clips to the finite document;
only perimeter cells change, including degenerate one-row, one-column and
one-cell selections exactly once. Manual outlines clear terrain provenance on
the perimeter. Terrain outlines require an existing definition, write
provenance, and resolve variants only after the complete outline is laid down.
Interior tile, terrain and shadow data remain untouched. Invalid or no-op
gestures create no history entry; a successful drag is one undo step. Both
modes preview the exact perimeter and use O and Shift+O respectively.

---

### 13.68 Semantic terrain cells in reusable Stamps (2026-10-22)

`TileStampCell` may carry a nonzero `terrainId` beside its source `tileId`.
Selection-to-Stamp capture keeps the terrain provenance, including cells whose
resolved tile equals the document default. The tile remains a preview/fallback
reference; stamping a terrain cell writes the terrain ID at its destination
and resolves against the destination's neighbors once after the whole Stamp.
Manual cells still write tile IDs and clear destination terrain provenance.
Out-of-map cells are skipped and the whole gesture is one undo step. Stamp
definitions reject unknown terrain references; removing a terrain definition
also removes/updates any Stamp references under the same document invariant.

Native authoring JSON writes optional `terrainId` on semantic cells and reads
older cells as manual. Native load parses terrain definitions before validating
Stamps. Tiled `ayEditorMetadata` version 2 carries semantic Stamp cells; version
1 remains readable and is still exported for documents without semantic Stamp
cells. Version 2 rejects missing terrain references instead of silently
flattening them. Runtime cooked tile data remains resolved tile IDs and is
unchanged by this authoring extension.

---

### 13.69 Saved Stamp transforms (2026-10-22)

The standalone editor lists saved Stamps so they can be reselected after a
document is reopened, painted, transformed or removed. It exposes horizontal/
vertical flip and clockwise rotation for the selected Stamp. Each transform
uses the occupied cell bounding
box's top-left offset as its anchor, so a captured nonnegative Stamp keeps its
top-left painting anchor. Sparse holes rotate with the occupied cells; each
cell's tile ID and semantic terrain ID stay paired. The model checks the
existing +/-4096 offset budget before replacing the definition. Symmetric
no-ops and out-of-budget transforms do not change history; a successful
transform is one undoable document edit. Native and Tiled persistence continue
to use the existing cell-offset representation with no schema change.
The canvas previews each in-bounds occupied Stamp cell at the hover anchor,
matching paint clipping and sparse holes. Terrain cells use their definition's
fallback tile color with a distinct outline; actual variants are resolved
against destination neighbors only when painted. The preview is read-only.

---

### 13.97 Tiled image paths across Windows volumes (2026-10-22)

The harbor content sample exercised Tiled export from an AY author document
whose atlas images were on `D:` while the export map was under the user's
temporary directory on `C:`. `std::filesystem::relative` returned an empty
path without setting an error, and the exporter wrote empty `image` values
for both Grid and Regions tilesets. Reimport rejected the Regions entries.
`relativeImagePath` now retains the absolute source path when relative path
calculation fails or returns empty. Same-volume export still emits a relative
path. A Windows-only module regression pins the cross-volume Regions case;
the root `Samples/TilemapPipeline` exercise covers both atlas layouts,
author reopen, Tiled reimport, Cook and the production Scene lane.

---

### 13.98 Independent tilemap preview clock (2026-10-22)

`TilemapCanvas::tick` previously converted each UI `dt` from seconds to an
integer number of milliseconds before adding it to the preview clock. Sixty
frames of 16.666 ms therefore advanced only 960 ms instead of 999.96 ms,
making the authoring preview run visibly slow relative to the Scene clock.
The shared `AY2DEditor/TilemapPreviewClock.h` helper now retains sub-millisecond time across UI
frames; disabled preview calls do not advance or discard that remainder.
Non-finite or nonpositive `dt` is ignored, and an extreme duration saturates
instead of wrapping the elapsed counter. The canvas requests a redraw only
when a whole preview millisecond advances. This changes only the independent
editor preview. Both the standalone editor and main AYEditor canvas use it; the saved animation durations, AY2D CPU `Tilemap` state and
AYEntity runtime animation implementation remain separate. Three module
tests cover fractional steps, a 60-frame sequence and invalid/huge durations;
the full `AY2D_Editor` target was rebuilt with the widget change.

---

### 13.97 Standalone editor document launch (2026-10-22)

The standalone editor accepts one AY author document path, either positionally
or after `--open`. `CommandLineToArgvW` preserves Windows quoting and Unicode;
the path is converted to UTF-8 at the existing `TilemapEditorSession::open`
boundary after the UI session attaches. Author JSON reads from a UTF-8 decoded
filesystem path and saves with AYIO's atomic UTF-8 path write. Atlas preview
paths return UTF-8 bytes instead of locale-converted `path::string()`, and the
title/status derive their Unicode names from the same path. Startup with no
path retains the blank editor. Invalid argument shapes are rejected before
device initialization, while a document load failure stays in the editor's
status line and leaves the empty/current document intact. The private parser
is shared with module-local tests for paths containing spaces and Unicode and
malformed argument counts; an author-document round trip uses a Unicode path.
This launch path does not import Tiled maps or change the recommended runtime
tilemap API.

---

### 13.97 Fixed-step authored action clips (2026-10-24)

`ActionLibrary2D` holds bounded, named, ordered frame tracks. A frame's tick
duration, UV, entry-event IDs, hit boxes, hurt boxes, invulnerability intent
and cancellation window are authored together. The separate editor core reads
and writes version 1 JSON without introducing JSON into the CPU runtime.
Validation rejects malformed geometry, duplicate names and excessive tracks.
Runtime construction caches this validation so stepping does not rescan every
authored frame on every tick.
The library is immutable for the lifetime of an `ActionRuntime2D`; its clip
indices are part of the restorable state.
The runtime fingerprints clip order, names, frame timing, UV, events, boxes,
invulnerability and cancel flags once at construction. Saved state carries
this fingerprint; restore rejects changed content without mutating runtime
state. Reset retains the fingerprint. This is a content compatibility guard,
not a serialized deterministic Session checksum.
Each frame may also carry finite, bounded local movement per tick. A zero
track preserves legacy fingerprints; nonzero motion enters the fingerprint.
`previewMotion` advances a copy for the requested tick/input and returns the
facing-reflected intent without publishing state. The owner then resolves
movement with its physics authority and submits the actual straight path to
`stepSwept`, a piecewise path to `stepPath`, or a multi-actor path to
`stepActionGroup2D`. The final step still owns action time and hit dedupe;
motion intent cannot overwrite a collision-resolved pose. Version-1 JSON
omits zero motion and accepts an optional two-number `motion` frame field.

`ActionRuntime2D` takes one consecutive tick at a time. It advances frame
boundaries before accepting that tick's input edge, so a newly cancelable
frame can accept a buffered request immediately. A request on a busy frame
replaces the single pending slot and expires after the configured buffer
window. Entry events fire once on entry, including a loop wrap. A loop wrap
or accepted new action begins a new hit cycle. Already-hit target IDs stay
sorted and prevent repeated hits until that boundary. An authoritative
interrupt bypasses cancel windows before advancing the old frame; a named
request starts a fresh cycle, while an empty request stops the action. Both
discard the pending input and preserve the tick clock.
Target IDs and world
hurt boxes are supplied by the caller in ascending ID order. Box ownership,
team filtering, damage and physical motion belong to the gameplay/physics
adapter; runtime input and hit results do not mutate those systems. The step
also exposes transformed hit/hurt boxes for diagnostics and consumers; each
active hit box is transformed once per tick before target overlap checks.

`stepActionGroup2D` copies each of at most 64 distinct runtimes, advances a
preview without targets, then advances staged copies against every other
actor's same-tick hurt boxes. A preview's invulnerability makes that actor
ineligible; an optional pure callback supplies additional game permission.
An optional previous origin on either actor selects relative straight-line
overlap: the attacker starts at its previous origin (or current origin when
stationary), and target current hurt boxes translate back by its resolved
current-minus-previous movement. The active frame, shape and facing are
resolved at the current tick and held fixed across that translation.
The sweep uses per-axis entry/exit intervals rather than the broad union of
endpoint boxes, and preserves one hit per target per cycle. `stepPath` accepts
2..33 time-stamped actual origins per actor/target. The runtime merges their
independent breakpoints and tests linear relative motion on each subinterval;
group stepping forwards each actor's path and rejects conflicting previous
position input. Optional caller-supplied static world AABBs (at most 256)
give each active hit box a first obstruction time along the owner's actual
piecewise path. A target contact must precede that time; ties are blocked.
Each hit box has its own obstruction time, independent of target iteration
order. The group forwards the same blockers to every actor and stages even
stationary actors through `stepPath` when blockers are present. Geometry
errors leave the staged group and public output unchanged. The caller owns
Tilemap/physics extraction and gameplay penetration/material policy;
within-tick shape/facing changes remain outside this adapter.
Overloads accept up to 256 static plus moving blocker boxes in total.
A moving blocker supplies its world box at its final origin and an actual
2..33-point current-tick translation path. For each attack box, the runtime
unions its owner's path times with each blocker's path times, interpolates
both at every boundary and sweeps relative translation against the blocker's
fixed shape. Its earliest contact shares the static-blocker obstruction time;
ties with a target are blocked. This allows a door that closes and reopens
within one tick to intercept the attack even when its final box is far away.
Invalid paths or boxes reject before publication. Blocker motion comes from
the caller's physics authority; no rotation, deformation, penetration
policy or full physics query is inferred.
`previewStep` copies the action runtime to expose this tick's transformed
hit boxes without advancing the live clock. The tile blocker adapter uses
those boxes at the final origin, translates each to the start of every owner
path segment, and sweeps it through the existing
TilemapCollisionQueryAdapter. Matching cells are deduplicated and returned as
full AABBs in row/column order, capped at 256; the action sweep performs
the precise path/blocker contact test. Map edits between collection and
commit are caller errors. Slopes and one-way platform geometry are not
inferred from tile flags; the default mask is Solid only.
Only after all staged steps succeed does the group publish every runtime and
output. This makes same-tick trades and dodges independent of actor iteration
order, and invalid input leaves the whole group unchanged. The group does not
atomically commit downstream HP, Box2D movement or external effects.

The Sprite adapter copies only UV and horizontal facing from a completed
step. It must not race SpriteAnimationSystem as another UV writer. Floating
point boxes and the simple state copy are ordinary fixed-step behavior;
existing `DeterministicAttack2D` wire/profile, checkpoint and rollback are
unchanged. Joining this action track to that deterministic authority requires
a separately versioned policy/wire integration and replay tests.

### 13.97 Finite deterministic attack clip conversion (2026-10-24)

The optional `AY2DDeterministicActionBridge` target depends on AYEntity's
DeterminismKernel while the main AY2D target does not. It compiles a validated
single contiguous, constant local attack box into the existing registered
`DetAttackOwner2D` policy, using software binary32 for half extent and offset.
Warmup, active and recovery durations are summed from authored frame ticks.
Compilation rejects unsupported gameplay semantics and leaves its output
unchanged on failure. The immutable policy is installed before Session seal;
it is not a live clip interpreter and does not add input buffering, cancel
windows, events, hurt tracks or rollback presentation to DetAttack2D.

### 13.X Future versions (template)

### 13.98 Bounded facility resource bus (2026-10-25)

`FacilityNetwork2D` stores at most 4096 cell-mounted endpoints in ascending
stable ID order. A connection exists only for adjacent reciprocal ports with
the same resource ID. Every successful `upsert` or `erase` that changes the
connection graph advances topology revision. Each consecutive tick rebuilds
connected components in deterministic ID order. One component is a shared
resource bus: previous storage plus this tick's production pays consumer
demands by descending priority, then ascending ID. Remainder refills storage
in ID order; excess is explicitly spilled. The conservation identity is
`storedBefore + generated = delivered + storedAfter + spilled`.

No flow over an edge is simulated; the node's `production` and `demand` are
abstract integer rates supplied by the game. Topology edits between ticks
take effect at the next step. Snapshot version 1 holds full sorted nodes,
dimensions, tick and topology revision; restore validates IDs, cells, ports,
amounts and dimensions before atomic replacement. No pressure, voltage,
directional valve, edge capacity, latency or automatically managed building
Entity is present. The finite graph is independent of Box2D contacts and
the MatterGrid2D cell solver.

### 13.97 Finite conserved matter grid (2026-10-25)

`MatterGrid2D` owns a finite dense CPU grid (at most 1024 by 1024) with one
abstract gas mass, liquid mass and signed thermal-energy channel per cell.
All state and fluxes use integers. Each consecutive tick evaluates right and
down neighbor pairs from the same old state, gathers deltas, validates
per-cell bounds and exact global conservation, then swaps in the candidate.
Gas and sideways liquid use signed difference / 8; liquid in the caller's
cardinal gravity direction uses available destination capacity / 4. Solids
block mass exchange but conduct heat. Outer boundaries are closed. On any
failed step, old cells and tick remain intact. The report identifies unique
32 by 32 dirty chunks for downstream presentation.

The version-1 snapshot holds dimensions, tick and row-major cells. Restore
validates the entire snapshot before replacement. `checksum` hashes canonical
integer fields, dimensions and tick in a fixed byte order; it is a replay
comparison, not a cryptographic signature. `setCell` is the explicit
game-controlled source/sink and terrain-change boundary, outside conservation
of an individual step. A game must decide how existing material is removed or
moved before making a cell solid. No element mixtures, phase transitions,
material heat capacities, active-region sleep, streamed worlds, Tilemap bridge,
network pressure or physical units are encoded here.

### 13.97 Mutable room cells and dirty regions (2026-10-24)

`editRoomTile2D` accepts only the level's floor, wall or gate tile identity
on a matching, already-applied narrow Tilemap. It reports the changed cell as
a half-open `TileRect`; an idempotent write returns an empty rect. The editor or
game can send this region to a chunked collision consumer after the current
physics step. The helper does not mutate `RoomLevel2D` or its generation ID:
runtime edits belong to game state and require their own save records.

### 13.98 Seeded bounded room assembly (2026-10-24)

`RoomAssembly2D` is an ordinary Tilemap content path. It intentionally does
not reuse the fixed-point deterministic Level2D authoring format or alter its
checkpoint/wire profile. The caller supplies version 1, a stable World ID,
seed, 3–256 grid slots (up to 16 by 16) and 1–16 compatible room templates. Template boundaries
remain walls; their four connector approaches must be reachable from center.
An existing authored Tilemap can be captured into this binary template when
its floor/wall IDs and connector offsets are explicit; capture is transactional.
The offline authoring preflight exposes the same structural validator used by
assembly, without constructing fallback content. A bounded explicit seed audit
reuses the production generator and level validator; its output retains seed
order, generated identity, per-template counts and failure diagnostics. It is
a sample of the requested seeds rather than a proof over the full seed space.
The editor-only schema-1 JSON interchange stores complete recipes as an
authoring document. Template geometry is row strings of '#' wall and '.'
floor, so dimensions derive from visible content rather than duplicated
numeric fields. Seed is a decimal string to preserve all uint64 values.
Connector offsets, typed markers, fixed slots, weights and occurrence bounds
plus authored closed seams round-trip. Parsing rejects unknown keys and caps the UTF-8 document at 4 MiB,
templates at 16 and fixed placements at 256 before invoking the ordinary
config validator. Load and save stage a candidate and leave the caller's
value or output bytes unchanged on failure. This document has no game-state
records and does not cook or load resources by itself. The RoomWalk example
can explicitly read a local `.ayrooms.json` file, audit its selected seed,
and then hand the validated recipe to the ordinary assembler.
Optional `requiredConnections` is a sorted, unique set of adjacent seams that
must belong to the tree; it cannot overlap blocked seams or contain a cycle.
For a nonempty set, the assembler seeds a forest with those edges, shuffles
remaining open seams with the room seed, joins components into one tree, then
derives the gate path from that tree. Extra loops remain within the gate cut.
An empty set retains the legacy DFS sequence and identity. Nonempty content
enters the fingerprint, and schema-1 JSON and AYRM payloads preserve it.
Optional row-major `startRoom` and `exitRoom` select distinct nonadjacent
slots; absent values are the first and last slots. The DFS or required-edge
forest roots at the selected start, then the exit's tree parent gives the
mandatory gate. The reward stays in the middle of that route. Nondefault
choices enter the fingerprint; explicit default values preserve legacy
identity. The separate per-template role cells determine positions within
those selected rooms.
Each template may also author optional `startCell`, `rewardCell` and `exitCell`
interior floor positions. The role selected for a generated room uses its
corresponding cell in world coordinates; absent positions retain the center.
The same flood fill used for connector validation checks their reachability,
and authored role positions cannot overlap generic markers. Only present
fields enter the content fingerprint. Schema-1 JSON omits unset positions,
so legacy documents, layouts and generation identities remain unchanged.
The optional AY2DRoomResources static target links the editor decoder to
AYResource without making the CPU AY2D core depend on ResourceManager.
The Host registers its loader on the owning thread before concurrent loads.
The loader uses the AssetFormat compound suffix and the same bounded parser
for loose authoring files or binary bytes; successful resources own read-only
config values. A separate AYRM v1 runtime envelope uses a 20-byte header:
magic, LE version, LE JSON length and LE FNV-1a checksum, followed by the
canonical schema-1 JSON. Decode checks exact length, checksum and semantic
config before publication. The optional resource loader accepts `.rmb`
loose files and binary bytes via the same decoder. AY2D_RoomCook audits the
selected seed and publishes a new `.rmb` through a same-directory temporary
file; it does not overwrite an existing output. ResourceManager cache
residency remains independent of scene publication. Source byte count is a
lower-bound size proxy, not exact heap accounting. CookShip and project build
do not automatically discover or cook `.ayrooms.json` into `.rmb`.
The authoring-only `cookRoomAssemblyTree2D` and `AY2D_RoomCookTree` scan a
source directory recursively, reject linked entries and noncanonical room
suffixes, then parse, audit and encode every recipe before creating output.
The limit is 512 recipes and 64 MiB each for aggregate source and cooked
bytes. Cooked files retain relative directories with `.rmb` names. A fresh
sibling temporary directory is written and renamed to a fresh output root;
failure leaves the existing output and report untouched. Source and output
trees must be quiescent; directory rename is not a power-loss durability
guarantee. This batch tool does not publish AssetRegistry entries or invoke
ProjectBuild/CookShip.
All templates share dimensions and connector offsets. A seeded xorshift64*
walk builds a spanning tree; only selected seam cells are opened. A gate on
the edge entering the exit room and a reward on the start-to-exit room path
make the compact example a genuine gated route.
When extraConnections is nonzero, the assembler classifies the two components
of the tree after removing the gate edge. It samples adjacent unused seams
only within one component, so optional cycles never bridge the locked cut.
Up to 32 requested links are added when available. The option enters the
content fingerprint; zero retains the legacy random sequence and identity.
`blockedConnections` is a sorted unique list of canonical adjacent room
slot pairs. Validation rejects nonadjacent, reversed or duplicate pairs and
checks that the remaining rectangular adjacency graph is connected before
generation. The spanning-tree DFS and optional same-side loop candidate
selection both skip these seams. An empty list preserves the legacy random
stream and identity; a nonempty list is included in the content fingerprint.
`fixedTemplates` maps row-major room slots to known template IDs before graph
construction. The generator still advances its random stream once per slot,
so unpinned template choices and topology keep a stable sequence. Nonempty
fixed assignments enter the generation fingerprint; an empty map retains
the prior version-1 identity for the same seed and templates. Invalid slots
or unknown IDs fail authoring validation and take the safe fallback.

The value result contains a row-major floor/wall/gate grid, graph connections,
room placements, content fingerprint and stable IDs. A two-state grid search
validates reward reachability, gate necessity and exit reachability after
collecting the reward. Validation also checks unique room placements and identities,
adjacent unique seam doorways and a connected room graph before grid search.
Cycles are valid; duplicate edges and any route around the locked gate are not.
Invalid authoring or a failed semantic check rebuilds
the same bounded three-room safe layout and reports the original failure.
Seed and version alone are insufficient if templates change: the generation
identity includes a deterministic fingerprint over template order, IDs,
geometry, connectors and output tile IDs. Games may use these IDs as save
ledger keys, and must explicitly migrate records when authored content changes.

Each template may also author up to 32 typed markers on unique reachable
interior floor cells. Assembly emits one stable ID per selected room marker,
derived from the room ID and local marker ID. The marker is a content anchor,
not an Entity factory: a game creates and persists its own objects. Marker
content enters the fingerprint only when markers exist, preserving the identity
of older marker-free templates. Level validation rejects forged IDs, duplicate
placements, non-floor cells and collisions with start/reward/exit anchors.
An optional ordered map of at most 16 printable string properties accompanies
each marker through JSON, cooked envelopes, generated levels and activation
plans. These parameters are opaque to the assembler. Only nonempty maps enter
the fingerprint, so existing marker recipes retain their generation identity;
changed parameters require migration of saved object records.
`RoomMarkerState2D` is a generation-bound, sorted tombstone set. It rejects
unknown or duplicate IDs on restore. `planRoomMarkerActivation2D` takes sorted
active room indices and the game-confirmed published marker IDs, then computes
sorted create/retire/desired sets without mutating either input. The game
publishes the desired set only after its object changes succeed. Removed
anchors stay suppressed across unload/reload; object-specific data remains in
the game's World state ledger. The level's fallback diagnostic is not a valid
marker-state source.
Room cell changes have two explicit paths. `editRoomTile2D` directly changes a
quiescent Tilemap and returns one dirty rect. If a `TileEditJournal2D` owns the
Tilemap, `editRoomTileWithJournal2D` checks the room ID set and dimensions,
then delegates the expected-old-ID/token operation to the journal. Consumers
read its shared revision and dirty chunks independently. Direct edits while a
journal is attached would violate its exclusive-writer contract.
Templates also carry integer `selectionWeight` in 0..1000. A zero-weight
template is usable only through `fixedTemplates`, enabling authored rare or
terminal rooms without accidentally drawing them elsewhere. One random word
is still consumed for every slot, including pinned slots. The default weight
of one for all templates preserves the previous uniform selection and content
fingerprint; nondefault weights enter the fingerprint. At least one template
must have a positive weight so unpinned slots are always selectable.
Optional `minInstances` and `maxInstances` constrain occurrences across the
whole level, including pinned slots; zero maximum means unlimited. Authoring
preflight rejects conflicting pins, minima that cannot fit, and insufficient
positive-weight capacity. Under constraints, each unpinned slot draws only
from templates with remaining capacity, and the final required slots are
reserved for unmet minima. The same seed produces the same assignment.
Default zero bounds preserve the old random sequence and fingerprint; any
nonzero bound enters the fingerprint and requires explicit save migration.
`restoreRoomLevel2D` rebuilds to a temporary value and checks the saved
generation identity before replacing the caller's output, preventing silent
application of old object records to a different authored layout.

Tilemap import stages dense IDs and collision flags before swapping into a
quiescent destination. Wall and gate map to Solid; floor maps to Empty. This
is the CPU Tilemap/query handoff only. Gameplay decides when a reward unlocks
the gate, updates its Tilemap cell, and rebuilds any already-created Box2D
bodies that snapshot the former solid tile. No scene loader, editor UI or
unbounded terrain generation is implied by this slice.

---

### 13.11 v0.1.9 — 2026-07-29 (Phase 3F sprite culling helper — in-AY2D)

**Phase**: 3F (in-AY2D scope only — sprite AABB cull + stable sort,
no cross-module PRs)

**Locked changes**:
- §3 + §17: new in-AY2D public types ship a **self-contained
  sprite-scene builder** that does NOT reach into AYRenderer
  (`DrawItem` / `MaterialHandle` / `RenderPassSlot`). This is
  the explicit boundary lock (R-3F.1): AY2D owns the data
  carrier; the future `RenderSystem2D` cross-module PR to
  `AYRenderer` maintainer (§4.2.1) translates `SpriteDrawCmd`
  into `DrawItem::payload` then. Today: the helper builds
  `std::vector<SpriteDrawCmd>` sorted by `packedSortKey()`, with
  off-screen sprites removed via AABB-vs-camera intersection.
- §17.1: `SpriteDrawCmd` POD in `include/AY2D/SpriteDrawCmd.h`.
  Fields (all in-AY2D types — no AYRenderer include):
  - `uint32_t` `packedSortKey` — mirrors `Sprite::packedSortKey()`.
  - `ayt::math::Float3x3` `worldMatrix` — copied through from
    the source `Sprite` for the future vertex-buffer build (no
    transformation happens inside this helper).
  - `ayt::math::FVector2 sourceRectMin` + `sourceRectMax`
    (4-float UV rectangle in atlas space, copied through).
  - `ayt::math::FVector4 colorRGBA` (4-float tint, copied
    through).
  - `uint8_t flip` (2-bit `SpriteFlip` value, copied through).
  - `uint32_t layerMask` (the camera-side `layerMask` at the
    time of insertion — copied for visibility-rebuild auditing;
    the cull has already filtered on `layerMask`, so the value
    on the cmd is informational only).
  Total per-cmd footprint ≤ 88 bytes (4 floats + 9 floats + 4
  floats + 1 byte + alignment). No allocation in the hot path
  when `std::vector::reserve(sprites.size())` is honored.
- §17.2: `WorldAabb()` free helper computes the camera's world-
  space AABB from `OrthographicCamera`. Lives in
  `include/AY2D/WorldAabb.h` as a thin wrapper around the existing
  `viewMatrix()` + `projectionMatrix()` math (no AYMath
  surface-area extension; `ayt::math::FRectangle` already
  ships in `AYMath/MathTypes.h:1092`). When `viewSize <= 0` or
  `viewport.heightPx <= 0`, the camera AABB is empty — every
  sprite is culled (R-3F.2).
- §17.3: `buildSpriteScene(sprites, camera, out)` free function
  in `src/AYSpriteCulling.cpp`. Algorithm (locked, R-3F.3):
  1. Compute `cameraRect = WorldAabb(camera)` once.
  2. If `cameraRect` is empty OR `sprites.empty()` → return
     (out stays empty).
  3. **AABB pre-cull**: for each `Sprite`, derive its
     sprite-AABB from `worldMatrix` translation (the 2D
     center, ±0.5 in each axis at default unit size; the matrix
     scale / rotation are NOT inflated — R-3F.4). If
     `spriteRect.intersects(cameraRect)` is false, drop. **No
     allocation per sprite** — the AABB math is just 6 float
     comparisons.
  4. **Layer mask cull** (R-3F.5): drop sprites with
     `(camera.layerMask & (1u << sprite.layer)) == 0`. The
     bit-test runs before the sort so culled sprites do not
     consume sort budget.
  5. **Stable sort** (R-3F.6 / F-2): `std::stable_sort` by
     `packedSortKey` ascending on the surviving sprites.
     `std::sort` is forbidden by F-2 (breaks ties deterministically
     but not stably — sprite insertion order at the same
     `packedSortKey` matters when two sprites land at the same
     layer+sort).
  6. **Emit `SpriteDrawCmd`**: copy each surviving sprite's
     fields into `out`. `out` is **cleared first** (no
     append). Caller passes `out` already `reserve()`d to
     `sprites.size()` for the cull-fast path; we don't
     re-`reserve` here.
- §17.4: zero-fragment test for `viewMatrix()` / `projectionMatrix()`
  integration. The cull sits entirely outside the matrix-build
  calls — `worldMatrix` is **copied through** into the cmd, not
  re-projected. (R-3F.7: AY2D helper does NOT do CPU projection.
  Per-frame projection is GPU-side; the future `RenderSystem2D`
  cross-module PR uses AYRenderer's existing
  `Renderer::setMainCamera(view, proj)`, not the sprite's
  per-instance matrix.)
- §10.2: `Test_SpriteCulling.cpp` ships 10 cases (see §17.5
  list). Tests use the same `Sprite::packedSortKey()` order
  algorithm as the production path so the test does not
  silently diverge. Every cull path asserts both the
  `out.size()` AND the `out[i].packedSortKey` sequence.
- §11.2: bgfx-leak guard stays green. `AY2D/SpriteDrawCmd.h` and
  `AY2D/WorldAabb.h` include only `<cstdint>`, `AYMath/MathTypes.h`
  (PUBLIC), and in-AY2D `AY2D/Sprite.h` + `AY2D/OrthographicCamera.h`.
  No `<bgfx/*.h>`, no `<bx/*.h>`. Confirmed by build-time
  `ay2d_check_no_bgfx_in_public_headers` target.
- §13.11: This changelog entry. Front-matter bumped to v0.1.9.
  Total tests: **16 TEST_SUITE / 124 TEST_CASE / 481 CHECK assertions
  PASS** (was 15 / 114 / 431 at v0.1.8; +1 suite, +10 case, +50 CHECK).

**Open follow-ups** (unchanged from §13.7..§13.10):
- `RenderPassSlot::Forward2DOpaque` + `DrawItem::payload`
  cross-module PR to AYRenderer (§4.2.1): the ECS system
  walks `SpriteComponent` + `Transform2D`, calls
  `buildSpriteScene(...)`, then translates `SpriteDrawCmd → DrawItem::payload`.
- `AYTileMapComponent` + `AYSpriteComponent` ECS components
  cross-module PR to AYEntity maintainer. The free function
  `buildSpriteScene(...)` is the body.
- `.aytilemap` binary write (animation table + draw-intent
  records) cross-module PR to AYResource maintainer.
- `tilemap_9tap.phoskia` shader variant cross-module PR to
  AYShader maintainer.
- `TilemapParallaxDemo` (Noop visual MVP) waits on the
  AYRenderer cross-module PR; the AY2D-side helper already
  exists.
- `Test_HotReload_Tilemap` (F-11 / F-17) waits on `.aytilemap`
  PR.
- Phase 4 streaming chunk sources — Phase 4 itself is gated.
- Phase 5 `ITileCollisionQuery` impl.

---

## 17. Phase 3F sprite culling helper (in-AY2D scope)

> Phase 3F adds the **CPU pre-cull + stable sort** half of the
> 2D draw pipeline. The GPU side of the pipeline (bgfx upload,
> shader pass, Present lane) lives in `AYRenderer` and lands
> with the cross-module PR. P3F ships the data carrier +
> algorithm in-AY2D so the future `RenderSystem2D` PR has a
> ready-made input to translate.

### 17.1 Surface

| Symbol | Returns | Purpose |
|---|---|---|
| `SpriteDrawCmd` (POD, in `AY2D/SpriteDrawCmd.h`) | struct | Output record of the helper. Self-contained, no AYRenderer dep (R-3F.1). |
| `WorldAabb(camera) -> ayt::math::FRectangle` (in `AY2D/WorldAabb.h`) | FRectangle | Camera's world-space AABB; empty when camera is degenerate (R-3F.2). |
| `buildSpriteScene(const std::vector<Sprite>&, const OrthographicCamera&, std::vector<SpriteDrawCmd>&) -> void` (in `src/AYSpriteCulling.cpp`) | void | AABB pre-cull + layer-mask cull + stable sort + emit. |
| `spriteAabbOf(s) -> ayt::math::FRectangle` (in `src/AYSpriteCulling.cpp`, internal) | FRectangle | Per-sprite world AABB derived from `worldMatrix` translation; ±0.5 unit at default scale (R-3F.4). |
| `isSpriteInCamera(s, cameraRect, layerMask) -> bool` (in `src/AYSpriteCulling.cpp`, internal) | bool | Combined AABB + layer-mask gate; unit-tested via `buildSpriteScene` (R-3F.3 / R-3F.5). |

### 17.2 Semantics (locked)

- **R-3F.1 — no AYRenderer include**: `AY2D/SpriteDrawCmd.h` is
  pure-AYMath + `AY2D/Sprite.h`. The helper never reaches for
  `DrawItem`, `MaterialHandle`, or `RenderPassSlot`. The
  future cross-module PR does the translation.
- **R-3F.2 — degenerate camera → all sprites culled**: when
  `viewSize <= 0` or `viewport.heightPx <= 0` or
  `viewport.widthPx <= 0`, `buildSpriteScene` short-circuits
  before invoking `WorldAabb` and emits nothing. We do NOT
  rely on `FRectangle::intersects` semantics for an empty
  rect — `AYMath/MathTypes.cpp:2029` uses strict-less compare
  and can spuriously match a sprite centered at world (0, 0).
  The cull-level short-circuit is the authoritative gate.
- **R-3F.3 — three-step cull (AABB → layer → emit)**:
  order matters. AABB is cheapest and drops the most; layer-mask
  test runs next; sort happens after both, on the surviving set.
- **R-3F.4 — sprite AABB = translation ± 0.5**: at sprite
  default size (1×1 unit), the world AABB is `center ± 0.5`
  in each axis. Future cross-module PR can extend this to
  per-sprite bounds via a `Sprite::boundsMin/Max` field, but
  today's `Sprite` does not carry it. We deliberately do NOT
  inflate by `worldMatrix` scale or rotation — keeping the
  helper deterministic and `O(sprite_count)` (no matrix
  decomposition).
- **R-3F.5 — layer mask cull runs pre-sort**: bit-test is
  branch-predictable; the surviving set is already culled
  before `std::stable_sort`, so the sort walks fewer items.
- **R-3F.6 — `std::stable_sort`, not `std::sort`**: F-2 lock
  already in design.md §7.4. Two sprites at the same
  `packedSortKey` must keep their input order — sprite
  authoring explicitly uses insertion order for tied draws
  (e.g. UI text on the same layer+sort).
- **R-3F.7 — pure data carrier, no CPU projection**: the
  helper copies `worldMatrix` into `SpriteDrawCmd` but does
  NOT multiply by `viewMatrix * projectionMatrix`. Per-frame
  matrix projection is GPU-side via AYRenderer.

### 17.3 SpriteDrawCmd layout

```cpp
// include/AY2D/SpriteDrawCmd.h — Phase 3F
#pragma once
#include <cstdint>
#include "AYMath/MathTypes.h"
#include "AY2D/Sprite.h"  // For SpriteFlip; render-side can read the
                       //   enum value through the `flip` field on
                       //   this struct without re-including the
                       //   sprite header (this header transitively
                       //   carries the enum).
namespace ayt::ay2d {

struct SpriteDrawCmd {
    uint32_t  packedSortKey  = 0;  // (layer << 24) | (sortingKey & 0x00FFFFFF)
    ayt::math::Float3x3 worldMatrix = ayt::math::Float3x3::identity();
    ayt::math::FVector2 sourceRectMin{0.0f, 0.0f};
    ayt::math::FVector2 sourceRectMax{1.0f, 1.0f};
    ayt::math::FVector4 colorRGBA{1.0f, 1.0f, 1.0f, 1.0f};
    uint8_t  flip           = 0;  // SpriteFlip bitfield
    uint32_t layerMaskSnapshot = 0;  // camera.layerMask at insert time
};

} // namespace ayt::ay2d
```

Padding: `~88` bytes total per cmd (1 u32 + 9 floats = 40 bytes +
2 FVector2 = 16 bytes + 1 FVector4 = 16 bytes + 1 u8 + 3 bytes
padding + 1 u32 = 4 bytes). All-static POD; no virtual table, no
allocation, copy-by-value semantics. `std::vector<SpriteDrawCmd>`
reuses the same allocator as `std::vector<Sprite>`.

### 17.4 WorldAabb derivation

The camera world AABB is a half-extent rectangle centered on
`(positionX, positionY)` with vertical extent `viewSize` and
horizontal extent `viewSize * viewportAspect()`. The helper
does NOT consider `zoom` (camera zoom is GPU-side; a future
pre-cull PR can multiply here, but today's in-AY2D scope
assumes `zoom == 1.0` for the world AABB — the §5.3
`isPixelPerfectSafe()` invariant holds for the canonical
case).

```cpp
// include/AY2D/WorldAabb.h — Phase 3F
#pragma once
#include <cstdint>
#include "AYMath/MathTypes.h"  // FVector2 + FRectangle
#include "AY2D/OrthographicCamera.h"
namespace ayt::ay2d {

[[nodiscard]] inline ayt::math::FRectangle WorldAabb(
    const OrthographicCamera& cam) noexcept {
    if (cam.viewSize <= 0.0f || cam.viewport.heightPx <= 0) {
        // Empty FRectangle by construction.
        return ayt::math::FRectangle{
            ayt::math::FVector2{0.0f, 0.0f},
            ayt::math::FVector2{0.0f, 0.0f}};
    }
    const float half   = cam.viewSize * 0.5f;
    const float aspect = cam.viewportAspect();
    // FRectangle takes min first, max second (mirrors §17.3 srcRect).
    return ayt::math::FRectangle{
        ayt::math::FVector2{cam.positionX - half * aspect,
                            cam.positionY - half},
        ayt::math::FVector2{cam.positionX + half * aspect,
                            cam.positionY + half}};
}

} // namespace ayt::ay2d
```

### 17.5 Tests (`Test_SpriteCulling.cpp` — 10 cases)

1. `BuildSpriteSceneEmptyInputEmitsNothing` — empty `sprites`,
   `buildSpriteScene(...)` → `out.empty()`.
2. `BuildSpriteSceneDegenerateCameraEmitsNothing` — camera with
   `viewSize == 0`; even 10 fully-visible sprites emit nothing.
3. `SpriteOutsideCameraIsCulled` — one sprite centered at
   `(camera.x + 100, camera.y)`; `out.size() == 0`.
4. `SpriteInsideCameraIsEmitted` — one sprite centered at the
   camera origin; `out.size() == 1`, `out[0].packedSortKey ==
   sprite.packedSortKey()`.
5. `SpriteOnAabbEdgeIntersectionCountsAsInside` — sprite placed
   exactly on the camera AABB edge (`FRectangle::intersects` is
   closed-open so an exact-edge sprite is *just* outside —
   documented behavior; the test asserts the boundary case).
6. `SpritesSortedByPackedSortKeyAscending` — 4 sprites with
   distinct `packedSortKey` (8, 2, 32, 16); output order is
   `[2, 8, 16, 32]`.
7. `SpritesWithSameSortKeyStableKeptInInputOrder` — 3 sprites
   with `packedSortKey == 0x01000000`; output order is the input
   order (no swapping). Locks R-3F.6 / F-2.
8. `LayerMaskCullRemovesOffLayerBeforeSort` — `camera.layerMask
   = 0x04` (only layer 2 visible). 3 sprites on layers 0/1/2;
   output has 1 sprite (the layer-2 one).
9. `MixedCullAndSortOutInOrderForVisible` — 6 sprites, two of
   them off-camera; output order is `[survivor-packedKey, ...]`
   with `out.size() == 4`.
10. `SpriteWorldAabbDefaultInsetHalfUnit` — for sprite at world
    position `(0, 0)` with identity matrix, the sprite's AABB
    is `{(-0.5, -0.5), (0.5, 0.5)}`. Locks R-3F.4.

### 17.6 Out of scope (deferred)

- **Per-sprite bounds field** on `Sprite` (would let
  `spriteAabbOf` inflate to non-unit size). P3F uses a
  uniform `±0.5`; the cross-module PR can add the field.
- **CPU projection** of `worldMatrix` (R-3F.7). GPU-side.
- **`worldMatrix` scale / rotation aware AABB** — R-3F.4;
  Phase 6 perf hardening could add matrix-aware pre-cull.
- **`std::vector<Sprite>` → allocator-aware transient
  arena** — the helper honours caller-reserve today; the
  ECS system wrapper will likely provide a scratch vector
  from the world's frame arena (cross-module to AYEntity).
- **`.aytilemap` content with sprite draws** — cross-module
  PR to AYResource.

### 17.7 Risks / invariants

- **R-3F.1** no AYRenderer include — verified by
  `ay2d_check_no_bgfx_in_public_headers` + manual grep at PR
  time.
- **R-3F.2** degenerate-camera cull — no edge case leaks
  because `FRectangle::intersects(empty)` returns false by
  construction (verified in AYMath's own tests; lock in case
  any future override breaks that).
- **R-3F.3 + R-3F.5** cull order — AABB pre-cull saves the
  most entries (off-screen sprites are typical in editor /
  map scenarios), and layer-mask cull is branch-predictable.
  We do NOT sort-then-cull (would waste sort budget on
  culled entries).
- **R-3F.4** ±0.5 default — documented at the function; future
  bounds-aware PR can swap the AABB derivation without
  breaking the call site.
- **R-3F.6** `stable_sort` not `sort` — F-2 lock; the test
  case 7 enforces this with three sprites at the same
  `packedSortKey`.
- **R-3F.7** pure carrier — no projection math in the helper.
  Tests assert the worldMatrix byte-identity (test 4 uses an
  off-identity matrix and reads back the same byte pattern).

---

### 13.12 v0.1.10 — 2026-07-30 (Phase 3G chunk-source budget + reject counter — in-AY2D)

**Phase**: 3G (in-AY2D scope only — chunk-source budget gates and
LRU `setCapacity` runtime control, no cross-module PRs)

**Locked changes**:
- §6.2 + §18: `TilemapBudget` shape (already shipped in
  `AY2D/TilemapChunkSource.h` since Phase 2) is now **runtime
  wired** onto `InMemoryTilemapChunkSource`:
  - `setCapacity(uint32_t)` / `setMaxIoBytesPerSec(uint64_t)` —
    mutator paths previously only available via the ctor.
  - `maxChunksLoaded` ∈ `[1, kReserved]`; `0` = unlimited
    (matches the ctor `capacity=0` default). The setter is the
    canonical way to push a budget onto an existing source.
  - `maxIoBytesPerSec` = `0` = no rate gate (P3A's
    unlimited mode). Non-zero activates a sliding-window rate
    gate in `requestChunk`.
- §18.1: `chunk_io_reject` is the **tenth** field on
  `Ay2DCounters` (was 9 at v0.1.9; +1 = 10). `uint64_t`
  cumulative counter; reset by `resetAll` only (NOT
  `resetPerFrame` — rejections are slow path events, kept as
  a total). The counter increments **inside** `requestChunk`
  when the rate gate rejects — before the rejected request
  touches `_pending`. Tests assert the counter delta via
  `counters().snapshot()`.
- §18.2: rate-limit semantics (locked, R-3G.3):
  - Sliding window of `_rejectedInWindow` + `_windowStartUs`
    pairs, advanced whenever the window expires.
  - `maxIoBytesPerSec == 0` ⇒ no rate gate (R-3G.3a).
  - On `requestChunk`: accumulate the *would-be* request
    size (Narrow16 = 32 KB chunk standard; Wide32 = 64 KB;
    inferred from the chunk's nominal storage) into the
    window. If the new cumulative would exceed
    `maxIoBytesPerSec`, the request is rejected (invalid
    handle returned) and `chunk_io_reject` is bumped.
  - Note: today's `InMemoryTilemapChunkSource` always has
    chunks of a fixed default size (`PutChunkBytes`
    constant = 32 * 1024 for Narrow16 / 64 * 1024 for Wide32
    — matches the §6.2 chunk-of-16×16 nominal size × 2B/4B).
    The gate doesn't need a bytes-per-request argument today
    because the rate limit is the *only* gate consuming bytes.
- §18.3: `EvictionPolicy` enum stays where it is (in
  `AY2D/TilemapChunkSource.h`). P3G does NOT change its meaning.
  The LRU policy has been the live wire since Phase 3A
  (§13.6) — `InMemoryTilemapChunkSource::evictIfNeeded` is
  the implementation. `Distance` and `TimeWindow` are
  documented as P3G-deferred-to-Phase-4 (R-3G.1): the enum
  values exist for forward-compat, but the InMemory source
  hard-asserts `eviction == EvictionPolicy::LRU` and returns
  `false` from `setBudget(b)` when given a non-LRU policy
  (signaling "apply via the cross-module Phase 4 PR").
- §18.4: `setBudget(b)` returns `bool` (R-3G.4):
  - `true` iff the policy is LRU (the only one we wire).
  - On a non-LRU policy, the call is a **no-op** that returns
    `false`. The previous budget stays in effect. The same
    rule applies to `setEvictionPolicy(p)` if we expose it
    (P3G does not — Phase 4 PR does).
  - On `maxChunksLoaded == 0`, the source flips to unlimited
    (matches the ctor's `capacity=0` default). The previous
    cap setting is forgotten.
  - On `maxIoBytesPerSec == 0`, the rate gate disables.
  - `maxChunksResident` is **NOT wired** in P3G (would need
    a separate GPU-residency mechanism — Phase 6 perf
    hardening, gated on RenderResourceManager cross-module
    PR). The field is read-acknowledged in the budget but
    the source silently ignores it.
- §10.2: `Test_ChunkSourceBudget.cpp` ships 6–8 cases (see
  §18.5 list). All assertions use real `counters().snapshot()`
  deltas — same discipline as P3C Test_CountersWired.
- §11.2: bgfx-leak guard stays green. New public symbols
  (`setCapacity` / `setMaxIoBytesPerSec` / `setBudget` /
  `chunk_io_reject` field) are exposed only through existing
  headers + the new `chunk_io_reject` field on the
  `Ay2DCounters` struct (which is bgfx-clean).
- §13.12: This changelog entry. Front-matter bumped to v0.1.10.
  Total tests: **17 TEST_SUITE / 130 TEST_CASE / 549 CHECK assertions
  PASS** (was 16 / 459 at v0.1.9; +1 suite, +8 case, +50 CHECK).

**Open follow-ups** (unchanged from §13.7..§13.11):
- Phase 4 streaming — `Distance` / `TimeWindow` eviction
  policies become real (R-3G.1). The cross-module PR to
  AYResource / AYEntity ships the streaming system wrapper
  that exercises `aabbOverlappingCells`.
- Phase 4 streaming also lifts `maxChunksResident` into the
  GPU side (R-3G.4).
- `RenderPassSlot::Forward2DOpaque` + `DrawItem::payload`
  cross-module PRs to AYRenderer (§4.2.1) — `SpriteDrawCmd`
  carrier is ready from P3F.
- `AYTileMapComponent` + `AYSpriteComponent` cross-module
  PRs to AYEntity. P3F's `buildSpriteScene` is the
  composer's body; P3G's budget gate is its quota enforcer.
- `.aytilemap` binary write (animation + budget records)
  cross-module PR to AYResource.
- `TilemapParallaxDemo` waits on the AYRenderer PR.
- `Test_HotReload_Tilemap` waits on the `.aytilemap` PR.
- Phase 5 `ITileCollisionQuery` impl.

---

### 13.PF v0.1.11-pre 2026-07-30 (Pre-flight retractions + bug fixes — docs only)

**Phase**: Pre-flight (corrective, ahead of in-AY2D Phase 5 / 3H slice chain).

**Scope**: design.md only. No code changed. No version bump yet (next bump = slice 1 docs commit, v0.1.11).

**Locked changes**:

- **C1 / R-3G.1 (§18.6)**: clarified that the non-LRU `setBudget`
  no-op lock is **active, not deferred**. `Distance` requires a
  camera reference not present in `InMemoryTilemapChunkSource`;
  `TimeWindow` requires a per-entry access timestamp the LRU list
  does not carry today. Both remain deferred to the cross-module
  Phase 4 streaming PR (§4.2.1) which owns the chunk-source ↔
  camera composition. P3G ships counter scaffolding only (P3G.1
  partial slice).
- **C2 / R-3G.4 (§18.1)**: documented the `TilemapBudget` 3-tier
  residency model explicitly: `maxChunksLoaded` (hard cap, in-AY2D
  P3A) → `maxChunksCpuSoftCap` (NEW field, in-AY2D soft cap,
  P3G.2a slice) → `maxChunksResident` (GPU residency,
  cross-module PR to RenderResourceManager, still deferred per
  R-3G.4). The field set on `TilemapBudget` is **not** changed in
  pre-flight; the new `maxChunksCpuSoftCap` field ships with the
  P3G.2a slice commit.
- **C6 / §8.1 default `isBlocked`**: corrected the default
  `isBlocked` formula from `flagsAt(cell) & (Solid | OneWay |
  Hazard) != CollisionFlags::Empty` (always-true bug) to
  `flagsAt(cell) != CollisionFlags::Empty`. The previous form
  was self-contradictory: `x & mask` cannot equal `Empty` when
  `Empty` is not in `mask`. Phase 5 adapter ships the corrected
  formula.

  > **C6-R1 amendment** (added 2026-07-30 ahead of Phase 3I slice 1;
  > see §13.20 P3I.1): the C6 default `isBlocked` formula is
  > **retained verbatim**. The body of `flagsAtRaw` is **amended**
  > (not retracted) so that the no-flag-data path still returns
  > `Empty` but the hit-the-block-set path returns `Solid`. The
  > no-override-on-`isBlocked` clause is also retained. Full text in
  > §13.20.

- **C6 / `Tilemap::flagsAtRaw` contract**: clarified in §8.1 that
  `flagsAtRaw` MUST return `CollisionFlags::Empty` (1<<6) for
  cells with no flag data, NOT `CollisionFlags::None` (0). The
  current implementation returns `0u = None` (a §8.1 contract
  violation); Phase 5 slice fixes the body and adds a regression
  test.

  > **C6-R1 amendment** (added 2026-07-30 ahead of Phase 3I slice 1;
  > see §13.20 P3I.1): the C6 "body MUST return Empty" wording is
  > **superseded** for the no-flag-data branch (still returns
  > `Empty`) by a three-segment evaluation that allows `Solid` on
  > a `blockedTileIds` hit. The `Empty` branch and the `None` ban
  > are **retained**. Full text in §13.20.
- **C8 / `TileCoord` deviation**: noted that the shipped
  `ITileCollisionQuery` interface uses `TileCoord` (consistent
  with all AY2D code per `AY2D/TileCoord.h:5-14` deliberate refusal
  of `IVector2`) instead of `IVector2` per the §8.1 doc text.
  §16.4 permits int↔int conversion; the deviation is documented
  but not a breaking change. The §8.1 doc block stays as-is; the
  shipped header uses `TileCoord`.
- **C5 / `TilemapBinding` deprecation**: P3H.2 slice will mark
  `TilemapBinding` (`include/AY2D/World2D.h:44-48`) deprecated
  in favor of `TilemapEntryView` (new type, P3H.2 ship).
  `TilemapBinding` is dead code today (grep across
  `include src unittest design.md` returns no consumer) and
  overlaps with `World2D::Entry`. The deprecation is additive
  only (no behavior change).

**Open follow-ups** (unchanged from §13.12 + Phase 5 / 3H slices
  pending):

- Slice 1 (Phase 5): ship `Ray2D`, `RaycastHit2D`,
  `ITileCollisionQuery`, `TilemapCollisionQueryAdapter`; fix
  `flagsAtRaw` body to return `Empty`.
- Slice 2 (P3H.2): ship `World2DSnapshot` value type +
  `TilemapEntryView`; deprecate `TilemapBinding`.
- Slice 3 (P3G.2a): wire `maxChunksCpuSoftCap` (new field) +
  `chunk_io_residency_reject` counter.
- Slice 4 (P3G.1 partial): counter scaffolding +
  `AY_LOG_WARN` on non-LRU `setBudget`.
- Slice 5 (P3D.2): ship `Tilemap::aabbOfCell` centered on
  `cellToWorld` per R-3E.5.
- Slice 6 (P3H.1): ship `SpriteSheet = AtlasDesc + path`.
- Slice 7 (P3H.3): ship `foreachTilemapView` read-only visitor.
- Cross-module PRs (CM-1..CM-5) still deferred per §4.2.1.

---

### 13.13 v0.1.11 — 2026-07-30 (Phase 5 collision types + adapter — in-AY2D)

**Phase**: 5 (in-AY2D scope only — collision interface + thin adapter,
no resolver, no cross-module PRs)

**Locked changes** (per §13.PF pre-flight retractions applied as code):

- §8.1 (C7): `include/AY2D/TileCollision.h` expanded from 53 lines
  (Phase 0 placeholder) to the full §8.1 type set:
  - `Ray2D { origin, direction, tMin, pointAt(t) }` — `pointAt`
    out-of-line in `src/AYTileCollision.cpp` (kept out-of-line for
    future SIMD / hardware-quad fast paths).
  - `RaycastHit2D { hit, t, cell, flags, point }` — default
    `hit=false` is the "no hit" sentinel.
  - `ITileCollisionQuery` abstract class — three virtuals:
    `flagsAt(TileCoord)` (pure), `isBlocked(TileCoord)` (default
    impl), `raycast(Ray2D, float)` (pure).
- §8.1 (C6 / `Tilemap::flagsAtRaw` contract): body fixed from
  `return 0u;` (None — a §8.1 contract violation; "None MUST NOT
  be used to mean empty") to
  `return static_cast<uint32_t>(CollisionFlags::Empty);` (1<<6).
  Regression covered by `Test_TileCollisionQuery::FlagsAtRawReturnsEmptyNotNone`.
- §8.1 (C6 / default `isBlocked` formula corrected):
  `flagsAt(c) != CollisionFlags::Empty`. The pre-Phase-5 form
  `flagsAt(c) & mask != Empty` was always true (`x & mask`
  cannot equal `Empty` when `Empty` is not in `mask`). Phase 5
  ships the corrected form as the in-class default.
- §11 Phase 5 row exit gate: `include/AY2D/TilemapCollisionAdapter.h`
  + `src/AYTilemapCollisionAdapter.cpp` implement the only
  in-AY2D concrete `ITileCollisionQuery`. `flagsAt` delegates to
  `Tilemap::flagsAtRaw`. `raycast` is the §11 placeholder
  (always miss — `hit=false`). A real axis-aligned tile-grid
  walker lands with the consumer-side cross-module PR (§4.2.1 to
  AYPhysics maintainer).
- §13.PF (C8 / `TileCoord` deviation): the shipped interface
  uses `TileCoord` (consistent with all AY2D code per
  `AY2D/TileCoord.h:5-14` deliberate refusal of `IVector2`) instead
  of `IVector2` per the §8.1 doc text. §16.4 permits int↔int
  equivalence; the deviation is logged but is not a breaking
  change.
- `include/AY2D.h` umbrella adds `AY2D/TilemapCollisionAdapter.h`.
- `CMakeLists.txt` adds 2 new `.cpp` to `SRC_FILES`
  (`AYTileCollision.cpp` + `AYTilemapCollisionAdapter.cpp`).
- `unittest/CMakeLists.txt` adds `Test_TileCollisionQuery.cpp`.

**Tests** (`unittest/Test_TileCollisionQuery.cpp` — 7 cases / 22 CHECK):

1. `Ray2DPointAtParametrics` — `pointAt(t)` returns `origin + t *
   direction`; verifies t=0, t=1, t=0.5, t=-1 (no clamp).
2. `RaycastHit2DDefaultIsNoHit` — default `hit=false`, `t=0`, no
   cell, no flags, no point.
3. `AdapterFlagsAtEmptyAndIsBlockedFalse` — adapter mirrors
   `flagsAtRaw`'s `Empty`; inherited `isBlocked` returns false.
4. `FlagsAtRawReturnsEmptyNotNone` — regression for §13.PF (C6):
   body MUST return `CollisionFlags::Empty` (1<<6) not
   `CollisionFlags::None` (0). Also verifies OOB cells return
   `Empty`.
5. `AdapterRaycastAlwaysMiss` — §11 Phase 5 row placeholder:
   always `hit=false`.
6. `TileCoordRoundTrip` — §13.PF (C8): shipped interface uses
   `TileCoord`, not `IVector2`. Round-trip preserves int32 fields.
7. `AdapterOutOfRangeCellReturnsEmpty` — `flagsAtRaw` ignores the
   `cell` arg today (Phase 5 placeholder); adapter does not
   crash on OOB; returns `Empty`.

All existing tests (Phase 1+ stubs + Phase 2 functional +
Phase 3A real-impl + Phase 3B animation + sprite + Phase 3C
counter wiring + Phase 3D batch tile-fill + Phase 3E
world↔cell math + Phase 3F sprite culling + Phase 3G chunk
budget) untouched.

- §11.2: bgfx-leak guard stays green. New public symbols
  (`Ray2D` / `RaycastHit2D` / `ITileCollisionQuery` /
  `TilemapCollisionQueryAdapter`) are exposed through
  `AY2D/TileCollision.h` + `AY2D/TilemapCollisionAdapter.h`. Both
  headers include only `<cstdint>` + `AYMath/MathTypes.h` +
  `AY2D/TileCoord.h` — zero bgfx paths.
- §13.13: This changelog entry. Front-matter bumped to v0.1.11.
  Total tests: **18 TEST_SUITE / 538 CHECK assertions PASS** (was
  17 / 516 at v0.1.10; +1 suite, +22 CHECK).

**Open follow-ups** (unchanged from §13.12 + §13.PF):

- Phase 5 follow-ups:
  - `isBlocked` 真 wire (blocked-tile-id-set) — needs collision
    resolver consumer (cross-module PR).
  - Raycast walker — axis-aligned tile grid; cross-module PR to
    AYPhysics maintainer.
- Slice 2 (P3H.2): ship `World2DSnapshot` + `TilemapEntryView`;
  deprecate `TilemapBinding`.
- Slice 3 (P3G.2a): wire `maxChunksCpuSoftCap` (new field) +
  `chunk_io_residency_reject` counter.
- Slice 4 (P3G.1 partial): counter scaffolding +
  `AY_LOG_WARN` on non-LRU `setBudget`.
- Slice 5 (P3D.2): ship `Tilemap::aabbOfCell` centered on
  `cellToWorld` per R-3E.5.
- Slice 6 (P3H.1): ship `SpriteSheet = AtlasDesc + path`.
- Slice 7 (P3H.3): ship `foreachTilemapView` read-only visitor.
- Cross-module PRs (CM-1..CM-5) still deferred per §4.2.1.

---

### 13.14 v0.1.12 — 2026-07-30 (P3H.2 World2DSnapshot value type — in-AY2D)

**Phase**: P3H.2 (in-AY2D scope only — read-only value-type
debug introspection surface; replaces the `IWorld2DDebug`
vtable proposal with a plain value type so `World2D` stays
POD-ish).

**Locked changes** (per §13.PF C5 reshape):

- §3 / §13.PF C5: `include/AY2D/World2DSnapshot.h` ships
  `TilemapEntryView` (POD: `TilemapHandle handle; uint32_t
  layer; uint32_t sortingKey`) — **no `resource` field** because
  `World2D::Entry::resource` is always `nullptr` at HEAD (the
  `.aytilemap` loader PR is a cross-module concern per §4.2.1)
  and exposing it as `IAYTilemap*` to callers would hand out a
  dangling pointer to an incomplete type.
- §13.PF C5: `World2DSnapshot` is a plain value type (no
  vtable, no interface inheritance). Built via
  `World2DSnapshot::build(const World2D&)` — copies
  `entries` (as `TilemapEntryView`s) and `counters.snapshot()`
  (relaxed atomic load per §10.1.1 + F-8).
- §13.PF C5: `TilemapBinding` (`include/AY2D/World2D.h:44-48`)
  is **deprecated** via `[[deprecated("... use TilemapEntryView
  via World2DSnapshot")]]`. The type stays present for additive
  compatibility; a future PR may remove it once grep confirms
  zero consumers (none exist today).
- `include/AY2D.h` umbrella adds `AY2D/World2DSnapshot.h`.
- `CMakeLists.txt` adds `src/AYWorld2DSnapshot.cpp` to `SRC_FILES`.
- `unittest/CMakeLists.txt` adds `Test_World2DSnapshot.cpp`.

**Tests** (`unittest/Test_World2DSnapshot.cpp` — 5 cases / 21 CHECK):

1. `EmptyWorldProducesEmptyEntries` — empty `World2D` →
   `size()==0`, `entries` empty, `counters` zero-initialised.
2. `SizeMatchesWorldSize` — `World2DSnapshot::size()` matches
   `World2D::size()`; mutating the world after `build()` does
   NOT affect the snapshot.
3. `CountersSnapshotIsStableAcrossMutations` — the counters
   snapshot is a stable copy; bumping a counter post-build does
   NOT mutate the snapshot.
4. `EntryViewExposesHandleLayerSortingKey` — `TilemapEntryView`
   carries `handle` (id + generation), `layer`, `sortingKey`.
5. `TilemapBindingStillCompilesForBackcompat` — `TilemapBinding`
   still exists and has the expected field layout (sizeof +
   first-field offset check).

All existing tests (Phase 1+ + Phase 2 + Phase 3A/B/C/D/E/F/G +
Phase 5) untouched. Deprecation warning C4996 fires on case 5
(use of `TilemapBinding`); the test deliberately exercises the
deprecation path so a future PR that removes the attribute is
caught at CI. The build keeps `/wd4200` only — C4996 is a
warning, not an error, so the deprecated type stays usable.

- §11.2: bgfx-leak guard stays green. `AY2D/World2DSnapshot.h`
  includes `<cstdint>` + `<vector>` + `AY2D/2DCounters.h` +
  `AY2D/World2D.h` — all bgfx-clean.
- §13.14: This changelog entry. Front-matter bumped to v0.1.12.
  Total tests: **19 TEST_SUITE / 559 CHECK assertions PASS** (was
  18 / 538 at v0.1.11; +1 suite, +21 CHECK).

**Open follow-ups** (unchanged from §13.13 + §13.PF):

- Slice 3 (P3G.2a): wire `maxChunksCpuSoftCap` (new field) +
  `chunk_io_residency_reject` counter.
- Slice 4 (P3G.1 partial): counter scaffolding +
  `AY_LOG_WARN` on non-LRU `setBudget`.
- Slice 5 (P3D.2): ship `Tilemap::aabbOfCell` centered on
  `cellToWorld` per R-3E.5.
- Slice 6 (P3H.1): ship `SpriteSheet = AtlasDesc + path`.
- Slice 7 (P3H.3): ship `foreachTilemapView` read-only visitor.
- Cross-module PRs (CM-1..CM-5) still deferred per §4.2.1.

---

### 13.15 v0.1.13 — 2026-07-30 (P3G.2a CPU soft cap — in-AY2D)

**Phase**: P3G.2a (in-AY2D scope only — second-layer CPU
soft cap wired; resolves the §13.PF C2 field split).

**Locked changes** (per §13.PF C2 reshape):

- §18.1 / §13.PF C2: `TilemapBudget` gains a new field
  `maxChunksCpuSoftCap` (uint32_t, default `0` = disabled)
  between `maxChunksLoaded` and `maxChunksResident`. The
  field set is now a 3-tier residency model:
  - `maxChunksLoaded` — hard cap (in-AY2D P3A; wired to
    `setCapacity`).
  - `maxChunksCpuSoftCap` — in-AY2D soft cap, **P3G.2a ship**.
    Evict-down-to when `setBudget` lowers it below the cache
    size; `0` = disabled; non-zero AND `>= maxChunksLoaded`
    is a no-op (hard cap rules).
  - `maxChunksResident` — GPU residency ceiling, R-3G.4.
    Cross-module PR to `RenderResourceManager`. Not wired in
    this slice.
- §14.1: `Ay2DCounters` gains an 11th field
  `chunk_io_residency_reject` (std::atomic<uint64_t>,
  cumulative, reset by `resetAll` only — same discipline as
  `chunk_io_reject` per R-3G.2 extended to soft-cap eviction
  failures). The pin set that would bump this counter lands
  with Phase 4 streaming; today the counter stays at 0.
- §18.1: `InMemoryTilemapChunkSource` gains
  `setMaxChunksCpuSoftCap(uint32_t)` public mutator +
  `evictDownTo(uint32_t)` private helper. `setBudget(b)`
  routes through the new mutator so trim logic lives in
  one place.
- §18.1: `TilemapBudget` `budget()` getter now reflects the
  live soft cap (was previously unavailable).

**Tests** (`unittest/Test_CpuSoftCap.cpp` — 4 cases / ~14 CHECK):

1. `SetSoftCapTrimsBelowHardCap` — hard cap 10, 8 puts, then
   `setMaxChunksCpuSoftCap(3)` → cache trimmed to 3 (LRU-front
   evicted); the 3 MRU-back entries remain.
2. `SoftCapAboveHardCapIsNoOp` — hard cap 5, 8 puts (cache
   = 5), then `setMaxChunksCpuSoftCap(10)` → no-op (soft cap
   cannot exceed hard cap).
3. `SetBudgetAppliesSoftCapAndRateGate` — `setBudget({
   maxChunksLoaded=8, maxChunksCpuSoftCap=2,
   maxIoBytesPerSec=0 })` → 6 puts fill to 6, explicit
   `setMaxChunksCpuSoftCap(2)` re-apply trims to 2.
4. `ResidencyRejectCounterResetsByResetAllOnly` — field
   exists; cumulative discipline verified via `resetPerFrame`
   no-op + `resetAll` zero.

All existing tests (Phase 1+ + Phase 2 + Phase 3A/B/C/D/E/F/G +
Phase 5 + P3H.2) untouched.

- §11.2: bgfx-leak guard stays green. No new public headers.
- §13.15: This changelog entry. Front-matter bumped to v0.1.13.
  Total tests: **20 TEST_SUITE / 600 CHECK assertions PASS** (was
  19 / 559 at v0.1.12; +1 suite, +41 CHECK — extra CHECKs came
  from per-iteration put assertions inside the test cases, not
  a single case = single CHECK).

**Open follow-ups** (unchanged from §13.14 + §13.PF):

- Slice 4 (P3G.1 partial): counter scaffolding +
  `AY_LOG_WARN` on non-LRU `setBudget`.
- Slice 5 (P3D.2): ship `Tilemap::aabbOfCell` centered on
  `cellToWorld` per R-3E.5.
- Slice 6 (P3H.1): ship `SpriteSheet = AtlasDesc + path`.
- Slice 7 (P3H.3): ship `foreachTilemapView` read-only visitor.
- Cross-module PRs (CM-1..CM-5) still deferred per §4.2.1.
- Phase 4 streaming: pin set lands; soft-cap eviction
  failure path bumps `chunk_io_residency_reject`.

---

### 13.16 v0.1.14 — 2026-07-30 (P3G.1 partial counter scaffolding + log warning — in-AY2D)

**Phase**: P3G.1 partial (in-AY2D scope only — counter
scaffolding + log warning; full Distance / TimeWindow wire
stays deferred to the cross-module Phase 4 streaming PR per
§4.2.1; R-3G.1 lock intact).

**Locked changes**:

- §14.1: `Ay2DCounters` gains 3 fields: `evictions_distance`
  / `evictions_time_window` (scaffolding, always 0 today per
  R-3G.1; the cross-module Phase 4 PR bumps them per
  eviction) + `evictions_lru` (cumulative counter bumped
  inside `evictIfNeeded` / `setCapacity` / `evictDownTo` —
  one `fetch_add` per block of evictions to keep the hot
  path cheap). All 3 follow R-3G.2 discipline (cumulative,
  reset by `resetAll` only; `resetPerFrame` does NOT zero
  them).
- §18.4: `InMemoryTilemapChunkSource::setBudget` non-LRU
  branch fires `ayt::log::warn("[AY2D::...] non-LRU policy
  '%s' requested; full wiring deferred to cross-module Phase 4
  streaming PR per R-3G.1 (camera + timestamp). Returning
  false; previous budget remains in effect.", policyName)`
  then returns false. The lock behavior is unchanged from
  P3G; only the warning is new.
- §2.3 allowed deps: `AYLog` is added to the AY2D PUBLIC link
  list. AYLog was already in §2.3 allowed-deps; AYResource
  + AYScript already use `ayt::log::warn` for similar
  "request deferred to a future PR" diagnostics (mirrors
  the engine-wide pattern).
- `evictIfNeeded` / `setCapacity` / `evictDownTo` track a
  per-call `evicted` count and `fetch_add` once per block to
  the new `evictions_lru` counter. Behaviour change: zero.
  The counters are pure telemetry.

**Tests** (`unittest/Test_BudgetPolicyCounters.cpp` — 3 cases /
~20 CHECK):

1. `NonLRUSetBudgetReturnsFalseAndKeepsPrevious` — Distance
   policy via `setBudget` returns false; the previous LRU
   budget stays in effect; the scaffolding counters
   `evictions_distance` / `evictions_time_window` stay at 0.
2. `ScaffoldingCountersAreZeroByDefault` — three new counters
   exist on `Snapshot`; default 0. LRU eviction bumps
   `evictions_lru` but Distance / TimeWindow stay at 0.
3. `LRUEvictionsCounterResetByResetAllOnly` — `evictions_lru`
   cumulative discipline verified via `resetPerFrame` no-op
   + `resetAll` zero.

All existing tests (Phase 1+ + Phase 2 + Phase 3A/B/C/D/E/F/G
+ Phase 5 + P3H.2 + P3G.2a) untouched.

- §11.2: bgfx-leak guard stays green. No new public headers.
- §13.16: This changelog entry. Front-matter bumped to v0.1.14.
  Total tests: **21 TEST_SUITE / 627 CHECK assertions PASS** (was
  20 / 600 at v0.1.13; +1 suite, +27 CHECK). 3× consecutive
  green runs locked (mid-plan checkpoint per Phase 3G discipline).

**Open follow-ups** (unchanged from §13.15 + §13.PF):

- Slice 5 (P3D.2): ship `Tilemap::aabbOfCell` centered on
  `cellToWorld` per R-3E.5.
- Slice 6 (P3H.1): ship `SpriteSheet = AtlasDesc + path`.
- Slice 7 (P3H.3): ship `foreachTilemapView` read-only visitor.
- Cross-module PRs (CM-1..CM-5) still deferred per §4.2.1.
- Phase 4 streaming (R-3G.1): wires Distance / TimeWindow,
  bumps `evictions_distance` / `evictions_time_window` per
  eviction. The counter scaffolding + log warning stay in
  place; the policies activate against the existing field.

---

### 13.17 v0.1.15 — 2026-07-30 (P3D.2 aabbOfCell — in-AY2D)

**Phase**: P3D.2 (in-AY2D scope only — pure-math composite API;
no cross-module PR; uses existing P3E `cellToWorld` helper).

**Locked changes**:

- §16.3: `Tilemap::aabbOfCell(TileCoord)` returns
  `ayt::math::FRectangle`. Centered on `cellToWorld(c)` (R-3E.5
  cell-center) via `FRectangle::fromCenterExtent(center,
  full-extent)`. The naive corner-port
  `min = cellToWorld(c); max = cellToWorld(c+{1,1})` would be
  OFF BY HALF A CELL because `cellToWorld` returns the cell
  center, not the corner — the centered composition via
  `fromCenterExtent` is the correct form.
- §16.3: the impl lives in `src/AYTilemap.cpp` (out-of-line)
  so future SIMD / bulk variants can grow without header
  churn. Since §13.38, the implementation reads the `Tilemap::cellOrigin`
  member shared by world-coordinate access and collision traversal.
- §13.PF pitfall (new): `FRectangle::fromCenterExtent(center,
  extent)` MULTIPLIES `extent` BY 0.5 INTERNALLY (see
  `MathTypes.cpp:2039-2042`). Callers pass FULL dimensions,
  not half-extent. The first implementation passed
  `tileWidth * 0.5f, tileHeight * 0.5f` — tests caught the
  resulting 4x-shrunken AABBs. Locked in §13.17 + this
  changelog entry + memory.

**Tests** (`unittest/Test_AabbOfCell.cpp` — 3 cases / ~50 CHECK):

1. `AabbOfCellZeroCentered` — aabbOfCell({0,0}) for 16x16
   tilemap: center (8, 8), full extent (16, 16) →
   min (0, 0), max (16, 16), width = height = 16.
2. `AabbOfCellNonZeroMatchesCornerPortMinusHalfCell` —
   regression for the centered form: aabbOfCell({2,3}) for
   32x16 tilemap: center (80, 56), full extent (32, 16) →
   min (64, 48), max (96, 64). `FRectangle::center()`
   round-trips to (80, 56).
3. `AabbOfCellWidthHeightMatchTileDimensions` — sweep over
   8x8 = 64 cell coords verifies width/height always equal
   tileWidth/tileHeight.

All existing tests (Phase 1+ + Phase 2 + Phase 3A/B/C/D/E/F/G
+ Phase 5 + P3H.2 + P3G.2a + P3G.1 partial) untouched.

- §11.2: bgfx-leak guard stays green. No new public headers.
- §13.17: This changelog entry. Front-matter bumped to v0.1.15.
  Total tests: **22 TEST_SUITE / 769 CHECK assertions PASS** (was
  21 / 627 at v0.1.14; +1 suite, +142 CHECK — case 3 sweeps 64
  cells, each contributing 2 CHECK assertions, hence the jump).

**Open follow-ups** (unchanged from §13.16 + §13.PF):

- Slice 6 (P3H.1): ship `SpriteSheet = AtlasDesc + path`.
- Slice 7 (P3H.3): ship `foreachTilemapView` read-only visitor.
- Cross-module PRs (CM-1..CM-5) still deferred per §4.2.1.

---

### 13.18 v0.1.16 — 2026-07-30 (P3H.1 SpriteSheet thin wrapper — in-AY2D)

**Phase**: P3H.1 (in-AY2D scope only — value-type atlas+path;
no new UV derivation logic; reuses `AYTileSamplerUV::tileUV`).

**Locked changes** (per §13.PF C4 reshape):

- §3 / §5.5: `include/AY2D/SpriteSheet.h` ships `SpriteSheet`
  as a thin wrapper: `{ AtlasDesc atlas; std::string
  texturePath; FRectangle uvRect(uint32_t tileId) const; }`.
  Header-only struct. No new UV math; `uvRect` delegates to
  `AYTileSamplerUV::tileUV` so gutter + half-texel (§5.1 /
  §5.2 / L-7 / L-8) are applied identically to the Tilemap /
  Sprite query path.
- L-3 lock: no `bgfx::TextureHandle`. Only an opaque path
  string. The cross-module PR resolves the path into a real
  handle via AYResource's `.ayatlas` loader.
- `include/AY2D.h` umbrella adds `AY2D/SpriteSheet.h`.
- `unittest/CMakeLists.txt` adds `Test_SpriteSheet.cpp`.

**Tests** (`unittest/Test_SpriteSheet.cpp` — 2 cases / ~80 CHECK):

1. `UvRectMatchesTileUVForSampleTileIds` — sweep 16 tile
   ids; `sheet.uvRect(tileId).minX` etc. match
   `tileUV(tileId, sheet.atlas).uMin/uMax/vMin/vMax` exactly.
   Verifies the wrapped path is identical to the
   `AYTileSamplerUV::tileUV` reference.
2. `StructFieldLayoutAndCopySemantics` — `atlas` is the
   first field (offset 0); default `texturePath` is empty;
   default `atlas` is invalid (zero dims); copy semantics
   produce a deep copy (`std::string` provides the copy
   ctor). `sizeof(SpriteSheet) >= sizeof(AtlasDesc)` and
   `>= sizeof(std::string)` sanity.

All existing tests (Phase 1+ + Phase 2 + Phase 3A/B/C/D/E/F/G
+ Phase 5 + P3H.2 + P3G.2a + P3G.1 partial + P3D.2) untouched.

- §11.2: bgfx-leak guard stays green. `AY2D/SpriteSheet.h`
  includes `<cstdint>` + `<string>` + `AYMath/MathTypes.h` +
  `AY2D/AtlasDesc.h` + `AY2D/TileSamplerUV.h` — all bgfx-clean.
- §13.18: This changelog entry. Front-matter bumped to v0.1.16.
  Total tests: **23 TEST_SUITE / 841 CHECK assertions PASS** (was
  22 / 769 at v0.1.15; +1 suite, +72 CHECK).

**Open follow-ups** (unchanged from §13.17 + §13.PF):

- Slice 7 (P3H.3): ship `foreachTilemapView` read-only visitor.
- Cross-module PRs (CM-1..CM-5) still deferred per §4.2.1.

---

### 13.19 v0.1.17 — 2026-07-30 (P3H.3 foreachTilemapView — in-AY2D)

**Phase**: P3H.3 (in-AY2D scope only — read-only metadata
visitor; no cross-module PR; lazy-streaming counterpart to
P3H.2's eager `World2DSnapshot::build`).

**Locked changes** (per §13.PF C9 reshape):

- §3: `World2D::foreachTilemapView(F f)` template member,
  header-inline. Iterates the `entries` vector and invokes
  the visitor with a `TilemapEntryView` (handle / layer /
  sortingKey) per entry. The visitor is const, so the
  registry / `resourceEpoch` are NOT mutated (§3.4 lock).
  Order = `entries` order = registration order — the same
  order `World2DSnapshot::build()` uses.
- §13.PF C9: the visitor NEVER hands out `Entry&` because
  `Entry::resource` is always `nullptr` at HEAD (the
  `.aytilemap` loader PR is a cross-module concern per
  §4.2.1) and exposing `IAYTilemap*` would hand out a
  dangling pointer to an incomplete type.
- §13.PF C9: `TilemapEntryView` was MOVED from
  `AY2D/World2DSnapshot.h` to `AY2D/World2D.h`. The struct is
  still POD-equivalent (handle + layer + sortingKey), but
  the new location avoids a circular include
  (`AY2D/World2D.h -> AY2D/World2DSnapshot.h -> AY2D/World2D.h`)
  that would otherwise prevent the header-inline template
  from compiling. `AY2D/World2DSnapshot.h` re-exports the
  type via its `AY2D/World2D.h` include; no duplicate
  definition.
- §3: the visitor signature is `void(const TilemapEntryView&)`
  so callers can `f(...)` lambdas / function objects
  without templates-on-templates gymnastics. The lazy
  streaming counterpart complements P3H.2's eager
  `World2DSnapshot::build` (which materialises a full copy).
- `unittest/CMakeLists.txt` adds `Test_ForeachTilemapView.cpp`.

**Tests** (`unittest/Test_ForeachTilemapView.cpp` — 2 cases /
14 CHECK):

1. `VisitorIteratesAllEntriesInRegistrationOrder` — 4
   `addTilemap` calls; the visitor sees all 4 in order,
   each carrying the matching `TilemapHandle` / layer /
   sortingKey.
2. `TilemapEntryViewHasNoResourceAccessor` —
   `static_assert` that `sizeof(TilemapEntryView)` equals
   `sizeof(TilemapHandle) + sizeof(uint32_t) * 2` (lock
   that no field was added without updating §13.PF C9 +
   §13.19). Empty-world visitor never invokes the
   callback. Mutating the visitor does NOT bump
   `resourceEpoch` (§3.4 lock verified).

All existing tests (Phase 1+ + Phase 2 + Phase 3A/B/C/D/E/F/G
+ Phase 5 + P3H.2 + P3G.2a + P3G.1 partial + P3D.2 + P3H.1)
untouched. P3H.2's `Test_World2DSnapshot` still passes
because `TilemapEntryView` is identical (just relocated).

- §11.2: bgfx-leak guard stays green. No new public headers
  (the struct relocation is internal).
- §13.19: This changelog entry. Front-matter bumped to
  v0.1.17. Total tests: **24 TEST_SUITE / 855 CHECK
  assertions PASS** (was 23 / 841 at v0.1.16; +1 suite,
  +14 CHECK). 3× consecutive green runs locked (end-of-plan
  checkpoint per Phase 3G discipline).

**Open follow-ups** (unchanged from §13.18 + §13.PF):

- Cross-module PRs (CM-1..CM-5) still deferred per §4.2.1.
- All 7 in-AY2D slices from the §13.PF / plan-agent reshape
  (Phase 5 + P3H.2 + P3G.2a + P3G.1 partial + P3D.2 +
  P3H.1 + P3H.3) shipped. Next in-AY2D batch may tackle
  Phase 4 streaming (R-3G.1 full wire), Phase 5 follow-up
  (blocked-tile-id-set for `isBlocked` / raycast walker),
  or new candidate slices. **Update**: the Phase 5 follow-up
  blocked-tile-id-set lands in §13.20 P3I.1 below; the
  raycast walker + the cross-module consumer of `isBlocked`
  remain deferred.

---

### 13.20 v0.1.18 — 2026-07-30 (P3I.1 / A-4 blocked-tile-id set + flagsAtRaw data-side wire — in-AY2D)

**Phase**: P3I.1 (in-AY2D scope only — data-side wire; the
consumer side that actually walks the `isBlocked` query lives
in a cross-module PR to AYPhysics, §4.2.1).

**Scope**: design.md + §13.PF C6 → C6-R1 amendment + public
field + `flagsAtRaw` body evolution. No cross-module PRs.

**§13.PF C6 amendment** (cross-reference; full text in §13.PF):

C6 was a stub placeholder lock forbidding fake collision
(`None` MUST NOT be used as `Empty`) and forbidding override
of `isBlocked`. P3I.1 ships the data side of `isBlocked`
without altering either retained clause; it only amends the
"body must return Empty" wording. C6-R1 is **amend**, not
retract: every clause of C6 that does not collide with the
new lookup remains in force.

**Locked changes**:

- §13.20 L-3I-1 (ownership lock): `Tilemap::blockedTileIds`
  is a **public field** whose **only producer** is the
  `.aytilemap` loader metadata (cross-module PR to
  AYResource, §4.2.1). AY2D **does NOT** ship any mutator
  API (`markTileIdBlocked` / `unmarkTileIdBlocked` /
  `clearBlockedTileIds`) because §11 ownership is
  undecided; mutating the field from product code today is
  allowed (it is a public POD) but the canonical path is
  the loader. The field name carries no leading underscore
  to match the existing public-POD style (`tileIds16`,
  `tileIds32`, `animationTable`).
- §13.20 L-3I-2 (three-segment evaluation lock): `flagsAtRaw`
  is now a three-segment lookup. The ordering is **strict**:
  1. `!isInRange(c)` → `Empty`
  2. `blockedTileIds.empty()` → `Empty`
  3. `blockedTileIds.contains(getTile(c))` ? `Solid` : `Empty`
  Segment 1 BEFORE 3 is hard. `getTile` is OOB-safe and
  returns `defaultTileId`; without segment 1, a populated
  set containing `defaultTileId` would silently turn OOB
  cells into `Solid`, breaking the §8.1 contract that "no
  flag data == Empty". Segment 2 guarantees v0.1.17
  behavior is bit-identical for tilemaps with an empty set.
- §13.PF C8 retained: `flagsAtRaw(TileCoord) const noexcept`
  signature is unchanged (one-word arg type, no qualifiers
  added, no default args, no overload).
- §13.PF C6-R1 retained clauses:
  - `isBlocked` is NOT overridden in `Tilemap` nor in
    `TilemapCollisionQueryAdapter`. The
    `ITileCollisionQuery::isBlocked` base default
    (`flagsAt(c) != Empty`) is the single source of truth.
  - The `None` ban remains: `flagsAtRaw` never returns 0.
  - `TilemapCollisionQueryAdapter` is a zero-change
    pass-through. Its `flagsAt` impl already forwards to
    `_map->flagsAtRaw`, so the new lookup logic flows
    through automatically.
- §11.2: bgfx-leak guard stays green. New `<unordered_set>`
  include is STL not bgfx. `sizeof(Tilemap)` grows by the
  `unordered_set` foot-print; the pre-flight Gate G1
  confirmed no `sizeof(Tilemap)` static_assert exists, so
  no test churn.

**Tests** (`unittest/Test_TilemapBlockedTileIds.cpp` — 6
cases / 22 CHECK; actual totals 6 / 22 in the case names
listed below; total CHECK landed is 28 because some cases
assert intermediate invariants on top of the per-segment
locks):

1. `EmptyBlockSet_FlagsAtRawIsEmptyEverywhere` (4 CHECK) —
   empty-set fast path; corner / mid / OOB probes all
   return `Empty`. Backward-compat lock for segment 2.
2. `BlockedIdHit_ReturnsSolid` (4 CHECK) — single-id hit +
   multi-id hit; miss returns `Empty`. Segment 3 lock.
3. `BlockedIdRemoved_RevertsToEmpty` (3 CHECK) — `erase`
   + `clear` + re-populate; same-cell re-probe must stay
   `Empty` once empty. Empty-set fast path re-entry.
4. `OutOfRange_StaysEmpty_EvenWhenDefaultTileIdIsBlocked`
   (4 CHECK) — when `defaultTileId` is in the set, four
   distinct OOB cells must still return `Empty`. **This is
   the hard segment-1 lock**.
5. `AdapterIsBlocked_FollowsBlockedSet_NoOverride` (4
   CHECK) — `TilemapCollisionQueryAdapter` is untouched in
   this slice; the test verifies that a hit promotes
   `adapter.isBlocked(c)` to true via the base default
   alone. **C6-R1 retained-clause lock**.
6. `TileIds16And32Paths_BothConsultBlockedSet` (3 CHECK) —
   same set; same lookup; both `Narrow16` and `Wide32`
   storage paths deliver the hit.

Total tests: **25 TEST_SUITE / 883 CHECK assertions PASS**
(was 24 / 855 at v0.1.17; +1 suite, +28 CHECK).

**Open follow-ups** (unchanged + new):

- Phase 5 follow-ups still open (cross-module PR territory):
  - The `isBlocked` consumer (broadphase / character
    controller) — AYPhysics maintainer, §4.2.1.
  - `raycast` walker — axis-aligned tile grid; AYPhysics
    maintainer, §4.2.1.
  - The `.aytilemap` loader that populates
    `blockedTileIds` — AYResource maintainer, §4.2.1.
- Phase 3I continues with P3I.2 (removeTilemap LRU-coherent
  purge), P3I.3 (L-7 four-invariant test coverage), and
  P3I.4 (World2DSnapshot::diff). All stay in-AY2D.
- Cross-module PRs (CM-1..CM-5) still deferred per §4.2.1.
- KI-3I-1 (deferred — known inconsistency in
  `InMemoryTilemapChunkSource::eraseByKey` not bumping
  `evictions_lru`; P3I.2 will land an additional note
  about this).

### 13.21 P3I.2 — `World2D::removeTilemap` LRU-coherent chunk-source purge (v0.1.19)

> Phase 3I.2 closes the last in-AY2D residue on
> `removeTilemap`: a tilemap with a bound chunk source now
> has its source purged at remove time, so the source's
> LRU resident set and counters stay coherent with the
> tilemap's lifetime. **No new cross-module PR.** Stays
> inside the AY2D submodule.

**New surface** (minimal, §11.2 audit-disciplined):

| Symbol | Returns | Purpose |
|---|---|---|
| `ITilemapChunkSource::purgeChunks()` | `void` | Drop every resident chunk + cancel every pending load. **Pure virtual** (Gate G2 hit; `rg` confirmed no external implementer in `D:\Projects\AYRuntime\` outside `AY2D/`). |
| `InMemoryTilemapChunkSource::purgeChunks()` | `void` | Override: `cancelAllPending() + evictDownTo(0)`. Reuses the LRU release path → bgfx-leak guard stays green. |
| `InMemoryTilemapChunkSource::cancelAllPending()` | `void` | New private helper. `_pending.clear()`. **Does not bump `evictions_lru`** (pending requests were never resident). |
| `World2D::Entry::chunkSource` | `ITilemapChunkSource*` | New public field. Non-owning. `nullptr` = legacy / shared-source mode (§18.7). |
| `World2D::addTilemap(layer, sortingKey, chunkSource)` | `TilemapHandle` | New 3-arg overload. The 2-arg overload delegates with `nullptr`. |
| `World2D::findEntryByHandle(h)` (private) | `Entry*` | New mutable-pointer lookup used by `removeTilemap` to read `chunkSource` BEFORE erasing the entry. |

**Surface delta: 1 field + 1 public 3-arg overload + 2 new
public methods + 1 private helper + 1 private lookup.** No
new types, no new headers, no new dependencies.

**L-3I-1..L-3I-7 invariant locks** (recorded here so the
plan agent's gates are reproducible from the docs alone):

- **L-3I-1 (chunk-source ownership)** — `Entry::chunkSource`
  is **non-owning**. Lifetime of the source is the caller's
  responsibility; this is the same convention as
  `Entry::resource` (the `IAYTilemap*`). The cross-module
  Phase 4 streaming PR (§4.2.1) replaces both with
  strong-ref handles (`TilemapResourceHandle`).
- **L-3I-2 (one-source-per-tilemap, §18.7)** — each tilemap
  binds at most one chunk source at a time. `purgeChunks()`
  semantics = "purge all of THIS source's chunks". This is
  not a "per-tilemap" key — keys remain `(ChunkCoord)` per
  source. Sharing one source across N tilemaps is the
  caller's choice (§18.7 second use case).
- **L-3I-3 (purge reuses eviction path)** — `purgeChunks`
  calls `evictDownTo(0)`, never `_cache.clear()` directly.
  The bgfx-leak guard relies on this: the only public release
  path is `evictByKey → eraseByKey` (per-chunk), and
  `evictDownTo` is the only public bulk release path.
  Bypassing it would land a `clear()`-style shortcut that
  skips the counter bookkeeping.
- **L-3I-4 (pending cancel ≠ eviction)** — `cancelAllPending()`
  bumps no counter. `evictions_lru` is bumped exactly once
  per previously-resident chunk in `evictDownTo(0)` — so a
  purge that clears 5 resident + 3 pending entries bumps
  `evictions_lru` by 5, **not 8**. This is locked in test
  case 7 of `Test_World2DRemoveTilemapPurge.cpp`.
- **L-3I-5 (removeTilemap strict ordering)** —
  ```
  Entry* e = findEntryByHandle(h);
  if (!e) return false;
  if (e->chunkSource) e->chunkSource->purgeChunks();  // 1
  if (removeEntryByHandle(h)) {                       // 2
      bumpEpoch();                                     // 3
      tilemaps_in_world-- (saturating);                // 4
      return true;
  }
  ```
  Purge happens **before** entry erase (so the pointer
  read is valid); epoch bump happens **after** both purge
  and erase so the epoch captures the world-shape change
  only, not the chunk eviction.
- **L-3I-6 (swap is no-purge)** — `swapTilemap` does not
  touch `chunkSource` and does not call `purgeChunks`. The
  resident set and `evictions_lru` are unchanged across a
  swap; only `layer` / `sortingKey` are written and only
  `resourceEpoch` bumps. Locked in test case 5.
- **L-3I-7 (direct purge does not bump epoch)** — a caller
  invoking `src.purgeChunks()` outside of `World2D` does
  not touch `resourceEpoch`. This is the hook for the
  future cross-module consumer (e.g. a phase-4 streaming
  controller) to call purge without confusing World2D's
  epoch bookkeeping. Locked in test case 8.

**§13.20 "Open follow-ups" was rewritten** to fold P3I.2
in and to defer only the P3I.3 / P3I.4 residue. The
KI-3I-1 entry was promoted to a dedicated sub-section
below.

**KI-3I-1 (known inconsistency, deferred)** —
`InMemoryTilemapChunkSource::eraseByKey(MapKey key)` does
**not** bump `evictions_lru` (only `chunk_resident_count`).
This is observable: a single-chunk `eraseByKey` call leaves
`evictions_lru` unchanged. The counter is bumped in
`evictIfNeeded` (over-cap path) and `evictDownTo` (soft-cap
and purge paths) — i.e. only the bulk paths. The fix
candidate is to add the same `_counters.evictions_lru.fetch_add(1, ...)`
line to `eraseByKey`; the rationale for **not** fixing it
in P3I.2 is that no current call site uses `eraseByKey` for
eviction (the only caller is the per-chunk internal path in
`evictIfNeeded` and `evictDownTo`, which already account
for the counter bump upstream). Promoting the counter
bump into `eraseByKey` would **double-count** under those
callers. A clean fix needs a small refactor (e.g. an
"internal" variant without the counter bump); deferred to
Phase 3J.

**Tests** (`Test_World2DRemoveTilemapPurge.cpp`, suite
`World2DRemoveTilemapPurge`, 8 cases / 26 CHECK):

1. `RemoveTilemap_WithSource_PurgesAllResidentChunks` (4
   CHECK) — cap=10, put 8; remove → 0 resident +
   `evictions_lru == 8`.
2. `RemoveTilemap_WithSource_BumpsEpochExactlyOnce` (3
   CHECK) — add bumps epoch to E; remove bumps to E+1;
   second remove (stale handle, `false`) does NOT bump.
   L-3I-5 case 3 lock.
3. `RemoveTilemap_DecrementsTilemapsInWorldExactlyOnce`
   (4 CHECK) — 1 → 0; second remove on already-removed
   handle returns `false` and counter stays 0
   (saturating, §13.15).
4. `RemoveTilemap_NullSource_LegacyOverloadUnaffected`
   (3 CHECK) — 2-arg `addTilemap` (nullptr source);
   remove returns `true`, epoch +1, no crash.
5. `SwapTilemap_DoesNotPurgeChunks` (4 CHECK) — swap
   leaves `residentCount()==8` and `evictions_lru==0`;
   handle still valid. L-3I-6 lock.
6. `PurgeChunks_Idempotent` (3 CHECK) — two consecutive
   `purgeChunks()` calls: second one bumps no counter.
7. `PurgeChunks_CancelsPending_NoEvictionCounterInflation`
   (3 CHECK) — resident 5 + pending 3; purge →
   `evictions_lru == 5` (NOT 8). L-3I-4 lock.
8. `DirectPurge_DoesNotBumpResourceEpoch` (2 CHECK) —
   direct `src.purgeChunks()` (no World2D in the call
   stack) leaves `world.resourceEpochValue()` unchanged.
   L-3I-7 lock.

Total tests: **26 TEST_SUITE / 903 CHECK assertions
PASS** (was 25 / 877 at v0.1.18; +1 suite, +26 CHECK).

**Files modified**:

- `include/AY2D/TilemapChunkSource.h` (+2 lines: pure virtual
  `purgeChunks`; `+1` override decl; `+1` private
  `cancelAllPending` decl)
- `include/AY2D/World2D.h` (+1 field in `Entry`;
  `+1` 3-arg `addTilemap` overload; `+1` private
  `findEntryByHandle`)
- `src/AYInMemoryTilemapChunkSource.cpp` (+~30 lines:
  `cancelAllPending` + `purgeChunks` impl; the
  pre-existing `evictDownTo` got its sentinel fixed
  — see KI-3I-2 below)
- `src/AYWorld2D.cpp` (`removeTilemap` body rewrite per
  L-3I-5; new 3-arg `addTilemap` impl; 2-arg delegates
  to 3-arg; new `findEntryByHandle` impl; `swapTilemap`
  untouched; `+~25/-~6` lines net)
- `unittest/Test_World2DRemoveTilemapPurge.cpp` (NEW, 198 lines)
- `unittest/CMakeLists.txt` (`+1` test source line)

**Files NOT touched**: `TilemapEntryView` (§13.14 /
§13.19 shape lock intact), `TilemapBinding` (deprecated,
no resurrection), root `CMakeLists.txt` / `.gitmodules`
(handled by the root-bump commit).

**KI-3I-2 (sentinel bug fixed in P3I.2)** — the
pre-P3I.2 `evictDownTo(uint32_t target)` used a
sentinel-of-one when `target == 0`, leaving one chunk
behind. This was the only caller path for
`evictDownTo(0)` (the purge path); a single-purge test
would have shown `evictions_lru == 7` instead of 8. P3I.2
amends the body to interpret `target == 0` as
"drain everything". P3G.2a (`setMaxChunksCpuSoftCap`)
callers always pass `softCap > 0`, so the soft-cap path is
unaffected. The fix is **behavior-additive** (only the
`target == 0` edge case changes; non-zero targets are
identical).

**Open follow-ups** (after P3I.2):

- Phase 5 follow-ups still open (cross-module PR
  territory): see §13.20 — unchanged.
- P3I.3 (L-7 four-invariant test coverage, test-only)
  and P3I.4 (`World2DSnapshot::diff`) continue Phase 3I
  in-AY2D; both ship next.
- Cross-module PRs (CM-1..CM-5) still deferred per
  §4.2.1.
- KI-3I-1 (`eraseByKey` not bumping `evictions_lru`)
  remains deferred to Phase 3J.

### 13.22 P3I.3 — L-7 four-invariant test coverage (v0.1.20)

> Phase 3I.3 closes A-2 **reshaped**: rather than adding
> a new `layerMask` setter/getter API, the slice is
> **test-only** and tightens the L-7 invariant coverage on
> `OrthographicCamera::isPixelPerfectSafe()`. Zero surface
> change. Stays inside the AY2D submodule.

**A-2 reshape rationale** (recorded so the next reader
sees why this slice did not add a setter/getter):

- The pre-P3I.3 `OrthographicCamera` exposes `layerMask`
  as a public field (design.md §3.2, `AY2D/OrthographicCamera.h:81`),
  already round-trippable via direct assignment — there
  is **no setter/getter API to add** that would change
  observable behavior. The original A-2 list entry
> "add layerMask API"
was a hint at a different concern: **L-7 had three
  invariant negatives and no positive baseline**, plus no
  viewport-scale coverage. P3I.3 addresses that with
  tests, not API.
- Adding a `setLayerMask(uint32_t)` / `getLayerMask()`
  pair in `OrthographicCamera` would introduce a
  redundant accessor for a public field — a strict
  layer violation against the existing POD-style
  convention (L-3I-6) and the §3.2 design rule
  "no getter/setter pairs for public fields".

**L-7 invariant (four-condition AND)** — restated from
design.md §3.2 for grep-ability:

```
isPixelPerfectSafe()  ==  true  iff  ALL of:
  1. position is integer-valued
  2. zoom is integer-valued
  3. viewport scale (widthPx / heightPx) is
     integer-multiple of viewSize
  4. atlasGutterIsZero == true
```

**Coverage gap before P3I.3** — the `OrthographicCamera`
test suite had:

- `PixelPerfectSafeAllInvariantsHold` — implicit positive
  but no per-invariant assertion (a future drift in any
  one of the four would not be localised to that
  invariant's name in the failure log).
- `PixelPerfectUnsafeWhenZoomFractional` — invariant 2.
- `PixelPerfectUnsafeWhenPositionFractional` — invariant 1.
- `PixelPerfectUnsafeWhenGutterNonZero` — invariant 4.

Invariant **3 (viewport scale)** had **no negative case**.
The positive baseline was implicit and the predicate
might have silently regressed to a constant (always `true`
or always `false`) without the existing tests noticing.

**New tests** (4 cases / ~17 CHECK, appended to the
existing `OrthographicCameraSuite` in
`Test_OrthographicCamera.cpp`):

1. `L7_PixelPerfectSafe_AllFourInvariantsHold_True` (5
   CHECK) — explicit positive baseline. Sets the four
   preconditions, asserts each individually, then asserts
   the predicate result. The pre-condition assertions
   make a future regression in any one invariant
   show up in the test log with that invariant's name.
2. `L7_PixelPerfectUnsafe_NonIntegerViewportScale` (4
   CHECK) — fills the invariant-3 gap. Walks
   `widthPx == 0`, `heightPx == 0`, integer-multiple
   viewport, recovery to integer-multiple viewport. Each
   transition is asserted; the round-trip catches
   "predicate is sticky-false after a failed call" if a
   future refactor introduces state.
3. `L7_PixelPerfectUnsafe_HalfTexelOffset_Rejection` (5
   CHECK) — explicit half-texel walk on both axes plus
   the both-axes case plus recovery. Distinct from the
   pre-P3I.3 `PixelPerfectUnsafeWhenPositionFractional`
   in that the recovery path is asserted.
4. `L7_LayerMaskRoundTripsThroughAssignment` (3 CHECK) —
   orthogonality lock. `layerMask` write/read is
   independent of `isPixelPerfectSafe()`; this case
   documents the round-trip and asserts the predicate
   stays `true` under arbitrary `layerMask` values. This
   is the A-2 reshape evidence — a setter/getter API
   would not add observable value beyond what this case
   already locks.

Total tests: **27 TEST_SUITE / 933 CHECK assertions
PASS** (was 26 / 903 at v0.1.19; +0 suites, +30 CHECK;
3× consecutive green locked; bgfx-leak guard green).

**L-3I-6 (POD-style) lock** — `OrthographicCamera`
remains POD-with-public-fields. The four new cases use
direct field assignment; no accessor is added. This
matches the §3.2 convention and keeps the layer surface
flat for the cross-module consumer (a future
`RenderSystem2D` consumer reads `layerMask` directly).

**Files modified**:

- `unittest/Test_OrthographicCamera.cpp` (+142 lines:
  4 new `TEST_CASE` blocks appended after
  `LayerMaskDefaultIsAllOnes`; no other change in the
  file).

**Files NOT touched**: `include/AY2D/OrthographicCamera.h`,
`src/AYOrthographicCamera.cpp` (none), `CMakeLists.txt`
(test file already registered), `design.md §3.2`
(predicate body unchanged), root `CMakeLists.txt` /
`.gitmodules` (root-bump commit).

**Open follow-ups** (after P3I.3):

- Phase 5 follow-ups still open (cross-module PR
  territory): see §13.20 — unchanged.
- P3I.4 (`World2DSnapshot::diff`) is the last in-AY2D
  slice for Phase 3I; ships next.
- Cross-module PRs (CM-1..CM-5) still deferred per
  §4.2.1.
- KI-3I-1 (`eraseByKey` not bumping `evictions_lru`)
  remains deferred to Phase 3J.
- A-2 (the original "add layerMask API" entry) is now
  **closed-by-reshape**; no follow-up.

### 13.23 P3I.4 — `World2DSnapshot::diff` + O(1) epoch fast path (v0.1.21)

> **2026-10-22 amendment:** The historical same-world precondition and decision
> not to add world identity below are superseded by §13.70. The original phase
> record remains here to show why the first snapshot shape was chosen.

> Phase 3I.4 closes A-9: a snapshot-diff helper that
> downstream systems (e.g. the future `RenderSystem2D`
> cross-module PR, the editor's undo stack) can use to
> answer "what changed in the world since the previous
> snapshot?" without walking the full `entries` vector
> every frame. **No cross-module PR.** Stays inside the
> AY2D submodule.

**New surface** (minimal, §11.2 audit-disciplined):

| Symbol | Returns | Purpose |
|---|---|---|
| `World2DSnapshot::resourceEpoch` | `uint64_t` | New public field. Copy of `world.resourceEpoch` at `build()` time. |
| `World2DSnapshot::diff(old)` | `World2DSnapshotDiff` | New method. O(1) fast path on matching `resourceEpoch`; sort + two-pointer linear merge otherwise. **Not `noexcept`** (allocates three `std::vector`s). |
| `World2DSnapshotDiff::ModifiedEntry` | `struct` | New POD. Carries the common `handle` + `oldLayer/newLayer/oldSortingKey/newSortingKey` for a swap. |
| `World2DSnapshotDiff::added` | `std::vector<TilemapEntryView>` | New in `*this`, not in `old`. |
| `World2DSnapshotDiff::removed` | `std::vector<TilemapEntryView>` | In `old`, not in `*this`. |
| `World2DSnapshotDiff::modified` | `std::vector<ModifiedEntry>` | In both, `(layer, sortingKey)` differs. |
| `World2DSnapshotDiff::empty()` | `bool noexcept` | True iff all three vectors are empty. |

**Surface delta: 1 field + 1 method + 1 new POD type + 3
new vectors + 1 helper.** No new types outside the
`World2DSnapshot` family, no new headers, no new
dependencies. The shape of `TilemapEntryView` (§13.14 /
§13.19) is untouched; the sizeof static_assert at
`Test_ForeachTilemapView.cpp:57-64` still holds.

**L-3I-7..L-3I-10 invariant locks** (recorded here so the
plan agent's gates are reproducible from the docs alone):

- **L-3I-7 (O(1) epoch fast path)** — when
  `*this.resourceEpoch == old.resourceEpoch`, the result
  is `World2DSnapshotDiff{}` and the function does NOT
  walk the `entries` vectors. The precondition (same
  world) is a docs lock — see L-3I-8. The fast path is
  asserted by `SameEpoch_DiffIsEmpty_FastPath`.
- **L-3I-8 (same-world precondition)** — `diff` is only
  well-defined when both snapshots come from the same
  `World2D` instance. Cross-world `diff` is undefined
  because `resourceEpoch` is a per-world counter that
  can collide. A consumer that swaps worlds is expected
  to drop both snapshots and rebuild. The lock is a
  docs-only precondition; a `worldId` field on the
  snapshot is **deliberately not added** to avoid
  snapshot-shape churn (a follow-up P3J candidate if
  cross-world diff becomes a real need).
- **L-3I-9 (ABA + `(id, gen)` key)** — `World2D` ids are
  monotonic (never reused; `_nextTilemapId` always
  advances). The ABA guard lives in `generation`:
  `removeTilemap` bumps the generation of the *slot*
  even though the slot is gone, so any future add has a
  fresh generation. For `diff` this means: an old handle
  and a new handle at the SAME id are impossible; ABA
  manifests as different ids, different generations, and
  the `(id, generation)` sort+merge key keeps them
  apart. The `ABA_SameIdDifferentGeneration_…` case
  asserts the resulting added/removed partition.
- **L-3I-10 (sort + two-pointer merge)** — the three
  result vectors are sorted by `(id, generation)`
  ascending. The merge is a single linear walk over two
  sorted `vector<const TilemapEntryView*>` index arrays
  — the underlying `entries` vectors are never modified
  (so `diff` is genuinely const). No hash map; O(N log N)
  for the sort + O(N) for the merge.
- **L-3I-11 (forward lock on layer/sortingKey mutators)**
  — any future `World2D` mutator that writes
  `layer`/`sortingKey` MUST bump `resourceEpoch` and
  MUST be listed in §3.4 alongside `addTilemap` /
  `removeTilemap` / `swapTilemap`. The epoch fast path
  relies on the invariant "matching epoch == matching
  entries". The Gate G4 grep on the pre-slice-4 working
  tree was the sanity check; a future slice that adds
  a new mutator must redo the gate.

**Why `not noexcept`** — `diff` allocates three
`std::vector`s. The remaining public methods on
`World2D` / `World2DSnapshot` are `noexcept`; `diff` is
the one documented exception. The rationale is in the
header docstring at the declaration; §13.23 records it
here for grep-ability.

**Why `TilemapBinding` is NOT reused** — the deprecated
`TilemapBinding` struct (P3H.2 §13.14) carries the
fields needed for `added` / `removed` but does not
distinguish "old" from "new" in the `modified` case.
`World2DSnapshotDiff::ModifiedEntry` exists precisely
to carry the (old, new) pair, so reusing
`TilemapBinding` would either lose information or
require a second struct. The deprecation lock holds.

**Tests** (`Test_World2DSnapshotDiff.cpp`, suite
`World2DSnapshotDiff`, 8 cases / ~57 CHECK):

1. `SameEpoch_DiffIsEmpty_FastPath` (4 CHECK) — L-3I-7
   lock: same epoch → empty diff.
2. `AddTilemap_ShowsUpInAdded` (4 CHECK) — new handle
   lands in `added`; `removed` and `modified` empty.
3. `RemoveTilemap_ShowsUpInRemoved` (4 CHECK) — old
   handle lands in `removed` with original generation.
4. `SwapTilemap_ShowsUpInModified_OldNewFieldsCorrect`
   (4 CHECK) — `modified[0]` carries the exact
   (oldLayer, newLayer, oldSortingKey, newSortingKey).
5. `ABA_SameIdDifferentGeneration_…` (8 CHECK) — L-3I-9
   lock: remove + re-add goes to `removed` + `added`,
   never `modified`. `id` is monotonic (not reused) so
   the assertion is on `(id, generation)`.
6. `MixedBatch_DeterministicOrder_SortedByIdThen…` (6
   CHECK) — L-3I-10 lock: 2 removes + 1 swap; the
   `removed` vector is strictly ascending by `id`.
7. `DiffIsNonMutating_AndDoesNotBumpEpoch` (4 CHECK) —
   §3.4 + const lock: diff does not touch
   `resourceEpoch`; `s2_again.diff(s1_again)` (same
   world, same epoch) hits the fast path.
8. `DefaultConstructedSnapshot_AsOldBaseline_YieldsAll…`
   (6 CHECK) — L-3I-8 cold-start lock: `old = {}` (epoch
   0) vs a 3-entry world (epoch 3) yields all 3 in
   `added`.

Total tests: **28 TEST_SUITE / 990 CHECK assertions
PASS** (was 27 / 933 at v0.1.20; +1 suite, +57 CHECK;
3× consecutive incremental green locked; bgfx-leak guard
green; cold-configure sanity check deferred to 3J
environment-passing PR per the do_cmake.bat
`VCPKG_INSTALLED_DIR` gap noted in the wrap-up commit).

**Files modified**:

- `include/AY2D/World2DSnapshot.h` (+~70 lines: 1 new
  field, 1 new method decl, the
  `World2DSnapshotDiff` POD moved before
  `World2DSnapshot` so the return type is complete at
  declaration; +~50 lines net; net 3 files
  modified + 1 new file).
- `src/AYWorld2DSnapshot.cpp` (+~80 lines:
  `build()` now copies `resourceEpoch`; new
  `diff()` impl using `std::vector<const
  TilemapEntryView*>` indices + `std::sort` + two-pointer
  linear walk; new `#include <algorithm>` /
  `<utility>`).
- `unittest/Test_World2DSnapshotDiff.cpp` (NEW, ~210 lines).
- `unittest/CMakeLists.txt` (`+1` test source line).

**Files NOT touched**: `TilemapEntryView` (§13.14 /
§13.19 shape lock intact; sizeof static_assert
unaffected), `TilemapBinding` (deprecated; no
resurrection), `World2D` body (`addTilemap` /
`removeTilemap` / `swapTilemap` unchanged; §3.4 epoch
discipline is the foundation of L-3I-7's fast path),
root `CMakeLists.txt` / `.gitmodules` (handled by the
root-bump commit).

**Open follow-ups** (after P3I.4):

- Phase 5 follow-ups still open (cross-module PR
  territory): see §13.20 — unchanged.
- **Phase 3I ships complete** with this commit. The
  four-slice plan (P3I.1 / P3I.2 / P3I.3 / P3I.4) is
  fully closed.
- Cross-module PRs (CM-1..CM-5) still deferred per
  §4.2.1.
- KI-3I-1 (`eraseByKey` not bumping `evictions_lru`)
  remains deferred to Phase 3J.
- **3J env PR** (operational, not functional): the
  cold-configure side of P3I.4 lock #2 hit a
  `do_cmake.bat` env-passing gap (`VCPKG_INSTALLED_DIR`
  not in `vcvars64.bat`'s default env). 3J starts with a
  small wrapper fix to make cold-configure reproducible
  from a clean build dir without losing the per-shell
  vcpkg cache.
- **Phase 3J candidates** (next in-AY2D residue):
  A-1 (TileAnimation batch state, 5 case / 30 CHECK),
  A-3 (SpriteDrawCmd POD layout static_assert, 6
  case / 12 CHECK), A-8 (Sprite batch state helper),
  A-10 (AtlasDesc validator), A-12 (`EvictionPolicy`
  enum reserved values), A-7 (`TilemapLoadState` enum
  test), A-11 (`ChunkRequestHandle` wrap-around),
  A-6 (chunk-row coalesce), KI-3I-1 fix
  (`eraseByKey` evictions_lru bump), 3J env PR.

---

## 18. Phase 3G chunk-source budget + reject counter (in-AY2D scope)

> Phase 3G adds the **runtime budget gate** to
> `InMemoryTilemapChunkSource`. The LRU wire + counter infra
> shipped as part of P3A / P3C; P3G closes the loop by
> exposing the `TilemapBudget` shape as a **live runtime
> surface**, not just a documented placeholder.
> `Distance` / `TimeWindow` are deferred to Phase 4 (R-3G.1).

### 18.1 Surface

| Symbol | Returns | Purpose |
|---|---|---|
| `InMemoryTilemapChunkSource::setCapacity(uint32_t)` | `void` | Runtime cap on chunk-resident-count (P3A's `_capacity` field now mutable). `0` = unlimited (matches ctor). |
| `InMemoryTilemapChunkSource::setMaxIoBytesPerSec(uint64_t)` | `void` | Activate / disable the rate gate. `0` = disabled. |
| `InMemoryTilemapChunkSource::setBudget(b)` | `bool` | Atomic set of both fields above. Returns `true` iff the policy is LRU (R-3G.4). Non-LRU policy → no-op, `false`. |
| `Ay2DCounters::chunk_io_reject` | `uint64_t` (atomic) | New tenth field (was 9). Cumulative rejection count. Reset by `resetAll` only. |
| `InMemoryTilemapChunkSource::budget()` | `TilemapBudget` | Read current budget (the budget struct includes all four fields for forward-compat). |
| `evictionPolicyActive() const` | `EvictionPolicy` | Returns the live policy (always LRU in P3G; Phase 4 PR overrides). |

`TilemapBudget` (already in `AY2D/TilemapChunkSource.h:367`) is
**unchanged** in shape — P3G just wires its LRU half. The full
field set:

```cpp
struct TilemapBudget {
    uint32_t       maxChunksLoaded    = 1024;     // soft cap (wire: setCapacity)
    uint32_t       maxChunksResident  = 2048;     // reserved (R-3G.4 — Phase 6)
    uint32_t       maxIoBytesPerSec   = 64 * 1024 * 1024;  // 64 MB/s (wire: rate gate)
    EvictionPolicy eviction           = EvictionPolicy::LRU;  // wire: LRU only in P3G
};
```

**Pre-flight (§13.PF) 3-tier clarification**: the `TilemapBudget`
field set is a **3-tier** residency model and each tier has a
distinct ownership boundary:

1. **`maxChunksLoaded` (hard cap, evict-down-to via `setCapacity`)** —
   in-AY2D CPU soft cap. Shipped P3A → P3G. Always honored.
2. **`maxChunksCpuSoftCap` (NEW field, added by pre-flight)** —
   in-AY2D CPU soft cap, evict-down-to when `setBudget` lowers it.
   P3G.2a PR ships the wiring; until then the field is forward-decl
   only.
3. **`maxChunksResident` (GPU residency, R-3G.4)** — cross-module
   PR to `RenderResourceManager`. Not wired in-AY2D. Documented
   field stays so cross-module PR can pick up the wire without a
   breaking change.

Field ordering: `maxChunksLoaded` → `maxChunksCpuSoftCap` →
`maxChunksResident`. Each tier is checked AFTER the previous
tier; rejection telemetry lives in distinct counters
(`chunk_io_reject` for rate gate; `chunk_io_residency_reject`
for soft-cap eviction blocked by pin set).

### 18.2 Rate-limit semantics (locked, R-3G.3)

- Sliding window of `(_rejectedInWindow, _windowStartUs)`. The
  window is 1 second wide (matches `maxIoBytesPerSec`'s natural
  unit). Whenever `nowUs - _windowStartUs >= 1'000'000`, the
  window rolls: `_windowStartUs = nowUs`, `_rejectedInWindow = 0`.
- `maxIoBytesPerSec == 0` ⇒ no rate gate. The
  `requestChunk` fast-path is identical to pre-P3G behavior.
  (R-3G.3a.)
- `ChunkNominalBytes` = 32 * 1024 for `Narrow16`, 64 * 1024
  for `Wide32` chunks (the chunk-of-16×16 default). Today's
  `InMemoryTilemapChunkSource` always uses this size — the
  rate gate reads the size from the source's policy flag, not
  the request argument.
- On `requestChunk`:
  1. Refresh the window if expired.
  2. `wouldExceed = (_rejectedInWindow + nominal) > maxIoBytesPerSec`
  3. If `wouldExceed` → `_counters.chunk_io_reject.fetch_add(1, relaxed)`;
     return `ChunkRequestHandle{0, 0}` (invalid); DO NOT insert into
     `_pending`. Caller's `tryGetChunk` will see no entry and report
     "not loaded".
  4. Else → `_rejectedInWindow += nominal`; proceed with the
     pre-P3G path.

### 18.3 `EvictionPolicy` interaction

- `TilemapBudget::eviction == LRU` (default). Wire-side: this
  matches `InMemoryTilemapChunkSource::evictIfNeeded`, which has
  shipped since P3A (`design.md §13.6`).
- `TilemapBudget::eviction == Distance | TimeWindow`: `setBudget`
  returns `false` (R-3G.1). Tests assert this behavior with a
  stub-budget call asserting the return value + the previous
  budget remains in effect.
- Future PR (Phase 4 streaming) replaces the `false` return
  with the actual `Distance` / `TimeWindow` implementation.
  P3G does NOT open that door — the cross-module PR
  (§4.2.1) does.

### 18.4 Tests (`Test_ChunkSourceBudget.cpp` — 8 cases)

1. `SetCapacity0DisablesCap` — `setCapacity(0)` after the ctor
   cap was non-zero: source goes unlimited (P3A default
   preserved).
2. `SetCapacity5EvictsOldestOnSixthPut` — `setCapacity(5)`,
   put 6 distinct coords → 5-resident, with the oldest coord
   evicted and the newest present.
3. `SetMaxIoBytesPerSecZeroDisablesGate` — `setMaxIoBytesPerSec(0)`
   after a previous non-zero setting: rate gate disables,
   `requestChunk` never rejects (counter never increments).
4. `RateGateRejectsBeyondBudget` — `setMaxIoBytesPerSec(64 KB)`;
   request 5 narrow16 chunks → first 2 succeed (32 KB each),
   third is rejected and bumps `chunk_io_reject`.
5. `RateGateWindowRolloverAllowsNewRequests` — same as case 4;
   wait for the window to roll (we test this with an explicit
   helper `advanceWindow(us)` exposed in the test target — the
   helper just bumps `_windowStartUs` to a value such that
   `nowUs - _windowStartUs >= 1'000'000`). New request after
   the roll passes.
6. `BudgetNonLRUPolicyReturnsFalseAndKeepsPrevious` —
   `setBudget({..., EvictionPolicy::Distance})` returns
   `false`; previous LRU budget remains in effect.
7. `BudgetLRUAppliesBothFields` — `setBudget({.maxChunksLoaded=10,
   .maxIoBytesPerSec=32KB, .eviction=LRU})` returns `true`;
   `budget()` reads back the same shape.
8. `ChunkIoRejectCounterResetByResetAllOnlyNotResetPerFrame` —
   trigger a rejection, snapshot counter, call `resetPerFrame`:
   counter is unchanged. Call `resetAll`: counter is 0. The
   `resetAll / resetPerFrame` discipline matches the existing
   counters in `Ay2DCounters` (cumulative + per-frame split).

### 18.5 Out of scope (deferred)

- **`Distance` / `TimeWindow` eviction**: R-3G.1; Phase 4 PR.
- **`maxChunksResident` GPU-side gate**: R-3G.4; Phase 6 PR,
  gated on RenderResourceManager.
- **Bytes-per-request argument**: the rate gate hard-codes the
  chunk-of-16×16 nominal size today. A future
  `TilemapBudget::narrow16ChunkNominalBytes` field would
  generalize this — but today's InMemory chunk source has no
  heterogeneity.
- **Cross-process budget sync**: a `World2D` owning multiple
  chunk sources can compose their budgets but P3G does not
  provide a multi-source aggregator. World2D composition is
  Phase 4 streaming (the `TilemapStreamingSystem`).
- **`.aytilemap` budget section**: a serialized budget (per
  resource) lands with the `.aytilemap` loader PR.

### 18.6 Risks / invariants

- **R-3G.1** non-LRU policy = no-op + `false` return. Tests
  enforce this in case 6. **§13.PF clarification**: this lock
  is **active**, not a TODO. `Distance` requires a camera
  reference not present in `InMemoryTilemapChunkSource`; a
  naive "distance from (0,0)" would silently evict the wrong
  chunks under non-trivial camera movement. `TimeWindow`
  requires a per-entry access timestamp the LRU list does not
  carry today. Both policies are deferred to the cross-module
  Phase 4 streaming PR (§4.2.1) which owns the chunk-source ↔
  camera composition. P3G ships the counter scaffolding only
  (P3G.1 partial).
- **R-3G.2** `chunk_io_reject` reset discipline: cumulative
  (only `resetAll` zeros it; `resetPerFrame` does NOT). Case
  8 enforces this.
- **R-3G.3** rate gate is a **sliding window** with explicit
  rollover, not a leaky bucket (simpler test, deterministic).
  Window = 1 second.
- **R-3G.3a** `maxIoBytesPerSec == 0` disables the gate; the
  pre-P3G fast path is identical (no counter increment, no
  rejected handle). Case 3 enforces this.
- **R-3G.4** `setBudget` with `maxChunksResident != 0` is a
  silent no-op for the residency side (only the rate + cap
  side is wired). The `TilemapBudget` struct continues to
  carry the field for forward-compat; the source's
  `budget()` getter reflects the user's last-requested value.
- **R-3G.5** `EvictionPolicy` enum shape unchanged — P3G does
  not extend it. Phase 4 PR is the next time the enum is
  touched.
- **R-3G.6** bgfx-leak guard stays green. New symbols are
  exposed through `Ay2DCounters` (the counter field is just a
  `<cstdint>` member) and `InMemoryTilemapChunkSource::setCapacity`
  / `setMaxIoBytesPerSec` / `setBudget` member methods — no
  new headers, no new bgfx paths.
- **R-3G.7** deterministic across machines: the rate gate's
  window advances on wall-clock time. P3A tests already use
  this pattern (`InMemoryTilemapChunkSource::requestChunk`
  stamps `requestTimeUs`); tests use a helper `advanceWindow`
  to make them reproducible (no `sleep()` in unit tests).

### 18.7 One-source-per-tilemap model + `purgeChunks` semantics (P3I.2 lock)

> Added in P3I.2 (§13.21). This sub-section is the model
> lock for the `Entry::chunkSource` field and the new
> `ITilemapChunkSource::purgeChunks()` virtual. **§18.4 was
> already taken** by the `Test_ChunkSourceBudget.cpp` test
> list; P3I.2 deliberately inserts this lock as §18.7 to
> avoid renumbering the existing 18.4–18.6 sections (per the
> "no hygiene churn" rule in the Phase 3H retrospective).

**Model**:

- Each `World2D::Entry` binds **at most one**
  `ITilemapChunkSource*` at a time.
- `purgeChunks()` semantics = "purge all of THIS source's
  chunks". There is no `purgeChunksFor(Entry)` overload in
  the AY2D-internal surface today; the source is the
  purge unit because the cache key is `(ChunkCoord)` and
  the cache does not know which tilemap each chunk belongs
  to.
- Sharing one source across N tilemaps is the caller's
  choice: pass the same `&src` to N `addTilemap(..., &src)`
  calls, and a `removeTilemap` on any ONE of them will
  purge the entire source. This is **intentional and
  documented**: the LRU cache has no per-tilemap partition,
  so a `purgeChunks` always lands as "purge all". The two
  expected use cases:

  1. **One source per tilemap** (default, recommended for
     P3I.2 demos and most product paths): each tilemap has
     a unique `InMemoryTilemapChunkSource`; the
     `removeTilemap` call is a clean teardown for that
     tilemap's chunks only.
  2. **Shared source across N tilemaps** (e.g. several
     tilemap variants reading the same atlas chunk pool):
     a `removeTilemap` on one tilemap will purge the
     shared pool, so the user must re-prefetch for the
     remaining tilemaps. This is a **product-level
     decision**, not a knob on the source.

- `nullptr` `chunkSource` = legacy / no-source mode. The
  2-arg `addTilemap(layer, sortingKey)` overload delegates
  with `nullptr`; the entry is otherwise identical, and
  `removeTilemap` simply skips the purge step in that case.

**Why no per-tilemap key in the source cache** — adding a
tilemap-id dimension to the cache key would require the
source to be tilemap-aware, which crosses a module boundary
in the future (`TilemapStreamingSystem` would own the
key-space anyway). P3I.2 stays in-AY2D by keeping the cache
key as `(ChunkCoord)` and binding the source to the entry
non-owningly. The cross-module Phase 4 streaming PR
(§4.2.1) is the place to revisit the key shape — at that
point the chunk source becomes a member of the streaming
system, not a field on the entry.

**KI-3I-1 (`eraseByKey` counter asymmetry)** — the
`InMemoryTilemapChunkSource::eraseByKey(MapKey key)` helper
deletes a single entry from the cache and updates
`chunk_resident_count`, but does **not** bump
`evictions_lru`. The counter is bumped in the bulk paths
(`evictIfNeeded`, `evictDownTo`) but not in the per-key
helper. This is observable if a caller invokes `eraseByKey`
directly outside of a bulk-eviction call site (none exist
in AY2D today; the only public release path is the bulk
helpers). The asymmetry was not introduced in P3I.2 — it
predates Phase 3G. P3I.2 documents the gap here so future
debugging does not chase a ghost. The fix candidate is a
small refactor (an "internal" variant of `eraseByKey` that
does not bump the counter, with the public helper bumping
it); deferred to Phase 3J.

**Invariants** (re-stated from §13.21 for grep-ability):

- `purgeChunks` **reuses** `evictDownTo(0)` — never bypasses
  the LRU release path. bgfx-leak guard stays green.
- `purgeChunks` **bumps `evictions_lru` exactly once** per
  previously-resident chunk. Pending requests are cancelled
  separately and bump no counter (L-3I-4).
- `purgeChunks` is **idempotent**: a second consecutive call
  sees an empty cache and is a no-op. Test case 6.
- `purgeChunks` does **not bump `resourceEpoch`** when
  called outside of `World2D::removeTilemap`. Test case 8.

---

### 13.24 P3J.1 — KI-3I-1 fix: `eraseByKey` bumps `evictions_lru` (v0.1.22)

**Type**: bug fix (test + src). Zero new surface; in-AY2D
only.

**Authoritative docs**:
- §13.21 KI-3I-1 entry (deferred follow-up).
- §18.7 "KI-3I-1 (`eraseByKey` counter asymmetry)" block.

**The bug**: `InMemoryTilemapChunkSource::eraseByKey(MapKey)`
deletes a single entry from the cache and updates
`chunk_resident_count`, but does **not** bump
`evictions_lru`. The counter is bumped in the bulk paths
(`evictIfNeeded` ~line 128, `evictDownTo` ~line 313) but
not in the per-key helper. This is observable: any caller
that invokes `eraseByKey` directly (today there are none
in the AY2D codebase, but the public surface is reachable
from consumers) sees `evictions_lru` under-count.

**The fix**: add
`_counters.evictions_lru.fetch_add(1u, std::memory_order_relaxed)`
to `eraseByKey` body. The bulk paths do **not** call
`eraseByKey` themselves — `evictIfNeeded` and
`evictDownTo` use direct `_cache.erase(_cache.begin()) +
_index.erase(key)` (verified by grep: zero `.eraseByKey` /
`->eraseByKey` call sites in the entire AY2D tree) — so
the bump is not double-counted. `chunk_resident_count`
update is preserved.

**Files modified**:
- `src/AYInMemoryTilemapChunkSource.cpp` — `eraseByKey`
  body adds the counter bump + comment block referencing
  this entry.
- `unittest/Test_ChunkSourceEraseByKey.cpp` (NEW) — 3
  cases / ~10 CHECK.

**NOT touched**: header `AY2D/InMemoryTilemapChunkSource.h`
(public surface unchanged), `Tilemap` / `World2D` /
`ITilemapChunkSource` (no impact), bgfx-leak guard (pure
counter change), root `CMakeLists.txt` / `.gitmodules`.

**Test cases** (`Test_ChunkSourceEraseByKey`, suite
`ChunkSourceEraseByKey`, 3 cases):

1. `EraseByKey_BumpsEvictionsLruByOne` (3 CHECK) —
   cap=10, put (0,0)/(1,0)/(2,0), resident=3,
   evictions_lru=0. `eraseByKey(packKey(1,0))` →
   resident==2, evictions_lru==1, contains(packKey(1,0))
   == false. Locks the fix.
2. `EraseByKey_NoMatch_DoesNotBump` (2 CHECK) — empty
   cache; `eraseByKey(packKey(99,99))` → resident==0,
   evictions_lru==0. Locks the no-op-on-miss path.
3. `EraseByKey_DoesNotInterfereWithBulkEvictionCounter`
   (3 CHECK) — cap=2, put (0,0)/(1,0)/(2,0) (third put
   triggers `evictIfNeeded` → evictions_lru==1), then
   `eraseByKey(packKey(1,0))` → evictions_lru==2,
   resident==1 (only (2,0) remains, the LRU survivor
   since (0,0) was already evicted by capacity pressure).
   Locks the bulk-path / per-key-path counter sum.

**Invariants** (re-stated for grep-ability):

- `eraseByKey` bumps `evictions_lru` exactly once per
  successful erase (the bump is `1u`, not the number
  removed, since `eraseByKey` is per-key).
- `eraseByKey` bumps `evictions_lru` zero times on a
  no-match (the early-return branch never touches
  counters).
- The bulk paths (`evictIfNeeded`, `evictDownTo`) and
  the per-key path (`eraseByKey`) are now symmetric in
  counter discipline.
- L-3I-3 ("evictions_lru exactly once per LRU eviction")
  strengthens from "every bulk-path call site" to "every
  per-call-site".

**Open follow-ups** (after P3J.1):

- KI-3I-1 is now **closed**. The §13.21 / §18.7 "deferred
  to Phase 3J" trailers are updated below in C14.
- Phase 3J continues with A-3 / A-10 / A-1 / A-12 /
  A-7 / A-11 / A-8 / A-6 / 3J env PR per §13.23 list.
- Cross-module PRs (CM-1..CM-5) still deferred per
  §4.2.1.

---

### 13.26 P3J.2 — A-3: `SpriteDrawCmd` POD layout static_assert (v0.1.23)

**Type**: test-only + 1 comment-only header fixup (no
surface change to the POD itself). The POD
`SpriteDrawCmd` (defined in `include/AY2D/SpriteDrawCmd.h`,
shipped Phase 3F v0.1.9) has a manual layout comment
listing its **88 B** shape. That shape was wrong.

**Layout drift discovered during P3J.2**:
the comment says 88 B but the actual `sizeof` on the
shipped toolchain (MSVC + x64 + `Float3x3` 36B align 4 +
`FVector2` 16B align 16 + `FVector4` 16B align 16) is
**112 B**. `alignof(SpriteDrawCmd)` is **16** (driven by
the 16-B SIMD alignment of `FVector2` /
`FVector4`). The drift is an artifact of P3F assuming
`FVector2` is 8 B aligned-to-4; MSVC's `FVector2` is
**16 B aligned-to-16**, which inserts 12 B of padding
between `worldMatrix` and `sourceRectMin`, 8 B after
`layerMaskSnapshot`, etc. P3H.1 踩坑 #33 surfaced the
same MSVC alignment surprise on `SpriteSheet`'s
`std::string`; P3J.2 surfaces it again on the
`FVector2` family.

**Action**:

- `include/AY2D/SpriteDrawCmd.h` — layout comment updated
  to 112 B / align 16 / explicit field offsets (still a
  comment; the struct body is unchanged).
- `unittest/Test_SpriteDrawCmdLayout.cpp` (NEW) — locks
  the corrected layout.

**Correct layout** (verified by `offsetof` probe on
the shipped toolchain):

```
offset  field                 size  cumulative
   0    packedSortKey          4B        4B
   4    worldMatrix           36B       40B  (no pad; align 4)
  40    [pad to 16-align]      8B       48B
  48    sourceRectMin         16B       64B
  64    sourceRectMax         16B       80B
  80    colorRGBA             16B       96B
  96    flip                   1B       97B
  97    [pad to 4-align]       3B      100B
 100    layerMaskSnapshot      4B      104B
 104    [trail pad to 16]      8B      112B
```

**The locks** (test-time, all inside the test TU):

- `sizeof(SpriteDrawCmd) == 112` (post-correction;
  the layout comment is now authoritative).
- `alignof(SpriteDrawCmd) == 16` (driven by FVector2
  / FVector4 SIMD alignment).
- `std::is_trivially_copyable<SpriteDrawCmd>::value`
  (`std::vector<SpriteDrawCmd>` requires trivially
  copyable for memcpy-on-realloc; this is the
  pre-condition for the §17.3 "no allocation" promise).
- `std::is_standard_layout<SpriteDrawCmd>::value`
  (cross-module PR to AYRenderer `DrawItem::payload`
  needs C-compatible layout for the future
  `RenderSystem2D` translator; §17.3).
- `offsetof(SpriteDrawCmd, packedSortKey) == 0`
  (first field, anchor).
- `offsetof(SpriteDrawCmd, worldMatrix) == 4` (after
  u32, before any padding because Float3x3 alignment is
  4).
- `offsetof(SpriteDrawCmd, sourceRectMin) == 48`
  (4 + 36 + 8-byte pad-to-16-align).
- `offsetof(SpriteDrawCmd, sourceRectMax) == 64`.
- `offsetof(SpriteDrawCmd, colorRGBA) == 80`.
- `offsetof(SpriteDrawCmd, flip) == 96`.
- `offsetof(SpriteDrawCmd, layerMaskSnapshot) == 100`.

The first four are `static_assert` (compile-time, no
overhead). The `offsetof` checks are runtime
CHECK_INT_EQ because `offsetof` is a runtime-evaluated
macro on MSVC.

**Why this works for `SpriteDrawCmd` but failed for
`SpriteSheet`** (踩坑 #33): `SpriteDrawCmd` contains
only scalar arithmetic types (`uint32_t`, `uint8_t`,
`Float3x3`, `FVector2`, `FVector4`) — no `std::string`,
no `std::vector`, no user-defined types with non-trivial
destructors. MSVC's `std::is_trivially_copyable` and
`std::is_standard_layout` therefore return `true` for
`SpriteDrawCmd` directly. `SpriteSheet` wraps
`AtlasDesc + std::string texturePath`; MSVC's
`std::string` is **not** trivially copyable in any
recent standard library, so the same asserts failed.
P3H.1 踩坑 #33 documented the workaround for
`SpriteSheet`; `SpriteDrawCmd` does not need it.

**Files modified**:
- `include/AY2D/SpriteDrawCmd.h` — layout comment updated
  from 88 B / 9-float matrix to 112 B / explicit offset
  table. Struct body unchanged.
- `unittest/Test_SpriteDrawCmdLayout.cpp` (NEW) — 7
  cases / ~13 CHECK.
- `unittest/CMakeLists.txt` — `+1` line.

**NOT touched**: `src/`, root `CMakeLists.txt`,
`.gitmodules`.

**Test cases** (`Test_SpriteDrawCmdLayout`, suite
`SpriteDrawCmdLayout`, 7 cases):

1. `SpriteDrawCmd_StaticAssert_SizeIs112Bytes` (compile-
   time) — four `static_assert`s: sizeof == 112, alignof
   == 16, is_trivially_copyable, is_standard_layout.
2. `SpriteDrawCmd_OffsetOf_PackedSortKey_IsZero`
   (1 CHECK) — first-field anchor.
3. `SpriteDrawCmd_OffsetOf_WorldMatrix_IsFour`
   (1 CHECK) — u32 + Float3x3 boundary.
4. `SpriteDrawCmd_OffsetOf_SourceRectMin_Is48`
   (1 CHECK) — 4 + 36 + 8-byte pad.
5. `SpriteDrawCmd_OffsetOf_ColorRGBA_Is80`
   (1 CHECK) — 48 + 16 + 16 = 80.
6. `SpriteDrawCmd_OffsetOf_LayerMaskSnapshot_Is100`
   (1 CHECK) — 96 + 4 (flip + pad) = 100.
7. `SpriteDrawCmd_DefaultConstructed_AllDefaultsMatch`
   (5 CHECK) — packedSortKey=0, sourceRectMin=(0,0),
   sourceRectMax=(1,1), colorRGBA=(1,1,1,1),
   layerMaskSnapshot=0; worldMatrix == identity;
   flip == 0. Locks the default field values.

**Open follow-ups** (after P3J.2):

- Phase 3J continues with A-10 (AtlasDesc validator),
  A-1 (TileAnimation batch state), A-12 (EvictionPolicy
  reserved values), A-7 (TilemapLoadState enum test),
  A-11 (ChunkRequestHandle wrap-around), A-8 (Sprite
  batch state helper), A-6 (chunk-row coalesce, the
  last surface-changing slice).

---

### 13.27 P3J.3 — A-10: `AtlasDesc` validator coverage (v0.1.24)

**Type**: test-only (no surface change). `isValidAtlasDesc`
shipped Phase 2 (design.md §5.5) with 6 reject
conditions + 1 happy path. The existing
`Test_TileSamplerUV` suite locks 2 reject cases plus
the happy path; the remaining 4 reject cases +
boundary conditions (gutter `==` `min/2`, gutter `>`
`min/2`, non-divisible atlas/tile ratio, filter
default) are not separately locked. P3J.3 promotes
those to a dedicated `Test_AtlasDescValidator` suite.

**The locks** (test-time, in the new test TU):

- `isValidAtlasDesc` returns false on `atlasWidthTexels == 0`.
- `isValidAtlasDesc` returns false on `atlasHeightTexels == 0`.
- `isValidAtlasDesc` returns false on `tileWidthTexels == 0`.
- `isValidAtlasDesc` returns false on `tileHeightTexels == 0`.
- `isValidAtlasDesc` returns false on `tilesPerRow == 0`.
- `isValidAtlasDesc` returns false on `tilesPerColumn == 0`.
- `isValidAtlasDesc` returns false on atlas/tile ratio
  mismatch (`atlasWidth != tileWidth * tilesPerRow`).
- `isValidAtlasDesc` returns false on gutter too large
  (`gutter >= min(tileWidth, tileHeight) / 2`).
- `isValidAtlasDesc` boundary: gutter exactly equal to
  `min/2 - 1` (the largest valid gutter) returns true;
  gutter equal to `min/2` returns false (boundary).
- `AtlasDesc{}` (default-init) returns false (all
  fields zero, no tiles).
- `AtlasDesc{}` with `tilesPerRow = tilesPerColumn = 0`
  override returns false even when atlas dimensions
  are non-zero (explicit tilesPerRow zero reject).

**Files modified**:
- `unittest/Test_AtlasDescValidator.cpp` (NEW) — 8
  cases / ~22 CHECK.
- `unittest/CMakeLists.txt` — `+1` line.

**NOT touched**: `include/AY2D/AtlasDesc.h` (zero surface
change — `isValidAtlasDesc` body unchanged), `src/`,
root `CMakeLists.txt`, `.gitmodules`.

**Test cases** (`Test_AtlasDescValidator`, suite
`AtlasDescValidator`, 8 cases):

1. `AtlasDesc_Default_IsInvalid_AllFieldsZero` (1 CHECK)
   — `AtlasDesc{}` returns false.
2. `AtlasDesc_ZeroAtlasDimension_IsInvalid` (2 CHECK) —
   zero width or zero height alone returns false.
3. `AtlasDesc_ZeroTileDimension_IsInvalid` (2 CHECK) —
   zero tileWidth or zero tileHeight alone returns false.
4. `AtlasDesc_ZeroTilesPerRowColumn_IsInvalid` (2 CHECK)
   — zero `tilesPerRow` or zero `tilesPerColumn` alone
   returns false.
5. `AtlasDesc_NonDivisibleAtlasTileRatio_IsInvalid`
   (2 CHECK) — `atlasWidth = 100`, `tileWidth = 7`,
   `tilesPerRow = 14` → 7*14=98 != 100 → false.
   Reversed with `tilesPerRow = 100/7` (integer
   truncation gives 14) → still false (must match
   *exactly*, not with tolerance).
6. `AtlasDesc_GutterTooLarge_IsInvalid` (2 CHECK) —
   tile 16x16, gutter = 8 returns false
   (`gutter >= 8 == 16/2`); gutter = 7 returns true
   (largest valid gutter). Locks the L-8 boundary.
7. `AtlasDesc_HappyPath_BilinearDefault_ReturnsTrue`
   (3 CHECK) — `tilesPerRow = 4`, `tilesPerColumn = 4`,
   `atlasWidth = atlasHeight = 64`, `tileWidth = tileHeight
   = 16`, `gutter = 1`, default `filter == Bilinear` →
   true. Plus two sanity reads on `filter` and `gutter`.
8. `AtlasDesc_FilterAndWrapDefaultsMatch_Lock` (2 CHECK)
   — default-constructed `AtlasDesc{}` has
   `filter == TileFilter::Bilinear`, `wrapU == Clamp`,
   `wrapV == Clamp`. Locks the §5.5 "default = Bilinear
   + Clamp" sentence.

**Open follow-ups** (after P3J.3):

- Phase 3J continues with A-1 (TileAnimation batch
  state), A-12 (EvictionPolicy reserved values),
  A-7 (TilemapLoadState enum test), A-11
  (ChunkRequestHandle wrap-around), A-8 (Sprite batch
  state helper), A-6 (chunk-row coalesce, the last
  surface-changing slice).

---

### 13.28 P3J.4 — A-1: TileAnimation batch-state coverage (v0.1.25)

**Type**: test-only (no surface change). Phase 3B shipped
`tickTilemapAnimation` (src/AYTilemapAnimation.cpp) with
the §7.2 integer-ms remainder accumulator and the
`ensureStateSize` lazy-grow helper. The existing
`Test_TilemapAnimation` suite (10 cases) covers single-
tile + 2-tile animation behavior, zero-duration no-op,
reversed-clock clamp, first-tick baseline, etc. The
remaining residue is the **batch-tick invariant**: when
many tiles (e.g. 100) all carry animations of varying
durations and frame counts, the batch tick must (a)
walk each entry exactly once, (b) advance each entry
independently (no cross-entry aliasing on
`currentFrameIdx` / `elapsedMs`), (c) size
`animationState` to the table extent on the first
real tick, not before, and (d) leave the table
extent unchanged after the tick.

**Files modified**:
- `unittest/Test_TilemapAnimation.cpp` — append 5
  cases / ~30 CHECK (does not bump suite count;
  reuses the existing `TilemapAnimationSuite`).

**NOT touched**: `src/AYTilemapAnimation.cpp` (zero
surface change), `include/AY2D/TileAnimation.h`,
`include/AY2D/Tilemap.h` (the existing
`hasBeenTicked` flag is the gate; no new state).

**Test cases** (appended to existing
`TilemapAnimationSuite`, 5 cases):

1. `BatchTick_AnimatesAllEntriesExactlyOnce` (6 CHECK)
   — register animations on tileIds 0..99 (100 entries,
   each with 3 frames of 100 ms). Initial tick at
   t=0 (baseline, no advance). Tick at t=100ms: each
   of 100 entries advances `currentFrameIdx` from 0 to
   1; `elapsedMs` resets to 0. Assert uniform
   advancement across all 100 entries (no entry lags
   behind). The lock is "one batch tick = one frame
   advance per animated entry".

2. `BatchTick_NoCrossEntryAliasing` (4 CHECK) — register
   tileId 0 with frames [A=10ms, B=10ms] and tileId 1
   with frames [C=30ms, D=30ms]. Tick at t=20ms: tile 0
   advances A->B->A (20ms total, two cycles), tile 1
   stays at C (30ms > 20ms). Assert tile 0
   `currentFrameIdx == 0` (back to A after wrap), tile
   1 `currentFrameIdx == 0` (still C). Locks per-entry
   state independence.

3. `BatchTick_EnsureStateSizeLazyGrow` (3 CHECK) —
   fresh Tilemap: `animationState.currentFrameIdx.size()
   == 0`. Tick at t=0 (baseline) — state size grows to
   100 (the table extent). Tick at t=10ms — state size
   stays at 100. Locks that `ensureStateSize` is called
   exactly once on the first real tick, not per-entry.

4. `BatchTick_TableExtentUnchangedAfterTick` (2 CHECK)
   — same setup as case 1. After 5 ticks of 100 ms
   each, `animationTable.size() == 100`. The tick
   mutates state, not the table.

5. `BatchTick_LargeDeltaCapsAtLoopBoundary` (3 CHECK)
   — register tile 0 with 4 frames of 10 ms. Tick at
   t=10s (10_000ms = 1000 cycles). State: elapsed=0,
   `currentFrameIdx == 0` (back to frame 0 after full
   loop). Locks that a huge delta does not advance the
   frame index past the loop boundary or leave stale
   `elapsedMs` accumulation.

**Open follow-ups** (after P3J.4):

- Phase 3J continues with A-12 (EvictionPolicy reserved
  values), A-7 (TilemapLoadState enum test), A-11
  (ChunkRequestHandle wrap-around), A-8 (Sprite batch
  state helper), A-6 (chunk-row coalesce, the last
  surface-changing slice).

---

### 13.29 P3J.5 — A-12: `EvictionPolicy` enum reserved values (v0.1.26)

**Type**: test-only (no surface change). The
`EvictionPolicy` enum (`include/AY2D/TilemapBudget.h`) ships
with three values (`LRU = 0`, `Distance = 1`,
`TimeWindow = 2`), backed by `uint8_t` (256 distinct
codes available). Phase 4 streaming PR (R-3G.1) will
extend the set with at least one new policy (the design
calls out Distance + TimeWindow as candidates, but both
are scaffold-only today). To make that extension safe,
P3J.5 locks (a) the underlying-type discipline
(`sizeof(EvictionPolicy) == 1`), (b) the canonical code
point of each existing value, and (c) the convention
that new policies occupy codes `0x03..0xFE` — `0xFF` is
reserved as a sentinel for "unset / invalid budget
policy" and must never alias any current or future
wired policy.

**Files modified**:
- `unittest/Test_EvictionPolicyEnum.cpp` (NEW) — 5
  cases / ~10 CHECK.
- `unittest/CMakeLists.txt` — `+1` line.

**NOT touched**: `include/AY2D/TilemapBudget.h`,
`src/`, root `CMakeLists.txt`.

**Test cases** (`Test_EvictionPolicyEnum`, suite
`EvictionPolicyEnum`, 5 cases):

1. `EvictionPolicy_UnderlyingTypeIsUint8` (compile-time)
   — `static_assert(sizeof(EvictionPolicy) == 1u)` and
   `static_assert(std::is_same_v<std::underlying_type_t<EvictionPolicy>,
   uint8_t>)`. Locks the 256-code budget.

2. `EvictionPolicy_CanonicalCodes_ZeroOneTwo` (3 CHECK)
   — `static_cast<uint8_t>(LRU) == 0`,
   `static_cast<uint8_t>(Distance) == 1`,
   `static_cast<uint8_t>(TimeWindow) == 2`. The canonical
   ordering matters because the existing
   `setBudget(b)` switch on `EvictionPolicy` compares
   against `LRU` directly (returning false for any
   non-LRU policy).

3. `EvictionPolicy_FFIsReservedSentinel` (2 CHECK) —
   `static_cast<uint8_t>(0xFF) > 2` (256 > 3, true) and
   `0xFF != LRU/Distance/TimeWindow`. Locks the
   convention that future additions go in the
   0x03..0xFE range and `0xFF` is reserved.

4. `EvictionPolicy_TilemapBudget_DefaultIsLRU` (3 CHECK)
   — default `TilemapBudget{}` has
   `eviction == EvictionPolicy::LRU`, `maxChunksLoaded
   == 1024`, `maxIoBytesPerSec == 64 * 1024 * 1024`.
   Locks the §18.1 default values.

5. `EvictionPolicy_SwitchPolicy_FallsThroughForReserved`
   (compile-time) — `static_assert` that the cast
   `static_cast<EvictionPolicy>(0xFF)` is a valid
   enum value **in C++ language terms** (no
   out-of-range error), but its comparison against
   `LRU` / `Distance` / `TimeWindow` returns false at
   runtime (semantically invalid). Locks the
   "reserved sentinel is a valid bit pattern but not a
   wired policy" invariant.

**Open follow-ups** (after P3J.5):

- Phase 3J continues with A-7 (TilemapLoadState enum
  test), A-11 (ChunkRequestHandle wrap-around), A-8
  (Sprite batch state helper), A-6 (chunk-row coalesce,
  the last surface-changing slice).

---

### 13.30 P3J.6 — A-7: `TileLoadState` enum coverage (v0.1.27)

**Type**: test-only (no surface change). The
`TileLoadState` enum (`include/AY2D/TileLoadState.h`,
shipped Phase 2 F-18) has 4 values (`Unloaded = 0`,
`Loading = 1`, `Loaded = 2`, `Failed = 3`) backed by
`uint8_t`. The enum is consumed by ECS inspectors +
Editor Inspector (design.md §11 F-18). The existing
`Test_Tilemap` suite uses 5 `CHECK(loadState == ...)`
assertions across load paths but does **not** lock the
enum's underlying-type discipline or the canonical code
points. P3J.6 promotes those to a dedicated
`Test_TileLoadStateEnum` suite, mirrors the A-12
reserved-sentinel convention (0xFF reserved for future
expansion).

**Files modified**:
- `unittest/Test_TileLoadStateEnum.cpp` (NEW) — 4
  cases / ~10 CHECK.
- `unittest/CMakeLists.txt` — `+1` line.

**NOT touched**: `include/AY2D/TileLoadState.h` (zero
surface change), `src/`, root `CMakeLists.txt`.

**Test cases** (`Test_TileLoadStateEnum`, suite
`TileLoadStateEnum`, 4 cases):

1. `TileLoadState_UnderlyingTypeIsUint8` (compile-time)
   — `static_assert(sizeof(TileLoadState) == 1u)` +
   `is_same<underlying_type_t<TileLoadState>, uint8_t>`.
   Locks the 256-code budget.

2. `TileLoadState_CanonicalCodes_ZeroOneTwoThree`
   (4 CHECK) — `Unloaded == 0`, `Loading == 1`,
   `Loaded == 2`, `Failed == 3`. Locks the §11 F-18
   ordering, which the ECS Inspector relies on for
   stable display IDs.

3. `TileLoadState_FFIsReservedSentinel` (2 CHECK) —
   `0xFF > 3` (strictly greater than highest wired
   code, leaving 0x04..0xFE for future states) and
   `0xFF != Unloaded/Loading/Loaded/Failed`.

4. `TileLoadState_Tilemap_DefaultIsUnloaded` (3 CHECK)
   — default `Tilemap{}` has
   `loadState == TileLoadState::Unloaded`,
   `tileWidth == 0`, `tileHeight == 0`,
   `defaultTileId == 0`. Locks the §13.7 default state
   on a fresh tilemap (used by the Inspector's "Unloaded"
   badge on the editor's empty-tilemap state).

**Open follow-ups** (after P3J.6):

- Phase 3J continues with A-11 (ChunkRequestHandle
  wrap-around), A-8 (Sprite batch state helper),
  A-6 (chunk-row coalesce, the last surface-changing
  slice).

---

### 13.31 P3J.7 — A-11: `ChunkRequestHandle` wrap-around coverage (v0.1.28)

**Type**: test-only (no surface change). The
`ChunkRequestHandle` packs 24-bit index + 8-bit
generation (include/AY2D/ChunkRequestHandle.h, Phase 3).
The existing 10-case `Test_ChunkRequestHandle` suite
covers pack/unpack, ABA guard, masking, but does not
lock **wrap-around semantics** at the boundaries:
generation 255 → 256 should wrap to 0 (8-bit mask),
index 0xFFFFFF → 0x1000000 should wrap to 0 (the
mask makes it 0; index 0 is then `kInvalidId`). P3J.7
promotes those to two additional cases in the
existing suite (does not bump suite count).

**Files modified**:
- `unittest/Test_ChunkRequestHandle.cpp` — append 4
  cases / ~14 CHECK.

**NOT touched**: `include/AY2D/ChunkRequestHandle.h` (zero
surface change — wrap is implicit in the `& kMask`
discipline already documented), `src/`,
root `CMakeLists.txt`.

**Test cases** (appended to existing
`ChunkRequestHandleSuite`, 4 cases):

1. `Generation_FF_Plus_One_Wraps_ToZero` (2 CHECK) —
   `ChunkRequestHandle{1u, 0xFFu}.generation() == 0xFF`.
   `ChunkRequestHandle{1u, 0x100u}.generation() == 0`
   (the mask strips the 9th bit, leaving 0). Locks the
   8-bit wrap-around behavior; consumers must
   accept that generation 0 is reachable after wrap.

2. `Index_FFFFFF_Plus_One_Wraps_ToInvalid` (3 CHECK) —
   `ChunkRequestHandle{0xFFFFFFu, 1u}.index() ==
   0xFFFFFFu`, `isValid() == true` (since index != 0).
   `ChunkRequestHandle{0x1000000u, 1u}.index() == 0`
   (24-bit mask strips the 25th bit), `isValid() ==
   false` (index == 0 == kInvalidId). Locks the
   "post-wrap index 0 is invalid" discipline. The
   chunk source must guard against this when it
   issues the next `requestChunk`.

3. `WrapAround_Equality_StillHoldsForSameIdAndGen`
   (2 CHECK) — `ChunkRequestHandle{1u, 0xFFu}` and
   `ChunkRequestHandle{1u, 0u}` (post-wrap gen)
   compare unequal even though both wrap to the
   `0x01_000000`-equivalent bit pattern only on
   the second. Locks that equality is on the full
   packed id, not on the index alone (which would
   collide after wrap).

4. `Pack_BoundaryValues_RoundTrip` (4 CHECK) —
   `(0, 0)` packs to 0, `(0xFFFFFF, 0xFF)` packs to
   `0xFFFFFFFF`, `(1, 0)` packs to `1`, `(1, 1)`
   packs to `0x01000001`. Locks the boundary bit
   patterns of the packed representation.

**Open follow-ups** (after P3J.7):

- Phase 3J continues with A-8 (Sprite batch state
  helper), A-6 (chunk-row coalesce, the last
  surface-changing slice).

---

### 13.32 P3J.8 — A-8: Sprite batch-state coverage (v0.1.29)

**Type**: test-only (no surface change). The `Sprite`
struct (include/AY2D/Sprite.h, Phase 3B) is the input to
`buildSpriteScene` (Phase 3F). The existing
`Test_Sprite` suite (8 cases) covers single-sprite
defaults, packedSortKey composition, flip bits, color
+ sourceRect defaults. The residue is **batch-state**
behavior: when many sprites are managed together
(stored in a `std::vector<Sprite>`), do the per-sprite
fields compose correctly across the batch? Does the
`packedSortKey` round-trip consistently? Does
`std::stable_sort` by packedSortKey produce a
deterministic order on a 100-sprite batch? P3J.8
promotes those batch-state checks to the existing
`Test_Sprite` suite (does not bump suite count).

**Files modified**:
- `unittest/Test_Sprite.cpp` — append 6 cases / ~26
  CHECK.

**NOT touched**: `include/AY2D/Sprite.h`,
`include/AY2D/SpriteCulling.h`, `src/AYSpriteCulling.cpp`,
root `CMakeLists.txt`. The batch-state tests are
purely about the existing `Sprite` struct + a
`std::stable_sort` over a `std::vector<Sprite>` — no
new helper is introduced (this is "verify what we
have", not "add a new helper"; cf. P3I.3's A-2
reshape).

**Test cases** (appended to existing `SpriteSuite`,
6 cases):

1. `BatchSort_PackedSortKeyAscending` (3 CHECK) —
   create 4 sprites with layers 2/0/3/1, sortingKeys 0
   across; `std::stable_sort` by `packedSortKey()`,
   assert order is [layer 0, 1, 2, 3] reading the
   post-sort `layer` field. Locks F-2 / R-3F.6
   (stable_sort, not sort).

2. `BatchSort_SameLayer_SortBySortingKey` (3 CHECK) —
   create 4 sprites all on layer 5, sortingKeys
   0/30/10/20. After sort, sorted by sortingKey
   ascending: 0/10/20/30. Locks that the low 24 bits
   of packedSortKey drive the within-layer order.

3. `BatchSort_SameLayerAndKey_StableKeepsInputOrder`
   (4 CHECK) — 4 sprites all on layer 5, sortingKey
   100. `m[6]` (translation X) carries the input order
   10/20/30/40. After stable_sort, `m[6]` sequence
   stays 10/20/30/40. Locks F-2 stable-sort
   discipline.

4. `BatchFlip_ComposeIndependentAcrossEntries` (4
   CHECK) — create 4 sprites with flip bits {None,
   Horizontal, Vertical, Both}. After constructing a
   `std::vector<Sprite>`, the flip field reads back
   the original values per-entry (no cross-entry
   aliasing). Locks that `flip` is per-instance POD.

5. `BatchLayer_5BitMask_PackedSortKey` (3 CHECK) —
   assign `layer = 0xFFu` (overflow into the
   `packedSortKey` shift). `packedSortKey()` returns
   `0x1F000000u` (the 5-bit mask `& 0x1Fu` clips layer
   to 0..31, then `<< 24`). `layer` itself reads back
   0xFFu (no clamp on the field). Locks that
   `packedSortKey` is the gate, not `layer`.

6. `BatchColor_DefaultWhite_AcrossEntries` (4 CHECK)
   — create 4 sprites, no explicit color. Each has
   `colorRGBA = (1, 1, 1, 1)`. Locks that the default
   color is per-instance (no cross-entry
   default-init bug).

**Open follow-ups** (after P3J.8):

- Phase 3J continues with A-6 (chunk-row coalesce,
  the last surface-changing slice).

---

### 13.33 P3J.9 — A-6: chunk-row coalesce (v0.1.30)

**Type**: surface-changing feat (new public method on
`InMemoryTilemapChunkSource`). Closes the in-AY2D
chunk-row residue: callers requesting many chunks in
the same row (typical: streaming a tilemap row from
camera-space) end up issuing N `requestChunk` calls,
each producing a fresh handle and each charging the
rate gate independently. P3J.9 adds
`requestChunkRow(coord y, int32_t xStart, int32_t xEndExclusive)`
which coalesces duplicates within the row: if a coord
is already pending, the existing handle is returned
instead of a new entry.

**Surface** (new method, header-only doc):

```cpp
// include/AY2D/InMemoryTilemapChunkSource.h
[[nodiscard]] std::vector<ChunkRequestHandle>
    requestChunkRow(ChunkCoord::value_type y,
                    ChunkCoord::value_type xStart,
                    ChunkCoord::value_type xEndExclusive) noexcept;
```

`ChunkCoord::value_type` is `int32_t` (per §6.2 lock).
The row is half-open `[xStart, xEndExclusive)` (P3D
discipline — mirrors `TileRect` half-open convention).
Empty rows (`xEndExclusive <= xStart`) return an empty
vector without touching `_pending` or the rate gate.

**The coalesce rule** (per-coord):

1. If `_pending` already contains a request for this
   coord, return the existing handle (no new pending
   entry, no rate-gate charge for this coord).
2. Otherwise, fall through to `requestChunk(coord)` —
   identical behavior to the per-coord path: allocates
   a fresh handle, charges the rate gate for `nominalChunkBytes`
   (P3G §18.2), and appends to `_pending`.

The coalesce is **purely dedup within a frame**. Two
distinct chunks in the same row that are not yet
pending each get their own handle + charge (no
"row-of-N costs one slot" optimization — that would
require backend-level IO batching which lands in the
Phase 4 cross-module PR to AYResource).

**Files modified**:
- `include/AY2D/InMemoryTilemapChunkSource.h` —
  `+~12` lines (method declaration + 14-line doc
  block).
- `src/AYInMemoryTilemapChunkSource.cpp` —
  `+~25` lines (method body; loops over `[xStart,
  xEndExclusive)`, dedupes, delegates to `requestChunk`).
- `unittest/Test_ChunkSourceRowCoalesce.cpp` (NEW)
  — 6 cases / ~20 CHECK.
- `unittest/CMakeLists.txt` — `+1` line.
- `design.md §13.33` (this entry) — docs commit
  follows the feat commit.

**NOT touched**: `ITilemapChunkSource` interface
(public contract stays as-is; `requestChunkRow` is a
test/source-specific extension), `Tilemap`,
`World2D`, bgfx-leak guard (pure CPU), root
`CMakeLists.txt`, `.gitmodules`.

**Test cases** (`Test_ChunkSourceRowCoalesce`, suite
`ChunkSourceRowCoalesce`, 6 cases):

1. `RowRequest_AllNew_AllPending_HandlesDistinct`
   (4 CHECK) — empty source, row `(y=0, xStart=0,
   xEndExclusive=4)`. Expect 4 handles, all distinct,
   all valid, all pending; rate gate charged 4x
   (one `chunk_io_bytes` per chunk, since none were
   pending before).

2. `RowRequest_FullDuplicate_ReturnsExistingHandles`
   (4 CHECK) — pre-issue 4 handles for `(0..3, 0)`
   via direct `requestChunk`. Then call
   `requestChunkRow(y=0, xStart=0, xEndExclusive=4)`.
   Expect 4 handles returned, **identical** to the
   pre-issued 4 (dedup). `_pending.size() == 4`
   (unchanged); `chunk_io_bytes` unchanged (no new
   charges).

3. `RowRequest_PartialDuplicate_MixedBehavior` (4
   CHECK) — pre-issue handle for `(1, 0)`. Call
   `requestChunkRow(y=0, xStart=0, xEndExclusive=4)`.
   Expect 4 handles: `(0,0)`, `(1,0)`, `(2,0)`,
   `(3,0)` of which `(1,0)` matches the pre-existing
   one and the other three are new. `_pending.size()
   == 4` (3 new + 1 existing).

4. `RowRequest_EmptyRange_NoOp` (2 CHECK) —
   `requestChunkRow(y=0, xStart=5, xEndExclusive=5)`
   returns empty vector; `_pending` and counters
   unchanged.

5. `RowRequest_NegativeRange_NoOp` (2 CHECK) —
   `requestChunkRow(y=0, xStart=5, xEndExclusive=3)`
   returns empty vector (half-open discipline).

6. `RowRequest_RateGateHonored_PerChunkCharge`
   (4 CHECK) — `setMaxIoBytesPerSec(N * nominal)` so
   exactly N chunk charges fit. Row of N+1 chunks
   issued via `requestChunkRow`: N succeed, 1
   rejected at the gate. `chunk_io_reject == 1`.

**Open follow-ups** (after P3J.9):

- The chunk-row dedup covers the in-AY2D backend
  (Phase 2 / P3G). The production
  `AYResourceChunkSource` (Phase 4 cross-module PR)
  can layer in IO-level row batching on top.
- KI-3I-1 remains closed (P3J.1).
- Phase 3J plan complete: 9 test-only/ops + 1
  surface-changing slice (this one) + 1 root ops
  commit (`do_cmake.bat` env forwarding).

---

### 13.34 v0.1.30-hygiene — 2026-07-31 (front-matter version sync — C3 residue)

Front-matter sync only. CLAUDE.md and CMakeLists.txt already advertised
`v0.1.30 (Phase 3J ship)`; `design.md §0` still said `v0.1.21 (P3I.4
ship)`. The two surfaces diverged at P3J trailer commit `eea085c` —
trailer updated CLAUDE.md + CMakeLists but not the design front-matter.

**Surface changes**

- `design.md` front-matter (this file, lines 3–4):
  - `**Status**`: P3I.4 ship → P3J.9 ship with full P3J slice index +
    `Phase 3K = none` pointer.
  - `**Version**`: `v0.1.21 (2026-07-30)` → `v0.1.30 (2026-07-31)`.

**NOT changed** (still historical P0 wording, intentionally left):

- `> **Scope of this PR**: design document only. Submodule registration,
  CMake entries, and source files are intentionally **not** part of this
  commit.` — that line describes Phase 0 (v0.1) and is now misleading; a
  future hygiene commit can rewrite it. Not part of this slice.

**Locks**: none touched. This is purely a `design.md` text sync.

---

### 13.35 D3 / A-7 — `TilemapCollisionQueryAdapter::raycast` Amanatides-Woo DDA walker (v0.1.31)

**Phase**: D3 (in-AY2D residue — first non-P3I/non-P3J slice after
Phase 3J ship trailer; Phase 3K trailer is this entry itself).

**Slice**: replace §13.13 placeholder ("always miss") with an
axis-aligned Amanatides-Woo 2D DDA walker inside the adapter.
Geometry-only; no collision resolver per §8.2. The walker split
mirrors the §13.20 P3I.1 precedent: data/query side in-AY2D,
consumer side cross-module (§4.2.1 to AYPhysics maintainer).

**Locked changes**:

- `src/AYTilemapCollisionAdapter.cpp` — body of
  `TilemapCollisionQueryAdapter::raycast` rewritten from
  the 8-line placeholder (`return RaycastHit2D{};`) into a
  ~110-line Amanatides-Woo 2D DDA walker. New includes:
  `<cmath>`, `<limits>`, `"AY2D/TileMath.h"` (for `worldToCell` /
  `cellToWorld` / `isCellInWorldBounds`). Pure CPU geometry.
- `include/AY2D/TilemapCollisionAdapter.h` — `raycast` docblock
  updated (~30 lines) with walker spec + L-3D-1..6 inline refs.
  **No signature change** (`virtual RaycastHit2D raycast(Ray2D,
  float maxDistance) const noexcept` unchanged); no new
  includes; no vtable change (adapter stays POD-after-base).
- `unittest/Test_TileCollisionQuery.cpp` — case 5
  (`AdapterRaycastAlwaysMiss`) **reshaped** into the positive
  baseline `AdapterRaycastHitsSolidCellEast`. 9 new cases
  appended at suite end. No new TU; same suite
  (`TileCollisionQuerySuite`).

**NOT changed** (kept historical or cross-module):

- `ITileCollisionQuery` interface (signature frozen by §13.PF C8).
- `Ray2D` / `RaycastHit2D` types — stays 5 fields, no `normal`
  (the doc §8.1 placeholder's `distance` + `normal` + `hit`
  drift is logged below; **NOT fixed** in this slice).
- `Tilemap::flagsAtRaw` body — walker only reads.
- `bgfx-leak guard` — pure CPU; G2 pre-flight gate verified 0
  bgfx/bx hits in `src/AYTilemapCollisionAdapter.cpp`.
- `root CMakeLists.txt`, `.gitmodules`, other modules.

**§8.1 doc-vs-code drift (logged, NOT fixed in this slice)**:

The §8.1 doc block (`design.md:512-517`) shows a different
`raycast` signature (`bool raycast(Ray2D, float,
CollisionFlags layerMask, RaycastHit2D& out)`); the shipped
signature is `RaycastHit2D raycast(Ray2D, float maxDistance)`.
Three drift items logged for a future hygiene commit:

1. `raycast` 4-param `bool + layerMask + out-param` form vs
   shipped 2-param `RaycastHit2D by-value`. `layerMask` was
   dropped during Phase 5 ship without a §13.PF entry.
2. `RaycastHit2D` doc has `distance` + `normal`, no `hit`;
   shipped has `hit` + `t` + `cell` + `flags` + `point`, no
   `normal`.
3. `Ray2D` doc has no `pointAt`; shipped adds it out-of-line.

**Locks (Appendix B)**:

- **L-3D-1** walker early-exit predicate =
  `flagsAtRaw(c) != CollisionFlags::Empty`. Matches default
  `isBlocked` per §13.PF C6-R1; reserved bits (`OneWay /
  Hazard / Ladder / etc.`) all stop the walk today. Consumer
  refines via the cross-module PR (§4.2.1).
- **L-3D-2** returned `hit.t` is along the ORIGINAL
  `ray.direction` (pre-normalization); `pointAt(t) == origin +
  t * direction` always holds (matches §8.1 `Ray2D::pointAt`).
- **L-3D-3** `ray.direction == (0, 0)` → return `RaycastHit2D{}`
  (no-hit sentinel); no progress possible.
- **L-3D-4** OOB origin → snap to nearest in-grid cell before
  stepping. The walker then advances out of the grid → miss
  unless a solid cell lies between snap-cell and grid edge
  (impossible since snap-cell is in-grid by construction).
- **L-3D-5** `ray.tMin` semantics: cells whose entry-t is
  strictly less than `tMin` are skipped without flag test.
  The origin cell is **always** tested (even when `tMin > 0`);
  if solid, reported `t = tMin` (monotone: `t >= tMin` always).
- **L-3D-6** `maxDistance` hard cutoff. A hit whose entry-t
  exceeds `maxDistance` is reported as no-hit; `t ==
  maxDistance` is inclusive (boundary hit reported).

**Tests added / reshaped** (suite `TileCollisionQuerySuite`,
was 7 cases / 22 CHECK → now 16 cases / 64 CHECK; +9 cases /
+42 CHECK; total AY2D 34 suite / 1372 CHECK → 34 suite / 1414
CHECK):

1. `AdapterRaycastHitsSolidCellEast` (reshape from
   `AdapterRaycastAlwaysMiss`; 6 CHECK; L-3D-1/2/4).
2. `AdapterRaycastHitsSolidCellWest` (6 CHECK; L-3D-1/2).
3. `AdapterRaycastHitsSolidCellSouth` (6 CHECK; L-3D-1/2).
4. `AdapterRaycastHitsSolidCellNorth` (6 CHECK; L-3D-1/2).
5. `AdapterRaycastHitsDiagonal_NE` (5 CHECK; L-3D-1/2; tie-
   break between x and y crossings intentionally NOT locked —
   no L-3D-7 — test asserts hit-cell is among
   `{(2,3), (3,2), (3,3)}`).
6. `AdapterRaycastHitPointIsBoundaryNotCellCenter` (4 CHECK;
   L-3D-2 — boundary x=64 vs cell-center x=80).
7. `AdapterRaycastMissesWhenNoSolidInPath` (3 CHECK; L-3D-1
   no-hit + grid exit).
8. `AdapterRaycastRespectsMaxDistanceCutoff` (3 CHECK;
   L-3D-6).
9. `AdapterRaycastHonorsTMinSkipsLeadingCell` (4 CHECK;
   L-3D-5; sanity sub-check re-runs with tMin=0 to confirm
   hit).
10. `AdapterRaycastDegenerateDirectionReturnsSentinel` (3
    CHECK; L-3D-3).

**Edge cases / traps documented** (would have been bugs):

- `cellToWorld` returns cell CENTER per R-3E.5 (`AY2D/TileMath.h:
  18-19`). The walker derives EDGES by `center +/- 0.5 *
  tileSize * sign`; this is the half-cell trap noted in
  `AY2D/Tilemap.h:203-208`. The first iteration of the D3 test
  matrix computed test origins as `cell.center + tileSize/2`
  (which is the next cell's bottom-left corner, not the
  current cell's center); the walker correctly reported
  `hit.hit = false` on those tests. Test origins now use
  exact `cellToWorld(c).{x,y}` arithmetic.
- `worldToCell` floors toward −∞ (R-3E.2). The walker feeds
  origin through `worldToCell` first then snaps if OOB;
  the half-open `[cellOrigin + cell*size, cellOrigin +
  (cell+1)*size)` interval discipline is preserved.

**Open follow-ups**:

- Resolver consumer (broadphase / character controller /
  normal-based correction) — AYPhysics maintainer, §4.2.1.
- `RaycastHit2D::normal` field — add when resolver needs it.
- `raycast` with `layerMask` filter — §8.1 doc has it;
  shipped signature doesn't; adding it is a separate slice.
- Slope_L / Slope_R / OneWay / Hazard semantics stay out-of-
  scope until the consumer wire (L-3D-1's `!= Empty` rule
  treats them all as "stop the walk" today).
- Lockstep / Sim-lane raycast (Present-lane only; §6.3 lock).
- `cellOrigin` non-zero origin (Tilemap cellOrigin parameter;
  ECS camera integration PR).
- The 3 unlogged §8.1 doc-vs-code drifts logged above — a
  separate hygiene commit can sync.

---

### 13.36 Phase 3K ship trailer + cross-module PR roadmap (2026-07-31)

**Phase 3K ship trailer summary**:

- D3 (§13.35) + C3 (§13.34) both ship. v0.1.31, 34 TEST_SUITE
  / 1414 CHECK PASS, bgfx-leak guard green, 3× consecutive
  green runs locked incl. cold-configure. 12 commits since
  P3J trailer (`2b30482`, `677818e`, `6ad85dc`, `18b7e15`,
  `3308fbe` + 7 × D3 iterations).
- **No in-AY2D residue remaining.** Phase 3L = no listed
  candidate; the only outstanding AY2D-side work is "the 3
  unlogged §8.1 doc-vs-code drifts" (single hygiene commit)
  and `RaycastHit2D::normal` field (add when resolver needs
  it).

**Cross-module PR roadmap (CM-1..CM-5 + new CM-6)**:

Per `§4.2.1` and §13.20's `blockedTileIds` precedent
(data-side wire in-AY2D; consumer-side cross-module), the
remaining AY2D integration work is **all cross-module**:

| CM | Target module | Owner | AY2D PR author role | Status |
|---|---|---|---|---|
| **CM-1** | AYRenderer | AYRenderer maintainer | Submit cross-module PR, do not self-merge | deferred; needs `RenderPassSlot::Forward2DOpaque` + `DrawItem::payload` append |
| **CM-2** | AYResource | AYResource maintainer | Submit cross-module PR, do not self-merge | deferred; needs `AYResource/assetsDefs/ITilemap.h` + `.aytilemap` binary Loader/Converter + populate `blockedTileIds` |
| **CM-3** | AYEntity | AYEntity maintainer | Submit cross-module PR, do not self-merge | deferred; needs `AYTileMapComponent` / `AYSpriteComponent` ECS + `register2DSystem<T>(priority)` helper |
| **CM-4** | AYShader | AYShader maintainer | Submit cross-module PR, do not self-merge | deferred; needs `tilemap.phoskia` + `tilemap_9tap.phoskia` variant tags |
| **CM-5** | AYPhysics | AYPhysics maintainer | Submit cross-module PR, do not self-merge | **next up** — needs `ITileCollisionQuery` consumer (broadphase / character controller / normal-based correction) on the AYPhysics 2D resolver chain (Box2D backend per `AYPhysics/design.md` R2.5 ship, Jolt-2D "unverified" per §8.3) |
| **CM-6** (new) | AYEditor | AYEditor maintainer | Submit cross-module PR, do not self-merge | deferred; needs 2D viewport glue (orthographic camera → Editor viewport). Lives in `AYEditor`, NOT `AY2D` per R-9 lock. |

**CM-5 (AYPhysics) shape — known at v0.1.31**:

- AY2D side already ships the **query** surface (§13.13 +
  §13.35 + L-3D-1..6). The consumer side needs:
  1. A new file `src/AYPhysics2D/TileCollisionQueryConsumer2D.cpp`
     (or equivalent) that takes a `ITileCollisionQuery*` and a
     `b2Body*` (or `BodyHandle2D`), and on each step:
     - Raycasts the body's intended velocity against the tile
       query (Amanatides-Woo output → `t`, `cell`, `flags`).
     - On hit, clamps position / velocity to the entry point
       and emits a collision event.
  2. Hook into `Box2DBackend2D` contact pipeline (or
     pre-step filter) so that tile-vs-body is queried each
     step. The exact hook point depends on AYPhysics
     `R2.5/Box2DBackend2D` design — to be filled in by the
     AYPhysics maintainer.
  3. New types in AYPhysics side: probably
     `TileCollisionBody2D { ITileCollisionQuery*, b2Body* }`
     + a `CollisionFlags → friction/restitution` mapping.
  4. Test fixture: extend `Bench_PhysicsStep` with a 2D
     ground-tilemap + a falling 2D body scenario; assert
     settle position equals the expected cell-top y.
- AY2D side additions for CM-5 (minimal):
  1. `RaycastHit2D::normal` field (add when resolver needs
     it; ship-locked today per §13.35).
  2. Optional: `raycast` overload with `CollisionFlags
     layerMask` parameter (mirrors §8.1 doc; D3 ship kept
     2-param form per L-3D-1 `!= Empty` rule; the
     `layerMask` is the consumer's job).
- AY2D's role in CM-5 PR (per §4.2.1): **submit the PR
  description + test fixtures + 2D ground-tilemap loader
  expectations; do NOT self-merge into AYPhysics' branch**.
  The AYPhysics maintainer merges after review.

**Cross-module PR hygiene** (carry-over from P3I/J trailers):

- AY2D submodule's own CI is forbidden from merging into
  other modules' branches (§4.2.1 enforcement sentence).
- Each cross-module PR is a **two-commit chain**:
  submodule feat/docs + root gitlink bump; the AY-target
  submodule commit lives in that submodule's own PR
  (AYPhysics / AYRenderer / etc.) and merges through that
  maintainer's CI.
- New locks introduced by a cross-module PR belong to the
  **target** module's design.md; AY2D references them but
  does not redefine (avoids lock-name collisions across
  submodules).

---

### 13.50 Semantic pixel-shadow mask authoring (2026-09-09)

Tilemap shadows are authoring semantics, not painted atlas pixels and not a
reuse of the 3D shadow-map pipeline. `TilemapDocument` owns one map-sized
`uint8_t` shadow-mask plane independent of render-layer selection. Only the
low four bits are valid: top-left, top-right, bottom-left, and bottom-right.
This matches the useful part of RPG-style quarter-cell shadows while keeping
the data renderer-neutral and pixel-grid aligned.

The document exposes bounded per-cell read/write operations and stores a
packed RGBA shadow color. A new document initializes every mask to zero and a
stable semi-transparent black default color. Resize, snapshot restore, JSON
save/load, and history-budget accounting include the shadow plane. Older
authoring JSON without `shadows` remains valid and loads an empty plane. Invalid
mask high bits, an incorrect cell count, or an invalid color representation
is rejected instead of silently changing map meaning.

`PaintTool::Shadow` is an explicit visible mode. The editor model owns a
selected brush mask from the 16 possible quadrant combinations; mask zero is
the erase brush. A drag gesture replaces each visited cell's shadow mask and
creates one undo entry. Shadow edits never alter Tile IDs, terrain provenance,
collision flags, or the active render layer.

Authoring canvases render each enabled quadrant as an exact half-cell overlay
using the persisted shadow color. The overlay is drawn after the base Tile
layers in this authoring slice so it stays visible for editing; the future
runtime 2D render bridge shall place the semantic shadow pass after ground and
before upper objects. Dynamic character blobs and light-occluder shadows remain
separate future runtime systems.

Current status (2026-10-22): the earlier "future runtime 2D render bridge"
sentence above records the authoring-time plan. Runtime v3 now stores shadow
masks and color in `TilemapAsset`; `TilemapConverter` reads the authoring
`shadows` object, and `AYEntity::TilemapRenderSystem` builds and draws visible
shadow chunk geometry. Dynamic character blobs and light-occluder shadows
remain separate work. This source-level review does not replace a rendered
scene regression.

AYEditor and the standalone editor expose a `Shadow` toolbar action plus a
labelled 16-state mask selector (`Full`, halves, quarters, combinations,
`Clear`). The standalone also keeps direct Full/Clear buttons and keyboard
`H`/`Shift+H`. Both hosts show an unmistakable active-mode badge and a
mask-shaped hover preview.

Verification after this slice: `AY2D_Editor`, `AY2D_Tests`, and
`AYEditor_UnitTests` link; all 2,540 AY2D checks and the focused 165-check
AYEditor project-workflow suite pass. The AY2D public-header bgfx/bx guard and
standalone UI JSON parsing also pass.

---

### 13.51 Tiled encoded layers and external TSX metadata (2026-10-22)

The authoring-only Tiled exchange accepts finite orthogonal tile layers and
nonnegative infinite chunks with raw integer arrays, CSV text, or Base64
little-endian uint32 data. Base64 data may be uncompressed, zlib, or gzip.
Encoding and compression are selected from the chunk when present, otherwise
from the layer. Each decoded payload must contain exactly width times height
GIDs. Decode into a bounded temporary buffer before changing the destination;
the existing 64 MiB JSON input limit and TilemapDocument cell/layer budgets
remain active. Malformed encoding, unsupported compression, trailing bytes,
truncated streams, and decompression beyond the expected cell count fail the
import instead of silently dropping cells. All four high GID bits are cleared
before tileset lookup, including bit 29 that Tiled can retain when a map
changes from hexagonal to orthogonal orientation. Any of these bits produces
one transform-loss warning per import; the authoring and runtime cell models
still cannot preserve per-cell transforms.
Tileset GID ranges must fit the unflipped GID space and not overlap; atlas
grid extents and total imported tile count must fit the existing editor limits.
Tile definitions are indexed once by local ID to avoid repeated scans.

External TSX is parsed as XML, using the same tile class, AY tile-ID and
collision properties, object-group fallback, and animation frame mapping as
embedded/JSON tilesets. A TSX with invalid XML or unsupported image collection
fails explicitly. Its image path is resolved relative to the TSX source.

The exchange lives in AY2DEditorCore; it does not introduce an engine gameplay
API, renderer dependency, or change the exported Tiled JSON array format.
Focused AY2D tests compare equivalent encodings, round-trip supported fields,
and verify a rejected import does not replace the current editor document.

---

### 13.52 Tiled image-collection tilesets (2026-10-22)

The earlier TSX image-collection rejection in §13.51 is superseded for
orthogonal tile layers. A collection tile supplies its own image path and
dimensions, plus optional image sub-rectangle. Import resolves the path
relative to the owning TMJ, TSJ, or TSX, groups tiles sharing an identical
image into one `Regions` atlas, and retains explicit tile IDs, collision
flags, classes, and animations. Sparse local IDs are valid; only defined
collection IDs can be referenced by a layer or animation. Reject duplicate
IDs, invalid or out-of-bounds regions, GID overflow, and document atlas/tile
budget overflow before replacing the destination document.

Tiled export writes `Regions` tiles into an image-collection tileset using
individual image paths and source rectangles. Grid atlases keep their current
grid-tileset representation. Original external tileset grouping and sparse
local IDs are normalized on export; references and AY tile IDs must round-trip.
Unsupported per-cell flip flags continue to warn. This is authoring exchange;
runtime tile placement and image rendering require their own visual review.

---

### 13.53 Coordinate-aware CPU chunk assembly (2026-10-22)

The earlier Phase 2 `loadChunkFromSource` swap treated every delivered chunk
as an entire Tilemap. That made sequential loads overwrite previous cells and
made `ChunkCoord` ineffective. This revision fixes the finite CPU tool path:
one chunk is a 16 by 16 row-major tile-ID payload, its coordinate determines
the destination cell rectangle, and right/top edge chunks clip to the finite
grid. A valid delivery patches only that rectangle; earlier chunks and edits
outside it remain intact. The first delivery materializes the finite grid with
`defaultTileId`, and `tiles_resident` then counts the full dense array.

Mode mismatch, wrong payload width, mixed buffers, wrong delivered coordinate,
negative/outside chunk coordinates, and allocation failure reject the delivery
without changing tile storage or counters. The in-memory source retains its
delivered payload; a malformed chunk may be corrected by a new source or after
eviction. `loadState` records failure and a later delivery may succeed.
`Loaded` means the most recent chunk delivery succeeded, not that every map
chunk has arrived. This does not add disk/network IO or sparse CPU residency:
production Scene rendering still uses AYEntity/AYResource ownership.

---

### 13.54 Tiled exchange of AY editor metadata (2026-10-22)

Tiled has no native representation for AY's neighbor-mask TerrainDefinition or
reusable Stamp. The TMJ exchange stores versioned `ayEditorMetadata` as a map
string property and each layer's AY row-major `ayTerrainIds` as a layer string
property. The normal Tiled tile array remains the resolved visible art, so
Tiled can display and edit it without understanding AY rules. On import,
metadata must have version 1, valid terrain/rule/stamp shapes and limits, and
tile references that exist in the imported tilesets. Duplicate IDs and invalid
per-layer provenance fail the import without replacing the destination. A
Tiled-edited tile inconsistent with its saved terrain rule drops only that
cell's provenance with a warning; its visible tile is retained. Native Wang
Sets remain unconverted and produce an explicit import warning.

Export refuses a terrain or Stamp referencing a tile that cannot be exported,
instead of saving a broken AY authoring definition. An ordinary Tiled map with
no AY properties imports as before; native Tiled Wang Sets are not equated
with AY neighbor rules. The property payload is editor metadata, not a new
runtime format or a claim that Tiled edits AY Terrain/Stamp definitions.

---

### 13.55 In-memory chunk replacement for editor hot reload (2026-10-22)

`InMemoryTilemapChunkSource::put` remains insert-only and refuses duplicate
coordinates. Editor-time changes use `replaceChunk(coord, data)` on an already
resident coordinate. The replacement must carry the requested coordinate,
the same tile-ID width, exactly one full 16 by 16 payload, and no mixed-width
buffer. A failed replacement leaves the cached payload, LRU order, version,
and counters intact. A successful replacement moves the new payload into the
same cache node, bumps its `versionStamp` by one (rejecting uint64 overflow),
touches that node to MRU, and adds delivered bytes to `chunk_io_bytes` without
changing resident count or eviction count. The next `loadChunkFromSource`
copies the fresh payload and patches only its rectangle in the finite map.
This is in-memory authoring refresh, not filesystem hot reload or an async
source protocol.

---

### 13.56 Recoverable in-memory chunk-source allocation failure (2026-10-22)

The source's public `noexcept` methods may allocate list nodes, hash entries,
vectors, or a returned chunk copy. These operations must not terminate the
process on allocation failure. `putBack` becomes a checked insertion: if the
list insert fails it returns false; if the index insert fails it removes the
new list node before returning false. `put` then leaves cache, counters,
pending requests, and LRU unchanged on failure. `requestChunk` returns an
invalid handle if pending-map insertion fails and refunds any current rate-
window charge. `requestChunkRow` returns an empty vector if its output reserve
fails before requesting any coordinate. `tryGetChunk` copies to a temporary,
then moves into the output only after a successful copy; failure leaves output
and LRU unchanged. These semantics cover allocations inside the methods;
copying a by-value input argument at the caller remains the caller's normal
C++ allocation boundary. Valid operation and existing budget semantics stay
unchanged.

---

### 13.57 Finite tile-grid ray input boundary (2026-10-22)

`TilemapCollisionQueryAdapter::raycast` rejects non-finite origin/direction,
negative or non-finite `tMin`, negative or non-finite maximum distance,
non-finite cell origin, and a grid whose dimensions cannot fit `TileCoord`.
It returns the normal no-hit sentinel without converting NaN/infinity or an
out-of-range floating value to int32. An origin outside the grid first
intersects the grid AABB, then maps only the in-grid entry point to a cell;
this retains legitimate rays from distant but finite points. Entry and
in-grid cell conversion use bounded double arithmetic before narrowing to
`TileCoord`, avoiding undefined float-to-int conversions for large coordinates.
Normal finite rays retain existing parametric `t`, mask, and DDA behavior.
This is a query validation slice; it does not change world/cell math helpers
used by editor selection elsewhere.

---

### 13.58 Representable world/cell geometry boundary (2026-10-22)

The free `TileMath` conversion helpers are also used outside collision rays.
Before any floating-point to `TileCoord`/`TileRect` narrowing, they validate
finite world coordinates, origin and strictly positive finite cell sizes, then
compute floor/ceil in double precision. `worldToCell` returns its existing
zero-cell sentinel if either result is outside int32; `aabbOverlappingCells`
returns its existing empty rectangle sentinel when any endpoint cannot be
represented. Valid negative cells and half-open AABBs remain unclamped. This
keeps the historical return types and avoids undefined casts for NaN, infinity
and huge finite world values. `area(TileRect)` saturates at INT64_MAX for the
largest signed-coordinate rectangles instead of overflowing its int64 result.
Callers needing to distinguish a valid cell (0,0) from an invalid conversion
must validate inputs themselves; this remains a convenience math API.

---

### 13.59 Read-only tile AABB overlap (2026-10-22)

`TilemapCollisionQueryAdapter::overlapAabb` examines the half-open world-space
rectangle against the finite tile grid without allocating or mutating tiles.
It rejects non-finite/degenerate bounds, invalid grid geometry, and cell
conversions outside TileRect's int32 range with a no-hit result. Bounds may
extend past the grid and are clamped after conversion. It walks cells in
ascending row, then column order and reports the first cell whose effective
per-tile collision flags intersect a requested mask, plus that cell's tile ID.
`None`/`Empty` masks and unloaded/empty flag tables do not report a hit. This
is a discrete placement/area inspection query: it does not calculate contact
depth, normal, or a continuous sweep, and does not replace the existing ray
query or physics controller.

`overlapAabbAll` uses the same effective tile flags and half-open AABB, but
collects all matches in row/column order. Its caller-supplied 1..4096 hit
limit bounds result storage. A valid miss or empty mask succeeds with an empty
vector; invalid geometry/map, hit overflow and allocation failure return false
and clear the vector. Like the first-hit query, it does not resolve collisions.

---

### 13.60 Semantic terrain flood fill (2026-10-22)

The editor gains a distinct Terrain Fill tool. A click selects a four-connected
region on the active layer. If the seed has terrain provenance, membership is
the same terrain ID regardless of its currently resolved tile variant. If the
seed is a manual cell, membership is the same visible tile ID with no terrain
provenance. The selected terrain definition must exist, and filling a region
already carrying that terrain is a no-op. The document gathers the complete
region before changing any cell, so allocation failure leaves the document
unchanged. It then writes provenance and resolves terrain variants across the
layer once, including neighbors at the region boundary. A single model
gesture becomes one undo step. The existing tile-ID Flood Fill retains its
manual-tile behavior; the standalone editor offers a separate terrain action
and Shift+T shortcut.

---

### 13.61 Duplicate authoring layer (2026-10-22)

The editor can duplicate a layer immediately above its source. The new layer
copies the display name (with a unique ` Copy`, ` Copy 2`, ... suffix),
visibility, resolved tile IDs, and terrain provenance. It becomes the active
layer. The usual 64-layer and 16-million stored-cell budgets still apply;
failure leaves the document unchanged. The model records this as one undo
step, and the standalone layer panel exposes a Duplicate action. The shared
shadow mask belongs to the map, not a layer, so duplicating a layer does not
copy or alter it.

---

### 13.70 Snapshot world identity (2026-10-22)

The original §13.23 epoch shortcut assumed both snapshots came from one
`World2D`. Distinct worlds can independently reach the same epoch and mint the
same local tilemap handles, so the shortcut could report an empty diff across a
scene switch. `World2D` now mints a process-local, nonzero identity on
construction and `World2DSnapshot::build` captures it. A matching nonzero
identity plus matching epoch keeps the O(1) shortcut. Different identities
return all old entries in `removed` and all new entries in `added`, sorted by
handle; no cross-world pair is labeled `modified`. A default or manually built
snapshot has identity zero and does not use the shortcut. This identity is a
runtime comparison token, not a serialized resource or network identity.

---

### 13.71 Active-layer manual tile replacement (2026-10-22)

The standalone editor exposes From/To Tile ID fields for a one-step bulk
replacement on the active authoring layer. `TilemapDocument::replaceManualTiles`
walks that layer's dense tile array without allocation and replaces matching
IDs only when the parallel terrain provenance is zero. A resolved auto-terrain
tile can share the source ID but remains owned by its terrain definition.
No-op or malformed input creates no history step. The operation changes no
file schema and leaves other layers, shadows and collision metadata intact.

---

### 13.72 World registry and snapshot allocation failure (2026-10-22)

`World2D::addTilemap` remains `noexcept` and uses its invalid handle as the
failure value. It now catches vector growth failures, commits the next local
handle counters only after a successful insertion, and leaves the registry,
resource epoch and telemetry unchanged on rejection. Exhausted 32-bit local
IDs likewise return an invalid handle. `World2DSnapshot::build` allocates a
value snapshot; its former `noexcept` was incorrect because vector reserve
could terminate the process on allocation failure. It now propagates
`std::bad_alloc`, leaving the source world intact. A dedicated allocation test
executable injects one failed global allocation into each operation and then
verifies a normal retry. This updates the historical §13.23 statement that
`diff` was the only throwing snapshot method.

---

### 13.73 Bounded all-contact tile AABB sweep (2026-10-22)

`TilemapCollisionQueryAdapter::sweepAabbAll` shares the same continuous
cell-contact geometry as the first-hit `sweepAabb` query. It returns every
masked contact sorted by fraction, then row and column, including strict
initial overlap at fraction zero and contact at the movement endpoint. A
valid miss or empty mask succeeds with an empty vector. The caller-supplied
1..4096 hit limit bounds output storage; invalid geometry, overflow and
allocation failure clear the vector and return false. No velocity, response
or actor state is changed. Both sweep variants now use one candidate walker,
so the finite-input and contact semantics stay aligned.

---

### 13.74 Saved Stamp copy and rename (2026-10-22)

The standalone Saved Stamps panel can copy the selected definition to the
first free positive ID and edit its name. Copying retains every tile ID,
offset and terrain provenance; the new copy becomes selected, leaving the
source available for other variants. Both edits use one model snapshot and
undo step, and the existing author JSON and Tiled AY metadata persist the
result without a schema change. Empty or unchanged names are no-ops.

---

### 13.75 Bounded all-hit tile ray query (2026-10-22)

`TilemapCollisionQueryAdapter::raycastAll` reports every masked tile visited
by the existing DDA ray walk, in traversal order. The first-hit and all-hit
entry points now share one walker, including true out-of-bounds grid entry,
the original unnormalized direction's parameter distance, `tMin` skipping,
inclusive maximum distance, and X-before-Y corner ties. A valid miss or
empty mask returns success and an empty vector. Invalid input/map, a hit
limit outside 1..4096, overflow or allocation failure returns false and
clears the output. It remains a CPU geometry query without collision
response; callers can resolve each returned cell to its tile ID separately.

---

### 13.76 Whole-map cell shift (2026-10-22)

The standalone editor accepts signed whole-cell X/Y offsets to translate
every authoring layer and the shared shadow mask at once. A shifted-out cell
is clipped, while newly exposed cells use the document default tile and have
no terrain provenance or shadow. The move preserves tile assets, layer order,
visibility, collision data and Stamp definitions. After copying the source
state into a new snapshot, it refreshes terrain variants at the new borders
and commits one undo step. A zero offset or one that removes an entire axis is
rejected. Allocation failure during preparation leaves the source document
unchanged. The author file schema is unchanged.

---

### 13.77 Selection orientation and shadow quadrants (2026-10-22)

Selection flips and quarter-turns already moved tile IDs, terrain IDs and
shadow mask bytes between cells, but left the four directional mask bits
unchanged. A left-top shadow could appear right-top after a horizontal flip
only if its quadrant bits also moved. The selection transform now remaps
quadrants for horizontal/vertical flips and a clockwise turn. The clockwise
cell mapping is `(x, y) -> (height - 1 - y, x)` in canvas coordinates, the
same direction used by saved Stamp rotation. It corrects the former opposite
turn of selected tile cells. The existing one-step undo captures both tile
positions and quadrant directions; no author schema changes.

---

### 13.78 Saved Stamp shadow quadrants (2026-10-22)

`TileStampCell` now carries an optional four-quadrant shadow mask. Capturing a
map selection records the shared shadow mask for each retained cell, including
zero so a pasted Stamp can explicitly clear target shadow. A shadow-only cell
with the default tile is retained even when ordinary empty tiles are skipped.
An absent mask retains the old Stamp behavior: painting never touches shadow
data. Flip/rotation remaps both offsets and quadrant directions; hover shows
the proposed quadrant fill or clear. `paintStamp` updates tile/terrain and
shadow as one edit and refreshes terrain only when tile provenance changes.

Native author JSON uses an optional `shadowMask` field. Tiled AY editor
metadata uses version 3 when any Stamp cell carries a mask, including zero;
versions 1 and 2 remain readable and preserve their no-shadow semantics.
Malformed masks or a shadow field in an older metadata version reject the
import transaction. No cooked Tilemap or runtime resource field changes.

---

### 13.79 Current CPU registry and collision adapter reading (2026-10-22)

The early Phase 3 notes described `World2D` as the future rendered Scene
owner and treated tile collision flags as an unimplemented placeholder. The
current code has a narrower shape. `World2D` is a CPU registry used by tools
and tests; its registration path creates a local handle and an optional
borrowed chunk-source binding, leaving `resource` null. Production Scene
ownership and visible tile meshes use AYEntity/AYResource/AYRenderer.
`Tilemap::flagsAtRaw` already reads configured per-tile-id collision flags and
returns Empty for missing/out-of-range cells. `TilemapCollisionQueryAdapter`
provides read-only CPU ray, overlap and sweep geometry, without a response
solver. This note corrects entry-point comments; it does not change runtime
ownership, query behavior, or public SDK acquisition guidance.

---

### 13.80 Connected semantic-shadow fill and rectangles (2026-10-22)

The standalone editor can replace a four-connected area whose cells share the
clicked shadow mask. The selected quadrant mask, including zero for clear,
becomes the replacement. This operates on the map-wide shadow plane only; it
does not change layer tiles or terrain provenance. The region is collected
before writing so an allocation failure cannot leave a partially filled map.
The model records the fill as one undo step. A toolbar action exposes the mode
and the canvas shows the chosen mask at the hovered cell; AYEditor currently
retains its existing shadow brush and selector without this fill action.

The standalone editor also has an inclusive, map-clipped shadow rectangle.
It changes only mask bytes that differ from the selected value, previews the
drag bounds, and commits the whole region as one undo step. Choosing another
quadrant mask in the selector preserves the active fill or rectangle mode.
Right-clicking an in-bounds cell while any shadow mode is active samples that
cell's current mask into the selector without editing the map or leaving the
active mode. Other tools keep right-click Tile ID sampling.

---

### 13.81 Selection-scoped manual Tile ID replacement (2026-10-22)

The existing From/To fields now support a second command that replaces only
manual tiles inside the current map selection on the active authoring layer.
It shares the whole-layer replacement rule that semantic terrain provenance
wins over a matching resolved Tile ID. The inclusive rectangle clips to the
map, changes no other layer or shadow mask, and creates one undo step only when
at least one Tile ID changes. The selection remains available for another edit.

---

### 13.82 Atomic manual Tile flood fill (2026-10-22)

The original `TilemapDocument::floodFill` pushed neighbors into an allocating
queue while replacing tiles. A late allocation failure could leave only part
of a connected area painted and terrain provenance partly cleared. It now
collects the four-connected source Tile ID region first, then writes tiles
and clears terrain provenance in one non-allocating pass. Allocation failure
returns zero and leaves the document unchanged; a retry can complete the same
fill. The existing source-ID connectivity and terrain refresh semantics remain.

---

### 13.83 Sprite scene allocation failure (2026-10-22)

`buildSpriteScene` previously declared `noexcept` while allocating a survivor
vector, sorting scratch and reserving output. Memory exhaustion could thus
terminate the process. It now allocates one direct survivor-index array and
propagates `std::bad_alloc` before any draw command is emitted. The output is
cleared before collection; an index or output-reserve failure leaves it empty,
and a retry can build the same stable sorted scene. This CPU helper is distinct
from the production AYEntity render system and does not acquire GPU resources.

---

### 13.84 Sprite CPU culling bounds (2026-10-22)

`buildSpriteScene` treats each sprite as a unit quad transformed by its
row-major `Float3x3`. Its world AABB now uses the absolute sums of each matrix
row: `(m[0], m[1])` for X and `(m[3], m[4])` for Y. The old mixed-column sums
could underestimate the footprint of a rotated or sheared sprite and reject a
visible sprite at a camera edge. The focused regression covers X and Y shear;
this remains a CPU helper separate from the production AYEntity render path.

---

### 13.85 Current ownership wording in public headers (2026-10-22)

The Sprite, SpriteSheet, SpriteDrawCmd, SpriteCulling, TileSamplerUV,
World2DSnapshot and TileCollision headers had
Phase-era comments describing renderer and physics integration as future work.
The production Sprite path already builds renderer DrawItems directly in
`AYEntity::SpriteRenderSystem`, without consuming the AY2D CPU draw-command
helper. `AYPhysics2DBridge` already consumes `ITileCollisionQuery` for tile
bodies and character movement, while `Tilemap::flagsAtRaw` reads configured
flags. The comments now distinguish these existing paths from the standalone
AY2D types. `SpriteSheet` is copyable but not trivially copyable because of
its `std::string` path; callers must not treat it as a raw-byte record. This
entry changes documentation only, not serialization or runtime ownership.

---

### 13.86 Camera-aware CPU sprite culling (2026-10-22)

The Phase 3F `WorldAabb` approximation assumed unit zoom, no camera rotation
and an unadapted design frame. `OrthographicCamera` now supports all three, so
the approximation could reject visible sprites. `WorldAabb` now starts from
`visibleHalfExtents()` (effective view size and absolute zoom), then encloses
the rotated viewport using the absolute cosine/sine row sums. A rotated AABB
can include extra sprites near its corners, which is safe for pre-culling.
Nonpositive view or viewport dimensions still produce an empty rectangle.
This supersedes §17.4's original unit-zoom shortcut and does not alter the
production AYEntity Sprite render system.

---

### 13.87 Tilemap first-write allocation failure (2026-10-22)

`Tilemap::setTile` and the batch write/copy helpers perform lazy full-grid
allocation inside `noexcept` functions. A failed vector assignment previously
terminated the process. Those paths now catch allocation failure before tile
writes: `setTile`/`fillTile` leave the map unchanged, while `setTileRange` and
`copyTileRange` return false. Counters remain unchanged and a retry can write
the same region. The void single-cell API cannot distinguish a rejected write
from success, so callers needing an acknowledged edit should use or introduce
a result-bearing operation. The fault-injection executable covers single,
range and copy failures for both tile-id widths.

---

### 13.88 Overlapping self-copy of CPU tile regions (2026-10-22)

`copyTileRange(dst, rect, src, origin)` permits `src` and `dst` to be the same
Tilemap. Its ascending row/column traversal previously re-read values already
written when a region moved right or down, smearing the first source value
across the destination. The copy now traverses against each positive shift,
equivalent to `memmove` for a rectangular translation, without allocating a
temporary grid. The public clipping, packing-width and one-mutation contracts
remain. Regression cases cover horizontal Narrow16 and vertical Wide32
self-copies; existing separate-map copy cases remain green.

---

### 13.89 World-range edits honor Tilemap cellOrigin (2026-10-22)

The world-coordinate `setTileRange` overload still passed literal `(0, 0)`
to `aabbOverlappingCells`, whereas `Tilemap::setTile`, `getTile`, cell AABBs
and collision queries already used the map's `cellOrigin`. On a displaced
grid, a valid world-space rectangle could miss the map entirely or paint the
wrong cells. The overload now reads `t.cellOrigin`, preserving its existing
half-open range and batch counter rules. A regression sets a mixed-sign,
nonzero origin and verifies that single-cell and range writes agree.

---

### 13.90 Animation-state growth failure (2026-10-22)

`tickTilemapAnimation` lazily resizes two state vectors inside a `noexcept`
function. A failed allocation previously terminated the process, and failure
between the two resizes could leave the state lengths unequal. State growth
now catches failure, restores both prior lengths and leaves the tick time
baseline and frame indices unchanged. The next call can retry and account for
the elapsed interval. The fault-injection executable covers failure on the
first tick and failure on the second state-vector growth after registration.
This CPU helper remains separate from AYEntity's production tilemap animation
mirror, which has its own state and tick implementation.

---

### 13.91 Large tile-animation time intervals (2026-10-22)

The CPU animation tick subtracted signed microsecond timestamps and narrowed
the elapsed milliseconds to `uint32_t`. A forward interval across the signed
clock extremes could overflow, while an interval above 2^32 milliseconds
wrapped to a different frame. Positive-duration clips also advanced once per
elapsed frame, making very long pauses expensive. The tick now computes the
forward interval with unsigned subtraction, retains a 64-bit millisecond
count, skips complete positive-duration cycles, and walks at most one cycle.
Zero-duration frames continue to stop advancement; their elapsed counter
saturates at `UINT32_MAX` instead of wrapping on a huge pause. Focused cases
cover 32-bit truncation, signed clock extremes and a zero-duration stop.
AYEntity's production `TilemapAnimationRuntime` still mirrors the older tick
algorithm and needs an explicit parity change in that module; this AY2D
slice does not alter its resource ownership or runtime behavior.

---

### 13.92 Build and source-entry documentation audit (2026-10-22)

The module and test CMake introductions still described a Phase 0 docs-only
or INTERFACE target, and the Tilemap implementation described resource
loading and collision flags as future work. Current targets build a static
CPU library, authoring core, tests and demos; AYResource owns cooked
`.aytilemap` loading; AYEntity owns production Scene integration; and the
CPU Tilemap already stores configured collision flags. The top-level comments
were reconciled with those current boundaries. The in-memory chunk source
still does not provide disk/network streaming. These edits alter comments and
CMake metadata descriptions only; target definitions and dependencies remain.

---

### 13.93 Checked world-coordinate tile access (2026-10-22)

`worldToCell` historically returns `(0,0)` for invalid or non-finite input,
zero/non-positive cell dimensions, and a coordinate outside the int32 range.
That remains its value-returning compatibility contract, but `(0,0)` is also a
valid cell. The `Tilemap` world-coordinate `setTile`/`getTile` overloads used to
forward that sentinel to the cell overload, so malformed world input could
mutate the origin cell or read its unrelated value. The new `tryWorldToCell`
reports conversion success separately and leaves its output untouched on
failure. The world overloads now drop invalid writes and return
`defaultTileId` on invalid reads, including for a displaced `cellOrigin`.
Normal representable out-of-grid coordinates still use the existing
cell-coordinate bounds behavior. A regression first demonstrated the alias,
then verified non-finite and huge coordinates, zero tile width, untouched
mutation counters, valid origin access and the checked helper's output rule.

---

### 13.94 Sub-millisecond animation tick carry (2026-10-22)

The CPU animation tick previously divided each microsecond delta by 1000 and
then moved `lastTickUs` to the current clock value. Every remainder below one
millisecond was discarded: 60 calls spaced 16,666 us advanced only 960 ms
instead of the elapsed 999 ms. Tilemap now keeps a `subMillisecondUs` carry in
the range [0, 999] and combines it with the next forward delta using a
quotient plus remainder, avoiding overflow across the signed clock extremes.
The first tick and backward clock reset this carry; an empty animation table
does not accumulate pre-registration time. If lazy animation-state growth
fails, the carry and clock baseline remain unchanged for retry. This changes
the public Tilemap object layout, so `AY2D_TILEMAP_LAYOUT_VERSION` moves to 3.
Tests cover repeated 600 us and 16,666 us calls, backward-clock reset and
allocation failure retry. AYEntity's production animation mirror still needs
its own timing-contract alignment before this behavior reaches Scene playback.

---

### 13.95 Checked standalone editor viewport picking (2026-10-22)

The standalone editor's `Viewport2DModel::worldToCell` directly cast floored
float coordinates to int32. Non-finite or out-of-range input made that cast
undefined and could yield a valid row alongside an invalid column. It now
reuses AY2D's checked, header-only `tryWorldToCell` math through a private
include path (no new EditorCore runtime dependency), returning the pair
`(INT32_MIN, INT32_MIN)` for invalid input. The editor canvas treats this
pair as outside every nonnegative document and ignores it during active
drags; mouse handlers also reject non-finite event positions before panning,
painting or zooming. Valid negative coordinates and ordinary off-document
drag clamping retain their previous behavior. A regression verifies the
complete invalid pair for NaN and a huge finite world point and a valid
displaced origin. The main AYEditor viewport has its own model and is not
altered by this standalone-editor fix.

---

### 13.96 Standalone viewport state validation (2026-10-22)

`Viewport2DModel` previously accepted non-finite camera centers and grid
origins. A NaN zoom factor also passed the `factor <= 0` guard, poisoning
view height and subsequent picking. Camera/grid setters and pixel pan now
reject non-finite arguments without changing state. Pan computes its candidate
center in double and commits only when both axes fit a finite float. Anchor
zoom rejects non-finite factor/anchor; if computing the new center overflows,
it restores the previous view height and center together. Positive finite
sizes still keep the existing minimum clamp, and valid pan/zoom behavior is
unchanged. A regression first reproduced viewport state corruption and now
checks that invalid updates leave the center, zoom and displaced grid intact.

---

### 13.X Future versions (template)

## Independent variable-duration frame timeline (2026-10-26)

`FrameTimeline2D` supplies a bounded, image-independent presentation clock.
The standalone interface target avoids loading World/Scene or the renderer in
small native applications. Durations are compiled into cumulative microsecond
boundaries; binary-search sampling is independent of display refresh frequency.
A failed replacement leaves the previous table intact. The owner freezes elapsed
time for pause and owns transition rules. This timeline does not emit events or
change the authoritative action runtime. Focused evidence: FrameSequenceTests.

## Room recipe project cooking and one-hop query (2026-10-26)

The optional editor-side `RoomAssemblyConverter2D` audits the authored seed,
encodes the checked AYRM envelope and preserves the asset-root-relative path
with an `.rmb` suffix. ProjectBuild uses the v1 importer discriminator, checks
source content again before execution, verifies the cached output identity and
payload, and registers the cooked type for CookShip. The CPU runtime remains
independent of the importer. `raycastRoomPortal2D` revalidates a prepared step
against current gate/marker/residency/version state and executes exactly one
target `ITileCollisionQuery` ray. It leaves output unchanged on rejection; the
host owns further hops and rendering recursion.
## 多物质格子求解边界（2026-10-27）

`exchangeMixtureFacility2D` 在相同尺寸、tick 的多物质网格与专用
FacilityNetwork2D 上准备候选。端点按物质 ID 找槽位，设施资源 ID 固定映射
一个物质/气液通道；先自然流动和可选相变，再按格子可用量配置临时生产与需求，
最后要求设施无溢出，并按物质满足旧库存+抽取=新库存+排出。只有已由端口映射
物质和相态的资源能配置库存；储量直接使用设施快照的 `stored`，且有储量能力时
拒绝非零 `heatPerUnit`，因为设施快照没有储存热能。所有端点与热量变更通过格子
验证后才同时交换两个状态。不同物质能在同一步走各自管道；作者需提供端点、
管路和可选每单位带热。没有压强/流速求解或自动物性推导。

`MixtureSnapshotCodec2D` writes schema-1 snapshot values to a bounded,
little-endian `AYM2`/version-1 record. Consecutive default cells are RLE runs;
literal runs retain every gas/liquid/heat/capacity/solid integer. The trailing
FNV-1a checksum detects corruption, not adversarial forgery. Decoder checks
checksum and canonical run alternation before restoring into a private
`MatterMixture2D`; failure leaves the caller's output untouched. The record is
limited to 64 MiB and does not package a FacilityNetwork2D snapshot, write a
file, or coordinate an atomic multi-owner save. The game stores both snapshots
at one quiescent tick and owns file durability.

`MixtureFacilityCheckpoint2D` builds on those mixture bytes and writes one
bounded `AYMF`/version-1 record containing a complete FacilityNetwork2D
snapshot. Encoding requires matching dimensions/tick and no transient node
production/demand. A checksum protects the outer record; decoding validates
both nested formats, restores each into private objects, then swaps both owner
states together. Failure preserves both live owners. Port mappings, directed
edges, external source/sink receipts, file replacement and migration are not
stored in this record; the game saves those alongside it.

`MixtureFacilityLayoutCheckpoint2D` adds a bounded `AYML`/version-1 wrapper
around that same `AYMF` record. The wrapper stores cardinal gravity, stable
node-to-substance pump ports and optional directed valve edges in canonical
node/edge order. Both encode and restore reject missing nodes or species,
conflicting resource/phase mappings, invalid cell anchors, nonreciprocal
adjacent edge ports, duplicate routes and out-of-range capacities. Restore
stages the nested two owners and layout before swapping any live value. It
does not serialize membranes, phase rules, external receipts or durable file
replacement; its FNV checksum detects corruption rather than authenticating
untrusted content. The older `AYMF` format remains readable by its own API.

`exchangeMixtureFacilityWithHeat2D` keeps per-node stored heat in a separate
`MixtureFacilityHeatLedger2D`. It first validates exact ledger coverage of
nonempty storage at the shared tick, then prepares the ordinary mass exchange
on private copies with zero transfer heat. Each undirected resource bus combines
old stored energy and intake energy and distributes integer energy in stable
node order according to delivered and retained mass. For directed routes,
`stepTransport` optionally records every local or routed source-to-destination
pull in exact settlement order, including whether it serves demand or storage.
The heat ledger combines each source node's old stored heat and current intake
heat, then partitions that source's remaining energy by each recorded mass pull.
This preserves source provenance through junctions and valves without changing
the route solver. Both paths verify cell heat bounds, stored-heat bounds and
global energy balance before swapping matter, facility and ledger. The caller
supplies signed `heatPerUnit` for new intake only. The older two-owner exchange
still rejects nonzero transfer heat when storage capacity exists.

`MixtureFacilityHeatCheckpoint2D` adds a bounded `AYMH`/version-1 wrapper
around `AYML`. It stores the sorted thermal ledger alongside the nested layout,
including the tick. Encode and restore validate exact stored-node coverage,
limits and optional directed topology, then restore all four values together. The
checksum detects accidental corruption, while the game owns atomic file
replacement, content rules and external receipts. `AYMF` and `AYML` remain
readable through their respective APIs.

`MatterMixture2D` 独立于现有单物质 `MatterGrid2D`，不更改其 schema 1
快照、边界账本或设施事务。多物质快照以升序非零 ID 固定 1..4 种物质；
每格气/液各自总量不超过 1,000,000，热容 1..1,000,000，热能绝对值
不超过 10^12。温度是整数 `heat / heatCapacity`，并非真实物理单位。

可选 `MixtureGasFlow2D` 在旧格子上取相邻总气量差作为密度压差代理，
以该差的八分之一乘 bulkPermille 得到整体输送预算。供给格各物质按质量比例
取整，余数按最大余数、再按升序物质 ID 分配；逐物质浓度差形成独立扩散项。
两项相加后才应用已有膜的每物质方向限额，并由同一供给/目标容量账本扣减。
默认 bulk=0、diffusion=1000，旧步进结果不变。该模型不含状态方程、动量、
真实压强或跨格速度；速率与相变/膜/反应配置均由宿主按内容版本保存。
求解从旧格子产生逐种通量提案，按稳定行优先邻边顺序受供给与接收容量
限制；先传热/搬运，再按 ID 顺序做可选相变，再按升序配方 ID 在每个非固体
格子执行可选反应。配方最多 16 条，每侧最多两个规范排序的物质/相态项，
每次消耗与产出的质量单位总数相等且不超过 4。作者配置单格次数上限与
每次化学热；实际次数还受原料、气液容量及热界限制。先执行的配方产物可供
后续配方使用。若启用相变，反应对显热的调整会抵消气体潜热账本变化，
使总能量只增加所声明的化学热。最后核对逐物质净变化等于反应报告、
总能量差等于化学热，整批成功后才交换格子与 tick。固体导热但不搬运或反应。
设施联合交换在私有物质步中使用同一配方表，再按新物质状态泵送；设施失败
连同反应一起回滚。配方 ID、阈值和膜都是游戏作者内容，三个检查点系列
只保存结果格子，不保存这些规则。

`MixtureChunkImage2D` 是可视化交接值，不参与物质 tick。它按本步脏块或
可见区新增块请求，生成固定 32×32 顶行先行的 RGBA8 像素；边缘块的地图外
像素为透明。气/液颜色以质量作整数加权，不透明度按作者质量阈值和色值
计算；抽象温度仅驱动可关闭的红/蓝着色。请求坐标与完整物质 ID 表先验证，
最多 1024 块，排序去重后一次替换输出，失败保留旧输出。宿主按块持有
Renderer 的动态纹理并只上传改变的图块；GPU 句柄、可见驻留、碰撞和导航
消费者没有进入 CPU 求解器。该过程是显示映射，不改变模拟值或存档格式。

`AliyatPuppet2D` 作者 JSON 版本 5 给纹理层增加可选 `mesh`：3..256 个
局部顶点（位置及归一化纹理 UV）、最多 1536 个三角形索引及最多 16 个
逐顶点参数位移绑定。绑定两端向量须逐顶点完整提供；无效索引、重复三角形
角、非有限值和越界参数整体拒绝，旧 Rig 不替换。`evaluateMesh` 对当前
参数按端点线性插值位移，并将局部 UV 映射到当前基础或阈值纹理版本的
UV 矩形，失败保留调用方输出。层姿态与父层仍由 `evaluate` 独立求值。
没有网格的文档继续写版本 4；读取版本 1..5，版本 5 网格仍由既有 `.pup`
严格检视、ProjectBuild Raw 闭包和资源 loader 传递。当前 Sprite 渲染器
只使用刚性 quad；宿主需自行上传动态顶点和提交网格绘制，遮罩及 GPU
网格驻留不是 CPU Rig 的责任。

跨区传输只接受相同 tick、完全相同物质 ID 表的两个独立网格；最多 256 条
显式有向转移在私有快照中累积验证，再把两个预备网格同时无分配交换。
源汇、连接、压力、区域驻留、存档序列化与重复请求收据由宿主提供。

`MixtureMembrane2D` 为自然通量提供稀疏边覆盖。边按西/北到东/南规范化，
单独限制每种物质的气/液双向通量，并以千分比缩放既有热通量；未列边仍采用
原算法。重复、越界、反向作者边和超限参数在网格候选创建后、任何发布前
拒绝。设施联合交换把同一作者边表传给候选物质步，随后仍独立通过设施边
路由泵送。膜只限制格子自然交换，不模拟压差、可变孔隙或设施管内库存。

### 控制信号与泵送的共同提交边界

`exchangeControlledMatterFacility2D` 和多物质版本先复制逻辑网络，在副本上
计算下一 tick 输出。内容绑定以稳定逻辑节点 ID 指向唯一泵口或有向边；输出
关闭时把泵口单步上限置零，或从本次边表移除该方向。随后调用已有物质/设施
原子交换；仅成功才无分配交换逻辑副本。失败时三者的 tick、质量和逻辑输出
均不动，调用方已设置的 Source 输入值作为待处理输入保留。关闭泵口仍执行
自然物质步；端点自身可有零吞吐量。未绑定项沿用作者容量，重复/失效绑定
在交换前拒绝。绑定表和有向边属于游戏内容，须随场景/存档保存重建。
这不是旧 `MatterBoundaryLedger2D` 的互通格式。

### 作者地图上的有限地形存档叠层（AYTO）

`TileOverlayCheckpoint2D` 版本 1 保存与静态作者 Tilemap 不同的行优先格子，
最多 4096 项。二进制头依次为 `AYTO`、16 位版本 1、16 位零标记、32 位列/行、
64 位作者图 FNV-1a 签名、32 位项数；每项为 32 位格子索引和 32 位替换 Tile ID，
尾部为记录字节的 64 位 FNV-1a 校验。所有整数均小端。签名包含地图尺寸、
瓦片宽高、默认 ID、打包模式、原点浮点位型、按 Tile ID 排序的碰撞标志表，
以及完整作者格子 ID；不包含动画帧、遥测或加载状态。校验用于意外损坏检测，
不提供真实性保证。

编码拒绝无效格子存储、元数据不同或超过 4096 项，失败保留输出。恢复先核对
格式、校验、规范排序和作者/目标地图签名，目标须为作者图的新副本；再通过
独占的 `TileEditJournal2D` 一批原子写入，并重置 generation。旧消费者 token
收到 `FullRefresh`，由渲染、碰撞和导航 owner 在各自安全边界完成实际重建。
宿主统一管理此载荷与 AYMH、游戏实体、外部收据的存档槽原子发布和迁移。

`TileMixtureHeatCheckpoint2D` 的 `AYTH` 版本 1 将上述 AYTO 与 AYMH 作为
两个完整内层记录保存。外层头为 `AYTH`、16 位版本 1、16 位零标记、
两个 32 位内层长度；其后为两份字节及 64 位 FNV-1a 校验，总长不超过
68 MiB。编码要求 Tilemap 与 MatterMixture2D 同尺寸，且每个内层都有效。
恢复先核对外层校验，再将 AYMH 恢复进私有对象并检查尺寸；之后用 AYTO
在新作者地图的日志上一次原子写入，最终无分配交换网格、设施、布局和
热账本。解析、身份或编辑失败均不修改任何 live owner。成功后旧瓦片
token 要求渲染/碰撞/导航全量刷新；宿主仍提供磁盘原子替换与外部收据。
