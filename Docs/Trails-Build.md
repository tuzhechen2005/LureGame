# River 版构建与调试

River 沿用 [Field 山湖实景](Field-20261213.md)。完整重建需要[桦树细节层级](Tree-LOD.md)。测量方法见[帧率和卡顿](Gamepad-Performance.md)。

在 Windows 的项目根目录打开 PowerShell 7，以下命令共用同一会话。示例路径对应本机 UE 5.8、MSVC 和 Windows SDK 开发环境。已有完整的 `Content` 时，可跳过资源重建。

## 编译编辑器

```powershell
$ErrorActionPreference = 'Stop'
$Root = (Get-Location).Path
$UE = 'D:\epic\UE_5.8\Engine'
$Editor = "$UE\Binaries\Win64\UnrealEditor-Cmd.exe"
$Project = "$Root\LureGame.uproject"
$Release = "$Root\Release\River-20261213"
& "$UE\Build\BatchFiles\Build.bat" LureGameEditor Win64 Development "-Project=$Project" -MaxParallelActions=3 -WaitMutex
if ($LASTEXITCODE) { throw '编辑器编译失败' }
```

改动角色头文件后重新编译再启动。若 `LureTrailTest` 报角色尺寸或反射字段偏移不符，关闭编辑器，核对编译期间是否又改了头文件，再重建编辑器目标。

## 按需重建新增资源

下表中的脚本均在 `Tools`。导入会更新对应的项目资产。保留 Journey 基础资源，特别是钓手布料、黑鲈与狗鱼贴图。项目已启用 UE 的 Python 与编辑器脚本插件。

| 内容 | 源文件生成 | UE 导入 |
| --- | --- | --- |
| 林道、地形、路桩和蕨类 | `build_trails.py`，读取 `CoveTerrain.h` 的路线 | `import_journey_trails.py` |
| 29 段拟音和环境声 | `build_trail_audio.py`，生成 WAV 和清单 | `import_journey_audio.py` |
| 钓手与装备表面材质 | 复用 Journey 钓手贴图 | `import_journey_finishes.py` |
| 塘边植物 | `build_pond_flora.py` | `import_journey_flora.py` |
| 炸水模型、追饵水影和传说鱼材质 | `build_pond_spray.py` 生成炸水模型 | `import_journey_ghost.py` |

```powershell
$Blender = 'D:\blender.exe'  # 本轮使用 Blender 5.2.1 LTS
$Python = 'D:\Anaconda\envs\yolo\python.exe'  # 可换成装有 NumPy、SciPy 的 Python
foreach ($Name in 'trails','pond_flora','pond_spray') {
    & $Blender --background --factory-startup --python-exit-code 1 --python "$Root\Tools\build_$Name.py"
    if ($LASTEXITCODE) { throw "生成失败 $Name" }
}
& $Python .\Tools\build_trail_audio.py
if ($LASTEXITCODE) { throw '音频生成失败' }
foreach ($Name in 'trails','audio','finishes','flora','ghost') {
    & $Editor $Project -run=pythonscript "-script=$Root\Tools\import_journey_$Name.py" -unattended -nop4 -nosplash -nullrhi "-abslog=$Root\Saved\Logs\Import-$Name.log"
    if ($LASTEXITCODE) { throw "导入失败 $Name" }
}
```

可选运行 `Tools/mix_trail_preview.py` 生成 20 秒离线试听。游戏使用 `Content/Audio/Trail` 下的独立声音。

### 重建 Field 山湖画面

先完成上面的基础资源导入。三个场景脚本使用同目录下的 `field_nodes.py`。所需的两张枝叶贴图与一张天空 HDRI 保存在 `ArtSource/Field`，[授权和来源](Credits.md)随项目提供。关闭正在使用源码资产的游戏窗口与 UE 编辑器后执行。

```powershell
& $Blender --background --factory-startup --disable-autoexec --python-exit-code 1 --python "$Root\Tools\build_field_scenery.py"
if ($LASTEXITCODE) { throw '远山与树木生成失败' }
foreach ($Name in 'import_field_scenery','import_field_weather','import_field_drizzle','field_gear_materials','import_journey_finishes') {
    $Extra = @()
    if ($Name -eq 'import_field_scenery') { $Extra += '-FieldMeshUpdate' }
    if ($Name -eq 'import_journey_finishes') { $Extra += '-FieldJacketOnly' }
    & $Editor $Project -run=pythonscript "-script=$Root\Tools\$Name.py" @Extra -unattended -nop4 -nosplash -nullrhi "-abslog=$Root\Saved\Logs\Import-$Name.log"
    if ($LASTEXITCODE) { throw "导入失败 $Name" }
}
```

`-FieldMeshUpdate` 更新已有的 FBX 网格。贴图沿用首次导入的版本，更换源图时需另行重新导入对应贴图。`-FieldJacketOnly` 只刷新钓手外套。第一人称材质使用 Journey 骨架的绑定姿势，单独执行 `field_gear_materials.py` 时加 `-RestoreFieldGear` 可还原原先的装备材质槽。命令行导入不会验证显卡着色器，打包后仍要运行截图验收。

### 重建 River 钓手、岸边和鱼体

先完成 Field 导入，保留 `ArtSource/StandardArms`、Journey 钓手图集、鱼体材质和河鲈资源。第一人称装备使用 Field 的十个材质槽。第三人称只更新六个身体部件，沿用现有外套着色、手套和钓具。

```powershell
function Import-RiverArt([string]$Name, [string[]]$Flags = @()) {
    & $Editor $Project -run=pythonscript "-script=$Root\Tools\$Name.py" @Flags -unattended -nop4 -nosplash -nullrhi "-abslog=$Root\Saved\Logs\River-$Name.log"
    if ($LASTEXITCODE) { throw "导入失败 $Name" }
}
& $Blender --background --factory-startup --disable-autoexec --python-exit-code 1 --python "$Root\Tools\build_journey_tackle.py" -- --river
if ($LASTEXITCODE) { throw '第一人称装备生成失败' }
& $Blender --background --disable-autoexec "$Root\ArtSource\RiverRig\JourneyTackle.blend" --python-exit-code 1 --python "$Root\Tools\check_river_grip.py"
if ($LASTEXITCODE) { throw '握持检查失败' }
& $Blender --background --factory-startup --disable-autoexec --python-exit-code 1 --python "$Root\Tools\check_river_fbx.py"
if ($LASTEXITCODE) { throw '导出的 FBX 握持检查失败' }
Import-RiverArt 'import_river_tackle'

& $Blender --background --factory-startup --disable-autoexec --python-exit-code 1 --python "$Root\Tools\build_journey_angler.py" -- --field-body
if ($LASTEXITCODE) { throw '第三人称钓手生成失败' }
Import-RiverArt 'import_journey_angler' -Flags '-FieldBodyOnly'
Import-RiverArt 'import_bank_detail'
Import-RiverArt 'apply_fish_motion'
Import-RiverArt 'apply_river_skin'
```

源模型与导出的动画 FBX 分别输出 `HAND_VALIDATED 49 poses` 和 `FBX_CONTACT_VALIDATED 49 poses`。在 `Saved/Logs/River-*.log` 中核对 `RIVER_RIG_IMPORTED bones=97 slots=10`、`FIELD_BODY_COMPLETE meshes=6 restored=0`、`BANK_DETAIL_COMPLETE`、`FISH_MOTION_COMPLETE` 和 `FISH_FINISH ready`。

## 打包与回归

用独立目录打 Win64 Development 包。先验证编辑器，再验证 `Release/River-20261213/Windows` 下的开发包。测试不导入玩家存档。

```powershell
& "$UE\Build\BatchFiles\RunUAT.bat" BuildCookRun "-project=$Project" -noP4 -platform=Win64 -clientconfig=Development -build -cook -stage -pak -archive "-archivedirectory=$Release" -UbtArgs=-MaxParallelActions=2 -utf8output
if ($LASTEXITCODE) { throw 'Windows 打包失败' }
& .\Tools\VerifyShore.ps1 -GameExe $Editor
& .\Tools\VerifyPackaged.ps1
& .\Tools\VerifyPadCapture.ps1
& .\Tools\VerifyRiseCapture.ps1
& .\Tools\VerifyCurrentCapture.ps1
& .\Tools\VerifyTrailCapture.ps1
& .\Tools\VerifyPhotoCapture.ps1
& .\Tools\VerifyJourneyCapture.ps1
```

- 前两项各跑 13 组无渲染测试。失败时查看 `Saved/Logs/JourneyEditor-*.log` 或 `JourneyPackaged-*.log`，定位 `FAIL` 与缺失的完成标记。
- 后六项需要可用的图形设备，依次检查手柄九帧、追水花七帧、雨夜鱼讯七帧、林道九帧与自然咬口、两尾传说鱼的四张留影、主湖流程和模型共 31 帧。均可加 `-CheckExisting` 复查现有输出。手柄、追水花、雨夜鱼讯、林道与留影还支持 `-Editor`。林道两种运行方式共用 `Saved/Trails`，请逐次验证。
- 测试关闭音频播放，脚步、环境混音和暂停表现需另行开声试听。

## 只读汇总验收

```powershell
& .\Tools\VerifyTrailsRelease.ps1 -SkipCaptures  # 画面检查尚未完成时，先核验 13 组打包测试
& .\Tools\VerifyTrailsRelease.ps1                # 完整验收，另查 7 帧雨夜鱼讯、7 帧追水花、9 帧手柄、31 帧主湖、9 帧林道和 4 张留影
```

两条命令均不启动游戏。脚本核对 River 包可执行文件和资源容器的最后写入时间、日志中的程序目录、启动参数、断言与正常退出标记。汇总只统计通过整组核验的断言。完整验收还会调用六个截图脚本的 `-CheckExisting`。若出现 `FAIL`，按列出的项目补跑测试或截图。重新打包后应重跑全部打包验证。

## 旧档与恢复

### 从旧版迁移本地进度

日常在工程根目录运行 `PlayGame.cmd`。它会调用 `Tools/StartRise.ps1`，旧版正在运行时等待玩家自行保存退出，再按 Enter 重试，Esc 取消。无人值守模式遇到占用时返回 3。新版若已有主档、备用档或迁移标记则直接启动。

启动器的 `$new` 指定目标版本。首次导入按 `$older` 中的顺序检查旧版，以第一个存在主档或备用档的版本为准。各版均使用各自 `Windows/LureGame/Saved` 目录。首次启动复制 Photos 中的 PNG，并将 SaveGames 下的主档和备用档整组校验复制到新版。相册同名同内容跳过，不同内容保留两份。关闭游戏后可用 `Tools/TestStartRise.ps1` 在临时目录验证启动与迁移逻辑。对外分发前请排除个人存档和照片。

### 只读验证存档格式

单独验证旧档时可显式指定文件。以下测试只读原件，在内存中保存、重读并逐字段比较。

```powershell
$Fixture = "$Root\Release\Gamepad-20261212\Windows\LureGame\Saved\SaveGames\WildwaterV1.sav"
$Log = "$Root\Saved\Logs\TrailEd-Trail.log"
& $Editor $Project -game -LureTrailTest "-LureReadFixture=$Fixture" -nullrhi -nosound -unattended -nosplash -nop4 "-abslog=$Log"
if ($LASTEXITCODE) { throw '旧档验证失败' }
foreach ($Marker in 'LURE_SAVE_READER PASS: explicit read-only fixture','LURE_SAVE_READER COMPLETE failures=0','LURE_TRAIL COMPLETE failures=0') {
    if (!(Select-String -LiteralPath $Log -SimpleMatch $Marker -Quiet)) { throw "日志缺少 $Marker" }
}
```

省略 `-LureReadFixture` 时只运行合成读档检查。
