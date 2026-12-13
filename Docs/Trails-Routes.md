# 跨塘林道回归

## 路线和路桩

[CoveTerrain.h](../Source/LureGame/CoveTerrain.h) 使用世界 XY 坐标，单位为厘米。橙线 Amber 从沉木湾出发，经岔口到林隐塘（内部编号 3）。蓝线 Blue 从岔口到白雾潭（编号 4）。两线共用的节点是 `Amber[2]` 和 `Blue[0]`，坐标为 (-1730, -220)。跨塘时先逆行至岔口，再沿目标支路前进。

[CoveWoodland.cpp](../Source/LureGame/CoveWoodland.cpp) 按来路法线布置路桩。常规偏移 158 cm，倒数第二个节点偏移 242 cm。岔口橙桩需放在蓝线对侧，当前约为 (-1672, -367)。桩和角色的合计碰撞半径为 41 cm。

[LureTrails.cpp](../Source/LureGame/LureTrails.cpp) 在距岔口 185 cm 内优先引导玩家走向目标。外侧比较线段距离的平方，返程路线额外加上 180² cm²，避免在两条支路间反复改向。进入目标塘的 740 cm 岸线范围即触发发现。

## 离线回归

在工程根目录运行，需 Python 3.10 或更新版本，仅用标准库。第一条逐帧对准，第二条加入不同对准间隔和旧路桩负例。

~~~powershell
python Tools/check_trail_routes.py --strict
python Tools/check_trail_routes.py --strict --check-old-fork --interval 0 .1 .2 .25 .3
~~~

两种方向、步行和奔跑分别覆盖 6、8、10、12、15、20、24、30、60 FPS。间隔按秒输入并取整到帧。最大偏轨是移动子步到最近林道线段的距离。连续目标去重后，A → B → A 计一次回摆。严格模式下，未抵达或发生回摆都会返回非零退出码。

2026-12-12 两轮分别通过 36 组和 180 组，最大偏轨均为 148.5 cm，回摆均为 0。负例仅在内存中把岔口橙桩移回原侧并取消返程偏置。白雾潭至林隐塘的 30 FPS 步行在 (-1761, -42) 附近受阻，记录 1553 次回摆，符合预期。

## 引擎复核和扩展

同日 UE 编辑器和打包版的 `-LureTrailTest` 均零失败。按 30 FPS 步行，林隐塘至白雾潭用了 1058 步，反向 1082 步，两处发现记录均通过存档序列化检查。可在 `Saved/Logs` 下的 `JourneyEditor-LureTrailTest.log` 和 `JourneyPackaged-LureTrailTest.log` 搜索 `LURE_TRAIL cross`。

离线脚本读取上述 C++ 的路线、路桩和移动参数，近似模拟平面移动、碰撞及岸线投影，省略地形高度、生成树木、输入延迟和引擎浮点舍入。新增池塘时同步更新脚本中的水域编号、分支关系和测试方向，检查路桩在两个接近方向上的净空，再用 [LureTrailTest.cpp](../Source/LureGame/LureTrailTest.cpp) 验证实际通行与存档。
