# AY2D

AY2D 是 AY Engine 的 2D 世界与呈现模块，提供 Tilemap、Sprite、正交相机、图集、瓦片动画、碰撞查询和分块流送能力。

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

## 独立 2D 编辑界面（功能阶段）

`AY2D_Editor` 是当前首个独立作者工具，先聚焦 Tilemap 的完整操作闭环，暂不
接入 AYEditor，也暂不以最终视觉观感为目标。当前提供：

- 新建、打开、保存和另存 `.aytilemap.json`；
- 地图尺寸、图块尺寸与默认图块调整，调整尺寸时保留重叠区域；
- 铅笔、橡皮、区域填充、右键取样、图块编号面板；
- 笔划级撤销/重做、脏状态与标题提示；
- 图块碰撞 flags、图块动画帧编辑；
- 画布平移、锚点缩放、全图取景、网格和碰撞覆盖层。

图块目前使用“编号 + 确定性占位颜色”呈现；图集纹理预览、最终主题、停靠布局和
更完整的视觉反馈属于下一阶段。可复用的 `AY2DEditorCore` 不依赖 AYUI/AYEditor，
后续由 AYEditor 直接承载同一会话和数据模型，不复制编辑规则。

```powershell
cmake --build <build-dir> --target AY2D_Editor
```

## 引擎骨架选择

- 正式运行时只使用 `AYEntity` 的 `TilemapComponent` / `SpriteComponent` /
  `OrthoCameraComponent` 与对应系统；瓦片按可见 chunk 合批并按 LRU 控制 GPU
  驻留。
- `World2D` 保留为不依赖 ECS/GPU 的独立 CPU 注册表，供工具、预览和单元测试使用。
  同一个逻辑场景不得同时走两套路径，跨边界通过显式复制/适配完成。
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
