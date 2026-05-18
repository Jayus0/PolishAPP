#include "logger.h"

Logger &Logger::instance()
{
    static Logger instance;
    return instance;
}

void Logger::init(const QString &logPath, int rotationDays)
{
    if(m_logger)
    {
//        qWarning("Logger 已经初始化，跳过初始化!");
        return;
    }

    // 确保目录存在
    QDir dir(logPath);
    if(!dir.exists())
        dir.mkdir(".");

    // 创建日志文件名
    QString filePath= logPath + "/logger.log";

    try
    {
        m_logger = spdlog::daily_logger_mt("App",
                                           filePath.toStdString(),
                                           0,
                                           0,
                                           false,
                                           rotationDays);

        // 设置日志格式
        spdlog::set_pattern("[%l][%n][%Y-%m-%d %H:%M:%S]: %v");
        m_logger->set_level(spdlog::level::level_enum::trace);
        m_logger->flush_on(spdlog::level::info);
    }
    catch (const spdlog::spdlog_ex& ex)
    {
        qWarning("日志类初始化失败：%s", ex.what());
    }
}

void Logger::log(spdlog::level::level_enum level, const QString &className, const QString &message)
{
    init("./log/", 30);
    if(!m_logger)
    {
        qWarning("日志类尚未初始化，先初始化日志类!");
        return;
    }

    std::string msg = QString("[%1] %2").arg(className, message).toStdString();
    m_logger->log(level, msg);
}

Logger::Logger(QObject *parent) : QObject(parent)
{

}

Logger::~Logger()
{
    if(m_logger)
        m_logger->flush();
}
