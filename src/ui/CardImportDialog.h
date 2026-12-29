#pragma once

#include "organise/CardImporter.h"
#include "ui/CardImportJob.h"

#include <QDialog>
#include <QDate>
#include <QList>
#include <QSet>
#include <QStringList>

#include <atomic>
#include <memory>

class QCheckBox;
class QDialogButtonBox;
class QLabel;
class QLineEdit;
class QListWidget;
class QListWidgetItem;
class QProgressBar;

namespace pl {

class Application;

// Import from Card: the cards found (drives with a DCIM folder) and any
// folder chosen, as rows; what's on the one picked as a row per day, each
// with the folder it will go into and a tick box to leave it out; and where
// the day folders go. Import closes it: request() is then what to copy, for a
// CardImportJob to do in the background.
class CardImportDialog : public QDialog
{
    Q_OBJECT

public:
    explicit CardImportDialog(Application &app, QWidget *parent = nullptr);
    ~CardImportDialog() override;

    const CardImportJob::Request &request() const { return m_request; }

    // Adds `path` to the sources (if it isn't there) and reads it: what
    // Choose Folder… does with the folder chosen.
    void setSource(const QString &path);

private:
    QString currentSource() const;
    QListWidgetItem *addSourceRow(const QString &path, bool card);
    void fitSources();
    void chooseSource();
    void chooseDestination();
    void survey();            // what's on the card, on a worker
    // The destination changed: which files were imported there before (the
    // card isn't read again).
    void destinationChanged();
    void startUnticked();      // the days with nothing new are left out
    void showSurvey();         // the day rows and the source row's chips
    void showInto();           // where the first day's folder will be
    void startImport();
    void updateButtons();
    void showMessage(const QString &text, const QString &tone = QStringLiteral("muted"));
    QList<organise::CardImporter::Source> filesToCopy() const;

    Application &m_app;
    QListWidget *m_sources = nullptr;
    QLabel *m_noCard = nullptr;
    QListWidget *m_days = nullptr;
    QLineEdit *m_destination = nullptr;
    QLineEdit *m_name = nullptr;
    QLabel *m_into = nullptr;
    QLabel *m_message = nullptr;
    QCheckBox *m_again = nullptr;
    QProgressBar *m_progress = nullptr;
    QDialogButtonBox *m_buttons = nullptr;
    QSet<QDate> m_leftOut;   // days unticked

    QList<organise::CardImporter::Source> m_files;
    int m_surveyGeneration = 0;
    bool m_surveying = false;
    std::shared_ptr<std::atomic<bool>> m_surveyCancel;   // the survey running
    QString m_surveyedSource;                            // what m_files is from
    QString m_markedDestination;                         // ...and whose log marked it
    CardImportJob::Request m_request;
};

} // namespace pl
