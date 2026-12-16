#pragma once
#include <QWidget>
#include <functional>
#include <memory>
#include <string>
#include <filesystem>
#include <QtCore/QJsonObject>
namespace xu5 { struct ProgrammingProgress; }

class ChipEditor : public QWidget {
public:
    // Callback only queues the programming request. No socket or protocol in this widget.
    using Program = std::function<void(const std::string&)>;
    explicit ChipEditor(const QString& defaultDirectory, Program program, QWidget* parent=nullptr);
    ~ChipEditor() override;
    void appendLog(const QString& text);
    void setProgrammingStatus(const xu5::ProgrammingProgress& progress);
    void setTheme(bool dark);
    std::string programmingBits()const;
    QJsonObject configurationSnapshot()const;
    void saveConfiguration(const std::filesystem::path& directory)const;
    bool loadConfiguration(const std::filesystem::path& directory);
    bool loadConfiguration(const QJsonObject& snapshot,const std::filesystem::path& experimentFile);
private:
    struct Impl;
    std::unique_ptr<Impl> ui_;
};
