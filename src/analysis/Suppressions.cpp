#include "analysis/Suppressions.hpp"
#include <QDir>
#include <QFile>
#include <limits>
namespace opencodescan {
namespace {

constexpr int kOpenEnded = std::numeric_limits<int>::max();

bool ruleIdMatches(const QString& pattern, const QString& ruleId) {
    if (!pattern.contains(QLatin1Char('*')) && !pattern.contains(QLatin1Char('?'))) {
        return pattern.compare(ruleId, Qt::CaseInsensitive) == 0;
    }
    const QRegularExpression expression(
        QRegularExpression::anchoredPattern(QRegularExpression::wildcardToRegularExpression(pattern)),
        QRegularExpression::CaseInsensitiveOption);
    return expression.match(ruleId).hasMatch();
}

bool anyPatternMatches(const QStringList& patterns, const QString& ruleId) {
    if (patterns.isEmpty()) {
        return true;
    }
    for (const auto& pattern : patterns) {
        if (ruleIdMatches(pattern, ruleId)) {
            return true;
        }
    }
    return false;
}

QStringList parseRulePatterns(const QString& text) {
    QStringList patterns;
    for (const auto& part : text.split(QLatin1Char(','), Qt::SkipEmptyParts)) {
        const auto trimmed = part.trimmed();
        if (!trimmed.isEmpty()) {
            patterns << trimmed;
        }
    }
    return patterns;
}

QString globToRegularExpression(const QString& glob) {
    QString pattern = glob.trimmed();
    pattern.replace(QLatin1Char('\\'), QLatin1Char('/'));
    while (pattern.startsWith(QStringLiteral("./"))) {
        pattern.remove(0, 2);
    }
    bool anchored = pattern.startsWith(QLatin1Char('/'));
    while (pattern.startsWith(QLatin1Char('/'))) {
        pattern.remove(0, 1);
    }
    while (pattern.endsWith(QLatin1Char('/'))) {
        pattern.chop(1);
    }
    if (pattern.isEmpty()) {
        return {};
    }
    anchored = anchored || pattern.contains(QLatin1Char('/'));
    QString expression = QStringLiteral("^");
    if (!anchored) {
        expression += QStringLiteral("(?:.*/)?");
    }
    for (int index = 0; index < pattern.size(); ++index) {
        const QChar character = pattern.at(index);
        if (character == QLatin1Char('*')) {
            if (index + 1 < pattern.size() && pattern.at(index + 1) == QLatin1Char('*')) {
                ++index;
                if (index + 1 < pattern.size() && pattern.at(index + 1) == QLatin1Char('/')) {
                    ++index;
                    expression += QStringLiteral("(?:.*/)?");
                } else {
                    expression += QStringLiteral(".*");
                }
            } else {
                expression += QStringLiteral("[^/]*");
            }
        } else if (character == QLatin1Char('?')) {
            expression += QStringLiteral("[^/]");
        } else {
            expression += QRegularExpression::escape(QString(character));
        }
    }
    expression += QStringLiteral("(?:/.*)?$");
    return expression;
}

} // namespace

InlineSuppressions::InlineSuppressions(const QStringList& sourceLines) {
    static const QRegularExpression marker(
        QStringLiteral("(?://|/\\*).*?\\bNOLINT(NEXTLINE|BEGIN|END)?\\b(?:\\(([^)]*)\\))?"));
    for (int index = 0; index < sourceLines.size(); ++index) {
        const auto& line = sourceLines.at(index);
        if (!line.contains(QStringLiteral("NOLINT"))) {
            continue;
        }
        const auto match = marker.match(line);
        if (!match.hasMatch()) {
            continue;
        }
        const int lineNumber = index + 1;
        const auto kind = match.captured(1);
        const auto patterns = parseRulePatterns(match.captured(2));
        if (kind.isEmpty()) {
            entries_.push_back({patterns, lineNumber, lineNumber});
        } else if (kind == QStringLiteral("NEXTLINE")) {
            // The rules are text based, so a directive that names a rule (e.g. "NOLINTNEXTLINE(OCS-RULE-NULL-LITERAL)")
            // can trigger that same rule on its own comment-only line. Cover that line as well.
            const bool commentOnlyLine = line.left(match.capturedStart(0)).trimmed().isEmpty();
            entries_.push_back({patterns, commentOnlyLine ? lineNumber : lineNumber + 1, lineNumber + 1});
        } else if (kind == QStringLiteral("BEGIN")) {
            entries_.push_back({patterns, lineNumber, kOpenEnded});
        } else {
            for (auto& entry : entries_) {
                if (entry.lastLine == kOpenEnded && (patterns.isEmpty() || entry.rulePatterns == patterns)) {
                    entry.lastLine = lineNumber;
                }
            }
        }
    }
}

bool InlineSuppressions::isSuppressed(const QString& ruleId, const int line) const {
    if (line <= 0) {
        return false;
    }
    for (const auto& entry : entries_) {
        if (line >= entry.firstLine && line <= entry.lastLine && anyPatternMatches(entry.rulePatterns, ruleId)) {
            return true;
        }
    }
    return false;
}

bool InlineSuppressions::isEmpty() const {
    return entries_.isEmpty();
}

QString IgnoreFile::fileName() {
    return QStringLiteral(".opencodescanignore");
}

IgnoreFile IgnoreFile::load(const QString& projectRootPath, QStringList* notes) {
    QFile file(QDir(projectRootPath).filePath(fileName()));
    if (!file.exists()) {
        return parse(projectRootPath, {});
    }
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        if (notes != nullptr) {
            *notes << QStringLiteral("Unable to read %1; no ignore entries were applied.").arg(fileName());
        }
        return parse(projectRootPath, {});
    }
    auto ignoreFile = parse(projectRootPath, QString::fromUtf8(file.readAll()));
    if (notes != nullptr) {
        *notes << QStringLiteral("Loaded %1 suppression entries from %2.").arg(ignoreFile.entryCount()).arg(fileName());
    }
    return ignoreFile;
}

IgnoreFile IgnoreFile::parse(const QString& projectRootPath, const QString& contents) {
    static const QRegularExpression scopedLine(QStringLiteral("^([A-Za-z][A-Za-z0-9_*?-]+)\\s*:\\s*(.+)$"));
    static const QRegularExpression lineBreak(QStringLiteral("\\r?\\n"));
    IgnoreFile ignoreFile;
    ignoreFile.projectRootPath_ = projectRootPath.isEmpty() ? QString() : QDir::cleanPath(projectRootPath);
    QString text = contents;
    if (text.startsWith(QChar(0xFEFF))) {
        text.remove(0, 1);
    }
    for (const auto& rawLine : text.split(lineBreak)) {
        const auto line = rawLine.trimmed();
        if (line.isEmpty() || line.startsWith(QLatin1Char('#'))) {
            continue;
        }
        QString rulePattern;
        QString glob = line;
        const auto match = scopedLine.match(line);
        if (match.hasMatch()) {
            rulePattern = match.captured(1);
            glob = match.captured(2).trimmed();
        }
        const auto expression = globToRegularExpression(glob);
        if (expression.isEmpty()) {
            continue;
        }
        ignoreFile.entries_.push_back({rulePattern, QRegularExpression(expression, QRegularExpression::CaseInsensitiveOption)});
    }
    return ignoreFile;
}

bool IgnoreFile::isSuppressed(const QString& ruleId, const QString& filePath) const {
    if (entries_.isEmpty() || projectRootPath_.isEmpty() || filePath.isEmpty()) {
        return false;
    }
    const auto relativePath = QDir::fromNativeSeparators(QDir(projectRootPath_).relativeFilePath(QDir::cleanPath(filePath)));
    if (relativePath == QStringLiteral("..")
        || relativePath.startsWith(QStringLiteral("../"))
        || QDir::isAbsolutePath(relativePath)) {
        return false;
    }
    for (const auto& entry : entries_) {
        if ((entry.rulePattern.isEmpty() || ruleIdMatches(entry.rulePattern, ruleId))
            && entry.pathExpression.match(relativePath).hasMatch()) {
            return true;
        }
    }
    return false;
}

int IgnoreFile::entryCount() const {
    return entries_.size();
}

} // namespace opencodescan

