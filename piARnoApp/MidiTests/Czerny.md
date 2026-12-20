# Windows 车尔尼技巧训练

从顶部「技巧训练」选择 599、849 或 299。每十首为一个单元。分隔线上方是热身，包含原有基础、双手和真人课。下方是对应十首练习曲。建议先单手示范，再分手跟练，最后合手。按「下一课」会进入下一项并停在开头。单元目标是建议的练习重点。

## 数据与署名

Carl Czerny 作曲。以下 155 首的数字谱由 RANOTE 制作，采用 [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/)。各首所据版本、录入和核对说明见对应曲目页的 Source and licence。程序把谱面转换为 73 键练习事件，展开反复、调整速度和音域，依据指号所在位置匹配音符，自动补全指法和调整按键时长。数据转换与模拟动作由本项目完成。

- [Op.599](https://ranote.zzxxccvv.com/en/book/czerny-100) 第 1–100 首
- [Op.849](https://ranote.zzxxccvv.com/en/book/czerny-30) 第 1–30 首
- [Op.299](https://ranote.zzxxccvv.com/en/book/czerny-40) 第 1–15、17–18、21–22、24、27–28、30、36、39 首

其余 Op.299 第 16、19、20、23、25、26、29、31–35、37、38、40 首使用 [A5 Music Network 整册 MIDI](https://www.a5mic.com/en/piano/work/czerny__the-school-of-velocity-op299/) 作为本地待校练习。按长停顿切分为 40 段，暂按次序对应曲号，未核对逐首编号及音符。原录音转写可能多音或缺音，节拍网格按 4/4 近似，分手及指号由程序估算。不要把此版本当作定谱。仅在本地使用，未将曲目数据加入仓库。

「移八度」表示 E1–E7 以外的音向内移动八度，同一时刻重叠的同音键合并。手型和换指沿用现有动画系统，按动作匹配选用本地 FürElise 023、106、107 的换指片段，其余由程序模拟。正曲没有整首真人动作捕捉。真人热身保留原动作与原有估计指号。

## 本地构建

在 piARnoApp 目录运行 python MidiTests/BakeCzerny.py 输入目录 输出目录，输出目录为程序旁的 Czerny。Python 3 标准库即可。输入目录保存用户本地的 book.mid 和 155 首的数字谱。曲目标识为 czerny-op599-001 等，编号补足三位。来源页 https://ranote.zzxxccvv.com/en/s/czerny-op599-001 。将网站对应 /scores/曲目标识/play.json 和 score-1100.svg 保存为曲目标识直接拼接文件名。请将本文随本地数据保存。运行 Windows 程序 --test 验证加载、渲染和下一课。
