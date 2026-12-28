# 双目桌面钢琴 V3.1（单手稳键版）

用两台 USB 摄像头跟踪一根食指，在横放的 A4 纸上弹 C4 到 B5。左右移动选音，向前伸到黑键区，敲纸发声。默认关闭滑音。

这是独立的 Python 程序。窗口标题为 `desk stereo piano - steady v3.1 (1 hand)`。启动脚本在仓库外寻找 Python 环境和手部模型，无需另一个版本的钢琴目录。

## 首次运行

准备 Windows、64 位 Python 3.12、中文字体和两台能输出 1280×720 的摄像头。程序请求 60 帧/秒，实际帧率取决于设备和推理速度。

在本目录打开 PowerShell。已有对应环境时，可直接激活它。新建环境时运行以下命令。

```powershell
$runtime = Join-Path $env:LOCALAPPDATA 'StereoDeskPiano'
py -3.12 -m venv "$runtime\.venv"
& "$runtime\.venv\Scripts\python.exe" -m pip install -r .\requirements.txt
.\run.bat --selftest
```

另行准备 [MediaPipe 手部模型](https://storage.googleapis.com/mediapipe-models/hand_landmarker/hand_landmarker/float16/1/hand_landmarker.task)，放在 `%LOCALAPPDATA%\StereoDeskPiano\hand_landmarker.task`。仓库不含模型，启动脚本不会自动下载。已有模型时，也可在当前 PowerShell 会话将 `$env:HAND_MODEL` 设为该文件的完整路径。

双击 `run.bat` 或在上述终端运行 `.\run.bat`。使用环境变量时从设置变量的终端启动。启动脚本优先使用已激活的虚拟环境。可用 `.\run.bat --cams 0 2` 指定两个摄像头编号，编号仅为示例。

## 标定和演奏

1. 固定相机和纸，两边都要看到整张纸和食指。先检查预览，按 `1` 或 `2` 切换对应相机，`X` 互换左右，`B` 切换采集驱动。
2. 按空格，移开手，按窗口提示依次点两幅画面中的纸角。点错按退格。绿框应贴住纸边。
3. 食指贴纸后按空格，保持接触滑动 8 秒，覆盖中央和四角。随后按提示依次在四个目标位置停稳，听到提示音再换位置。
4. 标定完成后，抬指再轻敲同一位置可连奏。V3.1 会检查落指轨迹，并过滤突跳、越界和双目视线差距过大的点。快速轻点仍可能漏响。
5. 移动相机或纸、切换设备、绿框偏移时按 `C` 重新标定。只有设备、机位和纸均未变时，才在起始页按 `L` 复用本地记录。

演奏中按 `Z` 重新校零，`M` 开关位移校准，`G` 开关滑音，`T` 测高度，`P` 回到演奏，`Q` 退出。按键没反应时先点击窗口，切到英文输入法。

## 离线检查与真人复测

用装好依赖的 Python 运行以下三项检查。它们使用模拟数据，无需连接相机或加载模型。

```powershell
$python = Join-Path $env:LOCALAPPDATA 'StereoDeskPiano\.venv\Scripts\python.exe'
& $python -B -X utf8 piano.py --selftest
& $python -B -X utf8 test_steady.py
& $python -B -X utf8 test_lift.py
```

真人测试时，先在 C5 和最右侧 B5 各轻敲 10 次，再在 C5 快速连敲 10 次。每组间隔 3 秒。最后悬空横移 5 秒，检查有无误响。分别记录实际敲击、发声、错音和漏响次数。离线检查不能估计真人准确率。

## 数据留在本机

程序会在本目录写入相机选择 `settings.json`、标定与演奏记录 `results.jsonl` 和运行日志 `run.log`。V3.1 的启动标志为 `single_steady_v31`。检查延迟时，`age_ms` 从确认帧算到发声指令，`first_age_ms` 从首次候选帧算起，均不包含扬声器延迟。

本目录的 `.gitignore` 只放行已列出的程序、测试和说明。请将模型、虚拟环境、标定记录、日志、影像和凭据留在本机，不要强制加入版本库。
