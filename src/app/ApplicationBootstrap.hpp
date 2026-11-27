#pragma once
#include <memory>
class QApplication;
namespace opencodescan {
class IAnalysisEngine;
class SettingsService;
class MainWindow;
}
class ApplicationBootstrap final {
public:
    explicit ApplicationBootstrap(QApplication& application);
    ~ApplicationBootstrap();
    int run();
private:
    QApplication& application_;
    std::unique_ptr<opencodescan::SettingsService> settingsService_;
    std::unique_ptr<opencodescan::IAnalysisEngine> analysisEngine_;
    std::unique_ptr<opencodescan::MainWindow> mainWindow_;
};
