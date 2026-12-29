# 路灯

每个非分区关卡使用一个 Road Spawner Manager。首次 Bake Road Spawner Network 会创建管理器，后续烘焙会保留管理器设置。请将插件的 Content 和 Runtime 模块一起保留到打包阶段。

## 修改间距

1. 在 World Outliner 选中 Road Spawner Manager，打开 Details 的 Placement。
2. 修改 Single Lane Spacing、Two Lane Spacing 或 Four Lane Spacing。默认同侧间距为 24、32、40 米，模型缩放为 0.8、1、1.2。
3. 点击 Rebuild Street Lights，检查结果后保存关卡。Crosswalk Setback 控制首尾灯距斑马线外缘的目标距离，默认 5 米。中间按中心线弧长均分，因此间距是目标值。若两端灯位相距不足目标间距的 45%，合并为一处居中灯位。无斑马线时沿整条路排布。双道和四道成对布灯，一侧受阻会跳过整对。
4. 单条样条的 Street Lights 可覆盖间距和缩放，0 表示沿用默认值。单道默认沿绘制方向的右侧，Flip Single Side 可以换边。修改样条设置后重新 Bake。已导入静态路网则展开 Imported Routes，按路名找到 Options，修改后只需 Rebuild Street Lights。

关闭 Enable Street Lights 后点击 Rebuild Street Lights 会清空自动实例。Clear Street Lights 只清除当次结果，下一次重建会按现有开关重新布灯。手动摆放的灯不受影响。

Road Edge Offset 从路面外缘向外量取，默认 0.45 米。需要有可碰撞的路肩承托底座。过街保护以生成的斑马线为准，两端分别延长 3 米，并向两边各留 4 米。其他独立人行道网格没有自动语义识别。

## 灯光

Preview Night 和 Preview Day 只预览灯本身，场景的太阳、天空和曝光由项目控制。运行时每秒计算一次可见平行光的亮度乘太阳高度正弦，加上天空光亮度的 10%。这是项目内的相对值。默认低于 0.25 开灯，达到 0.2875 关灯，渐变 3 秒。Automatic Lighting 关闭时保持熄灯。

天气蓝图可以调用 Set Ambient Brightness 输入非负亮度，传入负值恢复场景检测。通过 Get Night Factor 和 Get Active Light Count 调试。实际光源使用无动态阴影的聚光灯，默认 120 米内最多 32 个。照明强度需结合项目曝光调整。远处保留三级 LOD 灯杆和发光灯罩，不铺设额外地面光斑。

替换模型时采用底座原点，+X 为伸臂方向，+Z 为竖直方向。当前聚光灯局部位置为 (186, 0, 718) 厘米，随模型缩放。灯罩材质通过 Custom Primitive Data 的第 0 个浮点值取得开灯比例。不同尺寸灯型需要匹配以上锚点。
