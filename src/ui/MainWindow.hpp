#pragma once
#include <QFutureWatcher>
#include <QMainWindow>
#include "core/Diagnostic.hpp"
class QLabel;
class QLineEdit;
class QProgressBar;
class QPushButton;
class QTableView;
class QTextEdit;
class QModelIndex;
namespace opencodescan {
class IAnalysisEngine;
class SettingsService;
class DiagnosticsTableModel;
class MainWindow final : public QMainWindow {
public:
    MainWindow(opencodescan::SettingsService& settingsService,
               opencodescan::IAnalysisEngine& analysisEngine,
               QWidget* parent = nullptr);
    ~MainWindow() override;
private:
    void setupUi();
    void restoreSettings();
    void persistSettings();
    void browseForProject();
    void startScan();
    void cancelScan();
    void exportJsonReport();
    void exportHtmlReport();
    void exportSarifReport();
    void handleScanFinished();
    void handleScanProgress(const opencodescan::ScanProgress& progress);
    void showAnalysisResult(const opencodescan::AnalysisResult& result);
    void updateDiagnosticDetails(const QModelIndex& current, const QModelIndex& previous);
    [[nodiscard]] opencodescan::AnalysisRequest buildRequestFromUi() const;
    [[nodiscard]] QStringList parseMultiValue(const QString& text) const;
    [[nodiscard]] QString formatSummaryText(const opencodescan::AnalysisResult& result) const;
    [[nodiscard]] QString availableRulesTooltip() const;
    enum class ReportFormat {
        Json,
        Html,
        Sarif
    };
    bool exportReport(ReportFormat format);

    opencodescan::SettingsService& settingsService_;
    opencodescan::IAnalysisEngine& analysisEngine_;
    QLineEdit* projectPathEdit_ {nullptr};
    QLineEdit* includePathsEdit_ {nullptr};
    QLineEdit* definesEdit_ {nullptr};
    QLineEdit* excludedPathsEdit_ {nullptr};
    QLineEdit* enabledRulesEdit_ {nullptr};
    QPushButton* browseButton_ {nullptr};
    QPushButton* startScanButton_ {nullptr};
    QPushButton* cancelScanButton_ {nullptr};
    QPushButton* exportJsonButton_ {nullptr};
    QPushButton* exportHtmlButton_ {nullptr};
    QPushButton* exportSarifButton_ {nullptr};
    QLabel* summaryLabel_ {nullptr};
    QLabel* progressLabel_ {nullptr};
    QProgressBar* progressBar_ {nullptr};
    QTableView* diagnosticsView_ {nullptr};
    QTextEdit* detailsView_ {nullptr};
    DiagnosticsTableModel* diagnosticsModel_ {nullptr};
    QFutureWatcher<opencodescan::AnalysisResult>* scanWatcher_ {nullptr};
    opencodescan::AnalysisResult lastResult_;
    opencodescan::CancelToken cancelToken_;
    bool scanInProgress_ {false};
};
} // namespace opencodescan
