#pragma once
#include "core/IReportExporter.hpp"
namespace opencodescan {
// Writes SARIF 2.1.0, readable by GitHub code scanning and the VS Code SARIF viewer.
class SarifReportExporter final : public IReportExporter {
public:
    [[nodiscard]] bool exportReport(const AnalysisResult& result,
                                    const QString& targetFilePath,
                                    QString* errorMessage = nullptr) const override;
};
} // namespace opencodescan
