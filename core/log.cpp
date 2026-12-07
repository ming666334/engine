#include "log.hpp"
#include <stringapiset.h>


namespace log_module {
    Level g_minLevel = Level::Debug;  // 默认最低日志等级为 Debug
    FILE* g_file = nullptr;  // 日志文件指针

    bool init(const char* filePath, Level minLevel) {
        // 初始化日志系统的实现
        // 打开日志文件并设置最低日志级别
        // 如果成功则返回true，否则返回false

        g_file = fopen(filePath, "a"); // 打开文件以追加模式
        if (!g_file) {
            OutputDebugStringA("无法打开日志文件\n");
            return false;
        }
        
        g_minLevel = minLevel;

        return true;
    }

    void shutdown() {
        // 关闭日志系统的实现
        // 关闭日志文件等资源
        if (g_file) {
            LOG_INFO << "日志系统关闭，日志文件已关闭";
            fclose(g_file);
            g_file = nullptr;
        }
    }

    std::string wideToUtf8(const wchar_t* s) {
        if (!s) return "<null>";
        int n = WideCharToMultiByte(CP_UTF8, 0, s, -1, nullptr, 0, nullptr, nullptr); // ① 问长度
        if (n <= 0) return "<convert failed>";
        std::string out(static_cast<size_t>(n), '\0');                                 // ② 分配
        WideCharToMultiByte(CP_UTF8, 0, s, -1, out.data(), n, nullptr, nullptr);       // ③ 真转换
        out.resize(static_cast<size_t>(n) - 1);                                        // ④ 砍掉结尾 \0
        return out;
    }

    std::string Log::getTimeString() const {
        // 获取当前时间的字符串表示
        auto now = std::chrono::system_clock::now();  // 从系统时钟获取当前时间点
        auto t = std::chrono::system_clock::to_time_t(now);   // 将时间点转换为time_t类型
        std::tm tm_val{};

        #if defined(_WIN32)
            localtime_s(&tm_val, &t);
        #else
            localtime_r(&t, &tm_val);
        #endif

        auto dur = now.time_since_epoch();
        auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(dur) % 1000;

        std::ostringstream oss;
        oss << std::put_time(&tm_val, "%Y-%m-%d %H:%M:%S")
            << "." << std::setw(3) << std::setfill('0') << ms.count();
        return oss.str();
    }

    Log::Log(const char* file, int line, Level lv) {
        enabled = (lv >= g_minLevel);  // 根据日志等级判断是否启用
        if (!enabled) {
            return; // 如果日志等级低于最低等级，则不启用
        }
        // 构建日志消息的前缀，包括文件名、行号和日志等级
        oss_ << getTimeString() << " [" << levelToString(lv) << "] > [" << file << ":" << line << "] | ";

    }

    Log::~Log() {
        if (!enabled) {
            return; // 如果日志未启用，则直接返回
        }
        oss_ << std::endl; // 在日志消息末尾添加换行符
        fputs(oss_.str().c_str(), g_file); // 将日志消息写入文件
        fflush(g_file); // 刷新文件缓冲区，确保日志立即写入文件
    }

    const char* Log::levelToString(Level lv) {
        switch (lv) {
            case Level::Debug: return "DEBUG";
            case Level::Info:  return "INFO";
            case Level::Warn:  return "WARN";
            case Level::Error: return "ERROR";
            case Level::Fatal: return "FATAL";
            default:           return "UNKNOWN";
        }
    }
}