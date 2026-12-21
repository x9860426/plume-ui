#pragma once
// 平台层只保留「控制台 UTF-8 编码初始化」这一项能力。
// 日志写入、格式与文件轮转全在 src/core/Log.cpp 与 LogSystem.cpp，
// 平台层不再持有第二份写入实现（想法 [016] 单源收编）。
namespace plat {

class ILogSink {
public:
    virtual ~ILogSink() = default;
    virtual void initConsoleUtf8() = 0;
};

ILogSink* createLogSink();

} // namespace plat
