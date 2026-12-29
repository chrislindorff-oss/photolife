#pragma once

#include <QWidget>

#include <functional>

class QLabel;
class QLineEdit;
class QListWidget;
class QPushButton;

namespace pl {

class Database;
class DialogMessage;

// File > Settings > Learned Names (Advanced): the names PhotoLife has learned
// from your corrections in Review -- what a word in your file names means, or
// that it isn't a taxon at all -- one row each, with a filter. Forgetting one
// puts the photos it decided back in the review queue on the next Match
// Library run.
class LearnedNamesPage : public QWidget
{
    Q_OBJECT

public:
    explicit LearnedNamesPage(Database &db, QWidget *parent = nullptr);

    // Asked before forgetting: false (e.g. a read-only server catalogue) stops it.
    void setCanEdit(std::function<bool()> canEdit) { m_canEdit = std::move(canEdit); }
    // Read the names again (they may have been learned meanwhile).
    void reload();
    int count() const;

signals:
    void aliasesChanged();

private:
    void applyFilter();
    void forgetSelected();
    void updateButtons();

    Database &m_db;
    std::function<bool()> m_canEdit;
    QLineEdit *m_filter = nullptr;
    QLabel *m_summary = nullptr;
    QListWidget *m_list = nullptr;
    QPushButton *m_forget = nullptr;
    DialogMessage *m_message = nullptr;
};

} // namespace pl
