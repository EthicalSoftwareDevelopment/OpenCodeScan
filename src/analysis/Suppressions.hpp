#pragma once
#include <QRegularExpression>
#include <QString>
#include <QStringList>
#include <QVector>
namespace opencodescan {

// Inline suppression comments, clang-tidy style:
//   code(); // NOLINT                      -> suppress every rule on this line
//   code(); // NOLINT(OCS-RULE-TODO, ...)  -> suppress only the listed rules (wildcards allowed)
//   // NOLINTNEXTLINE[(rules)]             -> suppress on the following line
//   // NOLINTBEGIN[(rules)] ... // NOLINTEND[(rules)] -> suppress a block of lines
// Markers are only recognised inside comments.
class InlineSuppressions {
public:
    explicit InlineSuppressions(const QStringList& sourceLines);
    [[nodiscard]] bool isSuppressed(const QString& ruleId, int line) const;
    [[nodiscard]] bool isEmpty() const;
private:
    struct Entry {
        QStringList rulePatterns;
        int firstLine {0};
        int lastLine {0};
    };
    QVector<Entry> entries_;
};

// Project-level ignore file (.opencodescanignore in the project root).
//   # comment
//   third_party/                 -> suppress all rules for everything under third_party/
//   *.generated.cpp              -> suppress all rules for matching files in any directory
//   OCS-RULE-TODO: tests/**      -> suppress one rule (wildcards allowed) for matching files
// Globs are gitignore-like: '*' and '?' do not cross '/', '**' does, a pattern without '/' matches
// at any depth, and a pattern also matches everything inside a matching directory.
// Paths are relative to the project root, use '/', and are matched case-insensitively.
class IgnoreFile {
public:
    [[nodiscard]] static QString fileName();
    [[nodiscard]] static IgnoreFile load(const QString& projectRootPath, QStringList* notes = nullptr);
    [[nodiscard]] static IgnoreFile parse(const QString& projectRootPath, const QString& contents);
    [[nodiscard]] bool isSuppressed(const QString& ruleId, const QString& filePath) const;
    [[nodiscard]] int entryCount() const;
private:
    struct Entry {
        QString rulePattern;
        QRegularExpression pathExpression;
    };
    QString projectRootPath_;
    QVector<Entry> entries_;
};

} // namespace opencodescan
