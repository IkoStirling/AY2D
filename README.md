# AY2D

## 有界多物质气液热格子

`MatterMixture2D` 是与旧单气液对网格并列的可选 CPU 核心：每格最多四种
稳定 ID 物质，各有气体和液体数量，共享有符号热能与热容。固定 tick 对每种
物质独立计算通量，在质量容量内转移，并按作者提供的阈值和潜热逐种相变；
无效输入或容量失败不发布半个 tick。快照和校验和可用于重放。
可选 `MixtureReactionRule2D` 在流动和相变之后按升序规则 ID 执行最多 16 条
质量守恒配方，每条最多两个输入、两个输出，并可声明化学热源/汇。前一条
的产物可供后一条使用；单格次数受原料、气液容量、热界和作者上限共同约束。
`MixtureStep2D` 报告每条次数、逐物质净变化和化学热量；规则可传给设施联合
结算。规则本身由游戏内容保存，不包含在格子快照中。
`rasterizeMixtureChunks2D` 可将本步 `dirtyChunks` 或新进入视野的区块转换为
32×32 的 RGBA8 图块。游戏给每种气/液物质配色和不透明质量阈值，函数做
确定性整数混色、可选冷热着色与固体色，边缘空像素透明。宿主可复用 Renderer
的动态 RGBA8 纹理逐块上传并摆放到世界格坐标；纹理预算、可见区驻留和
碰撞/导航刷新仍由宿主控制。空或无效请求不会产生半套图块。
可选 `AY2DRenderBridge::uploadMixtureChunkImage2D` 将有效图块写入宿主独占的
Renderer 动态纹理；后续更新保留句柄，旧句柄不兼容时先完整建立替代纹理。
宿主仍按区块坐标摆放，并管理可见区块的 GPU 驻留。
`advanceMixtureRegions2D` 可从最多 256 个候选区域中，按优先级及稳定 ID
分配最多 1000 万个格子步预算，逐区推进到游戏给出的目标 tick，每区单次最多
64 步。它先在私有网格里完成所有被选中的步骤，任一失败均不推进任何区域；
报告实际花费、待补进的区域与各区脏块。游戏决定活跃区、目标 tick、
跨区连接及存档；未选区域保持旧 tick，跨区转移仍要求两边 tick 一致。
`encodeMixtureRegionCheckpoint2D` 把按稳定 ID 升序排列的最多 256 个区域
及其目标 tick 编成一份有校验的版本 1 记录；
`restoreMixtureRegionCheckpoint2D` 先验证完整记录、区域身份和现有网格的
尺寸/物质表，再一次替换所有网格及目标 tick。总解码量最多 200 万格，
记录最多 64 MiB。宿主仍负责文件原子写入、内容身份、设施与跨区连接。
`transferMixtureBoundary2D` 在同种类表、同 tick 的两个区域间原子提交最多
256 条显式气、液、热转移。游戏负责区域连接、源汇、Tilemap 适配、
持久文件和重复请求收据；旧 `MatterGrid2D` 的格式与行为保持原样。

`MixtureMembrane2D` 可在自然流动的相邻边设置气体、液体双向单步限额和
热传导比例；未列出的边保持开放。它适合有限区域内的门、滤网和隔热层，
也可随 `exchangeMixtureFacility2D` 使用，使格子自然流动和设施泵送按不同
路径结算。作者边表由游戏随地形内容维护，不写入物质快照。
`MixtureGasFlow2D` 可选用总气量差作为抽象压差，按供给格的物质比例分配
整体气体输送，并与逐物质扩散通量相加后接受同一膜限额。两个速率均为
0..1000 千分比；默认仅开启原有扩散，旧调用与旧快照行为保持一致。
它不计算真实温度、体积、气体状态方程或管路压降；配置由宿主保存。
可选 `MixtureHeatAdvection2D` 让实际搬出的气液按来源格旧热量与旧总流体质量
比例携带热量，和原有独立导热叠加；同一 tick 新流入的物质不会立即再输出热量。
默认 0 保留旧结算，1000 表示完整比例，速率超过 1000 会拒绝整步。
该配置也可用于区域预算推进和设施联合结算，不随格子快照保存。

`TileMixtureTransaction2D` 将 `TileEditJournal2D` 的一次地形修订与
`MatterMixture2D` 格子修改共同发布。调用方同时提交旧瓦片、旧物质和替换值；
token 含瓦片修订、物质 tick 与完整校验和，过期命令拒绝。默认要求每种物质的
气、液质量及热能在批次内守恒，可显式标记外部源汇并读取各通道净变化。
改变物质时必须至少改变一个瓦片 ID，使日志版本覆盖整个批次；物质改变的
32×32 脏区块单独返回给表现层。每次暂存整张网格，适合聚合的地形操作。

## 参数化 2D 角色基础

可选 `AY2DRenderBridge` 将 `evaluateMesh` 结果转换为 Renderer 固定拓扑
动态网格：`syncPuppetMeshGpuLayer2D` 在拓扑不变时保留句柄，拓扑变化时先建立
替代网格；`makePuppetMeshDraw2D` 为 SceneOverlay 构造 BakedAtlas UV 与排序数据，
`activePuppetMeshTexture2D` 返回当前贴图路径。宿主负责材质贴图、层变换、
DrawItem 生命周期，并在 Renderer 关闭前释放网格。

`ParametricSpriteRig2D` 以有界参数和纹理层为输入，按参数范围两端的位移、旋转、缩放和透明度增量求出各层局部姿态。配置最多 64 个参数、256 层，每层最多 32 个参数绑定；重复名称、无效 UV、非有限数值、无效/循环父层和可能使层缩放坍塌的配置会被拒绝。父层可以位于绘制顺序的任一位置；`layerParentIndex` 返回父层索引或 -1。批量参数更新要么全部生效，要么保持原姿态。宿主按该索引以 `KeepLocal` 建立 Sprite Entity 层级，逐帧将求值结果交给 `presentParametricSpriteLayer2D`。

`TrackingParameterMap2D` 接受宿主捕获器提交的时间戳通道帧，可将面部、手部或身体通道映射到角色参数，并按置信度过滤、平滑和超时回当前表情基线（无预设时为作者默认值）。可选 `AY2DEditorCore` 的 `ParametricSpriteDocument2D` 读取严格的版本 1..6 JSON 作者文件；无网格且无遮罩的层仍保存版本 4，有网格层保存版本 5，有遮罩层保存版本 6。文档记录父层名称、纹理版本、具名参数预设及可选三角网格/逐顶点参数位移；版本 1 的层默认为根层，纹理与遮罩路径限项目相对路径。`evaluateMesh` 可按当前参数求局部顶点与所选纹理 UV，失败保留旧输出。当前 Sprite Entity 呈现器只绘制刚性四边形；网格顶点上传与 GPU 驻留由宿主渲染路径负责。引擎当前不提供摄像头关键点推理或动态层级遮罩；版本 6 的静态 Alpha 遮罩可用于普通 Sprite 和网格层。完整范围见 `AYDocs/PARAMETRIC-2D-AVATAR-FOUNDATION.md`。

每层还可配置最多 8 个离散纹理/UV 版本：某参数达到阈值时激活，多个命中按作者顺序以最后一个为准。阈值必须位于参数范围内；缺省仍绘制基础纹理。版本 1/2 没有纹理版本。每个候选纹理仍需项目相对路径。可用于眨眼、口型或离散表情贴图，连续几何变形仍需后续网格路径。

每份角色最多有 64 个具名预设。预设记录参数名到范围内数值的稀疏映射；`applyPreset` 把未列出的参数复位到作者默认值，并原子替换完整运行时姿态。`blendPresets` 在两个完整预设姿态之间按 0..1 权重线性混合，空名称代表全默认姿态。未知名称或无效权重不改变姿态。宿主负责过渡时钟；连续跟踪输入会继续写入其绑定的参数。
预设姿态作为独立基线保存，`setParameters` 和跟踪通道只覆盖当前实时值；通道
超时恢复到当前预设基线。`resetParameters` 同时清除预设基线和实时覆盖，回到作者
默认值。预设切换会重建完整实时姿态，宿主应在该帧随后提交跟踪输入。

`packageParametricSprite2D` 可从项目目录读取一个角色 JSON，验证所有基础/表情贴图是可完整解码的普通 PNG/JPEG/BMP/TGA 文件，在新目录发布规范化版本 4/5 JSON 和去重后的贴图相对路径。限制作者文档 4 MiB、单贴图 16 MiB、压缩总量 64 MiB、单张解码 RGBA 64 MiB、解码总量 128 MiB；缺图、坏图、路径越界、符号链接或输出目录已存在均拒绝，不发布半份目录。报告记录去重后的解码 RGBA 字节数。它产出可搬运的资源目录；项目构建可将规范 `.pup` 作者文档及贴图作为 Raw 闭包发布到 loose/Pak，可选运行时 loader 需显式注册。
`inspectParametricSpritePackage2D` 使用同一验证路径但不写目录，返回包含作者文档
和去重贴图的有序项目相对路径清单及字节预算，供项目发布规划核对闭包。
规范作者文件名后缀为 `.pup`；内容仍是版本化 JSON，现有目录发布入口仍接受合法的其他相对文件名。
可选 `AY2DPuppetResources` 把严格 JSON 解码器从编辑工具库分离，注册
`ParametricSpriteResource2D` 从 loose 或 Pak 字节取得已校验的 Rig 与排序去重
的项目相对贴图路径。游戏复制 Rig 后设置实时参数，可用
`acquireParametricSpriteTextures2D` 在 ResourceManager 中整组取得 CPU 贴图
引用；任一贴图失败不替换调用方已有引用。角色资源卸载不会改写已复制的 Rig。
可选 `AY2DPuppetGpu` 将完整 RGBA8 CPU 贴图集合分阶段上传为独占的 Renderer
句柄，按逻辑路径查找；上传失败释放新建句柄且不改变现有套件。游戏先绑定新
Sprite/网格材质再释放旧套件，并负责实体、贴图句柄生命周期与跨帧退休。
命令行工具 `AY2D_PuppetPack <项目源目录> <相对角色 JSON> <新输出目录>`
调用同一发布入口，输出文件数、去重贴图数和解码 RGBA 字节数；失败返回非零值。

每个绑定独立记录最后一次合格采样；一个手部通道持续更新时，丢失的面部通道仍会按自己的超时恢复默认值。恢复后的首帧直接采用新样本，再按该通道的采样间隔平滑。

独立桌面程序可只挂载 `frame-sequence/CMakeLists.txt` 并链接 header-only
`AY2DFrameSequence`，使用 `AY2D/FrameTimeline2D.h`。`configure` 接收逐帧毫秒时长与
循环标志，`sample` 按调用方微秒时钟返回帧、循环编号及结束标志；单次播放保持末帧，
暂停由调用方冻结时间。无效替换保留原时间轴。它不加载图片、不依赖 ECS/Renderer，
不处理角色状态或派发玩法事件。验证目标为 `AY2D_FrameSequenceTests`。

具名像素动画使用 `AY2D/SpriteClip2D.h` 的 `SpriteClipSet2D` 与
`SpriteClipPlayer2D`：逐帧时长、任意图集矩形、原始画布与透明裁切偏移、脚底等
枢轴、入帧提示及具名挂点均为独立数据。`AY2DSpriteClipCodec` 严格读写实验性
`.spc` JSON；`tools/import_sprite_clips.py` 可把带 `metadata.json` 的 PNG 帧 ZIP 或同结构目录
打成图集和文档；可选 `--annotations` JSON 边车保留重导入时的逐帧时长、枢轴、
入帧提示和挂点；`--atlas-size` 可在 512/1024/2048/4096 像素页间选择，
默认 2048，以便更高分辨率帧重导入；`AY2D_SpriteClipInspect` 检查页引用；
可选 `--pivot-visible-bottom` 将同一片段的枢轴 Y 设为该片段最低可见像素，
避免透明底边使角色悬空；显式逐帧标注仍优先，跳跃等动作应人工检查。
素材重绘为更高像素时，可用 `--retarget-from <旧.spc>` 按每帧新旧画布尺寸
转移时长、循环、提示，并缩放枢轴与挂点；片段名和帧数必须对应，新的
`--annotations` 可在转移后覆盖不合适的坐标。
`spriteClipArtSwapCompatible2D` 可在切换角色外观或更高像素版本前核对两组
片段：片段名、循环模式、各帧时长/提示及挂点名称必须相同；图集布局、画布、
枢轴和挂点坐标可变化。通过后，玩家或序列的播放快照可按同一片段名恢复，
宿主仍需单独管理新旧贴图驻留与画面切换。
`AY2D_SpriteClipInspect <原.spc> <原Assets根> [原.sproutes]
--art-swap-with <新.spc>` 可在命令行核对这份兼容性；新 `.spc` 的图集页
还应以新 Assets 根单独运行检查器验证。
`evaluateSpritePixelScale2D` 可把角色目标世界高度、原始画布高度、相机实际
可见世界高度与视口像素高度换算成每素材像素的世界单位和屏幕像素占比。
这样更高分辨率重绘仍可保持角色世界高度，且可先判断是否会在目标视口
缩小到一素材像素不足一屏幕像素；该数值不宣称像素网格严格对齐。
`selectSpriteDensityVariant2D` 可在多个经验证且动画兼容的正式重绘版本中，
按当前视口选择不会缩小原始像素、且符合图集 RGBA8 基础级预算的最高密度；
若都被缩小则选最低密度，预算不足时不改变已有选择。选择只给出候选索引，
游戏仍须按自身时机装载并切换版本，预算还需容纳切换期的新旧图集共存。
对于前后遮挡，`SpriteDepthSort2D` 可按角色脚底或道具接地点沿世界“向后”轴
计算同层 `sortingKey`；镜头转向时可改变轴，靠前者较晚绘制。无效或超范围
坐标会被拒绝，输出不变。裁切后的 Sprite 中心不适合作为排序锚点。
`tools/preview_sprite_clips.py` 可按共同枢轴导出透明 APNG 逐帧预览。游戏负责动作选择、视觉实体、
图片加载与发布。可选 `AY2DSpriteClipResources` 将 `.spc` 注册到 ResourceManager，
从 loose 或 Pak 字节取得已校验的片段及排序的图集路径；
`acquireSpriteClipPages2D` 可在角色显示前整组取得 CPU 图集页，逐页核对
解码尺寸；失败时保留已有页引用，游戏持有返回的租约直到角色退场。
制作期刷新 loose 素材可调用 `stageLooseSpriteClipBundle2D`，绕过已缓存的
ResourceManager 对象直接整组读取 `.spc` 与 PNG；路径、大小、解码或尺寸
有一项失败就保留旧文档和 CPU 页。宿主仍需先上传新的 GPU 页，再切换播放器
与 Sprite，待旧帧不再使用旧页时释放旧 GPU 页；此入口不处理 Pak 键。
可选 `AY2DSpriteClipGpu` 把完整 CPU 页集合分阶段上传为独占 GPU 贴图；
游戏先重绑视觉 Sprite 的 `residentAlbedoTextureId`，在旧帧退出后释放旧页组。
上传前可用 `measureSpriteClipGpuPages2D` 核对闭包并取得基础级 RGBA8 字节数；
页组保留该字节数，调用方可传入较小的单组上限，并把正在退休的旧页计入
自己的瞬时预算。该值不包括 mip、驱动开销或其他贴图。
可选 `sampleSpriteClipAlpha2D` 使用同一 CPU 图集页，按动画帧逻辑枢轴、
镜像、旋转和世界单位比例把世界点映回原画布像素，读取 RGBA8 Alpha。
它适合偶发的编辑器点选或精细交互，返回是否落在裁切帧内、Alpha 阈值
命中与原画布像素坐标；不跟随 GPU 过滤结果，也不替代物理碰撞体。
`inspectSpriteClipPackage2D` 完整解码 PNG 并给 ProjectBuild 提供 Raw 闭包。
动作/朝向路线可使用版本 2 的 `.sproutes` 文档，写明依赖的项目相对 `.spc` 路径。
`SpriteClipRouteResource2D` 从散文件或 Pak 读入已校验的路线结构，再按目标
片段集合配置映射；ProjectBuild 同时检查路线、片段和全部 PNG 页的 Raw 闭包。
旧版路线 JSON 仍可由编辑器 codec 读取，发布路径要求版本 2。
详细格式和限额见 SDK 的 `2d.animation.sprite-clips`。
需要左右镜像时，带 `mirrorX` 的姿态与挂点求值会围绕逻辑枢轴同时反射
四边形中心和挂点 X；仅翻转裁切区域 UV 会使非对称裁切帧的位置偏移。
`SpriteClipMap2D` 可把游戏定义的动作键与八方向显式映射到具名片段，
允许每条路线独立指定水平镜像，缺少精确方向时只使用作者明确给出的
`Any` 后备路线。配置会核对片段存在和路线唯一性，失败不替换原映射；
`sameRoutes` 可在换装时确认规范化后的动作、朝向、片段和镜像路线不变，
避免美术版本意外改变游戏状态对应的动画。
游戏仍决定当前动作和朝向，并拥有播放时钟与中断规则。
`AY2DSpriteClipCodec` 的 `decodeSpriteClipRouteDocument2D` 还可把独立的
`AliyatSpriteClipRoutes2D` version 1 JSON 路线表校验后配置为该映射；
每条记录给出 `action`、`facing`、`clip`、`mirrorX`，不从素材文件名推断动作。
该文档只定义作者路线，不定义游戏状态机或冲突优先级。
`AY2D_SpriteClipInspect <角色.spc> <Assets根> [路线.json]` 可在运行游戏前
同时核对片段、图集页尺寸和可选的路线引用。
循环的多方向动画可调用 `SpriteClipPlayer2D::selectLoopPhaseMatched`，按旧片段
的归一化播放相位进入新片段，保留暂停状态，切换本身不重复派发入帧提示；
非循环片段继续使用普通 `select` 并由游戏决定重播或中断。
`snapshot` / `restore` 可保存并恢复具名片段的呈现时钟、暂停状态和待派发
首次入帧提示；恢复只接受相同循环、逐帧时长和提示序列，允许更换画面图集。
游戏负责将快照与动作、角色状态一并持久化。
`SpriteClipSequence2D` 可让一个循环片段被临时的非循环片段覆盖，结束后
回到最新循环片段，并将同一次时间推进的剩余时间继续用于循环片段；双方的
入帧提示按顺序回调。游戏显式决定何时请求临时动作、是否打断已有动作，
以及动作片段到具体玩法行为的关系。
播放层也有完整的 `snapshot` / `restore`，同时保存临时片段的时钟与回归目标；
两者的时长和提示签名都要匹配，失败不替换当前播放状态。

若只有角色帧素材而尚无背景或完整编辑器，可运行
`tools/sprite_clip_workbench.py <角色.spc> --asset-root <Assets> --output <新文件.html>`。
也可运行 `tools/contact_sheet_sprite_clips.py <角色.spc> --asset-root <Assets>
--output <新文件.png>`，为每个片段并排绘制首帧、中帧、末帧，统一按枢轴对齐；
这是无需场景或浏览器的静态审阅图。输出限制为 64 Mi 像素、单轴 16384 像素，
仅写入不存在的新文件，源图集与文档不变。
工具完整解码并校验引用的 PNG，生成可离线打开的单文件工作台；可逐片段播放、
逐帧查看共同枢轴与相邻帧、调整时长/枢轴/提示/挂点，再导出与导入器兼容的
`AliyatSpriteClipAnnotations2D` 边车 JSON；枢轴或时长也可批量应用到当前片段。
工作台可在角色画面上直接点击设置枢轴或命名挂点，并显示挂点标记。
它也可编辑动作/朝向到片段的显式映射，检查重复路线与缺失片段，导入并导出
绑定项目相对 `.spc` 的版本 2 `.sproutes` 文件；若 `.spc` 位于传入的
Assets 根目录内，路径会自动填入。游戏仍决定何时使用哪个动作。
离线工作台还会列出已绑定与未绑定的片段；选择路线时跳到对应片段并按
`mirrorX` 预览左右翻转，画布上的枢轴和挂点点击坐标也按镜像换算。
未绑定的片段可直接选择查看，留作后续使用并不视为错误。
工作台不改写源 `.spc` 或图集，
也不代表最终像素密度、美术动作语义已确定。
`tools/recolor_sprite_clips.py <角色.spc> --asset-root <Assets>
--palette <换色.json> --output <新Assets目录> --asset-prefix <项目相对文件夹>
--basename <新名称> [--routes <原路线.sproutes>]` 可从现有图集按精确 RGB
色值派生一个角色版本。若提供与源 `.spc` 精确绑定的版本 2 路线，输出会
复制动作/朝向映射并重新绑定派生 `.spc`。
换色文件使用 `AliyatSpritePaletteSwap2D` 版本 1，`colors` 数组的每项为
`{"from":"#RRGGBB","to":"#RRGGBB"}`。它保留透明度、帧矩形、画布、
枢轴、时长、提示和挂点；只发布到不存在的新目录，并报告每项命中多少可见
像素。没有命中时拒绝发布。输出需要单独加入项目资源，运行时不会动态换色；
若画面含过渡色，应在映射中逐色列出，不能把少量色值匹配当成完整美术重绘。
`tools/audit_sprite_palette.py <角色.spc> --asset-root <Assets>
--palette <换色.json> --output <新报告.json>` 只统计动画帧矩形内 Alpha 非零的
像素，排除图集 gutter 和空白页，列出颜色频次、出现的片段数，以及换色表在
可见像素样本中的覆盖率；不修改原素材。
`tools/audit_sprite_clips.py <角色.spc> --asset-root <Assets> --output <新文件.json>`
可在无场景条件下按逻辑画布统计每片段的可见脚底相对枢轴范围、空帧、
连续相同画面、时长及缺失挂点。报告仅列观察值；离地、转身、躺卧等动作的
脚底变化是否合理仍由美术与玩法决定。源文件不被修改。
它还比较按枢轴对齐的相邻帧及循环首尾帧，报告可见像素并集中的变化比例；
透明像素中隐藏的 RGB 不计入。单次比较画布超过 16 Mi 像素时标记为未测量。
数值只帮助定位接缝，动作幅度大不等于错误。
`tools/plan_sprite_density.py <角色.spc> --asset-root <Assets> --atlas-size 2048
--scales 1 2 3 --actor-world-height 128 --visible-world-height 320
--viewport-heights 600 720 1080` 可在不制造放大素材的情况下估算统一重绘
像素倍数对应的图集页数、裁切后的 RGBA8 基础级字节量和视口素材像素占比。
它假设帧顺序和透明裁切轮廓按整数倍缩放；正式美术改变轮廓或压缩率时须
重新导入实测，估算不包含 mip、GPU 副本或游戏中同时驻留的其他角色。

`AY2D/MatterBoundaryTransfer2D.h` 可在两个相同 tick 的独立区域之间一次提交
最多 256 条有向气、液、热输送。它先合并同一格子的所有变化并验证容量和固体
规则，再写回两个网格；任一连接失败不改变两边。成功报告各区脏块并保持
两区合计质量与热量。可选 `MatterBoundaryLedger2D::applyOnce` 以稳定请求 ID、
有序区域 ID、tick 和完整转移表防止重试重复搬运；相同重试返回 `replayed`，
不同内容的同一 ID 会拒绝。游戏须将两个网格和账本快照放进同一次持久提交，
只在旧 tick 已完成检查点后清理其收据。连接、开关与压力仍由游戏决定；
接口不自动推进 tick。

AY2D 是 AY Engine 的 2D 世界与呈现模块，提供 Tilemap、Sprite、正交相机、图集、瓦片动画和碰撞查询。内存分块源可把多个 16×16 地图块按坐标装配进有限的 CPU Tilemap；磁盘异步流送及稀疏常驻仍待实现。

`AY2D/MatterGrid2D.h` 提供独立的有限格子物质场：每格一个气体质量、一个液体质量、带符号热量和固体屏障。`step(nextTick, gravity)` 在连续整数 tick 上一次性结算，气体扩散、液体沿四向可选重力流动、热量跨固体传导，封闭边界保持三种总量；返回变化格数和去重的 32×32 脏区块。用 `snapshot`/`restore` 保存或恢复完整值，用 `checksum` 核对重演。游戏负责物质种类、温度单位、相变、源汇、Tilemap/碰撞同步和表现；此有限 CPU 求解器不接入 Box2D，也不自动流送或并行模拟。

可选 `stepWithPhase` 在同一个候选 tick 内先流动、再依游戏给定的冷凝/蒸发热量阈值、每单位潜热和速率上限作本地相变。一单位液体与一单位气体互转，封闭区域保持气液总质量及“热量＋气体质量×潜热”不变；规则无效或求解失败不推进状态。游戏仍决定具体物质、温标和相变规则，单网格只容纳一个抽象气相与一个液相。

`AY2D/TileMatterTransaction2D.h` 将同尺寸有限 Tilemap 的一次乐观瓦片批次与 MatterGrid2D 格子替换共同发布。调用方提供旧瓦片、旧物质和替换值，并独占两个状态；先复制并校验物质，再调用瓦片日志的原子批次，成功后无分配交换物质状态。失败不发布任一侧；结果携带瓦片修订和物质脏区块。物质源汇及固体前的质量转移由游戏明确处理；渲染、碰撞和导航消费者仍在各自安全边界刷新。整张物质网格会暂存一份，因此不用于每帧大量细粒度编辑。

多物质版本使用 `AY2D/TileMixtureTransaction2D.h`，并以显式源汇策略
区分守恒的挖掘/建造与游戏主动注入或排空物质。

`FacilityNetwork2D::stepTransport` 为设施节点提供可选的有向、逐 tick 容量限制路线。游戏明确列出相邻且端口互向开放的连接；只列出一个方向即可表达单向阀。边可指定 1..1000 的非零阻力，默认 1；按需求优先级、最小总阻力及稳定 ID 分配资源，余量再按 ID 填储量，并报告溢出。默认阻力等同原最短跳数行为。旧 `step` 的即时共享总线语义仍可使用。新路径是有界贪心输送，阻力只表示择路成本，不模拟压力或求全局最大流，连接列表由游戏随构造/阀门状态提供并与存档一起维护。
传入第三个参数 `true` 可在结果中取得逐笔来源节点、目标节点、数量及是否
入库的 `transfers`；默认关闭，普通设施结算不承担这份记录的分配成本。

`AY2D/FacilityNetwork2D.h` 为管线、电路或其他抽象资源提供有限格子端口网络。相邻节点的同资源双向匹配端口组成连通总线；稳定节点 ID、拓扑版本和完整快照用于编辑与恢复。每个连续 tick 先汇总网络生产和旧储量，按优先级及 ID 分配需求，再按 ID 填储量并报告溢出；账目逐步守恒。最多 4096 个节点，当前逐步重建连通分量；压力、电压和传输延迟仍未模拟。建筑内容及生产/消费规则由游戏设置。

`AY2D/FacilityLogic2D.h` 提供独立的设施控制网络。作者给每格配置有方向的输入、输出端口及 Source/Relay/And/Or/Not/Xor 门，单一所有者在连续 tick 更新源状态并调用 `step`。门只读取上一 tick 已提交的邻居输出，信号每步前进一段，反馈环因此具有明确时序。变化列表、快照与 checksum 可用于驱动和恢复游戏侧阀门/产消配置；不会直接修改资源网络。

`AY2D/ControlledFacilityExchange2D.h` 可把独立逻辑输出绑定到单物质或多物质泵口及有向阀门，并将逻辑、物质和设施三个 tick 一起提交。关闭的泵口吞吐量为零，物质仍自然流动；失败时三个所有者均不推进。资源节点的产消控制仍由游戏配置。

`AY2D/FacilityMatterExchange2D.h` 将专用零储量设施管路与物质格联合结算。游戏给泵口配置稳定节点 ID、气/液通道、格子和单步上限；候选物质先自然流动（可选相变），设施网络再输送实际抽出的质量，最后更新出口格子。只有无溢出、全部抽取量抵达出口才同时发布两个状态。可选 `heatPerUnit` 让同一笔输送按统一的有符号热量系数从入口扣热、在出口加热，保持总热量；默认零保留旧行为，任一格超过热量边界便整步拒绝。建筑对象、物性与控制信号仍由游戏负责。

`AY2D/MixtureFacilityExchange2D.h` 将多物质网格与设施网络原子推进。端点增加稳定物质 ID；每个设施资源 ID 只能映射一种物质和一个气/液通道。自然混合/相变完成后按实际可用量抽取，按设施交付给出口补入；设施可在已映射资源的节点储存质量，关出口后稍后排出，并按物质报告前后库存。任何溢出仍整步拒绝。带储量时 `heatPerUnit` 必须为零，避免未跟踪管内热能造成跨 tick 生热；零储量时保留统一带热输送。支持已有有向限流边；端点、物性、路线和阀门仍由游戏提供。多个出口写同一格的容量超额时整步拒绝。

若库存也要携带热能，使用 `exchangeMixtureFacilityWithHeat2D` 并持有独立的
`MixtureFacilityHeatLedger2D`。账本按节点保存库存热量；每步从进料与旧库存
汇总热量，按各出口和新库存质量作确定的整数分配。网格、设施与热账本仅在
全部守恒及容量校验通过后同时发布。共享总线按连通分量混合；有向限流路线
可按实际源节点到出口/库存的逐笔质量记录分配热量，路径选择和阀门限额仍由
设施结算确定。原
`exchangeMixtureFacility2D` 的有储量零带热约束保持不变。

`MixtureSnapshotCodec2D` 将完整多物质网格快照编码为版本化小端字节；空白格用连续区间压缩，非空格保留精确整数。末尾校验和用于检测文件损坏。解码先检查版本、边界、区间和网格语义，再替换输出；单独格式不含设施快照。此格式不是联网鉴权或敌意输入的签名。

`MixtureFacilityCheckpoint2D` 可在同一 tick 将网格和设施快照封入一个版本化字节记录，并在两个暂存对象都验证成功后同时恢复。编码拒绝尺寸/tick 不同或设施仍带临时生产、需求的时点。它包含设施库存和拓扑版本；泵口配置、阀门边和原子磁盘写入仍由游戏保存或重建。

需要连同泵口和有向阀门一起恢复时，使用 `MixtureFacilityLayoutCheckpoint2D`。
它把原联合检查点、重力方向、按节点 ID 排序的物质端口和有向限流边封入
`AYML` 版本 1。编码与恢复均核对物质 ID、节点/格子位置、资源到物质/相态映射、
相邻互通端口和边容量；恢复先在私有对象中验证，再同时替换网格、设施和配置。
相变规则、膜、外部收据和磁盘原子写入仍由游戏保存或配置；文件校验和只检测损坏。

热库存路径用 `MixtureFacilityHeatCheckpoint2D` 的 `AYMH` 版本 1 同时保存
网格、设施、布局和热账本。恢复先验证内层 `AYML` 与热账本的节点、tick、
库存覆盖及热量边界，再一次替换四份状态；失败保留原值。它保存共享总线或
有向阀门布局；不保存相变规则、膜、外部收据或文件原子写入。

`TileEditJournal2D` 可作为有限 Tilemap 的单一编辑入口。每次最多 4096 个带旧值
校验的格子改动会原子提交为一个版本，并记录受影响的 32×32 区块。渲染、碰撞
和导航消费者各自保存版本 token，调用 `changesSince` 取得去重区块；超过最近
64 次提交或重装地图时收到全量刷新要求。普通 Tilemap mutator 的绕行写入会被
检测为 `ExternalMutation`，需在静止边界 `resetBaseline` 后让消费者全量刷新。
直接改写公开的底层数组无法检测，使用此入口时必须由同一 owner 独占格子写入。
该日志不自动刷新 GPU、Box2D 碰撞体或导航图，也不提供磁盘区块流送。

`TileWalkGrid2D` 是该日志的 CPU 导航消费者。`build(journal, mask)` 用 Tilemap
的碰撞标志生成四邻、单位代价可通行格网（最多 1,048,576 格）；成功编辑后在
静止边界调用 `sync(journal)`，通常只刷新 32×32 脏区块，过旧 token 和重置后的
generation 会触发全量重建。`findPath` 要求访问预算并在过期时拒绝查询，成功
返回包含起终点的最短格子路线；失败保留输出。默认只将 `Solid` 视为阻挡，
游戏可配置其他标志。碰撞标志元数据的改动不经过瓦片 ID 日志，需要显式 `build`。
这是普通俯视格子寻路，不规划跳跃、坠落、角色半径、跨房间连接或移动障碍。
需要较大角色时用 `findPathForFootprint` 指定 1..16 × 1..16 格的轴对齐占用；
路线坐标变为占用矩形的左上角。每次可附加最多 4096 个临时阻挡格，表示移动
角色或暂时关闭的门，不修改 Tilemap/日志。调用方应排除角色自身占用格。
这种局部查询仍不负责随时间移动的障碍预测或实际运动。
长期移动可用 `planPathForFootprint` 得到带日志 token 的最多 4096 个锚点，
每次地形或临时障碍变化后先同步地图，再用 `validateRemainingPath` 从当前
waypoint 验证余下路线。无关的瓦片修订仍可继续走原路线；被挡住返回 `NoPath`，
重装代际变化返回 `Stale`。验证的是可通行性，不保证原路线仍是最短。
当危险或慢速格应影响选择而不直接阻挡时，用 `findLeastCostPath` 为最多
4096 个格子指定 1..255 的进入代价，未列格子为 1；可同样附加临时阻挡格。
它返回一格占用角色的最小总代价路线（起点代价为 0），失败保留路线与总代价。
代价由游戏在查询时提供，不属于地图存档或该缓存的版本化状态。
若临时障碍来自场景中的轴对齐世界盒，可用
`rasterizeTileWalkWorldBlockers2D` 按 Tilemap 的格子原点和尺寸把最多 256 个
半开盒转换为有序去重的临时格；最多发布 4096 个格子，越界部分裁剪。
函数只制作查询输入，不改变 Tilemap、实体或碰撞体。
`projectTileWalkAnchors2D` 可将最多 4096 个路线格锚点转换为 Tilemap 世界坐标系
中的占用中心，兼容 1..16 × 1..16 格角色。它只准备移动目标；实际移动与到达
确认仍由游戏/角色运动系统负责。

`TileOverlayCheckpoint2D` 把相对作者 Tilemap 的最多 4096 个地形改动编码为
`AYTO` 版本 1 字节载荷，保存作者地图的格子、尺寸、原点、打包模式和碰撞元数据
签名。恢复须给日志一份与作者图完全一致的新地图；所有字节和地图身份先校验，
随后原子提交瓦片批次并切换日志 generation，使旧消费者执行全量刷新。超出
4096 个不同格子须分区保存或由游戏选择完整地图格式。动画状态、气液热网格和
外部收据不在此载荷中；游戏把它与 `AYMH` 等记录提交到同一存档槽。

需要地形与多物质设施热账本在一次内存读档中共同提交时，用
`TileMixtureHeatCheckpoint2D` 的 `AYTH` 版本 1 包装 `AYTO` 与 `AYMH`。
它要求 Tilemap 与多物质网格同尺寸，先私有解析全部物质/设施/布局/热量，
再恢复作者图叠层，最后无分配交换其余四份状态。任一格式、作者身份或
状态校验失败均保留全部 live owner；成功使旧瓦片消费者全量刷新。
宿主仍负责磁盘存档槽的原子替换、膜与相变规则及外部收据。

编辑器可用 `InMemoryTilemapChunkSource::replaceChunk` 替换一个已驻留的块，
再调用 `loadChunkFromSource` 只更新该块覆盖的地图区域；版本号递增，其他块及
地图格保持原样。此路径处理内存中的内容更新，不监视磁盘文件。
内存块源插入或查询结果复制失败时返回失败状态，不会留下半插入的缓存节点。
瓦片碰撞射线在进入网格遍历前校验有限坐标、方向和距离；超出格坐标范围的
地图或非法输入返回未命中，远处的有限射线仍按真正的网格入口进入遍历。
`TilemapCollisionQueryAdapter::raycastAll` 可按网格经过顺序返回有限数量的
全部命中，沿用原始方向的参数距离；最多 1..4096 项，超限、非法输入或
分配失败时清空结果并返回 false。
`worldToCell` 与 `aabbOverlappingCells` 的通用坐标转换也会拒绝非有限或
超出 32 位格坐标范围的输入，分别返回零格与空矩形；有效负坐标不被裁切。
超大 `TileRect` 的 `area` 最多返回 `INT64_MAX`，不会整数溢出。
`TilemapCollisionQueryAdapter::overlapAabb` 可按碰撞标记检查有限瓦片地图
与世界坐标矩形的重叠，返回第一个格、有效图块 ID 与标记，供放置或区域检查使用。
`overlapAabbAll` 可按行列顺序返回区域内所有匹配格；调用方指定最多
1..4096 项，超限、非法输入或分配失败时返回 false 并清空结果，不暴露半截列表。
`sweepAabb` 对移动矩形执行只读连续查询，返回最早接触的瓦片、位移比例、
矩形中心与轴向法线；起始重叠返回比例零，终点接触也计入命中。
`sweepAabbAll` 可按接触比例、行、列的顺序收集所有接触格；最多返回
1..4096 项，超限、非法输入或分配失败时清空结果并返回 false。
它只提供几何结果，不移动对象或计算碰撞响应。
`World2DSnapshot` 会记录创建它的 `World2D` 身份；同一世界且 epoch 未变化时
差异查询保持常数时间，不同世界即使句柄和 epoch 相同，也明确把旧条目视为移除、
新条目视为加入。
`World2D::addTilemap` 在注册表分配失败时返回无效句柄，不消费下一个句柄，
也不更改 epoch 或计数器；`World2DSnapshot::build` 的分配失败会抛出
`std::bad_alloc`，由调用方决定是否重试。
`buildSpriteScene` 先完成可见 Sprite 排序和输出容量预留，再提交绘制命令；
内存分配失败会抛出 `std::bad_alloc`，输出保持空列表，可在资源恢复后重试。

## 公开接口

```cpp
#include <AY2D.h>
#include <AY2D/Sprite.h>
#include <AY2D/Tilemap.h>
#include <AY2D/OrthographicCamera.h>
```

入口头文件 `AY2D.h` 位于模块根目录；公开实现头位于 `include/AY2D/`。

## 依赖

- AYMath
- AYLog
- AYTest（仅测试）

## 构建

```powershell
cmake --build <build-dir> --target AY2D
ctest --test-dir <build-dir> -R AY2D
```

完整架构和阶段状态见 [design.md](design.md)。

## 独立 2D 编辑界面

`AY2D_Editor` 是首个独立作者工具，先聚焦 Tilemap 的完整操作闭环；独立程序继续
保留，便于 2D 工具与主编辑器并行开发。AYEditor 的首次接入已经落地：主编辑器
直接承载同一 `AY2DEditorCore` 数据模型和编辑规则，独立工具仍用于验证完整图集
导入与 Source Sheet 工作流。
当前提供：

- 新建、打开、保存和另存 `.aytilemap.json`；
- 地图尺寸、图块尺寸与默认图块调整，调整尺寸时保留重叠区域；
- 铅笔、橡皮、区域填充、矩形填充、直线绘制（L）、右键取样；直线拖动时预览
  实际落格，松开后作为一次操作撤销；
- 独立语义阴影遮罩：每格四象限组合、完整 16 种笔刷、清除、颜色/透明度代码、
  显隐以及笔划级撤销/重做；阴影不占用 Tile ID，也不修改原图；
- 连续笔划插值，快速拖动时不会因为输入采样间隔留下空洞；
- 笔划级撤销/重做、脏状态与标题提示；
- 图块碰撞 flags、图块动画帧编辑；独立编辑器的动画预览累计不足 1 毫秒的帧时间，播放/暂停不会丢掉这部分时间；
- 多渲染图层的新建、删除、重命名、显隐和前后排序；
- 规则自动铺砖：逻辑 Terrain 笔刷、8 邻域 `0/1/*` 匹配、邻格即时重算；
- 地形填充：按四向连通的地形来源或手工图块区域一次铺设所选 Terrain，
  自动重算边界并作为单次撤销操作；独立编辑器可用地形面板按钮或 Shift+T。
- 地形直线：用 Shift+L 或地形面板的 Use Line 沿预览线路写入地形来源，
  一次重算相邻变体并作为单次撤销操作；普通直线仍绘制手工图块。
- 地形矩形：用 Shift+R 或地形面板的 Use Rectangle 拖出填充区域，
  一次写入地形来源、重算邻接变体并撤销；普通矩形仍绘制手工图块。
- 矩形描边：O 绘制一格宽的手工图块边框，Shift+O 或地形面板按钮绘制
  规则地形边框；只改变周边格，内部原样保留，拖动预览与撤销均按一次操作处理。
- 图层面板支持复制当前层，保留图块、自动地形来源及可见性，自动取唯一名称，
  并可一步撤销。
- 图层面板可按 From/To Tile ID 批量替换当前层或当前地图选区内的手工图块；
  自动地形格即使显示同一个图块 ID 也保持来源不变，整次替换只占一个撤销步骤。
- 普通图块的洪泛填充先收集四向连通区域再写入；若内存不足则保持原图不变，
  可重试而不会留下半填充区域。
- 地图内置的虚拟瓦片目录，可建立层级、搜索并移动已登记图块；
- PNG 图块表导入：自动给出像素网格建议，允许覆写图块宽高、XY 边距、XY
  间距、起始 ID 和目标虚拟目录，并可跳过全透明格；
- 现有地图可直接导入 Tiled TSX/JSON tileset，网格或图片集合图块的名称、
  碰撞与动画一起进入独立目录；占用的 Tile ID 会重映射，可一步撤销；
- 图集切片实时预览，导入后资产面板与多图层画布直接显示真实纹理；
- 原图式 Source Sheet 选砖：保留图集的完整行列与透明格位置，直接点击原图
  网格即可选中绘制；支持指针锚定缩放、中键平移和一键取景；
- AYEditor 主工作区的智能图集导入：选择 PNG 后会查找匹配图片名的 Tiled
  JSON/TSJ/TSX 或
  TexturePacker JSON；只接受明确格式签名，普通同目录 JSON 不会改变切片；
- Tiled 整图交换：工具栏可导入 `.tmj`/JSON 地图并恢复有限地图、多图层、嵌套
  组可见性、多个网格或图片集合 tileset、碰撞和序列帧，也可将当前地图导出为可由
  Tiled 打开的 `.tmj`；图片集合的分图及源矩形可往返，导出时会统一其 tileset 分组
  和局部 ID；AY 阴影通过自定义属性无损往返；
  AY 自动地形规则、各层地形格来源及可复用 Stamp 也通过版本化自定义属性往返，
  Tiled 仍直接显示已解析的图块，但不会原生编辑这些 AY 规则；
- AYEditor 主工作区的自由矩形切片：在导入弹窗的大幅原图上直接拖出整数像素区域，提交前可撤销
  最近区域或清空；导入后 Source Sheet 继续按真实区域选取；
- AYEditor 主工作区的可复用组合 Stamp：在规则网格 Source Sheet 上框选多个格生成地图内 Stamp，
  透明跳过格保留为空洞；Stamp 可重新选择、删除、保存并整组撤销/重做；
- 从地图选区保存 Stamp 时保留规则地形来源；贴到新位置按当地邻接重新选择图块，
  混合手工图块与规则地形仍为一次撤销。原生地图文件与 Tiled 自定义元数据均保留
  此来源；删除地形规则时，相关 Stamp 格退化为原有预览图块。Stamp 还可保存
  阴影四象限，包含明确清除目标阴影的空掩码；旧 Stamp 未携带阴影字段时不改目标阴影。
- 独立编辑器可从 Saved Stamps 列表重新选用或删除已保存的 Stamp；
  Stamp H/V/R 按占用边界翻转或顺时针旋转，图块及地形来源一起变换，
  可复制定义后单独变换或重命名；每次修改可单步撤销，结果继续保存与复用。
  地图设置中的 Shift 可按整格平移所有图层与阴影；越界格裁切，新露出的格使用
  默认图块，地形来源和阴影为空，整体操作可一步撤销。
  Stamp 工具悬停时逐格预览实际占用范围，超出地图的格不显示；地形格用回退图块色
  和绿色边框提示，阴影格显示象限覆盖或清除提示；落笔后仍按目标邻接规则解析具体图块。
  选区翻转和顺时针旋转会同步变换单格阴影的四象限方向；选区旋转与 Stamp
  旋转使用相同的画布方向，地形来源跟随图块位置移动。
- `Ctrl+Y` 与 `Ctrl+Shift+Z` 均可重做，工具栏按钮会按当前历史状态启用或禁用；
- 导入图块在画布和缩略图中使用半纹素内缩 UV，避免线性过滤采到相邻格的一像素；
- 通用 HSV 拾色器、十六进制颜色输入、跨启动命名记忆色组，以及实际作用于
  画布图块的逐 Tile 渲染色调；白色表示不修改原图；
- 中键或按住空格拖动画布、锚点缩放、全图取景、网格和碰撞覆盖层；
- 六区工作台、工具/视图激活态、地图与缩放读数、可滚动属性面板；标题栏与
  画布内常驻显示当前工具，橡皮擦使用警示色；
- 图块表导入参数位于独立模态窗口，切片预览占主体空间，不再挤占 Inspector；
- 选择图集格或目录图块时，若当前是橡皮擦会自动切回铅笔；
- 中性缩略图标签、碰撞/动画标记和辅助说明的图块面板。

规则网格 Sprite Sheet 另提供 UI-independent 的
`SpriteAnimationAuthoringModel`：用左上角、逐行递增的运行时约定维护网格与连续帧区间，
统一负责 Loop/Once 预览、播放/暂停/停止、逐帧和 scrub。支持整行选择及首尾循环的
上一行/下一行切换；按原始 RGBA/BGRA 像素透明度缩短区间末尾空帧，保留开头和帧间空格。
请求帧数与有效预览帧数分开维护，关闭裁剪可恢复完整范围；按 UV 网格中像素中心
分配检测范围，也支持非整除尺寸（每格至少一像素），缺失像素或全空区间不会变为零帧。
AYEditor 在此模型上提供原图
拖选和实时预览，因此编辑器看到的格序、UV 与 `SpriteAnimationComponent` 运行时完全一致；
不规则切片、逐帧时长、提示和命名片段由独立 `SpriteClipSet2D` 支撑；该编辑模型
目前只处理规则网格，尚无 `.spc` 时间轴界面。

没有图像来源的手工 Tile ID 继续使用确定性占位色；导入的图块则引用共享 PNG
纹理与各自的像素源矩形，不会为每个图块重复创建纹理。导入配置及来源路径保存在
`.aytilemap.json` 的作者数据中，重新打开后会恢复真实缩略图。当前虚拟目录属于
地图作者数据，不映射为磁盘文件夹，导入也不会复制或改写原图片。可复用的
`AY2DEditorCore` 不依赖 AYUI/AYEditor；AYEditor 已直接承载同一数据模型，提供
Tile 列表、正交编辑画布、图层/碰撞属性、工具快捷键和统一 Save/Undo/Redo。主
编辑器现在也通过宿主图片服务提供模态 PNG 切片、Source Sheet 原图选砖和真实纹理
画布；两种宿主共同调用 `TileAtlasImportModel`，因此透明格、边距、间距、Tile ID
和预览色的判定不会分叉。两个宿主均提供 Shadow 工具和四象限遮罩选择；独立编辑器
还可用 Shadow Fill 一次替换四向连通的同遮罩区域，或拖拽 Shadow Rect 批量绘制，
均支持选中遮罩或清除并单步撤销；在阴影模式下右键画布可取样现有四象限遮罩。AYEditor
另提供地图级 `#RRGGBBAA` 输入。当前运行时 v3 资源可保存语义阴影遮罩和颜色，
`TilemapRenderSystem` 会为可见块构建语义阴影网格并提交透明材质绘制；动态角色
阴影与光照遮挡阴影仍属于独立功能。

“跳过透明格”只影响是否为该格创建 Tile ID，不会压缩 Source Sheet 的视觉
布局；因此稀疏图集仍可依靠原图位置快速定位。Folder Tiles 卡片视图继续负责
文本搜索、目录归类和元数据提示，不再承担主要选砖入口。半纹素内缩只改变显示
采样，不改变持久化的整数切片矩形；若关闭线性过滤后仍能在原图网格中看到杂色，
则该像素属于素材本身，应通过 margin/spacing 或后续自由矩形切片处理。

虚拟目录采用“父目录包含整棵子树”的浏览语义：选中 `Tiles` 会看到所有后代
目录中的 Tile，目录名称后的数字也是递归资产数；选中更深目录则缩小范围。导入
目标与当前浏览目录相互独立，默认始终为 `Tiles/<图集名>`，导入完成后也不会跳离
当前目录。若确实需要嵌套，可在导入弹窗中显式填写目标路径。

对于只有图片、没有 Tiled/TexturePacker 等元数据的图集，不存在可靠的通用自动
切片标准：一张图里可能同时出现规则地块、跨格对象和留白。编辑器因此采用“建议
而非静默猜测”的策略：像素画优先给出常见的 16 px 网格并立即画出切片线，用户可
确认网格，也可切到 Free Regions 直接框选。带 JSON/TSX 元数据的 Tiled 图片集合
应走下述 Tiled 地图或 tileset 导入；无元数据图片不会被自动猜作图片集合。
原生 Wang Set、旋转的 TexturePacker frame 与需要恢复 pivot 的 trimmed frame
仍不做部分导入，当前会给出明确的不支持原因。

整图 Tiled 交换当前面向正交 JSON 地图：导入支持原始数组、CSV、Base64 原始数据，
以及 Base64 的 zlib/gzip 压缩层；非负坐标的 infinite chunks 可沿用图层编码或
指定自己的编码。外部 TSX 的逐瓦片名称、AY Tile ID、碰撞属性、对象碰撞标记和
动画也会导入，图片路径按 TSX 所在目录解析。数据长度、压缩流、图集范围或 XML
无效时会报错并保留原作者文档。导出仍写有限地图的 JSON 数组层。
Tiled 单格变换位因 AY 作者层尚无对应字段会被移除并提示；即使正交地图保留了
六边形旋转用的第 29 位，也会按 Tiled 规范清除后再识别图块。AY Terrain 规则和 Stamp
定义是编辑器元数据，导出时会保留已解析的 Tile 结果并给出提示。zstd 图层压缩、
负坐标 chunks 仍不支持。Tiled JSON/TSX 图片集合导入保留分图路径、局部 ID、
源矩形和动画；AY Regions 导出为一个图片集合 tileset 时会重排原分组和局部 ID，
保持地图引用，超出该集合的动画帧会提示并省略。导出图片路径优先相对目标地图；
源图与目标地图分属不同 Windows 盘符时保留绝对路径，避免写出空图片路径。

```powershell
cmake --build <build-dir> --target AY2D_Editor
```

独立编辑器也可直接打开作者文件，适合从内容样本或资源管理器进入：

```powershell
<build-dir>/AYRuntime/AY2D/demo/AY2D_Editor.exe --open Samples/TilemapPipeline/Assets/harbor.aytilemap.json
```

路径可作为唯一位置参数传入；含空格的路径应加引号。Windows 中文路径按 UTF-8
读取与原子保存，图集预览路径也从作者文件位置解析。未传路径仍打开空白编辑器，
无效命令参数会在初始化图形窗口前显示用法。打开失败时编辑器保持运行并显示错误状态，
不会替换当前文档。该入口只加载 AY 作者文档；Tiled `.tmj` 须走导入工作流。

## 引擎骨架选择

- 正式运行时只使用 `AYEntity` 的 `TilemapComponent` / `SpriteComponent` /
  `OrthoCameraComponent` 与对应系统；瓦片按可见 chunk 合批并按 LRU 控制 GPU
  驻留。
- `World2D` 保留为不依赖 ECS/GPU 的独立 CPU 注册表，供工具、预览和单元测试使用。
  同一个逻辑场景不得同时走两套路径，跨边界通过显式复制/适配完成。
- CPU `Tilemap` 的首次写入若内存不足，单格与整图填充保持原状态；
  区域写入和区域复制返回失败，计数器不计入未完成操作，之后可重试。
- `copyTileRange` 支持同一张 Tilemap 的重叠区域复制，向右或向下移动时
  也按复制前的源格值生成结果，不会连锁覆盖。
- 世界坐标的单格及区域写入共用 `Tilemap::cellOrigin`，平移地图后不会
  将区域画笔错误地映射到世界原点附近。
- 世界坐标单格读写会拒绝非有限坐标、无效格尺寸和超出整数格坐标范围的点；
  无效写入不影响原点格或计数器，无效读取返回 `defaultTileId`。
  底层 `worldToCell` 仍保留旧的 `(0,0)` 哨兵返回，需区分有效性时用
  `tryWorldToCell`。
- 独立 2D 编辑器拾取也使用有检查的世界到格转换；无效或超范围的点
  返回不属于地图的坐标，画布忽略此类拖动事件，不会误画原点格。
- 编辑器视口拒绝非有限的相机、网格、平移与缩放输入；
  不能表示为浮点坐标的平移或锚点缩放也保持原视口状态。
- CPU 瓦片动画首次建立或扩展帧状态时若分配失败，不会推进时间基线，
  下一次 tick 可从原时间和帧状态继续。
- CPU 瓦片动画的长时间间隔保留 64 位毫秒差，整轮循环直接跳过，
  不会因 32 位截断而落到错误帧，也不随停顿时长逐帧遍历。
- CPU 瓦片动画累计每次 tick 不足 1 毫秒的余数；倒退时间会清除此余数，
  无动画表时不把经过的时间留给之后注册的动画。
- 独立的 `buildSpriteScene` 对单位精灵按行主序变换的绝对行和计算包围盒，
  相机范围同时考虑缩放、旋转及设计画幅适配，可保守剔除变换后的精灵；
  正式 Scene 的 Sprite 绘制由 `AYEntity` 系统负责。
- `.aytilemap` 存地图和碰撞/动画数据，`.ayatlas` 存纹理路径、网格、gutter、过滤与
  wrap 元数据；GPU 纹理由 AYRenderer 持有。
- 默认仍是 Present-lane 浮点 2D；普通单机和权威服务器 2D 物理走现有 Box2D
  路径。该路径不是跨平台 lockstep 真相。
- 需要帧同步或 bit-exact replay 时，显式选用 `SimTileWorld`、
  `TileLockstepSession` 和 `DeterministicGrid2D`。玩法瓦片状态使用 AYMath
  Q16.16 `Fixed32`，输入按 frame/peer/sequence 排序并生成稳定校验和。
- 定点网格后端当前只承诺 AABB 对 `Solid` 格的轴分离扫掠；OneWay、斜坡、旋转、
  冲量和动态体互撞仍属于 Box2D Present 路径，不能冒充确定性能力。

## 确定性瓦片状态示例

```cpp
ayt::ay2d::TileLockstepSession sim({.peerCount = 2});

ayt::ay2d::TileInputFrame input{.frame = 0, .peerId = 0};
input.commands.push_back({
    .sequence = 0,
    .cell = {4, 7},
    .operation = ayt::ay2d::SimTileCommandOp::AddScalar,
    .scalar = ayt::math::Fixed32::fromInt(1),
});
sim.submit(std::move(input));
```

每个 peer 即使没有命令也必须提交空帧；只有当前帧的全部 peer 到齐后
`advance()` 才推进。AYEntity 已由 DET-04 提供 Sim/Bridge/Present 分轨和
固定平移到表现变换的插值桥；网络传输、重发、输入预测和 rollback/Replay
仍由后续 DET-05–06 集成层负责，不嵌入 AY2D。

## 固定步 2D 动作片段

`AY2D/ActionClip2D.h` 提供普通固定步动作运行时。每个具名片段可以给每帧配置独立 tick 时长、UV、入帧事件、攻击盒、受击盒、无敌意图和可取消窗口。`ActionRuntime2D::step` 在连续 tick 上推进，接受已解析的目标世界坐标受击盒，默认每轮动作每目标至多命中一次；游戏侧负责伤害、队伍筛选及物理位姿。帧可设置 `resetHitsOnEnter`，在首次进入该帧时清空本轮命中账本，使同一目标在新窗口中再次可命中；该帧后续 tick 仍去重，未设置的相邻帧共享当前窗口。循环片段进入下一轮时也会重新开始账本。输入缓冲和取消使用同一 tick 时钟。调用方可保存/恢复 `ActionState2D`；状态带作者内容指纹，片段内容改变会拒绝恢复，需由游戏迁移。
`ActionStep2D::hitWindow` 给出本轮从 0 开始的窗口编号；它也存于 `ActionState2D`，恢复时会与当前帧作者数据核对。低层 Combat 同一 attack 要重复命中同一目标时，游戏需选择 `HitScope::Segment` 并把该编号映射至 `HitRequest::segment`，同时为每次命中提供唯一请求 ID。
每帧还可作者定义 `motionX/motionY` 的本地每 tick 位移意图。固定步先用
`previewMotion` 读取当前输入对应的位移而不推进状态，再让游戏的物理控制器
处理移动，最后用实际前后原点调用 `stepSwept` 或多人 `stepActionGroup2D`。
输出中的位移仍是作者意图，不能拿它覆盖碰撞后的位姿；旧片段的零位移保持
原内容指纹，非零位移变化会拒绝旧动作状态恢复。

多个角色同 tick 交手可用 `stepActionGroup2D`：先暂存所有角色即将进入的帧，
再用这些帧的受击盒与无敌窗口结算各自动作。双方同时命中或同 tick 闪避不受遍历顺序影响；
任一角色输入/时钟无效时，所有运行时与输出保持原样。最多 64 名角色，游戏可提供纯权限谓词；
伤害与物理移动仍由游戏在成功 step 后提交。

`AY2DEditor/ActionClipDocument2D.h` 提供版本 1 JSON 往返和内容校验，供工具界面编辑及保存。`AYEntity/ActionSpritePresenter2D.h` 只将运行结果的 UV/朝向显示到 Sprite；同一 Sprite 不应再由独立的 `SpriteAnimationSystem` 写入。此路线使用浮点几何，不接入现有确定性 Session 的 wire、profile、checkpoint 或 rollback。
高速冲刺跨过窄目标时可调用 `ActionRuntime2D::stepSwept`，提交上一个和当前角色原点；它沿直线路径检查本 tick 攻击盒，结果中的世界攻击盒仍是当前原点处的盒。单目标可提供 `ActionTarget2D::movement`；多人结算在 `ActionActor2D::previousPosition` 提供上一原点后，会对双方采用同 tick 相对直线扫掠，静止攻击盒也能命中横穿的目标。受击盒取当前帧形状与朝向并沿路径平移；途中转向和形状变化仍由游戏或物理适配层处理。双方都无上一位置时继续使用终点判定。
每个扫掠命中的 `ActionHit2D::contactTime` 给出本 tick 归一化 0..1 的首次接触时刻；同一攻击盒面对多个受击盒取最早值。只做终点判定的 `step` 报告 1。攻击盒仍按作者顺序选择，命中结果仍按目标 ID 排序，不能把结果顺序当作接触时间顺序。
若物理路径拐弯，调用 `stepPath` 并提供一个 tick 内按 0..1 时间排序的 2..33 个实际原点；目标可独立提供 `ActionTarget2D::path`，多人群组可填 `ActionActor2D::path`。运行时合并双方路径断点做相对扫掠，避免把拐角当成对角捷径。路径只描述平移，帧内转向和受击盒变形仍由游戏或物理层处理。
`stepSwept`、`stepPath` 和 `stepActionGroup2D` 可选传入最多 256 个有效的世界坐标静态障碍盒。运行时沿攻击者实际路径求每个攻击盒首次碰障时间，只允许更早发生的命中；同时接触按受阻处理。调用方负责从 Tilemap/物理世界提取本 tick 的障碍，并决定材质、队伍、穿透等玩法规则。该输入不表示动态障碍、帧内形变或完整物理查询；非法障碍使本次状态和输出保持原样。
这三个入口另有接收 `ActionMovingBlocker2D` 的重载：调用方提供障碍在 tick 末的世界盒，以及从 0 到 1 的 2～33 个实际原点。每个障碍路径与攻击路径按时间断点合并，按相对运动求首次接触；静态与移动障碍共用每个攻击盒的阻断时间，总数最多 256。它支持平移的门或掩体，不推导物理运动，也不支持帧内旋转/形变；无效路径或盒不会推进动作及群组结果。
瓦片地图可使用 `AY2D/ActionTileBlockers2D.h` 的 `collectActionTileBlockers2D`：它先用 `previewStep` 无状态取得本 tick 攻击盒，再沿角色实际路径逐段从 `TilemapCollisionQueryAdapter` 只收集攻击盒扫过且匹配标志的碰撞格。输出直接传给 `stepPath` 或 `stepSwept`；未传 mask 时只取 `Solid`，最多 256 个不同格，超限拒绝且不改输出。地图不得在收集和正式动作 step 之间被改动。此适配器使用完整格 AABB，不解释斜坡/单向平台的特殊几何或可穿透规则。
受击硬直或剧情打断可在 `ActionInput2D::interrupt` 提交：带名称会无视取消窗口启动指定片段，空名称会停止当前动作；两者都清空缓冲且保持连续 tick。

若游戏需要注册式确定性近战权威，可选用 `AY2D/DeterministicActionClipBridge2D.h` 的
`compileDetAttackOwner2D`，在 Session 封存前把一个非循环片段转换为
`DetAttackOwner2D`，再按 AYEntity 的既有安装顺序装入 Attack/Vitality。
该转换只接受连续的单一固定攻击盒；帧 UV 可变化，但事件、受击盒、无敌、取消窗口和
输入缓冲均不进入此策略，出现这些字段时直接拒绝。目标权限与伤害由调用方显式提供，
不能让普通 `ActionRuntime2D` 同时结算同一招式。这个可选目标
`AY2DDeterministicActionBridge` 不改变 AY2D 核心依赖。

文档根节点为 `{"version":1,"clips":[...]}`。每个片段含 `name`、`loop`、`frames`；逐帧 `uv` 和攻受击盒均为 `[minX,minY,maxX,maxY]`，其余字段是 `ticks`、`events`、`hitBoxes`、`hurtBoxes`、`invulnerable`、`cancelable`。盒坐标相对角色原点；左朝向以原点镜像 X。`events` 仅是入帧 ID，不自动产生伤害。

`AY2D_ActionArena` 是可交互的单房间命令行示例（`a` 近战、`d` 闪避、`.` 等待），展示片段输入缓冲、判定命中以及由示例规则消费无敌意图。它不包含美术或渲染关卡。

## Tilemap 编辑器预览时钟

独立 Tilemap 编辑器与主 AYEditor 的 Tilemap 画布共用
`AY2DEditor/TilemapPreviewClock.h`。它累计 UI 帧的不足 1 毫秒余量，暂停时不推进，
避免 60 Hz 预览每帧截断导致的动画变慢；不修改地图保存格式或 Scene 动画时间。

## 有界房间装配

`AY2D/RoomAssembly2D.h` 将作者制作的房间模板、四边连接口和固定种子装配为最多 16×16 个房间的有限 Tilemap 网格。`fixedTemplates` 可把指定行优先索引固定为某个作者模板，例如让起始室或终点室有确定内容；其余房间仍按种子选取。奖励所在房间取决于生成路径。模板内部必须能从中心走到四个连接口；装配产生一棵连接所有房间的树，在起点到出口的路径上放置奖励与上锁门槛，并用实际网格搜索验证：奖励可达、未开门无法到出口、领取后能够到达出口。无效模板或版本进入内建三房间回退，结果带诊断。
`extraConnections` 可在锁门两侧各自加入最多 32 条种子确定的额外邻接通道，形成环路但不跨越门槛隔断。默认 0 保留旧布局和身份；非零值进入内容指纹。对外部提供的关卡值再次验证时，会拒绝重复房间身份/位置、非相邻或重复连接、绕门路径和不在共享边界的门口。
`blockedConnections` 可把作者指定的相邻房间缝隙保持封闭。每项是升序的行优先房间索引对，列表按对排序且无重复；剩余邻接图必须连通。生成树和可选环路均不会越过这些封闭缝隙，奖励和锁门的可通关验证仍照常执行。空列表保持旧种子结果与身份，非空列表进入内容指纹。
`requiredConnections` 可指定生成树必须打通的相邻缝隙。列表同样按房间索引对排序且无重复，不能与封闭缝隙重叠，也不能自身形成环；剩余通道由种子补成生成树，门槛仍阻断到出口的必经路径。非空列表改变内容身份；留空继续使用原有深度优先生成路径与旧种子结果。
配置可选指定行优先的 `startRoom` 和 `exitRoom`；未设时仍为第一个与最后一个房间。两者必须是不同且不相邻的有效房间，以保证中间奖励房间存在。生成树从指定起点展开，奖励放在通往指定出口的树路径中段，出口前门槛保持必经；非默认位置改变关卡身份。
模板可选设 `startCell`、`rewardCell`、`exitCell`，分别在该模板承担起点、奖励或出口房间时作为室内落点。未设时沿用中心格；设定值必须是可从连接口走到的内部地面，且不能与内容标记重叠。落点参与内容身份，旧存档需按游戏规则迁移。

现有 Tilemap 编辑器制作的单个房间可通过 `captureRoomTemplateFromTilemap2D` 转为模板：先设置模板 ID 与四边连接口偏移，再指定地面、墙的 Tile ID。第三种 Tile ID、封闭的连接口或不连通的内部均会被拒绝，原模板保持不变。
`AY2DEditor/RoomAssemblyDocument2D.h` 还提供版本 1 的 UTF-8 JSON 配方往返。每个模板以 `#` 墙、`.` 地面的等宽行书写，配置完整保存连接口、室内角色落点、标记、固定房间、封闭和必通通道、权重与出现次数；种子写成十进制字符串，避免 JSON 工具丢失 64 位精度。加载拒绝未知字段、过大文件、无效布局及重复固定位置，并保持调用方原配置。它是内容制作格式，不是运行存档或自动资源加载器；读入后仍需先审计选定种子再发布关卡。

```json
{
  "schemaVersion": 1, "worldId": "sample-world", "version": 1,
  "seed": "12345", "roomColumns": 2, "roomRows": 2,
  "floorTileId": 0, "wallTileId": 1, "gateTileId": 2,
  "extraConnections": 0, "blockedConnections": [],
  "fixedTemplates": [{"room": 0, "templateId": "plain"}],
  "templates": [{
    "id": "plain",
    "rows": ["#######", "#.....#", "#.....#", "#.....#",
             "#.....#", "#.....#", "#######"],
    "northCol": 3, "eastRow": 3, "southCol": 3, "westRow": 3,
    "selectionWeight": 1, "minInstances": 0, "maxInstances": 0,
    "markers": [{"id": "cache", "kind": "object/cache", "cell": [2, 2],
                 "properties": {"prefab": "chest/oak"}}]
  }]
}
```
可用 `AY2D_RoomWalk --recipe AYRuntime/AY2D/demo/RoomWalk.ayrooms.json`
在命令行演示中读入该类配方；入口先审计配方内的种子，再开始交互。
游戏若使用通用资源管理器，可显式链接 `AY2DRoomResources`，并在启动加载线程前
调用 `registerRoomAssemblyResource2D()`。随后
`ResourceManager::load<RoomAssemblyResource2D>(path)` 可读取
`.ayrooms.json` 或 `.rmb`，返回只读配方值；二进制字节加载也使用相同校验。
这是可选的 CPU 内容资源入口，不会自动生成关卡。
`AY2D_RoomCook input.ayrooms.json output.rmb` 会先审计配方中的种子，再写入
带版本、长度、校验的 AYRM 运行时封套；输出已存在时拒绝覆盖，写入采用同目录
临时文件后发布。`AY2D_RoomWalk --cooked output.rmb` 可验证运行时读取。
`AY2D_RoomCookTree source-dir output-dir` 可递归制作整棵内容目录，保留相对
子目录并把复合后缀换成 `.rmb`。它最多接受 512 份配方、累计 64 MiB 原文与
64 MiB 输出；先校验、审计和编码所有配方，随后写入同级临时目录并整体发布。
目标目录或临时目录已存在、输入树含符号链接、任一配方无效时拒绝，原目标与
报告不变。输入和目标在制作期间应保持静止。
启用 AYResource 作者工具时，ProjectBuild 还会自动识别 `.ayrooms.json`，先校验
配方和选定种子，再按相对路径制作 `.rmb`，使用内容寻址缓存并登记为
`RoomAssembly2D` 资源；CookShip 仅接受通过 AYRM 校验的最终 `.rmb`。

模板可附加最多 32 个具名 `markers`，以类型和房间内可达地面格描述通用内容落点。生成结果为每个落点给出世界格坐标、房间索引及稳定 `persistentId`；游戏用它创建敌人、拾取物或交互对象，并自行决定规则和存档状态。模板标记必须有不同的 ID 与格子，且生成格不可占用起点、奖励或出口。修改标记会改变关卡内容身份。`AY2D_RoomWalk` 将未发现的标记显示为 M。
每个标记可带最多 16 个通用字符串 `properties`，键沿用标记 ID 格式且最长 64 字节，值为最长 256 字节的可打印字符串。JSON 与 `.rmb` 完整往返，并随生成标记进入活动房间创建计划。引擎不解释键值；游戏可用它选择预制体、内容表或自有对象参数。非空属性改变生成身份，旧无属性配方保留原身份。
`portalLinks` 可把两个固定房间内的具名标记连接为逻辑入口，最多 64 条，按唯一 ID 排序；可设单向或双向。生成的 `RoomPortalLink2D` 给出两端稳定标记 ID、世界格坐标及 `requiresGateOpen`。后者在入口跨越锁门分区时为真，游戏应在开门前禁用此链接，避免绕过奖励门。逻辑链接不凿开 Tilemap，也不自动移动实体或渲染门内画面；这些行为接到空间连接基础接口或游戏传送逻辑。无链接的旧配方身份不变。
游戏可用 `resolveRoomPortal2D` 按链接 ID 与进入的标记 ID 查询目的端；它统一检查单向/双向和锁门条件，并保持失败输出不变。传入的关卡须预先验证且保持不变；接近范围、角色位置变换、相机与空间查询的实际接线仍归调用方。
若标记可被移除，实际穿越使用 `resolveActiveRoomPortal2D` 并传入生成身份匹配的 `RoomMarkerState2D`；入口或出口标记已消耗时拒绝穿越。无状态版本仍可用于静态拓扑预览。
`listActiveRoomPortals2D` 为指定房间列出相同方向、锁门与标记消耗约束下的所有可用出边，供导航、空间查询或视图规划复用。它只生成连接结果，不启动资源加载或递归渲染。
`portalLinks.clockwiseQuarterTurns` 可为每条链接编写 0～3 次顺时针直角旋转，默认 0 保持旧内容身份。反向穿越的解析结果自动携带逆旋转。`makeRoomPortalTransform2D` 将已解析入口/出口格中心和格子世界尺寸变成同一个世界空间刚体变换；角色位置用 `mapRoomPortalPoint2D`，速度、视线等方向用 `mapRoomPortalVector2D`。移动、查询和门内视图必须共享同一次解析得到的变换；何时触发传送仍由游戏判断。
`listNearbyRoomPortals2D` 在同一活动入口集合上按观察点到源标记格中心的世界距离过滤，提供可选的门内视图距离上限。它不做遮挡判断，也不安排递归渲染。
`prepareRoomPortalStep2D` 将活动连接、刚体变换、生成身份和宿主已发布的目标内容版本封装为一次单跳请求；`validateRoomPortalStep2D` 在使用前复核门状态、端点与目标版本。`projectRoomPortalPose2D` 将角色姿态或查询射线映射到目标房间，`projectRoomPortalView2D` 用同一请求生成对侧相机和源格矩形裁剪框，并且只对视图应用渲染距离限制。实际 Entity/物理绑定切换、射线继续查询和门内画面绘制仍由宿主在验证成功后提交；目标房间未驻留时无法准备请求。
`raycastRoomPortal2D` 在消费前复核相同连接与目标版本，再对宿主提供的目标
`ITileCollisionQuery` 执行一次射线查询；返回本跳的门 ID、映射射线和命中。
`AYPhysics2DBridge::transferRoomPortalBody2D` 可在同一固定游戏 tick 把映射后的
位置、速度和碰撞层作为单条 Box2D 命令入队。目标 Entity 归属和门内图像仍由
宿主发布；渲染距离不限制穿越。
`RoomMarkerState2D` 记录已消耗标记的稳定 ID；读档先校验其生成身份和 ID。`planRoomMarkerActivation2D` 对当前活动房间与已发布对象求出按 ID 排序的创建、撤销和期望集合。游戏成功完成对象变更后才替换已发布集合；对象自身的状态仍交给世界状态账本。`removeRoomMarker2D` 令已领取物品或已清除对象在房间重新激活时不再出现。
`saveRoomMarkerStateDocument2D` / `loadRoomMarkerStateDocument2D` 提供独立的版本 1 JSON 消耗记录，读写前与重建的关卡身份及标记 ID 核对；错误不会覆盖原状态或输出。它只保存消耗 ID，对象属性、生命和库存仍随游戏的世界存档保存。

`selectionWeight` 为 0..1000 的整数。默认 1 保留旧的等概率种子结果；0 排除随机抽取，但仍可通过 `fixedTemplates` 指定特殊房间。权重变化进入内容身份；至少一个模板须有正权重。
模板还可设置 `minInstances` 和 `maxInstances`，保证或限制整关出现次数；最大值 0
表示无限制，固定房间计入次数。零权重模板的最小次数只能由固定房间满足。
配置无法填满关卡时会进入带诊断的安全回退。未设置次数约束时保留旧种子结果与身份；
设置或更改约束会改变 `generationId`，旧存档需要显式迁移。
正式内容发布前可先调用 `validateRoomAssemblyConfig2D`，直接获得模板、连接口、
固定位置和次数约束的错误，不会生成回退关卡；再对作者选定的 1～256 个不同种子
调用 `auditRoomAssemblySeeds2D`。报告逐种子记录生成身份、每种模板次数、回退或
通关验证结果。审计不修改原配置，也不保证未检查种子的结果；发布流程应把
`valid=false` 视为失败，而不是发布内建回退内容。

`generationId` 包含 World ID、格式版本、种子及作者内容指纹；各房间、起点、奖励、门槛和出口得到稳定 ID，可由游戏登记到 `WorldStateLedger`。模板或格式变化会改变身份，旧存档需要游戏侧迁移。`applyRoomLevelToTilemap2D` 将墙和门槛写为 Solid，地面写为 Empty；`editRoomTile2D` 可修改已应用关卡的单格，并返回半开 dirty `TileRect`。地图碰撞查询立即读取新标志；若使用 `AYPhysics2DBridge/ChunkedTileCollisionBody2D.h`，应在物理静止边界把 dirty 区域传给 `rebuildRegion`，只更新相交分块。`AY2D_RoomWalk` 提供 WASD 操作的多房间命令行关卡。
若关卡由 `TileEditJournal2D` 独占格子写入，则使用 `editRoomTileWithJournal2D` 提交门槛或其他单格修改，传入当前 token 与预期旧 Tile ID。成功后各消费者用自己的旧 token 调用 `changesSince`，分别领取同一次修订的脏分块；旧直接编辑入口不得与同一地图的 Journal 混用。

读档时将保存的 `generationId` 交给 `restoreRoomLevel2D`，先核对当前种子、版本和模板内容，再把 T01 游戏状态记录应用到生成实体；身份不符时返回错误并保留旧输出，迁移由游戏侧显式处理。
