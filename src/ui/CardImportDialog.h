#pragma once

#include "organise/CardImporter.h"
#include "ui/CardImportJob.h"

#include <QDialog>
#include <QList>
#include <QStringList>

#include <atomic>
#include <memory>

class QCheckBox;
class QComboBox;
class QDialogButtonBox;
class QLabel;
class QLineEdit;
class QProgressBar;

namespace pl {

class Application;

// Import from Card: choose the card (one with a DCIM folder is found by
// itself) and where the photos go; it says what's on the card -- how many,
// over which days, and how many came off before. Import closes it: request()
// is then what to copy, for a CardImportJob to do in the background.
class CardImportDialog : public QDialog
{
    Q_OBJECT

public:
    explicit CardImportDialog(Application &app, QWidget *parent = nullptr);
    ~CardImportDialog() override;

    const CardImportJob::Request &request() const { return m_request; }

private:
    void chooseSource();
    void chooseDestination();
    void survey();            // what's on the card, on a worker
    // The destination changed: which files were imported there before (the
    // card isn't read again).
    void destinationChanged();
    void showSurvey();
    void startImport();
    void updateButtons();

    Application &m_app;
    QComboBox *m_source = nullptr;
    QLineEdit *m_destination = nullptr;
    QLineEdit *m_name = nullptr;
    QLabel *m_summary = nullptr;
    QCheckBox *m_again = nullptr;
    QProgressBar *m_progress = nullptr;
    QDialogButtonBox *m_buttons = nullptr;

    QList<organise::CardImporter::Source> m_files;
    int m_surveyGeneration = 0;
    bool m_surveying = false;
    std::shared_ptr<std::atomic<bool>> m_surveyCancel;   // the survey running
    QString m_surveyedSource;                            // what m_files is from
    QString m_markedDestination;                         // ...and whose log marked it
    CardImportJob::Request m_request;
};

} // namespace pl
