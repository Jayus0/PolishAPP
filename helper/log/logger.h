#ifndef LOGGER_H
#define LOGGER_H

#include <QObject>
#include <memory>
#include <QDir>
#include "spdlog/spdlog.h"
#include "spdlog/common.h"
#include "spdlog/sinks/daily_file_sink.h"


class Logger : public QObject
{
    Q_OBJECT
public:
    // 获取日志单例
    static Logger& instance();

    // 初始化日志类，只初始化一次
    void init(const QString& logPath, int rotationDays = 7);

    // 写入日志
    void log(spdlog::level::level_enum level, const QString& className, const QString& message);

private:
    explicit Logger(QObject *parent = nullptr);

    ~Logger();

    // 禁止拷贝
    Logger(const Logger&) = delete;

    Logger& operator = (Logger&) = delete;

    // 禁止移动
    Logger(Logger&) = delete;

    Logger& operator = (Logger&&) = delete;

private:
    std::shared_ptr<spdlog::logger> m_logger;
};

#endif // LOGGER_H
