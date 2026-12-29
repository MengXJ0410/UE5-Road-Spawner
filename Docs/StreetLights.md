# 路灯

每个非分区关卡使用一个 Road Spawner Manager。首次 Bake Road Spawner Network 会创建管理器，后续烘焙会保留管理器设置。请将插件的 Content 和 Runtime 模块一起保留到打包阶段。

## 修改间距

1. 在 World Outliner 选中 Road Spawner Manager，打开 Details 的 Placement。
2. 修改 Single Lane Spacing、Two Lane Spacing 或 Four Lane Spacing。默认同侧间距为 24、32、40 米，同组的 Single Lane Lamp Scale、Two Lane Lamp Scale、Four Lane Lamp Scale 分别控制三种路灯的大小，默认是 0.8、1、1.2 倍。1 倍对应约 7.5 米高。单条道路的 Scale 大于 0 时直接采用这个倍数，填 0 恢复跟随全局设置。
3. 点击 Rebuild Street Lights，检查结果后保存关卡。Crosswalk Setback 控制首尾灯距斑马线外缘的目标距离，默认 5 米。中间按中心线弧长均分，因此间距是目标值。若两端灯位相距不足目标间距的 45%，合并为一处居中灯位。无斑马线时沿整条路排布。双道和四道成对布灯，一侧受阻会跳过整对。
4. 单条样条的 Street Lights 可覆盖间距和缩放，0 表示沿用默认值。单道默认沿绘制方向的右侧，Flip Single Side 可以换边。修改样条设置后重新 Bake。已导入静态路网则展开 Imported Routes，按路名找到 Options，修改后只需 Rebuild Street Lights。

关闭 Enable Street Lights 后点击 Rebuild Street Lights 会清空自动实例。Clear Street Lights 只清除当次结果，下一次重建会按现有开关重新布灯。手动摆放的灯不受影响。

Road Edge Offset 从路面外缘向外量取，默认 0.45 米。需要有可碰撞的路肩承托底座。过街保护以生成的斑马线为准，两端分别延长 3 米，并向两边各留 4 米。其他独立人行道网格没有自动语义识别。

## 灯光

Preview Night 和 Preview Day 只预览灯本身，场景的太阳、天空和曝光由项目控制。运行时每秒计算一次可见平行光的亮度乘太阳高度正弦，加上天空光亮度的 10%。这是项目内的相对值。默认低于 0.25 开灯，达到 0.2875 关灯，渐变 3 秒。Automatic Lighting 关闭时保持熄灯。

天气蓝图可以调用 Set Ambient Brightness 输入非负亮度，传入负值恢复场景检测。通过 Get Night Factor 和 Get Active Light Count 调试。实际光源使用无动态阴影的聚光灯，默认 120 米内最多 32 个。照明强度需结合项目曝光调整。远处保留三级 LOD 灯杆和发光灯罩，同时使用实例化路面光斑和灯头光晕。

替换模型时采用底座原点，+X 为伸臂方向，+Z 为竖直方向。当前聚光灯局部位置为 (186, 0, 718) 厘米，随模型缩放。灯罩材质通过 Custom Primitive Data 的第 0 个浮点值取得开灯比例。不同尺寸灯型需要匹配以上锚点。

## 远景照明

选中 Road Spawner Manager，在 Details 的 Lighting 下调整后重新点击 Preview Night 预览。已有路灯关卡加载新版插件就会生效，无需重新烘焙。Preview Day 可退出夜景预览。

- Distant Ground Strength 默认 0.008，控制模拟路面亮度。设为 0 关闭。光斑中心按灯臂方向向道路内侧偏移，初始化时按道路碰撞面校正高度和倾角。
- Distant Halo Strength 默认 0.15，控制远处灯头的可见度。设为 0 关闭。光晕随视深从约 45 米到 145 米渐显。
- Light Distance 默认 120 米。在其 70% 至 100% 区间按距离降低真实光源权重。超出 Max Active Lights 预算的灯也会得到模拟光斑。每盏灯的模拟权重等于 1 减真实权重，换位时先淡出再回收。
- 灯杆、光斑和光晕共享夜间系数。模拟光不照亮动态物体，不产生阴影。急坡、桥头和遮挡处的光斑属于近似效果。光斑和光晕使用固定暖色，Light Temperature 仅控制真实聚光灯。
- 同一地图只需要一个控制器。真实灯池以本地第一台玩家相机为准，编辑器使用当前视口。未针对分屏独立分配预算。

## 扩大路灯的照射范围

在 Road Spawner Manager 的 Details 中展开 Light Distribution，调完后点击 Preview Night 重新预览。无需重建道路或灯杆。点击 Preview Day 退出预览，保存关卡即可保留参数。

| 参数 | 默认值 | 作用 |
|---|---:|---|
| Inner Cone Angle | 35° | 近景中心亮区半角。实际值会限制在外锥角以内 |
| Outer Cone Angle | 65° | 近景照射半角。想让光往两侧散开，先调这一项 |
| Attenuation Radius | 23 米 | 单盏灯的最大照射距离。高灯杆会自动保底至缩放倍数乘 11.5 米 |
| Ground Light Width | 14 米 | 模拟光斑横跨道路的宽度 |
| Ground Light Length | 26 米 | 模拟光斑顺着道路的长度。灯与灯之间太暗时可调大 |
| Ground Light Softness | 0.75 | 0 到 1。调大会让模拟光斑边缘更柔和，亮区更集中 |

光斑长宽会乘以每盏灯的实际缩放。Lighting 中的 Light Intensity 默认调为 36 流明。Performance 中的 Light Distance 仍控制相机附近使用真实聚光灯的范围。增大光锥角和衰减半径可能提高 GPU 开销。

想恢复旧布局的光照效果，按表格顺序填入 24、52、15.5、10、16、0.5，再把 Light Intensity 调回 24。
