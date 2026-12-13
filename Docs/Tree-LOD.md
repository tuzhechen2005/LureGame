# 桦树细节层级的重建与核验

主湖和林道共用 `/Game/Fishing/Trails/SM_BirchLOD`。近景 LOD 0 保留原扫描模型。远景保留完整树干和枝条，按固定种子 717113 逐级筛选整簇叶片，并按保留比例的平方根倒数放大剩余叶片，维持树冠密度。

## 重建

本次使用 Blender 5.2.1 和 UE 5.8，各自使用内置 Python。工程需启用 PythonScriptPlugin、EditorScriptingUtilities 和 ProceduralMeshComponent。输入为 `ArtSource/Realistic/SM_Birch.fbx` 和已绑定原材质的 `/Game/LureArt/SM_Birch`。源模型的材质槽 1 必须为叶片。

在 PowerShell 中依次运行以下命令。其他机器请替换工程和工具路径。

~~~powershell
Set-Location -LiteralPath 'D:\LureGame'
& 'D:\blender.exe' -b --factory-startup --python-exit-code 1 --python 'Tools\build_tree_cards.py'
if ($LASTEXITCODE -ne 0) { throw '生成远景树模型失败' }
& 'D:\epic\UE_5.8\Engine\Binaries\Win64\UnrealEditor-Cmd.exe' 'D:\LureGame\LureGame.uproject' -run=pythonscript '-script=D:\LureGame\Tools\build_tree_lods.py' -unattended -nop4 -nosplash -nullrhi '-abslog=D:\LureGame\Saved\Logs\BuildTreeLOD.log'
if ($LASTEXITCODE -ne 0) { throw '导入或核验树模型失败' }
Select-String -Path 'Saved\Logs\BuildTreeLOD.log' -Pattern 'LogPython: TREE_LOD'
~~~

[Blender 脚本](../Tools/build_tree_cards.py) 本次识别出 45,151 个独立叶片网格，在 `ArtSource/TreeLODs` 输出三个 FBX。[UE 脚本](../Tools/build_tree_lods.py) 首次复制原树，后续重建只替换派生资产的 LOD 1–3。若修改原树，需先同步派生资产的 LOD 0 和材质槽。

## 核验

日志应以 `TREE_LOD_COMPLETE` 标记保存成功。下表为 2026-12-12 从 UE 导入后网格读取的结果。Screen Size 为屏幕尺寸阈值，实际切换距离随树木缩放和相机视角变化。

| LOD | Screen Size | 每棵三角形数 | 叶片三角形数 | 叶片几何面积（m²） |
| --- | ---: | ---: | ---: | ---: |
| 0 | 1.000 | 89,111 | 85,903 | 53.77 |
| 1 | 0.530 | 44,187 | 40,979 | 53.47 |
| 2 | 0.280 | 21,589 | 18,381 | 54.08 |
| 3 | 0.145 | 10,365 | 7,157 | 52.80 |

四级均有三个网格分区，枝条 1,859 个三角形、树干 1,349 个。脚本会检查阈值、分区数、LOD 0 三角形数及各分区相对原版的面积偏差小于 10%。顶点读取仅用于编辑器离线核验，打包游戏无需开启 CPU 访问。

运行游戏后，在 `TRAIL_FOREST` 日志中确认 `tree_mesh=SM_BirchLOD`。[林地加载逻辑](../Source/LureGame/CoveWoodland.cpp) 在派生资源缺失时回退到原树。沿林道走近树冠，再从主湖和两塘观察对岸，检查叶片密度、树影和倒影在切换时是否突变。几何面积未扣除透明贴图，实际观感和帧时间仍需实机验证。
