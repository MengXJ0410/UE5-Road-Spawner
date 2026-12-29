# UE5道路生成器

**Road Spawner · 0.2.0 Beta** | UE 5.8 Editor · Windows x64 · MIT

用 UE 原生样条画路，自动生成平交路口、圆角边坡、斑马线和导向标线。烘焙结果是普通 Static Mesh Actor，可直接在关卡中检查和更换材质。无需 Blender。生成时需要外部 Python。

![在空白 UE 5.8 工程用两条样条生成的斜交路口](Docs/intersection.jpg)

[自动路灯使用指南](Docs/StreetLights.md) · 调整街段间距、斑马线退距、亮灯阈值与性能预算。

[护栏使用指南](Docs/Guardrails.md) · 选择布置侧、切换双车道三杆与四杆、调整路肩位置或单独重建护栏。[开发日志](Docs/DevelopmentLog.md)

## 安装

目前是源码插件。推荐先在空白、非世界分区的 C++ 测试项目中安装。需要能编译 UE 5.8 C++ 项目的 Visual Studio 工具链，以及 64 位 Python。开发测试使用 Python 3.13。

关闭目标编辑器，在项目根目录打开 PowerShell，执行下列命令。

```powershell
git clone https://github.com/MengXJ0410/UE5-Road-Spawner.git Plugins/RoadSpawner
python -m venv .road-python
$py = (Resolve-Path .road-python/Scripts/python.exe).Path
& $py -m pip install -r Plugins/RoadSpawner/requirements.txt
$env:ROADSPAWNER_PYTHON = $py
```

从这个 PowerShell 启动 UE，或把 ROADSPAWNER_PYTHON 设置为 Windows 用户环境变量并重新启动启动器。变量值是 python.exe 的绝对路径。不设置时调用 PATH 中的 python，禁用用户级 site-packages。无需开启 UE 内置 Python 插件，除非运行自动化测试。

重新生成项目文件，编译 Development Editor。在 Edit → Plugins 搜索 Road Spawner，启用并重启。下载 ZIP 时请确保目录只有一层，即 Plugins/RoadSpawner/RoadSpawner.uplugin。

## 第一个路口

1. 在非 World Partition 地图中，从 Place Actors 搜索 **Road Spawner Path**，拖入两条路径。默认长度约 160 米。没有地面时，可以在大纲中选中路径后按 F 聚焦。
2. 让两条线在同一高度相交。例如第一条放在 (-8000, 0, 20)，第二条放在 (0, -8000, 20)，第二条 Yaw 设为 90°。坐标单位是厘米。需要光照才能看清路面。
3. 选中路径，在 Details 的 Lanes 选择单车道、双车道或四车道。选中样条控制点拖动，Alt 拖动可增加控制点。闭合环路使用样条组件的 Closed Loop。
4. 选中一条路径点击 **Bake Current Level**，或选择 **Tools → Bake Road Spawner Network**。保存关卡和新资产。之后每次修改样条都要重新烘焙。

| 道路 | 铺装总宽 | 标线 |
| --- | ---: | --- |
| 单车道 | 5.6 m | 白边线和人行横道 |
| 双车道 | 10 m | 白色中心虚线、停止线和适用的箭头 |
| 四车道 | 17.4 m | 中央黄线、分道线、停止线和按车道分配的箭头 |

每条机动车道宽 3.70 m，双车道与四车道外侧白线中心到路边均为 1.30 m。斑马线沿局部道路法向横穿，路缘圆角、空间和其他标记决定退让距离。右侧通行，部分入口有菱形预告或“慢”字。规则用于游戏美术。

## 输出与限制

- 每次烘焙扫描当前关卡的全部路径，替换同一关卡带 RoadSpawner.Baked.v1 标签的静态网格 Actor。复制输出后若要单独保留，请移除副本的该标签。旧网格资产保留在 /Game/RoadSpawner，清理前检查引用。生产项目先备份。
- 路面使用复杂碰撞，白色与黄色标线无碰撞。默认材质 M_Asphalt、M_White、M_Yellow 可以直接编辑。UV 按本次烘焙的局部 XY 每 4 米平铺。打包前请保留编辑器插件和路径源数据，运行时网格不需要 Python。
- 只支持同层相交，不处理立交、隧道、自动整地、植被清理或交通 AI。相邻路径高度会混合。请自行调节样条高度，避免自交或在锐角处挤压路肩。道路末端应延伸到目标中心线。过短的街段可能省略标记。
- 同步生成期间编辑器会等待。建议从小路网开始。中间文件在 Saved/RoadSpawner，生成失败请查看 Output Log 的 [RoadSpawner] 条目。每次烘焙会启动本地 Python，请只指定可信的解释器。
- 已在 UE 5.8.0 Windows 编辑器验证。尚未验证其他平台、引擎版本和打包构建。

## 测试

从仓库根目录用已安装依赖的 Python 运行：

```powershell
& $env:ROADSPAWNER_PYTHON -E -s -m unittest discover -s Resources/Python -v
```

Tests/smoke.py 仅用于临时空白工程。启用 Python Editor Script Plugin，使用 UnrealEditor-Cmd.exe 加载该工程和 /Engine/Maps/Entry，传入 -ExecutePythonScript=测试脚本绝对路径 -RenderOffscreen -unattended。检查日志中的 RS TEST PASS。脚本生成正交与斜交路网，检查重复烘焙、碰撞和地面射线。

## English quick start

Clone into Plugins/RoadSpawner in a UE 5.8 C++ project. Install requirements.txt into a Python virtual environment and set ROADSPAWNER_PYTHON to its absolute interpreter path before launching the editor. Build the Editor target and enable Road Spawner. Place Road Spawner Path actors in a non-partitioned level, edit their splines and lane presets, then choose Tools → Bake Road Spawner Network. Generated meshes live under /Game/RoadSpawner. Baking replaces tagged actors in the current level and retains old assets. This beta handles at-grade crossings only.

[MIT License](LICENSE)
