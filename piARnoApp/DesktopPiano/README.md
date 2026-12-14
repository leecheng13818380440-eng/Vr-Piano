# 电脑摄像头跟练 · 2026-12-14

在 piARnoApp 目录运行 `python DesktopPiano/build.py D:/piARnoBuild D:/piARnoBuild/PianoCamera.html`。需先备好本地授权的 assets/moon81.bin，见根目录 1.19 记录。输出内嵌第 81 号的关节、键位、音色与许可，限非商业用途，不提交生成文件。

用 Edge 打开，直接播放可看虚拟键盘。点击开启摄像头，授权后优先选 OBSBOT。固定镜头拍全 73 键，选择对齐琴键，按低音端后角、高音端后角、高音端前角、低音端前角点选四次。按设备与分辨率在本地记忆四角。画面不录制，音符由 Web MIDI 读取 Digital Piano。点击连接钢琴，允许 MIDI，点跟练再开始。和弦容差 120 毫秒。拖动进度或切换模式重置本轮计数。

用 `node DesktopPiano/test.js D:/piARnoBuild/assets/moon81.bin` 验证 874 组、1473 次起音、错键和超时、键位和透视投影。已在 Windows 检测到摄像头和钢琴端口，Edge 已验证离线预览。待用户授权摄像头及 MIDI 后实测镜头角度、延迟与对齐。当前不从摄像头识别学生指法。
