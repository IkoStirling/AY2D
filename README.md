# AY2D

AY2D 是 AY Engine 的 2D 世界与呈现模块，提供 Tilemap、Sprite、正交相机、图集、瓦片动画和碰撞查询。内存分块源可把多个 16×16 地图块按坐标装配进有限的 CPU Tilemap；磁盘异步流送及稀疏常驻仍待实现。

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
- 图块碰撞 flags、图块动画帧编辑；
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
不规则切片、逐帧时长、事件和命名片段仍留给后续独立 clip 资产，而不扩张当前组件。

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
确认网格，也可切到 Free Regions 直接框选。Tiled 图片集合、Wang Set、旋转的
TexturePacker frame 与需要恢复 pivot 的 trimmed frame 仍不做部分导入；当前会给出
明确的不支持原因，避免产生看似成功但内容错误的 Tile。

整图 Tiled 交换当前面向正交 JSON 地图：导入支持原始数组、CSV、Base64 原始数据，
以及 Base64 的 zlib/gzip 压缩层；非负坐标的 infinite chunks 可沿用图层编码或
指定自己的编码。外部 TSX 的逐瓦片名称、AY Tile ID、碰撞属性、对象碰撞标记和
动画也会导入，图片路径按 TSX 所在目录解析。数据长度、压缩流、图集范围或 XML
无效时会报错并保留原作者文档。导出仍写有限地图的 JSON 数组层。
Tiled 单格翻转位因 AY 作者层尚无对应字段会被移除并提示。AY Terrain 规则和 Stamp
定义是编辑器元数据，导出时会保留已解析的 Tile 结果并给出提示。zstd 图层压缩、
负坐标 chunks、图片集合 tileset 仍不支持。

```powershell
cmake --build <build-dir> --target AY2D_Editor
```

## 引擎骨架选择

- 正式运行时只使用 `AYEntity` 的 `TilemapComponent` / `SpriteComponent` /
  `OrthoCameraComponent` 与对应系统；瓦片按可见 chunk 合批并按 LRU 控制 GPU
  驻留。
- `World2D` 保留为不依赖 ECS/GPU 的独立 CPU 注册表，供工具、预览和单元测试使用。
  同一个逻辑场景不得同时走两套路径，跨边界通过显式复制/适配完成。
- 独立的 `buildSpriteScene` 对单位精灵按行主序变换的绝对行和计算包围盒，
  可保守剔除旋转、缩放及切变的精灵；正式 Scene 的 Sprite 绘制由 `AYEntity` 系统负责。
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
