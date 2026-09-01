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

## 引擎骨架选择

- 正式运行时只使用 `AYEntity` 的 `TilemapComponent` / `SpriteComponent` /
  `OrthoCameraComponent` 与对应系统；瓦片按可见 chunk 合批并按 LRU 控制 GPU
  驻留。
- `World2D` 保留为不依赖 ECS/GPU 的独立 CPU 注册表，供工具、预览和单元测试使用。
  同一个逻辑场景不得同时走两套路径，跨边界通过显式复制/适配完成。
- `.aytilemap` 存地图和碰撞/动画数据，`.ayatlas` 存纹理路径、网格、gutter、过滤与
  wrap 元数据；GPU 纹理由 AYRenderer 持有。
- 当前仍是 Present-lane 浮点 2D。确定性 Sim-lane 属于后续独立里程碑，不在本骨架中
  暗中引入。
