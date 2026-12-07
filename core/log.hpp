#pragma once
#include <sstream>
#include <chrono>
#include <iomanip>
#include <debugapi.h>
#include <type_traits>
#include <string>

namespace log_module {
    enum class Level { Debug, Info, Warn, Error, Fatal};  // 日志等级

    // 显式初始化：打开文件、设最低等级。返回 bool 让你判断失败
    bool init(const char* filePath, Level minLevel);
    void shutdown();
    std::string wideToUtf8(const wchar_t* s);  // 将 wchar_t* 转为 UTF-8 std::string

    class Log {
    public:
        Log(const char* file, int line, Level lv);
        ~Log();     // 日志输出位置
        template<typename T> 
        Log& operator<<(const T& v) {
            if (enabled) {
                if constexpr (std::is_convertible_v<T, const wchar_t*>) {
                    oss_ << wideToUtf8(v);  // 如果是 const wchar_t*，转换为 UTF-8
                } else if constexpr (std::is_same_v<T, std::wstring>) {
                    oss_ << wideToUtf8(v.c_str());  // 如果是 std::wstring，转换为 UTF-8
                } else {
                    oss_ << v;  // 否则直接拼接
                }
            }
            return *this; // 返回当前对象以支持链式调用;  // 拼接
        }
        Log(const Log&) = delete;   // 禁止拷贝，防止临时对象被复制后提前析构
        Log& operator=(const Log&) = delete;
    private:
        std::ostringstream oss_;
        bool enabled;

        std::string getTimeString() const;  // 获取当前时间的字符串表示
        static const char* levelToString(Level lv);  // 将日志等级转换为字符串表示
    };
}

#define LOG_DEBUG  log_module::Log(__FILE__, __LINE__, log_module::Level::Debug)
#define LOG_INFO   log_module::Log(__FILE__, __LINE__, log_module::Level::Info)
#define LOG_WARN   log_module::Log(__FILE__, __LINE__, log_module::Level::Warn)
#define LOG_ERROR  log_module::Log(__FILE__, __LINE__, log_module::Level::Error)
#define LOG_FATAL  log_module::Log(__FILE__, __LINE__, log_module::Level::Fatal)