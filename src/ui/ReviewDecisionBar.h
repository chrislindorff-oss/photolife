#pragma once

#include <QFrame>
#include <QList>
#include <QString>

class QAction;
class QLabel;
class QLineEdit;
class QListWidget;
class QListWidgetItem;
class QPushButton;
class QVBoxLayout;

namespace pl {

class FlowLayout;

// Under Review's photos: the question ("Is this Scarlet Robin?"), the names
// it could be, a search, and the decisions, each with its key. Only the
// controls: ReviewPane connects them and does the deciding.
class ReviewDecisionBar : public QFrame
{
    Q_OBJECT

public:
    struct Choice
    {
        qint64 inatId = 0;
        QString name;
        QString commonName;
        QString rank;
        QString via;        // how it was found
        double score = 0;
        QString label() const;       // the one name that comes first (View > Display…)
        QString fullLabel() const;
    };

    explicit ReviewDecisionBar(QWidget *parent = nullptr);

    void setQuestion(const QString &question, const QString &detail);
    // The names offered as buttons, best first, and the one chosen (0: none).
    void setChoices(const QList<Choice> &choices, qint64 chosen);
    // Chosen from elsewhere (the search, a name used lately): among the
    // buttons, first when it's new to them.
    void choose(const Choice &choice);
    Choice chosen() const;
    const QList<Choice> &choices() const { return m_choices; }

    // Names used lately, keys 1 to 6. Shown for photos with no suggestion.
    void setRecent(const QList<Choice> &recent);
    bool chooseRecent(int index);
    // What the search found, listed under it; empty and not searching: hidden.
    void setResults(const QList<Choice> &results, bool searching);
    void endSearch();
    // Above the names: iNaturalist's suggestions.
    void insertPanel(QWidget *panel);
    static void setKeyed(QPushButton *button, const QString &text, const QString &key);

    QLineEdit *search;
    QPushButton *confirm, *skip, *noMatch, *undo, *identify, *suggest, *more, *folder;
    QAction *genusAction, *placeAction, *treeAction, *identifyAction, *viewAction;
    QAction *folderInfo, *applyAction, *subfoldersAction, *ignoreAction, *organiseAction, *suggestAction;

signals:
    void chosenChanged();
    void searchLeft();   // Esc, or a result taken: back to the queue

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    void rebuildChoices();
    void takeResult(QListWidgetItem *item);

    QLabel *m_question;
    QLabel *m_detail;
    QVBoxLayout *m_layout;
    QWidget *m_choiceRow;
    FlowLayout *m_choiceFlow;
    QWidget *m_recentRow;
    FlowLayout *m_recentFlow;
    QListWidget *m_results;
    QList<Choice> m_choices;
    QList<Choice> m_recent;
    QList<Choice> m_found;
    QList<QWidget *> m_choiceButtons;
    QList<QWidget *> m_recentButtons;
    qint64 m_chosen = 0;
};

} // namespace pl
