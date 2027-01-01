#pragma once

#include "collection/FileNamePattern.h"

#include <QDialog>
#include <QList>
#include <QString>

class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
class QListWidget;
class QListWidgetItem;
class QMenu;
class QPushButton;

namespace pl {
class Database;
}

namespace pl {

// Builds the naming protocol for an exported collection's files: the name is
// a row of part chips (scientific name, date taken, town, author, custom
// text, ...), each with ✕ to take it out, moved by dragging or Alt+←/→;
// "+ Add Part" offers the parts not used yet. Below: how they're joined. A
// live preview renders the pattern against a few real photos from the tree.
class FileNamingDialog : public QDialog
{
    Q_OBJECT

public:
    // A photo the preview shows its name for.
    struct Sample
    {
        collection::NameFields fields;
        QString suffix;
    };

    FileNamingDialog(pl::Database &db, int projectId, const collection::FileNamePattern &pattern,
                     const QString &authorName, QWidget *parent = nullptr);
    // Library photos, or ones being downloaded from iNaturalist: which parts
    // are offered, and whether the preview has a name before.
    enum class For { Library, Download };
    // For naming other photos than an export's (renaming library files):
    // `samples` are previewed, `hint` says what the names are for.
    FileNamingDialog(const QList<Sample> &samples, const collection::FileNamePattern &pattern,
                     const QString &authorName, const QString &hint, QWidget *parent = nullptr, For use = For::Library);

    collection::FileNamePattern pattern() const;
    QString authorName() const;

    // A sensible starting pattern when the user has never built one.
    static collection::FileNamePattern defaultPattern();

private:
    static QList<Sample> loadSamples(pl::Database &db, int projectId);
    void setPattern(const collection::FileNamePattern &pattern);
    void applyPreset(int index);
    void addPart(collection::NameToken token);   // asks for custom text
    void addToken(collection::NameToken token, const QString &text);
    void removePart(int row);
    void moveSelected(int delta);
    void editCustomText(QListWidgetItem *item);
    void fillAddMenu();
    void updatePreview();

    bool eventFilter(QObject *watched, QEvent *event) override;

    QList<Sample> m_samples;
    For m_for = For::Library;

    QComboBox *m_presets;
    QListWidget *m_chosen;   // the parts as chips, in order
    QPushButton *m_add;
    QMenu *m_addMenu;
    QComboBox *m_separator;
    QComboBox *m_dateFormat;
    QCheckBox *m_spacesToSeparator;
    QLineEdit *m_author;
    QLabel *m_preview;
    QLabel *m_warning;
    QPushButton *m_ok;
};

} // namespace pl
