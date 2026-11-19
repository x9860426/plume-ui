本工程默认加载：
    SourceHanSansSC-Regular.otf   （必需；缺失时 CMake 配置会告警，运行全界面无字）
    SourceHanSansSC-Bold.otf      （可选；缺失时大标题回退 Regular）

16MB 字体不进 Git，清理构建目录/换机后最容易丢。可从同版本
0-Verify/assets/fonts/ 或上一版本 assets/fonts/ 复制回来。

也可以放任意 TTF/OTF 并改名 font.ttf（当前 AppWindow 仍优先读上面的
SourceHan 文件名；换字体时请同步改 src/app/AppWindow.cpp 的加载路径）。
示例（Windows 自带微软雅黑）：
    copy C:\Windows\Fonts\msyh.ttf font.ttf