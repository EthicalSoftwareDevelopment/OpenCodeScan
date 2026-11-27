#include "reporting/SarifReportExporter.hpp"
#include <QDir>
#include <QFile>
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QUrl>
#ifndef OPENCODESCAN_VERSION
#define OPENCODESCAN_VERSION "0.0.0"
#endif
namespace opencodescan {
namespace {

const QString kRootUriBaseId = QStringLiteral("PROJECTROOT");

QString sarifLevel(const Severity severity) {
    switch (severity) {
    case Severity::Info:
        return QStringLiteral("note");
    case Severity::Warning:
        return QStringLiteral("warning");
    case Severity::Error:
    case Severity::Critical:
        return QStringLiteral("error");
    }
    return QStringLiteral("none");
}

QJsonObject textObject(const QString& text) {
    QJsonObject object;
    object.insert(QStringLiteral("text"), text);
    return object;
}

QString directoryUri(const QString& path) {
    auto uri = QUrl::fromLocalFile(path).toString(QUrl::FullyEncoded);
    if (!uri.endsWith(QLatin1Char('/'))) {
        uri += QLatin1Char('/');
    }
    return uri;
}

// Returns an empty object when the diagnostic is not attached to a file (for example scan-level notices).
QJsonObject makeArtifactLocation(const QString& projectRootPath, const QString& filePath) {
    const auto cleanFile = QDir::cleanPath(filePath);
    const auto cleanRoot = projectRootPath.isEmpty() ? QString() : QDir::cleanPath(projectRootPath);
    if (cleanFile.isEmpty() || cleanFile == QStringLiteral(".")
        || (!cleanRoot.isEmpty() && cleanFile.compare(cleanRoot, Qt::CaseInsensitive) == 0)) {
        return {};
    }
    QJsonObject artifactLocation;
    if (!cleanRoot.isEmpty()) {
        const auto relativePath = QDir::fromNativeSeparators(QDir(cleanRoot).relativeFilePath(cleanFile));
        const bool insideRoot = relativePath != QStringLiteral("..")
            && !relativePath.startsWith(QStringLiteral("../"))
            && !QDir::isAbsolutePath(relativePath);
        if (insideRoot) {
            artifactLocation.insert(QStringLiteral("uri"), QString::fromLatin1(QUrl::toPercentEncoding(relativePath, "/")));
            artifactLocation.insert(QStringLiteral("uriBaseId"), kRootUriBaseId);
            return artifactLocation;
        }
    }
    artifactLocation.insert(QStringLiteral("uri"), QUrl::fromLocalFile(cleanFile).toString(QUrl::FullyEncoded));
    return artifactLocation;
}

QJsonObject makeRuleObject(const RuleMetadata& rule) {
    QJsonObject defaultConfiguration;
    defaultConfiguration.insert(QStringLiteral("level"), sarifLevel(rule.defaultSeverity));
    defaultConfiguration.insert(QStringLiteral("enabled"), rule.enabledByDefault);
    QJsonObject properties;
    properties.insert(QStringLiteral("category"), toDisplayString(rule.category));
    properties.insert(QStringLiteral("tags"), QJsonArray {toDisplayString(rule.category)});
    QJsonObject ruleObject;
    ruleObject.insert(QStringLiteral("id"), rule.id);
    ruleObject.insert(QStringLiteral("name"), rule.name);
    ruleObject.insert(QStringLiteral("shortDescription"), textObject(rule.name));
    ruleObject.insert(QStringLiteral("fullDescription"), textObject(rule.description.isEmpty() ? rule.name : rule.description));
    ruleObject.insert(QStringLiteral("defaultConfiguration"), defaultConfiguration);
    ruleObject.insert(QStringLiteral("properties"), properties);
    return ruleObject;
}

} // namespace

bool SarifReportExporter::exportReport(const AnalysisResult& result,
                                       const QString& targetFilePath,
                                       QString* errorMessage) const {
    QFile file(targetFilePath);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        if (errorMessage != nullptr) {
            *errorMessage = QStringLiteral("Unable to open report file for writing: %1").arg(QDir::cleanPath(targetFilePath));
        }
        return false;
    }

    // Every result must reference a rule, so scan-level diagnostics (OCS-SCAN, ...) get a minimal rule entry.
    QVector<RuleMetadata> rules = result.availableRules;
    QHash<QString, int> ruleIndexById;
    for (int index = 0; index < rules.size(); ++index) {
        ruleIndexById.insert(rules.at(index).id, index);
    }
    for (const auto& diagnostic : result.diagnostics) {
        if (!ruleIndexById.contains(diagnostic.ruleId)) {
            RuleMetadata synthetic;
            synthetic.id = diagnostic.ruleId;
            synthetic.name = diagnostic.ruleId;
            synthetic.description = QStringLiteral("Scan-level diagnostic emitted by the OpenCodeScan engine.");
            synthetic.defaultSeverity = diagnostic.severity;
            ruleIndexById.insert(synthetic.id, rules.size());
            rules.push_back(synthetic);
        }
    }

    QJsonArray rulesArray;
    for (const auto& rule : rules) {
        rulesArray.push_back(makeRuleObject(rule));
    }

    QJsonArray resultsArray;
    for (const auto& diagnostic : result.diagnostics) {
        QJsonObject resultObject;
        resultObject.insert(QStringLiteral("ruleId"), diagnostic.ruleId);
        resultObject.insert(QStringLiteral("ruleIndex"), ruleIndexById.value(diagnostic.ruleId));
        resultObject.insert(QStringLiteral("level"), sarifLevel(diagnostic.severity));
        resultObject.insert(QStringLiteral("message"), textObject(diagnostic.message));

        const auto artifactLocation = makeArtifactLocation(result.projectRootPath, diagnostic.filePath);
        if (!artifactLocation.isEmpty()) {
            QJsonObject physicalLocation;
            physicalLocation.insert(QStringLiteral("artifactLocation"), artifactLocation);
            if (diagnostic.line > 0) {
                QJsonObject region;
                region.insert(QStringLiteral("startLine"), diagnostic.line);
                if (diagnostic.column > 0) {
                    region.insert(QStringLiteral("startColumn"), diagnostic.column);
                }
                physicalLocation.insert(QStringLiteral("region"), region);
            }
            QJsonObject location;
            location.insert(QStringLiteral("physicalLocation"), physicalLocation);
            resultObject.insert(QStringLiteral("locations"), QJsonArray {location});
        }

        QJsonObject properties;
        properties.insert(QStringLiteral("severity"), toDisplayString(diagnostic.severity));
        if (!diagnostic.remediationHint.isEmpty()) {
            properties.insert(QStringLiteral("remediationHint"), diagnostic.remediationHint);
        }
        resultObject.insert(QStringLiteral("properties"), properties);
        resultsArray.push_back(resultObject);
    }

    QJsonArray notificationsArray;
    for (const auto& note : result.notes) {
        QJsonObject notification;
        notification.insert(QStringLiteral("level"), QStringLiteral("note"));
        notification.insert(QStringLiteral("message"), textObject(note));
        notificationsArray.push_back(notification);
    }
    QJsonObject invocation;
    invocation.insert(QStringLiteral("executionSuccessful"), !result.summary.cancelled);
    if (result.generatedAtUtc.isValid()) {
        invocation.insert(QStringLiteral("endTimeUtc"), result.generatedAtUtc.toUTC().toString(Qt::ISODate));
    }
    invocation.insert(QStringLiteral("toolExecutionNotifications"), notificationsArray);

    QJsonObject driver;
    driver.insert(QStringLiteral("name"), QStringLiteral("OpenCodeScan"));
    driver.insert(QStringLiteral("version"), QStringLiteral(OPENCODESCAN_VERSION));
    driver.insert(QStringLiteral("rules"), rulesArray);
    QJsonObject tool;
    tool.insert(QStringLiteral("driver"), driver);

    QJsonObject run;
    run.insert(QStringLiteral("tool"), tool);
    if (!result.projectRootPath.isEmpty()) {
        QJsonObject rootBase;
        rootBase.insert(QStringLiteral("uri"), directoryUri(QDir::cleanPath(result.projectRootPath)));
        QJsonObject originalUriBaseIds;
        originalUriBaseIds.insert(kRootUriBaseId, rootBase);
        run.insert(QStringLiteral("originalUriBaseIds"), originalUriBaseIds);
    }
    run.insert(QStringLiteral("invocations"), QJsonArray {invocation});
    run.insert(QStringLiteral("results"), resultsArray);

    QJsonObject root;
    root.insert(QStringLiteral("$schema"), QStringLiteral("https://json.schemastore.org/sarif-2.1.0.json"));
    root.insert(QStringLiteral("version"), QStringLiteral("2.1.0"));
    root.insert(QStringLiteral("runs"), QJsonArray {run});

    const auto bytes = QJsonDocument(root).toJson(QJsonDocument::Indented);
    if (file.write(bytes) != bytes.size()) {
        if (errorMessage != nullptr) {
            *errorMessage = QStringLiteral("Failed while writing report file: %1").arg(QDir::cleanPath(targetFilePath));
        }
        return false;
    }
    return true;
}

} // namespace opencodescan

