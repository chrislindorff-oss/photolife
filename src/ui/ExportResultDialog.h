#pragma once

#include "collection/ExportEngine.h"

#include <QDialog>

namespace pl {

// After an export that needs a look: what was copied, skipped and renamed,
// the photos that couldn't be copied (with why), and files in the collection
// that aren't part of this export -- in one window, with Open Folder. An
// export that simply worked says so in the status bar instead.
class ExportResultDialog : public QDialog
{
    Q_OBJECT

public:
    explicit ExportResultDialog(const collection::ExportSummary &summary, QWidget *parent = nullptr);

    // Whether `summary` has anything this window would show beyond the counts.
    static bool worthShowing(const collection::ExportSummary &summary);
    // "123 copied · 40 already there · 2 failed"
    static QString counts(const collection::ExportSummary &summary);
};

} // namespace pl
