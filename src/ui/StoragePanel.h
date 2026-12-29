#pragma once

#include <QList>
#include <QString>
#include <QWidget>

class QComboBox;
class QLabel;
class QProgressBar;
class QPushButton;

namespace pl {

class Application;

// Settings > Catalogues, "On this computer" (was Storage Usage): how much
// disk the catalogue and each of PhotoLife's caches take, each with a bar
// against the total, and a way to clear what can be fetched or made again
// -- map tiles, iNaturalist's reference photos, and thumbnails of photos no
// longer in any catalogue on this computer. Photos themselves are never
// touched. Clearing asks first; what it removed is said on the panel.
class StoragePanel : public QWidget
{
    Q_OBJECT

public:
    explicit StoragePanel(Application &app, QWidget *parent = nullptr);

    void measure();   // sizes, on a worker

signals:
    void measured();   // the sizes are shown (tests)

private:
    void clearCache(int row);
    void removeUnusedThumbnails();
    void setBusy(bool busy);
    void showMessage(const QString &text, const QString &tone);

    struct Row
    {
        QString name;
        QString dir;          // empty for the catalogue
        QLabel *size = nullptr;
        QProgressBar *bar = nullptr;
        QPushButton *button = nullptr;
    };

    Application &m_app;
    QList<Row> m_rows;
    QLabel *m_total = nullptr;
    QLabel *m_message = nullptr;
    QComboBox *m_tileLimit = nullptr;
    int m_generation = 0;     // each measure() bumps it: older answers are dropped
};

} // namespace pl
